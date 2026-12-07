// FO4.Module.dll: the FO4 Cheat Menu's tabs (Player, Character, Perks, Items, World, Tweaks) as app rows over its own
// cheat code (Game.cpp, included here with TRAINER), on SeHost, without F4SE. F4SE 0.7.9's static library is linked for
// its game types and 1.11.240 addresses, as the mod's release build links it; F4SE itself is never loaded.
// Per frame: the main loop's frame function 0xC339D0 (task report). Console lines: the game's console execute function
// 0x1036250 (shims.cpp), queued and run later in the same frame by the console's queue runner, as typed lines are.
// God, Immortal and No Clip: the engine's own switches (setters 0xD60000/0xD60060, toggle 0x2D50F0), synced by state byte.
// Saves: the No Reload magazines are put back around every save (SaveGame detour); a load runs the mod's BeforeLoad.
#include <windows.h>
#define WritePrivateProfileStringA(...) ((void)0) // the mod's WritePrivateProfileStringA calls (its INI writes) compile to nothing
#include "Game.cpp"
#undef WritePrivateProfileStringA
#include "f4se/GameAPI.h"
#include "host.h"
#ifdef HUB_PROBE
#include "../Fallout/probe_load.h" // test build only: loads a save from the main menu
#endif
#include <atomic>
#include <cmath>
#include <cstring>
#include <optional>
#include <stdexcept>

namespace
{
    template <class T> T* At(uintptr_t rva) { return reinterpret_cast<T*>(RelocationManager::s_baseAddr + rva); }

    using se::ModuleDir;
    using se::Narrow;

    std::string Hex(UInt32 v) { char b[16]; sprintf_s(b, "%08X", v); return b; }

    UInt32 KeyId(const std::string& key)
    {
        char* end = nullptr;
        UInt32 v = strtoul(key.c_str(), &end, 16);
        if (key.empty() || *end) throw se::InputError("pick an entry first");
        return v;
    }

    // ---- the sites ResolveFrame checks (task report: probe bytes from the 1.11.240 exe) ----
    struct Site { uintptr_t rva; std::vector<unsigned char> bytes; const char* what; };
    const Site SITES[] = {
        { 0xC339D0, { 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x48, 0x89, 0x70, 0x10, 0x48, 0x89, 0x78, 0x18, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56 }, "the frame function" },
        { 0x1036250, { 0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xAC, 0x24, 0x78, 0xF8, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0x88, 0x08, 0x00, 0x00 }, "the console execute function" },
        { 0xBEE0B0, { 0x44, 0x88, 0x44, 0x24, 0x18 }, "BGSSaveLoadGame::SaveGame" },
        { 0xBEE760, { 0x48, 0x89, 0x5C, 0x24, 0x18 }, "BGSSaveLoadGame::LoadGame" },
        { 0xD60000, { 0x88, 0x0D, 0x97, 0x0A, 0x5A, 0x02, 0xC3 }, "the god mode setter (byte 0x3300A9D)" },
        { 0xD60060, { 0x88, 0x0D, 0x38, 0x0A, 0x5A, 0x02, 0xC3 }, "the immortal mode setter (byte 0x3300A9E)" },
        { 0x2D50F0, { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0x3D, 0x47, 0x38, 0xE1, 0x02, 0x00 }, "the collision toggle (byte 0x30E8944)" },
    };

    // ---- engine switches: rows say what the app wants, the apply step makes the game's byte match ----
    struct Engine { const char* toggle; uintptr_t state; void (*set)(bool on); int want = -1; }; // want -1: no opinion (a tgm typed in the console stays)
    Engine g_engine[] = {
        { "god", 0x3300A9D, [](bool on) { At<void(bool)>(0xD60000)(on); } },
        { "immortal", 0x3300A9E, [](bool on) { At<void(bool)>(0xD60060)(on); } },
        { "noclip", 0x30E8944, [](bool) { At<void()>(0x2D50F0)(); } }, // flips it; byte set = collision off ("Collision -> Off")
    };

    void ApplyEngine()
    {
        for (auto& e : g_engine)
        {
            if (e.want < 0) continue;
            if ((*At<UInt8>(e.state) != 0) != (e.want == 1)) e.set(e.want == 1);
            if (e.want == 0) e.want = -1; // switched back: the game's again
        }
    }

