// FO3.Module.dll: the FO3 Cheat Menu's tabs (Player, Character, Perks, Items, World, Tweaks, Debug) as app rows over
// its own cheat code (Tabs.cpp and Game.cpp, compiled with TRAINER), on SeHost, without FOSE.
// Game.cpp already runs console lines through the game's own Script functions (ctor 0x517010, SetText 0x517450,
// Run 0x518D30, dtor 0x519960) and reads numbers from the console output its ConsoleManager::Print hook captures; the
// one FOSE command the tabs used (GetNumericGameSetting) is an engine read under TRAINER.
// Per frame: the game's per-frame function 0x6EDBE0, called once per loop from WinMain's message loop (task report).
// FOSE 1.2 b2 has no main-loop hook; the module refuses with FOSE in the process (blocked fose_*.dll).
// Rows only record what the app wants; the engine toggles are synced on the second consecutive frame in the world.
#include "Tabs.cpp" // the mod's tab internals (its anonymous namespace), compiled once, here
#include "host.h"
#include <cstring>

namespace
{
#define SE_ROW_PREFIX "fo3."
#include "../Fallout/rows.h" // Sync, Rows, ApplyCarry, CarryTweak, Hex, HexOf, FormOf, ModuleDir, Narrow (shared with FNV)

    // ---- state ----
    // shortcut: the main menu and loading screens are read from engine bytes (task report); untested in the game
    bool g_leaving = false;  // a quit to the main menu was seen; cleared by the next loading screen
    UInt8 g_exitByte = 0;

    std::string State()
    {
        // FOSE 1.2b2 GameInterface.cpp (1.7): g_MenuVisibilityArray 0x011793DB, indexed by menu type - kMenuType_Message
        if (((UInt8*)0x011793DB)[kMenuType_Loading - kMenuType_Message]) { g_leaving = false; return "Loading"; }
        // OSGlobals (FOSE 1.3b2 g_OSGlobals 0x0107A0D4) +2: set by the pause menu's quit to the main menu (0x6799B1);
        // the game clears it again at 0x6E84CC (mov byte [eax+2],0, eax = OSGlobals from 0x6E84C3); only its rising edge counts, so a stale set byte
        // can't keep the module out of a later save
        auto os = *(UInt8**)0x0107A0D4;
        UInt8 exit = os ? os[2] : 0;
        if (exit && !g_exitByte) g_leaving = true;
        g_exitByte = exit;
        if (!Game::InGame() || g_leaving) return "TitleScreen";
        return "Running";
    }

    std::vector<se::Step> Steps(const std::vector<std::string>& syncRows)
    {
        const std::vector<std::string> tickRows{ "fo3.unlimitedAp", "fo3.unlimitedAmmo", "fo3.noRadiation" };
        return {
            // the mod's console print hook (its Game::Init): needed by every Eval; on the main thread, before any row
            // (ResolveFrame refused unless its 7 bytes are there; if they change before the first frame, every Eval throws)
            { "console", {}, [](const std::string&) { static bool done = false; if (!done) { done = true; Game::Init(nullptr); } } },
            { "spawned", { "fo3.spawn", "fo3.removeSpawned" }, [](const std::string& state) {
                if (state == "Loading" || state == "TitleScreen") s_spawned.clear(); // runtime ids are reused in another save
            } },
            { "settings", { "fo3.baseCarryWeight", "fo3.jumpHeight", "fo3.levelCap", "fo3.skillPointsPerLevel", "fo3.resetSettings", "fo3.unlimitedCarry" },
                [](const std::string& state) { // the rows s_vanilla serves
                if (state == "Running") for (const auto& s : SETTINGS) s_vanilla.try_emplace(s.gmst, GetSetting(s.gmst)); // launch values
            } },
            { "apply", syncRows, [](const std::string& state) { if (state == "Running" && g_wasLive) ApplySyncs(); } },
            { "tick", tickRows, [](const std::string& state) { if (state == "Running" && g_wasLive) Tabs::OnFrame(); } },
            { "track", {}, [](const std::string& state) { g_wasLive = state == "Running"; } },
        };
    }

    std::string BaseAV(const char* av) { return Num(Eval("player.GetBaseAV %s", av)); }

    // the mod's AVRow change: base value in steps, skills measured without the S.P.E.C.I.A.L. bonus
    std::string StepAV(const char* av, const std::string& name, int dir, int step, int lo, int hi)
    {
        int v = int(Eval("player.GetBaseAV %s", av));
        int target = (std::max)(lo, (std::min)(hi, v + dir * step));
        Run("player.SetAV %s 0", av);
        int bonus = int(Eval("player.GetBaseAV %s", av));
        Run("player.SetAV %s %d", av, (std::max)(0, target - bonus));
        return name + ": " + BaseAV(av);
    }

    std::vector<se::Entry> AVEntries(const char* const* avs, const UInt32* ids, int n)
    {
        std::vector<se::Entry> out;
        for (int i = 0; i < n; ++i) out.push_back({ avs[i], AVName(avs[i], ids[i]) + "  " + BaseAV(avs[i]) });
        return out;
    }

    std::string AVVerb(const char* const* avs, const UInt32* ids, int n, int verb, const std::string& key, int step, int lo, int hi, const char* none)
    {
        for (int i = 0; i < n; ++i) if (key == avs[i]) return StepAV(avs[i], AVName(avs[i], ids[i]), verb ? -1 : 1, step, lo, hi);
        throw se::InputError(none);
    }

    // FO3 has no GetPerkRank, but HasPerk prints "Perk Rank >> n" (the mod's BuildPerks)
    int Rank(BGSPerk* perk) { return int(Eval("player.HasPerk %08X", ((TESForm*)perk)->refID)); }

    // the mod's BuildPerks filter and labels
    std::vector<se::Entry> PerkEntries()
    {
        std::vector<BGSPerk*> perks;
        for (auto it = Game::Data()->perkList.Begin(); !it.End(); ++it)
            if (BGSPerk* perk = it.Get(); perk && Data(perk).isPlayable && !Data(perk).isHidden && !Game::Name((TESForm*)perk).empty())
                perks.push_back(perk);
        std::sort(perks.begin(), perks.end(), [](BGSPerk* a, BGSPerk* b) { return Game::Name((TESForm*)a) < Game::Name((TESForm*)b); });
        std::vector<se::Entry> out;
        for (BGSPerk* perk : perks)
        {
            int rank = Rank(perk), max = Data(perk).numRanks;
            out.push_back({ HexOf(((TESForm*)perk)->refID), Game::Name((TESForm*)perk) + "  " + (max > 1 ? Num(rank) + "/" + Num(max) : T(rank > 0 ? "Have" : "-")) });
        }
        return out;
    }

    std::string PerkVerb(int verb, const std::string& key)
    {
        TESForm* form = FormOf(key);
        if (form->typeID != kFormType_Perk) throw se::InputError("that is not a perk");
        auto perk = (BGSPerk*)form;
        int rank = Rank(perk);
        if (verb == 0 && rank >= Data(perk).numRanks) throw se::InputError(Game::Name(form) + ": already at the top rank");
        if (verb == 1 && rank <= 0) throw se::InputError(Game::Name(form) + ": you don't have it");
        Run(verb == 0 ? "player.AddPerk %08X" : "player.RemovePerk %08X", form->refID);
        return Game::Name(form) + T(": done");
    }

    const char* TypeName(UInt8 type)
    {
        for (const auto& t : ITEM_TYPES) if (t.type == type) return t.name;
        return "";
    }

    // the mod's AddItemRows over every item type
    std::vector<se::Entry> ItemEntries()
    {
        std::vector<std::pair<std::string, TESForm*>> items;
        auto add = [&](TESForm* o) {
            if (!IsItemType(o->typeID) || !IsPlayable(o)) return;
            std::string name = Game::Name(o);
            if (!name.empty()) items.push_back({ name, o });
        };
        for (TESBoundObject* o = Game::Data()->boundObjectList->first; o; o = o->next) add(o);
        for (auto it = Game::Data()->noteList.Begin(); !it.End(); ++it) if (it.Get()) add(it.Get()); // notes aren't bound objects
        std::sort(items.begin(), items.end());
        items.erase(std::unique(items.begin(), items.end()), items.end()); // a note can be in both lists
        std::vector<se::Entry> out;
        for (auto& [name, form] : items) out.push_back({ HexOf(form->refID), name + "  (" + T(TypeName(form->typeID)) + ")" });
        return out;
    }