    // ---- carry weight through the game setting, not the mod's saved actor-value modifier ----
    // Unlimited carry and Tweaks > Base carry weight share fAVDCarryWeightBase: the setting is the Tweaks value (or the
    // launch value) plus 100,000 while the toggle is on. Game settings are not saved.
    std::optional<float> g_carryTweak;
    bool g_carry = false;

    Setting* Gs(const char* gmst)
    {
        Setting* s = GetGameSetting(gmst);
        if (!s || s->GetType() != Setting::kType_Float) throw std::runtime_error(std::string("game setting ") + gmst + " is missing");
        return s;
    }

    void ApplyCarryGS()
    {
        const Tweak& t = kTweaks[0];
        Setting* s = Gs(t.gmst);
        s_vanillaGS.try_emplace(t.gmst, s->data.f32);
        s->data.f32 = g_carryTweak.value_or(s_vanillaGS[t.gmst]) + (g_carry ? kCarryBonus : 0.0f);
    }

    // ---- state and frame steps ----
    std::string g_state;
    bool g_wasLive = false;
    DWORD g_mainTid = 0;

    // No Reload's and Unlimited Ammo's records point into the world they were made in. They are dropped without writing
    // when that world is gone (main menu, no player; not a frame without a parent cell, e.g. MoveTo) or a load ran where
    // BeforeLoad could not put them back first (off the main thread). Every save load goes through LoadGame (F4SE's
    // PreLoadGame relies on the same).
    bool g_worldGone = true;
    std::atomic<bool> g_staleRecords{ false };

    bool WorldGone(bool ui, bool mainMenu, bool player) { return !ui || mainMenu || !player; }

    void ForgetIfGone()
    {
        if (!g_worldGone && !g_staleRecords) return;
        s_capacity.clear();
        s_ammoAdded.clear();
        g_staleRecords = false;
    }

    std::string State()
    {
        if (!*g_ui) { g_worldGone = true; return g_state = "TitleScreen"; }
        static BSFixedString loading("LoadingMenu"), mainMenu("MainMenu");
        bool menu = (*g_ui)->IsMenuOpen(mainMenu);
        g_worldGone = WorldGone(true, menu, *g_player != nullptr);
        if ((*g_ui)->IsMenuOpen(loading)) return g_state = "Loading";
        if (menu || !Game::InGame()) return g_state = "TitleScreen";
        return g_state = "Running";
    }

    bool On(const char* id) { return FindToggle(id)->on; }

    // the mod's Tick::Run body without its carry modifier and console flush; 200 ms, ammo every second
    void TickStep()
    {
        static DWORD last, lastAmmo;
        DWORD now = GetTickCount();
        if (now - last < 200) return;
        last = now;
        if (!s_pendingSpawns.empty()) CollectSpawns();
        if (On("ap")) RestoreAV(kAV_ActionPoints);
        if (On("rads"))
            if (auto* rads = AV(kAV_Rads); rads && PlayerAV()->GetValue(rads) > 0) PlayerAV()->Mod(2, rads, -PlayerAV()->GetValue(rads));
        if (On("needs"))
            for (UInt32 id : { kAV_HC_Hunger, kAV_HC_Thirst, kAV_HC_Sleep })
                if (auto* av = AV(id)) PlayerAV()->SetBase(av, 0);
        // off: what the toggles changed goes back here, in the world (their off() can come during a load or on the main menu)
        if (On("noreload")) BigMagazine();
        else if (!s_capacity.empty()) RestoreMagazines();
        if (!(*g_player)->inventoryList || now - lastAmmo < 1000) return; // ItemCount reads 0 without an inventory: never top up on that
        lastAmmo = now;
        if (On("ammo")) KeepAmmo();
        else if (!s_ammoAdded.empty()) RemoveAddedAmmo();
    }

    // ---- save and load hooks ----
    using SaveFn = void (*)(void* mgr, const char* name, UInt8 unk);
    using LoadFn = bool (*)(void* mgr, const char* name, UInt8 unk, void* unk2);
    SaveFn g_saveOrig;
    LoadFn g_loadOrig;

    void SaveHook(void* mgr, const char* name, UInt8 unk)
    {
        // shortcut: a save from another thread keeps the raised magazines (not seen in the probe), logged
        if (GetCurrentThreadId() != g_mainTid) se::Log("save on another thread: No Reload's magazines stay in it");
        else { ForgetIfGone(); RestoreMagazines(); } // never through records of an unloaded world; the tick raises them again
        g_saveOrig(mgr, name, unk);
    }

    bool LoadHook(void* mgr, const char* name, UInt8 unk, void* unk2)
    {
        // off the main thread: drop the records on the main thread's next step instead (no write, no race on the maps)
        if (GetCurrentThreadId() != g_mainTid) { g_staleRecords = true; se::Log("load on another thread: BeforeLoad skipped, records dropped"); }
        else Game::BeforeLoad(); // as the mod at F4SE's PreLoadGame: the magazines back while their weapons exist
        return g_loadOrig(mgr, name, unk, unk2);
    }

    std::vector<se::Step> Steps()
    {
        return {
            { "hooks", { "fo4.noReload", "fo4.unlimitedAmmo" }, [](const std::string&) {
                if (g_mainTid) return;
                g_mainTid = GetCurrentThreadId();
                Log::s_file = _fsopen((ModuleDir() + "FO4.Module.cheats.log").c_str(), "w", _SH_DENYWR); // the mod's Log::Write lines
                if (!se::Detour(At<void>(0xBEE0B0), (void*)&SaveHook, (void**)&g_saveOrig)) throw std::runtime_error("save hook failed");
                if (!se::Detour(At<void>(0xBEE760), (void*)&LoadHook, (void**)&g_loadOrig)) throw std::runtime_error("load hook failed");
                se::Log("save and load hooks at 0xBEE0B0, 0xBEE760");
            } },
            { "world", { "fo4.teleport" }, [](const std::string& state) {
                ForgetIfGone(); // before tick: the only other step that writes through the records
                static bool scanned = false;
                if (state == "Running" && !scanned) { scanned = true; StartMarkerScan(); } // the mod did it at GameDataReady
            } },
            { "apply", { "fo4.godMode", "fo4.immortal", "fo4.noClip" }, [](const std::string& state) { if (state == "Running" && g_wasLive) ApplyEngine(); } },
            { "tick", { "fo4.unlimitedAp", "fo4.noRadiation", "fo4.noNeeds", "fo4.unlimitedAmmo", "fo4.noReload" },
                [](const std::string& state) { if (state == "Running" && g_wasLive) TickStep(); } },
#ifdef HUB_PROBE
            { "probe load", {}, [](const std::string& state) { ProbeLoad(state, [](const char* l) { return Menu::Console(l); }); } },
#endif
            { "track", {}, [](const std::string& state) { g_wasLive = state == "Running"; } },
        };
    }

    // ---- rows ----
    struct Rows
    {
        std::vector<se::Row> all;

        se::Row& Add(const char* id, const char* label, const char* descId, const char* tab, int kind)
        {
            se::Row r;
            r.id = std::string("fo4.") + id; r.label = label; r.tab = tab; r.kind = kind;
            if (const char* d = descId ? Desc(descId) : nullptr) r.desc = d;
            all.push_back(std::move(r));
            return all.back();
        }

        se::Row& Act(const char* id, const char* label, const char* descId, const char* tab, std::vector<std::string> verbs,
            std::function<std::string(int verb, const std::string& key)> act, int kind = se::Action)
        {
            auto& r = Add(id, label, descId, tab, kind);
            r.verbs = std::move(verbs);
            r.act = [act](double verb, const std::string&, const std::string& key) { return act(int(verb), key); };
            return r;
        }

        se::Row& Number(const char* id, const char* label, const char* descId, const char* tab, double lo, double hi,
            std::function<void(double)> run, std::function<std::optional<double>()> read)
        {
            auto& r = Add(id, label, descId, tab, se::Number);
            r.min = lo; r.max = hi; r.run = std::move(run); r.read = std::move(read);
            return r;
        }
    };

    const char* const TOGGLE_IDS[] = { "godMode", "immortal", "noClip", "unlimitedAp", "noRadiation", "unlimitedCarry", "noNeeds", "unlimitedAmmo", "noReload" };

    std::string Title(const char* upper) { std::string s(upper); for (size_t i = 1; i < s.size(); ++i) s[i] = char(tolower(s[i])); return s; }