    std::vector<se::Entry> MarkerEntries()
    {
        std::vector<se::Entry> out;
        for (const Marker& m : MapMarkers()) out.push_back({ HexOf(m.ref), m.name + "  (" + m.world + ")" });
        return out;
    }

    // the mod's BuildSpawn list: every named person and creature, once per name
    std::vector<se::Entry> ActorEntries()
    {
        std::map<std::string, UInt32> actors;
        for (TESBoundObject* o = Game::Data()->boundObjectList->first; o; o = o->next)
        {
            if (o->typeID != kFormType_NPC && o->typeID != kFormType_Creature) continue;
            std::string name = Game::Name(o);
            if (name.empty() || !name.compare(0, 13, "AudioTemplate")) continue;
            actors.try_emplace(name, o->refID);
        }
        std::vector<se::Entry> out;
        for (auto& [name, id] : actors) out.push_back({ HexOf(id), name });
        return out;
    }

    // the mod's OnTarget: the crosshair ref as the calling reference (FO3 doesn't compile "00012345.Cmd")
    std::string OnCrosshair(const char* cmd)
    {
        TESObjectREFR* ref = Game::Crosshair();
        if (!ref) throw se::InputError(T("Look at something first (crosshair)."));
        Game::RunOn(ref, "%s", cmd);
        return std::string(cmd) + T(": done");
    }