    std::vector<se::Entry> ItemEntries()
    {
        std::vector<std::tuple<std::string, const char*, UInt32>> items;
        for (auto& c : Categories())
            for (UInt8 t : c.types)
            {
                if (t == kFormType_NPC_) continue; // the mod's NPCS category is the spawner (row "npcs"), not items
                auto& arr = FormsOfType(t);
                for (UInt32 i = 0; i < arr.count; i++)
                    if (Listed(arr[i])) items.emplace_back(Name(arr[i]), c.name, arr[i]->formID);
            }
        std::sort(items.begin(), items.end());
        // the mod's shortcut: same-name forms of one category collapse to one entry
        items.erase(std::unique(items.begin(), items.end(), [](auto& a, auto& b) { return std::get<0>(a) == std::get<0>(b) && std::get<1>(a) == std::get<1>(b); }), items.end());
        std::vector<se::Entry> out;
        for (auto& [name, cat, id] : items) out.push_back({ Hex(id), name + "  (" + Title(cat) + ")" });
        return out;
    }

    TESForm* ListedItem(const std::string& key)
    {
        TESForm* f = LookupFormByID(KeyId(key));
        if (f && f->formType != kFormType_NPC_ && Listed(f))
            for (auto& c : Categories())
                if (std::find(c.types.begin(), c.types.end(), f->formType) != c.types.end()) return f;
        throw se::InputError("that is not an item");
    }

    void NeedHasPerk() { if (!FindEval("HasPerk")) throw std::runtime_error("the game's HasPerk function is missing"); } // Eval would read rank 0

    BGSPerk* PerkOf(const std::string& key)
    {
        UInt32 id = KeyId(key);
        for (auto& [name, first] : PerkChains()) if (first->formID == id) return first;
        throw se::InputError("that is not a perk");
    }

    std::vector<std::pair<std::string, UInt32>>& ScannedMarkers()
    {
        if (!s_markersScanned) throw se::InputError("still reading the plugins' map markers, try again in a moment");
        return Markers();
    }

    TESObjectREFR* Target(bool npc)
    {
        TESObjectREFR* t = FindTarget();
        if (!t || !t->baseForm) throw se::InputError(npc ? "Face a person first." : "Face a door, container or person first.");
        if (npc && t->baseForm->formType != kFormType_NPC_) throw se::InputError("Face a person first.");
        return t;
    }

    std::string TargetName(TESObjectREFR* t) { const char* n = t->baseForm ? Name(t->baseForm) : nullptr; return n && *n ? n : Hex(t->formID); }

    float Glob(UInt32 id)
    {
        float v = GlobValue(id);
        if (v < 0) throw std::runtime_error("game global " + Hex(id) + " is missing");
        return v;
    }

    std::optional<double> ReadGlob(UInt32 id, double add = 0)
    {
        float v = GlobValue(id);
        return v < 0 ? std::nullopt : std::optional<double>(v + add);
    }

    ActorValueInfo* NeedAV(UInt32 id)
    {
        auto* av = AV(id);
        if (!av) throw std::runtime_error("actor value " + Hex(id) + " is missing");
        return av;
    }