    std::vector<se::Row> MakeRows(std::vector<std::string>& syncRows)
    {
        g_sync.clear();
        g_want.clear();
        Rows r;
        // Player: Cheats (the mod's order), Instant
        r.Synced("godMode", "God mode", "Take no damage, unlimited ammo in the clip and AP (the console's tgm).", "Player",
            [] { return Game::GodMode(); }, [](bool on) { Run("ToggleGodMode"); s_cheat.god = on; });
        r.Flag("unlimitedAp", "Unlimited action points", "AP refill every frame, so VATS never runs dry.", s_cheat.ap);
        r.Flag("unlimitedAmmo", "Unlimited ammo", "Keeps at least 100 rounds of the ammo your weapon uses.", s_cheat.ammo);
        r.Flag("noRadiation", "No radiation", "Removes radiation as soon as you take it.", s_cheat.rads);
        // +10,000 on the base carry weight setting, not on the player (the mod's ModAV would be kept by a save)
        r.Synced("unlimitedCarry", "Unlimited carry weight", "Adds 10,000 to your carry weight while on.", "Player",
            [] { return s_cheat.carry; }, [](bool on) { s_cheat.carry = on; ApplyCarry(); });
        r.Synced("walkThroughWalls", "Walk through walls", "No collision; you can also fly up and down (the console's tcl).", "Player",
            [] { return Game::NoClip(); }, [](bool on) { Run("ToggleCollision"); s_cheat.noclip = on; });
        r.Do("healFully", "Heal fully", "Restores health and every crippled limb.", "Player", "Heal", Heal);
        r.Do("removeRadiation", "Remove radiation", "Sets your rads to zero.", "Player", "Remove", [] { Run("player.RestoreAV RadiationRads 10000"); });

        // Character ("+" verbs first: an action hotkey runs verb 0)
        r.Act("levelUp", "Level", "Raises the level by one and opens the level-up menu.", "Character", { "+1" },
            [](int, const std::string&) { Run("AdvancePCLevel"); return std::string("Level +1"); });
        r.Act("addXp", "Add XP", "Adds 1,000 or 10,000 XP.", "Character", { "+1,000", "+10,000" },
            [](int verb, const std::string&) { Run("player.RewardXP %d", verb ? 10000 : 1000); return std::string(verb ? "+10,000 XP" : "+1,000 XP"); });
        r.Act("caps", "Caps", "Adds or removes 1,000 caps.", "Character", { "+1,000", "-1,000" },
            [](int verb, const std::string&) { Run(verb ? "player.RemoveItem F 1000" : "player.AddItem F 1000"); return "Caps: " + Num(Eval("player.GetItemCount F")); });
        r.Act("karma", "Karma", "Changes karma by 100.", "Character", { "+100", "-100" },
            [](int verb, const std::string&) { Run("player.RewardKarma %d", verb ? -100 : 100); return "Karma: " + Num(Eval("player.GetAV Karma")); });
        r.List("special", "S.P.E.C.I.A.L.", "Base value, 1 to 10.", "Character", { "+1", "-1" },
            [] { return AVEntries(SPECIAL, SPECIAL_IDS, 7); },
            [](int verb, const std::string& key) { return AVVerb(SPECIAL, SPECIAL_IDS, 7, verb, key, 1, 1, 10, "pick a S.P.E.C.I.A.L. value first"); });
        r.List("skills", "Skills", "Base value in steps of 5, up to 100.", "Character", { "+5", "-5" },
            [] { return AVEntries(SKILLS, SKILL_IDS, 13); },
            [](int verb, const std::string& key) { return AVVerb(SKILLS, SKILL_IDS, 13, verb, key, 5, 0, 100, "pick a skill first"); });
        r.Do("changeAppearance", "Change appearance", "Opens the character creation face editor (the console's showracemenu).", "Character", "Open", [] { Run("ShowRaceMenu"); });

        // Perks
        r.List("perks", "Perks", "Add or remove a rank.", "Perks", { "Add rank", "Remove rank" }, PerkEntries, PerkVerb);

        // Items
        static const int AMOUNTS[] = { 1, 5, 10, 50, 100, 500, 1000 };
        r.List("items", "Items", "Every item the game and the DLC have, the type in brackets.", "Items",
            { "Give 1", "Give 5", "Give 10", "Give 50", "Give 100", "Give 500", "Give 1000" }, ItemEntries,
            [](int verb, const std::string& key) {
                TESForm* item = FormOf(key);
                if (!IsItemType(item->typeID)) throw se::InputError("that is not an item");
                int n = AMOUNTS[(std::max)(0, (std::min)(6, verb))];
                Run("player.AddItem %08X %d", item->refID, n);
                return T("Added: ") + Num(n) + " x " + Game::Name(item);
            });

        // World
        r.List("teleport", "Teleport", "Every map marker, in the DLC worlds too.", "World", { "Teleport" }, MarkerEntries,
            [](int, const std::string& key) {
                for (const Marker& m : MapMarkers())
                    if (m.ref == Hex(key)) { Run("player.MoveTo %08X", m.ref); return T("Teleporting to ") + m.name; }
                throw se::InputError("that map marker is gone");
            });
        r.List("spawn", "Spawn people and creatures", "Every named person and creature, including the DLC and other mods. Spawns next to you.", "World",
            { "Spawn 1", "Spawn 5", "Spawn 10", "Spawn 50" }, ActorEntries,
            [](int verb, const std::string& key) {
                TESForm* form = FormOf(key);
                if (form->typeID != kFormType_NPC && form->typeID != kFormType_Creature) throw se::InputError("that is not a person or creature");
                static const int counts[] = { 1, 5, 10, 50 };
                int n = counts[(std::max)(0, (std::min)(3, verb))];
                for (int i = 0; i < n; ++i) PlaceActor(form);
                return T("Spawned: ") + Num(n) + " x " + Game::Name(form);
            });
        r.Act("removeSpawned", "Remove everything you spawned", "Deletes the people and creatures you spawned since you last loaded a save, alive or dead.", "World", { "Remove" },
            [](int, const std::string&) { return T("Removed: ") + Num(RemoveSpawned()); });
        r.Do("showMapMarkers", "Show all map markers", "Every location on the map, ready for fast travel (the console's tmm 1).", "World", "Show", [] { Run("tmm 1"); });
        r.Number("timeOfDay", "Time of day", "The hour, 0 to 23.", "World", 0, 23,
            [](double v) { Run("set GameHour to %d", int(v)); }, [] { return double(int(Eval("GetGlobalValue GameHour"))); });
        r.Number("timeScale", "Time scale", "Game minutes per real minute (default 30).", "World", 1, 1000,
            [](double v) { Run("set TimeScale to %d", int(v)); }, [] { return Eval("GetGlobalValue TimeScale"); }).def = 30;
        r.Act("unlockTarget", "Unlock", "Opens a locked door, container or terminal under the crosshair.", "World", { "Unlock" },
            [](int, const std::string&) { return OnCrosshair("Unlock"); });
        r.Act("killTarget", "Kill", "Kills the person or creature under the crosshair.", "World", { "Kill" },
            [](int, const std::string&) { return OnCrosshair("Kill"); });
        r.Act("resurrectTarget", "Resurrect", "Brings the dead person or creature under the crosshair back.", "World", { "Resurrect" },
            [](int, const std::string&) { return OnCrosshair("Resurrect 1"); });

        // Tweaks: game settings are not saved; off (disconnect) puts back the value the game had when the module first saw it
        static const char* const SETTING_IDS[] = { "baseCarryWeight", "jumpHeight", "levelCap", "skillPointsPerLevel" };
        for (int i = 0; i < 4; ++i)
        {
            const auto& s = SETTINGS[i];
            auto& row = r.Number(SETTING_IDS[i], s.name, s.info, "Tweaks", s.lo, s.hi,
                [gmst = s.gmst](double v) { SetSetting(gmst, float(v), false); }, [gmst = s.gmst] { return double(GetSetting(gmst)); });
            row.off = [gmst = s.gmst] { if (auto it = s_vanilla.find(gmst); it != s_vanilla.end()) SetSetting(gmst, it->second, false); };
        }
        CarryTweak(r.all[r.all.size() - 4]); // baseCarryWeight
        r.Do("resetSettings", "Reset game settings", "Back to the values of the game and DLC.", "Tweaks", "Reset", [] {
            for (const auto& [gmst, v] : s_vanilla) SetSetting(gmst.c_str(), v, false);
            g_carryTweak.reset();
            ApplyCarry(); // keeps Unlimited carry's 10,000 while it is on
        });
        r.Number("speedMult", "Movement speed %", "Stored in the save. Default 100.", "Tweaks", 50, 500,
            [](double v) { Run("player.SetAV SpeedMult %d", int(v)); }, [] { return Eval("player.GetBaseAV SpeedMult"); }).def = 100;

        // Debug
        auto& where = r.Add("whereAmI", "Where you are", "Cell, position and the crosshair target (base).", "Debug", se::Info);
        where.entries = [](const std::string&) {
            auto p = Game::Player();
            TESObjectCELL* cell = p->parentCell;
            char ids[64] = "-";
            if (TESObjectREFR* ref = Game::Crosshair())
                snprintf(ids, sizeof ids, "%08X (%08X)", ref->refID, ref->baseForm ? ref->baseForm->refID : 0);
            return std::vector<se::Entry>{
                { "cell", std::string(T("Cell")) + ": " + (cell ? Game::Name((TESForm*)cell) : "-") },
                { "pos", std::string(T("Position")) + ": " + Num(int(p->posX)) + " / " + Num(int(p->posY)) + " / " + Num(int(p->posZ)) },
                { "target", std::string(T("Target (base)")) + ": " + ids },
            };
        };
        r.Console("aiOff", "AI off", "Everyone stands still (the console's ToggleAI).", s_debug.ai, "ToggleAI");
        r.Console("combatAiOff", "Combat AI off", "No one attacks (ToggleCombatAI).", s_debug.combatAI, "ToggleCombatAI");
        r.Console("undetectable", "Undetectable", "No one notices you (ToggleDetection).", s_debug.detection, "ToggleDetection");
        r.Do("questTarget", "Go to the quest target", "Teleports you to the marker of the active quest, for a stuck quest (MoveToQuestTarget).", "Debug", "Go", [] { Run("MoveToQuestTarget"); });
        r.Do("killAll", "Kill everyone nearby", "Kills every actor in the loaded area, companions too (KillAllActors).", "Debug", "Kill", [] { Run("KillAllActors"); });
        r.Act("crippleLimbs", "Cripple limbs", "Cripples it (DamageAV); Heal fully on the Player tab fixes it.", "Debug",
            { "Head", "Torso", "Left arm", "Right arm", "Left leg", "Right leg", "Both legs" },
            [](int verb, const std::string&) {
                if (verb >= 6) { Run("player.DamageAV %s 100", LIMBS[4]); Run("player.DamageAV %s 100", LIMBS[5]); }
                else Run("player.DamageAV %s 100", LIMBS[(std::max)(0, verb)]);
                return std::string(T("Cripple limbs")) + T(": done");
            });
        r.Console("freeCamera", "Free camera", "Fly the camera around (ToggleFlyCam).", s_debug.flyCam, "ToggleFlyCam");
        r.Console("hideHud", "Hide HUD and menus", "For screenshots (ToggleMenus).", s_debug.menus, "ToggleMenus");
        r.Console("collisionGeometry", "Collision geometry", "Shows collision shapes (ToggleCollisionGeometry).", s_debug.collision, "ToggleCollisionGeometry");
        r.Console("grassOff", "Grass off", "ToggleGrass", s_debug.grass, "ToggleGrass");
        r.Console("treesOff", "Trees off", "ToggleTrees", s_debug.trees, "ToggleTrees");
        r.Console("skyOff", "Sky off", "ToggleSky", s_debug.sky, "ToggleSky");
        r.Do("freeCellMemory", "Free cell memory", "Unloads cells you aren't in (PurgeCellBuffers); can help with stutter after long sessions.", "Debug", "Free", [] { Run("PurgeCellBuffers"); });

        syncRows = r.syncs;
        return r.all;
    }

    // the game's per-frame function (task report): push ecx; push esi; mov esi, [0xD9B2A0]
    constexpr unsigned char FRAME_ENTRY[8]{ 0x51, 0x56, 0x8B, 0x35, 0xA0, 0xB2, 0xD9, 0x00 };
    // the 7 bytes the mod's HookPrint (Game.cpp) checks and overwrites: push -1; push 0xC642C6
    constexpr unsigned char PRINT_ENTRY[7]{ 0x6A, 0xFF, 0x68, 0xC6, 0x42, 0xC6, 0x00 };

    // after the version and module checks passed (1.7.0.3, no FOSE)
    void* ResolveFrame()
    {
        auto site = reinterpret_cast<unsigned char*>(0x006EDBE0);
        if (std::memcmp(site, FRAME_ENTRY, sizeof FRAME_ENTRY) != 0)
        {
            se::Log("refused: the per-frame function 0x006EDBE0 is already hooked or is not 1.7.0.3's");
            return nullptr;
        }
        // every Eval reads the console text the mod's print hook captures: without it no row could read a value
        if (std::memcmp(reinterpret_cast<void*>(0x0062B190), PRINT_ENTRY, sizeof PRINT_ENTRY) != 0)
        {
            se::Log("refused: ConsoleManager::Print 0x0062B190 is already hooked or is not 1.7.0.3's");
            return nullptr;
        }
        return site;
    }
}