    std::vector<se::Row> MakeRows()
    {
        Rows r;
        // Player: the mod's toggles in its order, through its own flags (s_toggles); the tick and apply steps act on them
        for (size_t i = 0; i < std::size(s_toggles); ++i)
        {
            Toggle* t = &s_toggles[i];
            auto& row = r.Add(TOGGLE_IDS[i], t->text, t->id, "Player", se::Toggle);
            row.run = [t](double) { t->on = true; };
            row.off = [t] { t->on = false; };
        }
        for (size_t i = 0; i < std::size(g_engine); ++i) // god, immortal, noclip: the first three toggles
        {
            Engine* e = &g_engine[i];
            r.all[i].run = [e](double) { FindToggle(e->toggle)->on = true; e->want = 1; };
            r.all[i].off = [e] { FindToggle(e->toggle)->on = false; e->want = 0; };
        }
        auto& carry = r.all[5];
        carry.run = [](double) { FindToggle("carry")->on = true; if (!g_carry) { g_carry = true; ApplyCarryGS(); } };
        carry.off = [] { FindToggle("carry")->on = false; g_carry = false; ApplyCarryGS(); };
        r.Act("heal", "Heal and Remove Rads", "heal", "Player", { "Heal" }, [](int, const std::string&) { Action("heal", 0); return std::string("Healed"); });

        // Character
        r.Act("levelUp", "Level Up", "levelup", "Character", { "+1" }, [](int, const std::string&) {
            int level = PlayerLevel();
            if (level <= 0) throw std::runtime_error("the player's level can't be read");
            Cmd("player.SetLevel %d", level + 1);
            return "Level " + std::to_string(level + 1);
        });
        r.Act("addXp", "Add 1000 XP", "xp", "Character", { "+1,000" }, [](int, const std::string&) { Action("xp", 0); return std::string("+1,000 XP"); });
        auto& special = r.Act("special", "S.P.E.C.I.A.L.", "av:", "Character", { "+1", "-1" }, [](int verb, const std::string& key) {
            UInt32 id = KeyId(key);
            if (id < kAV_Strength || id > kAV_Luck) throw se::InputError("pick a S.P.E.C.I.A.L. value first");
            auto* av = NeedAV(id);
            char k[16];
            sprintf_s(k, "av:%X", id);
            Action(k, verb ? -1 : 1);
            return std::string(av->GetFullName()) + ": " + std::to_string(int(PlayerAV()->GetBase(av)));
        }, se::List);
        special.entries = [](const std::string&) {
            std::vector<se::Entry> out;
            for (UInt32 id = kAV_Strength; id <= kAV_Luck; id++)
                if (auto* av = AV(id)) out.push_back({ Hex(id), std::string(av->GetFullName()) + "  " + std::to_string(int(PlayerAV()->GetBase(av))) });
            return out;
        };

        // Perks
        auto& perks = r.Act("perks", "Perks", "perk:", "Perks", { "Add rank", "Remove rank" }, [](int verb, const std::string& key) {
            NeedHasPerk();
            BGSPerk* first = PerkOf(key);
            int total, have = PerkRank(first, &total);
            if (verb == 0 && have >= total) throw se::InputError(std::string(first->GetFullName()) + ": already at the top rank");
            if (verb == 1 && have <= 0) throw se::InputError(std::string(first->GetFullName()) + ": you don't have it");
            Action(("perk:" + Hex(first->formID)).c_str(), verb ? -1 : 1);
            return std::string(first->GetFullName()) + (verb ? ": rank removed" : ": rank added");
        }, se::List);
        perks.entries = [](const std::string&) {
            NeedHasPerk();
            std::vector<se::Entry> out;
            for (auto& [name, first] : PerkChains())
            {
                int total, have = PerkRank(first, &total);
                out.push_back({ Hex(first->formID), name + "  " + std::to_string(have) + "/" + std::to_string(total) });
            }
            return out;
        };

        // Items
        static const int AMOUNTS[] = { 1, 5, 10, 50, 100, 500, 1000 };
        auto& items = r.Act("items", "Items", nullptr, "Items", { "Give 1", "Give 5", "Give 10", "Give 50", "Give 100", "Give 500", "Give 1000" },
            [](int verb, const std::string& key) {
                TESForm* item = ListedItem(key);
                int n = AMOUNTS[(std::max)(0, (std::min)(6, verb))];
                Cmd("player.AddItem %08X %d", item->formID, n);
                return "Added: " + std::to_string(n) + " x " + item->GetFullName();
            }, se::List);
        items.desc = "Every item of the game, the DLC and your mods, the category in brackets.";
        items.entries = [](const std::string&) { return ItemEntries(); };
        // NPC spawner (mod 1.6.0): the mod's Spawn without its INI write (the hub leaves no files); the tick collects the new refs
        static const int SPAWNS[] = { 1, 5, 10 };
        auto& npcs = r.Act("npcs", "Spawn NPCs", nullptr, "Items", { "Spawn 1", "Spawn 5", "Spawn 10" }, [](int verb, const std::string& key) {
            TESForm* f = LookupFormByID(KeyId(key));
            if (!f || f->formType != kFormType_NPC_ || !Listed(f)) throw se::InputError("that is not an NPC");
            int n = SPAWNS[(std::max)(0, (std::min)(2, verb))];
            s_pendingSpawns.push_back({ f->formID, n, RuntimeActors(), 0 });
            Cmd("player.PlaceAtMe %08X %d", f->formID, n);
            return "Spawned: " + std::to_string(n) + " x " + Name(f);
        }, se::List);
        npcs.desc = "People and creatures of the game, the DLC and your mods; they appear next to you.";
        npcs.entries = [](const std::string&) {
            std::vector<std::pair<std::string, UInt32>> list;
            auto& arr = FormsOfType(kFormType_NPC_);
            for (UInt32 i = 0; i < arr.count; i++) if (Listed(arr[i])) list.emplace_back(Name(arr[i]), arr[i]->formID);
            std::sort(list.begin(), list.end());
            list.erase(std::unique(list.begin(), list.end(), [](auto& a, auto& b) { return a.first == b.first; }), list.end()); // as the mod
            std::vector<se::Entry> out;
            for (auto& [name, id] : list) out.push_back({ Hex(id), name });
            return out;
        };
        r.Act("despawn", "Remove Spawned NPCs", nullptr, "Items", { "Remove" }, [](int, const std::string&) {
            return "Removed " + std::to_string(RemoveSpawned()) + " spawned NPCs";
        }).desc = "Removes the NPCs spawned since the last load.";
        r.Act("addAllJunk", "Add All Junk", "junk", "Items", { "+1", "+10", "+100" }, [](int verb, const std::string&) {
            static const int n[] = { 1, 10, 100 };
            Action("junk", n[(std::max)(0, (std::min)(2, verb))]);
            return std::string("Add All Junk: done");
        });
        r.Act("addAllComponents", "Add All Components", "components", "Items", { "+1", "+10", "+100" }, [](int verb, const std::string&) {
            static const int n[] = { 1, 10, 100 };
            Action("components", n[(std::max)(0, (std::min)(2, verb))]);
            return std::string("Add All Components: done");
        });

        // World
        r.Act("unlockTarget", "Unlock Target", "unlock", "World", { "Unlock" }, [](int, const std::string&) {
            TESObjectREFR* t = Target(false); Cmd("%08X.Unlock", t->formID); return "Unlocked: " + TargetName(t);
        });
        r.Act("killTarget", "Kill Target", "kill", "World", { "Kill" }, [](int, const std::string&) {
            TESObjectREFR* t = Target(true); Cmd("%08X.Kill", t->formID); return "Killed: " + TargetName(t);
        });
        r.Act("resurrectTarget", "Resurrect Target", "resurrect", "World", { "Resurrect" }, [](int, const std::string&) {
            TESObjectREFR* t = Target(true); Cmd("%08X.Resurrect", t->formID); return "Resurrected: " + TargetName(t);
        });
        r.Act("showMapMarkers", "Show All Map Markers", "markers", "World", { "Show" }, [](int, const std::string&) { Action("markers", 0); return std::string("Map markers shown"); });
        r.Number("timeScale", "Time Scale (default 20)", "timescale", "World", 1, 1000,
            [](double v) {
                auto* ts = (TESGlobal*)LookupFormByID(kGlob_TimeScale);
                if (!ts) throw std::runtime_error("game global TimeScale is missing");
                ts->value = float(v);
            }, [] { return ReadGlob(kGlob_TimeScale); }).def = kDefaultTimeScale;
        r.Number("hour", "Hour", "clock:hour", "World", 0, 23,
            [](double v) { float h = Glob(kGlob_GameHour); Cmd("Set GameHour to %.4f", int(v) + (h - std::floor(h))); },
            [] { auto h = ReadGlob(kGlob_GameHour); return h ? std::optional<double>(std::floor(*h)) : std::nullopt; });
        r.Number("day", "Day", "clock:", "World", 1, 31,
            [](double v) { SetGlob(kGlob_GameDay, float((std::min)(int(v), DaysInMonth(int(Glob(kGlob_GameMonth)))))); },
            [] { return ReadGlob(kGlob_GameDay); });
        r.Number("month", "Month", "clock:", "World", 1, 12,
            [](double v) {
                int day = int(Glob(kGlob_GameDay));
                SetGlob(kGlob_GameMonth, float(int(v)));
                SetGlob(kGlob_GameDay, float((std::min)(day, DaysInMonth(int(v)))));
            }, [] { return ReadGlob(kGlob_GameMonth); });
        r.Number("year", "Year", "clock:", "World", 2077, 2999,
            [](double v) { Glob(kGlob_GameYear); SetGlob(kGlob_GameYear, float(int(v) - 2000)); }, [] { return ReadGlob(kGlob_GameYear, 2000); });
        std::vector<std::string> weathers;
        for (auto& w : kWeathers) weathers.push_back(w.text);
        r.Act("weather", "Weather", "weather:", "World", weathers, [](int verb, const std::string&) {
            const Weather& w = kWeathers[(std::max)(0, (std::min)(int(std::size(kWeathers)) - 1, verb))];
            Cmd("ForceWeather %08X", w.id);
            return std::string("Weather: ") + w.text;
        });
        auto& tp = r.Act("teleport", "Teleport", "tp:", "World", { "Teleport" }, [](int, const std::string& key) {
            UInt32 id = KeyId(key);
            for (auto& [name, ref] : ScannedMarkers())
                if (ref == id) { Cmd("player.MoveTo %08X", ref); return "Teleporting to " + name; }
            throw se::InputError("that map marker is gone");
        }, se::List);
        tp.entries = [](const std::string&) {
            std::vector<se::Entry> out;
            for (auto& [name, id] : ScannedMarkers()) out.push_back({ Hex(id), name });
            return out;
        };
        auto fo4Area = []() -> std::pair<std::string, std::string> {
            Actor* p = *g_player;
            TESObjectCELL* c = p ? p->parentCell : nullptr;
            if (!c) throw se::InputError("load a save first");
            if (auto* ws = reinterpret_cast<TESForm*>(c->worldSpace))
                return { "ws:" + Hex(ws->formID), ws->GetFullName() ? ws->GetFullName() : "" };
            return { "cell:" + Hex(c->formID), c->GetFullName() ? c->GetFullName() : "" };
        };
        se::AddSavedPositions(r.all, "fo4.savepos", "fo4.saved", "World", L"FO4.positions.txt",
            [fo4Area]() -> se::Spot {
                auto [area, lbl] = fo4Area();
                Actor* p = *g_player;
                return { area, lbl, p->pos.x, p->pos.y, p->pos.z, "" };
            },
            [fo4Area](const se::Spot& s) -> std::string {
                auto [area, _] = fo4Area();
                if (!s.area.empty() && area != s.area)
                    throw se::InputError("enter " + (s.areaLabel.empty() ? s.area : s.areaLabel) + " first");
                Cmd("player.SetPos X %.0f", s.x);
                Cmd("player.SetPos Y %.0f", s.y);
                Cmd("player.SetPos Z %.0f", s.z);
                return "";
            });

        // Tweaks: game settings are not saved; off (disconnect) puts back the value the game had when first changed
        static const char* const TWEAK_IDS[] = { "baseCarryWeight", "jumpHeight", "fallHeight", "sprintApDrain" };
        for (int i = 0; i < 4; ++i)
        {
            const Tweak* t = &kTweaks[i];
            std::string descId = std::string("gs:") + t->gmst;
            auto& row = r.Number(TWEAK_IDS[i], t->text, descId.c_str(), "Tweaks", t->lo, t->hi,
                [t](double v) { Gs(t->gmst); SetTweak(*t, float(v), false); },
                [t]() -> std::optional<double> { Setting* s = GetGameSetting(t->gmst); return s && s->GetType() == Setting::kType_Float ? std::optional<double>(s->data.f32) : std::nullopt; });
            row.off = [t] { if (auto it = s_vanillaGS.find(t->gmst); it != s_vanillaGS.end()) SetTweak(*t, it->second, false); };
        }
        auto& carryTweak = r.all[r.all.size() - 4];
        carryTweak.run = [](double v) { g_carryTweak = float(v); ApplyCarryGS(); };
        carryTweak.read = []() -> std::optional<double> { return Gs(kTweaks[0].gmst)->data.f32 - (g_carry ? kCarryBonus : 0.0f); };
        carryTweak.off = [] { g_carryTweak.reset(); if (s_vanillaGS.count(kTweaks[0].gmst)) ApplyCarryGS(); };
        auto& travel = r.Add("noTravelTime", "No Time Passes During Fast Travel", "notraveltime", "Tweaks", se::Toggle);
        travel.run = [](double) { if (!s_noTravelTime) { Gs(kTravelGS); s_noTravelTime = true; ApplyNoTravelTime(); } };
        travel.off = [] { s_noTravelTime = false; ApplyNoTravelTime(); };
        r.Act("resetSettings", "Reset Game Settings", "gsreset", "Tweaks", { "Reset" }, [](int, const std::string&) {
            for (int i = 1; i < 4; ++i) if (s_vanillaGS.count(kTweaks[i].gmst)) SetTweak(kTweaks[i], s_vanillaGS[kTweaks[i].gmst], false);
            g_carryTweak.reset();
            if (s_vanillaGS.count(kTweaks[0].gmst)) ApplyCarryGS(); // keeps Unlimited carry's 100,000 while it is on
            return std::string("Game settings reset");
        });
        r.Number("speed", "Movement Speed % (default 100)", "speed", "Tweaks", 50, 500,
            [](double v) { PlayerAV()->SetBase(NeedAV(kAV_SpeedMult), float(v)); },
            []() -> std::optional<double> { auto* av = AV(kAV_SpeedMult); return av ? std::optional<double>(PlayerAV()->GetBase(av)) : std::nullopt; }).def = kDefaultSpeed;
        return r.all;
    }