// Game.h's log for the mod's _MESSAGE lines: beside the module, never in the game folder
void Log(const char* fmt, ...)
{
    static FILE* f = fopen((ModuleDir() + "FO3.Module.cheats.log").c_str(), "w");
    if (!f) return;
    va_list args;
    va_start(args, fmt);
    vfprintf(f, fmt, args);
    va_end(args);
    fputc('\n', f);
    fflush(f);
}

// Used by trainer_start's first frame and by the test DLL's row table; touches no game data.
se::Game FO3Make()
{
    se::Game g;
    g.name = "Fallout 3";
    g.version = [] { return Narrow(se::ExeVersion()); };
    g.state = State;
    std::vector<std::string> syncRows;
    g.rows = MakeRows(syncRows);
    g.frame = Steps(syncRows);
    return g;
}

#ifdef SE_TEST
std::string FO3SyncSelfTest() { return SyncSelfTest(); } // FO3.Module.Test.dll only
#endif

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    // 1.7.0.3 only; never with FOSE (the installed exe's start stub loads fose_1_7.dll itself, and the mod's own plugin
    // would run every cheat twice)
    return se::Start(pipeName, FO3Make, ResolveFrame, { { L"1.7.0.3" }, { L"fose_*.dll", L"FO3CheatMenu.dll" } });
}