    // after the version and module checks passed (1.11.240.0, no F4SE, not the mod)
    void* ResolveFrame()
    {
        for (const Site& s : SITES)
            if (std::memcmp(At<void>(s.rva), s.bytes.data(), s.bytes.size()) != 0)
            {
                char rva[16];
                sprintf_s(rva, "0x%X", unsigned(s.rva));
                se::Log(std::string("refused: ") + s.what + " at " + rva + " is already hooked or is not 1.11.240's");
                return nullptr;
            }
        return At<void>(SITES[0].rva);
    }
}

#ifdef SE_TEST // FO4.Module.Test.dll only: test code never ships
#include <thread>
// for the test DLL: "rva hexbytes" per checked site
std::string FO4Sites()
{
    std::string out;
    for (const Site& s : SITES)
    {
        char b[16];
        sprintf_s(b, "%X ", unsigned(s.rva));
        out += b;
        for (unsigned char c : s.bytes) { sprintf_s(b, "%02X", c); out += b; }
        out += "\n";
    }
    return out;
}

// for the test DLL: the record rules on a stand-in weapon (no game); 0 = pass, else the failed check
int FO4TestRecords()
{
    for (int m = 0; m < 8; ++m) // the world is there only with the UI, no main menu and a player (a null parent cell doesn't count)
        if (WorldGone(m & 1, m & 2, m & 4) != (m != 5)) return 1;
    alignas(16) unsigned char buf[sizeof(TESObjectWEAP::InstanceData)]{};
    auto* d = reinterpret_cast<TESObjectWEAP::InstanceData*>(buf);
    auto raised = [&] { s_capacity.clear(); s_capacity[d] = { 30, false }; d->ammoCapacity = 999; };
    auto saveOrig = g_saveOrig; auto loadOrig = g_loadOrig; auto tid = g_mainTid;
    g_saveOrig = [](void*, const char*, UInt8) {};
    g_loadOrig = [](void*, const char*, UInt8, void*) { return true; };
    g_mainTid = GetCurrentThreadId();
    int fail = 0;
    // a frame in the world: the records stay, a save puts the magazine back
    raised(); g_worldGone = false; ForgetIfGone();
    if (s_capacity.size() != 1) fail = 2;
    else { SaveHook(nullptr, "", 0); if (d->ammoCapacity != 30 || !s_capacity.empty()) fail = 3; }
    // main menu / no player: dropped, never written
    raised(); g_worldGone = true; ForgetIfGone();
    if (!fail && (!s_capacity.empty() || d->ammoCapacity != 999)) fail = 4;
    // a load off the main thread: the next step or save drops them without writing
    raised(); g_worldGone = false;
    std::thread([] { LoadHook(nullptr, "", 0, nullptr); }).join();
    if (!fail && (s_capacity.size() != 1 || d->ammoCapacity != 999)) fail = 5; // the other thread touched nothing
    SaveHook(nullptr, "", 0);
    if (!fail && (!s_capacity.empty() || d->ammoCapacity != 999 || g_staleRecords)) fail = 6;
    // a load on the main thread: BeforeLoad puts it back
    raised(); LoadHook(nullptr, "", 0, nullptr);
    if (!fail && (!s_capacity.empty() || d->ammoCapacity != 30)) fail = 7;
    s_capacity.clear(); g_worldGone = true;
    g_saveOrig = saveOrig; g_loadOrig = loadOrig; g_mainTid = tid;
    return fail;
}
#endif

// Used by trainer_start's first frame and by the test DLL's row table; touches no game data.
se::Game FO4Make()
{
    se::Game g;
    g.name = "Fallout 4";
    g.version = [] { return Narrow(se::ExeVersion()); };
    g.state = State;
    g.rows = MakeRows();
    g.frame = Steps();
    return g;
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    // 1.11.240 (next-gen) only; never with F4SE (f4se_loader.exe loads f4se_1_11_240.dll) or the mod's own plugin,
    // which would run every cheat twice
    return se::Start(pipeName, FO4Make, ResolveFrame, { { L"1.11.240.0" }, { L"f4se_*.dll", L"FO4CheatMenu.dll" } });
}
