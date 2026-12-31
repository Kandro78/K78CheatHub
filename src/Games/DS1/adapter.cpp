// DS1.Module.dll: Dark Souls: Remastered (Steam, DarkSoulsRemastered.exe, x64) rows on SeHost, injected after the game started; no mod installed.
// The game goes online by itself, so the module blocks its connections and keeps its online flag at 0 until it is restarted.
// A game that is online already is left alone, and no cheat runs in it.
#include "host.h"
#include "dllmain.cpp"

namespace
{
    std::string Utf8(const std::wstring& w)
    {
        int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string s(n, '\0');
        if (n) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
        return s;
    }
    std::string Num(long long v) { return Utf8(Number(v)); }

    se::Row Make(const char* id, const std::string& label, const char* tab, int kind, const char* desc)
    {
        se::Row r;
        r.id = std::string("ds1.") + id; r.label = label; r.tab = tab; r.kind = kind; r.desc = desc;
        return r;
    }

    se::Row Switch(int c, const char* id, const char* tab, const char* desc) // the frame step (CheatsTick) switches the game
    {
        se::Row r = Make(id, Utf8(kCheats[c].name), tab, se::Toggle, desc);
        r.run = [c](double) { g_val[c] = 1; };
        r.off = [c] { g_val[c] = 0; };
        return r;
    }

    se::Row Steps(int c, const char* id, const char* tab, const char* desc)
    {
        se::Row r = Make(id, Utf8(kCheats[c].name), tab, se::Number, desc);
        r.min = 0; r.max = kCheats[c].n - 1; r.def = kCheats[c].def;
        for (int k = 0; k < kCheats[c].n; ++k)
        {
            char b[24]; sprintf_s(b, c == cFov ? "%g=%d" : "%gx=%d", kCheats[c].steps[k], k);
            r.options.push_back(c == cFov && !k ? "Standard=0" : b);
        }
        r.run = [c](double v) {
            if (c == cGame && !g_speedReady) throw se::InputError("the game's clock could not be hooked");
            g_val[c] = (int)v;
        };
        r.off = [c] { g_val[c] = kCheats[c].def; };
        r.read = [c]() -> std::optional<double> { return g_val[c]; };
        return r;
    }

    se::Row Act(const char* id, const char* label, const char* tab, std::vector<std::string> verbs, std::function<std::string(int)> fn, const char* desc)
    {
        se::Row r = Make(id, label, tab, se::Action, desc);
        r.verbs = std::move(verbs);
        r.act = [fn](double verb, const std::string&, const std::string&) { return fn((int)verb); };
        return r;
    }

    se::Row Pick(const char* id, const char* label, const char* tab, std::vector<std::string> verbs, std::function<std::vector<se::Entry>()> entries,
                 std::function<std::string(int verb, const std::string& key)> fn, const char* desc)
    {
        se::Row r = Make(id, label, tab, se::List, desc);
        r.verbs = std::move(verbs);
        r.entries = [entries](const std::string&) { return entries(); };
        r.act = [fn](double verb, const std::string&, const std::string& key) { return fn((int)verb, key); };
        return r;
    }

    // Part of the save: no default, so a disconnect does not change them back.
    se::Row Saved(const char* id, const char* label, const char* tab, std::vector<std::string> options, int max, std::function<void(int)> set,
                  std::function<std::optional<double>()> read, const char* desc)
    {
        se::Row r = Make(id, label, tab, se::Number, desc);
        r.min = 0; r.max = max; r.options = std::move(options);
        r.run = [set](double v) { set((int)v); };
        r.read = read;
        return r;
    }

    // Travel and the game's own screens: not while the player is dead, and not over a list or screen that is already open.
    void Ready()
    {
        if (I32(Player() + 0x3E8) <= 0) throw se::InputError("not while you are dead");
        if (GameMenuOpen()) throw se::InputError("close the game's menu first");
    }

    // One owned weapon or armor piece; the key holds its slot and id, so a list from before a change can't hit another item.
    Entry Owned(const std::string& key, int& index)
    {
        int cat = 0, id = 0; Entry found{}; bool ok = false;
        if (sscanf_s(key.c_str(), "%d:%d:%d", &index, &cat, &id) == 3)
            ForInventory([&](int i, Entry& e) { if (i == index && e.cat == cat && e.id == id) { found = e; ok = true; } });
        if (!ok) throw se::InputError("that item has changed: open the list again");
        return found;
    }

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> rows;

        // ---- Player ----
        rows.push_back(Switch(cGod, "god", "Player", "Nothing can hurt you."));
        rows.push_back(Switch(cNoDeath, "nodeath", "Player", "Health never drops below 1."));
        rows.push_back(Switch(cStamina, "stamina", "Player", "Nothing you do costs stamina."));
        rows.push_back(Switch(cSpells, "spells", "Player", "Casting uses up no spell."));
        rows.push_back(Switch(cItems, "infitems", "Player", "Items and arrows are not used up."));
        rows.push_back(Switch(cDurability, "durability", "Player", "Your equipment is repaired all the time."));
        rows.push_back(Switch(cStatus, "status", "Player", "Poison, toxic, bleeding and curse do not build up."));
        rows.push_back(Switch(cNoFall, "nofall", "Player", "No damage from falling. Bottomless pits still kill."));
        rows.push_back(Switch(cNoWeight, "noweight", "Player", "You always roll as if you carried nothing."));
        rows.push_back(Steps(cSouls, "soulgain", "Player", "Multiplies the souls you earn."));
        rows.push_back(Act("restore", "Full Heal & Stamina", "Player", { "Restore" }, [](int) { Ready(); Heal(); return std::string("Health and stamina are full."); }, "Fills health and stamina."));
        rows.push_back(Act("cure", "Cure Status Effects", "Player", { "Cure" }, [](int) { Ready(); CureStatus(); return std::string("Status effects cured."); }, "Ends poison, toxic, bleeding and curse."));
        rows.push_back(Act("souls", "Souls", "Player", { "+1,000", "+10,000", "+100,000", "+1,000,000" }, [](int verb) {
            static const int kAdd[] = { 1000, 10000, 100000, 1000000 };
            AddSouls(kAdd[verb]); return "Souls: " + Num(I32(Stats() + 0x94)) + ".";
        }, "The souls you carry. Saved with the game."));
        rows.push_back(Act("humanity", "Humanity", "Player", { "+1", "+10", "-1" }, [](int verb) {
            AddHumanity(verb == 2 ? -1 : verb ? 10 : 1); return "Humanity: " + Num(I32(Stats() + 0x84)) + ".";
        }, "The humanity you hold, up to 99. Saved with the game."));
        rows.push_back(Saved("estus", "Estus Flask", "Player", { "+0=0", "+1=1", "+2=2", "+3=3", "+4=4", "+5=5", "+6=6", "+7=7" }, 7, [](int v) { SetEstus(v); },
            []() -> std::optional<double> { int l = EstusLevel(); if (l < 0) return std::nullopt; return l; }, "Sets the flask's level and fills it. Saved with the game."));

        // ---- Attributes ----
        static const char* const kStat[8][2] = { { "vitality", "Vitality" }, { "attunement", "Attunement" }, { "endurance", "Endurance" }, { "strength", "Strength" },
            { "dexterity", "Dexterity" }, { "resistance", "Resistance" }, { "intelligence", "Intelligence" }, { "faith", "Faith" } }; // the order of kAttr
        for (int i = 0; i < 8; ++i)
        {
            se::Row r = Make(kStat[i][0], kStat[i][1], "Attributes", se::Number, "Sets the attribute for free. Your level follows. Saved with the game.");
            r.min = 1; r.max = 99;
            r.run = [i](double v) { if (int add = (int)v - I32(Stats() + kAttr[i])) ChangeAttribute(i, add); };
            r.read = [i]() -> std::optional<double> { return I32(Stats() + kAttr[i]); };
            rows.push_back(r);
        }
        rows.push_back(Act("all99", "Set All Attributes to 99", "Attributes", { "Set" }, [](int) { ChangeAttribute(8, 0); return std::string("All attributes are 99."); }, "Saved with the game."));
        rows.push_back(Act("undoattributes", "Undo Attribute Changes", "Attributes", { "Undo" }, [](int) {
            if (!g_attrUndo) throw se::InputError("nothing to undo since the last load");
            ChangeAttribute(9, 0); return std::string("The attributes are back.");
        }, "Back to the attributes from before your first change since the last load."));

        // ---- Character ----
        {
            se::Row r = Make("character", "Character", "Character", se::Info, "");
            r.entries = [](const std::string&) {
                uintptr_t s = Stats(), p = Player();
                return std::vector<se::Entry>{ { "", "Level " + Num(I32(s + 0x90)) + ", health " + Num(I32(p + 0x3E8)) + "/" + Num(I32(p + 0x3EC)) + ", souls " + Num(I32(s + 0x94)) + ", humanity " + Num(I32(s + 0x84)) } };
            };
            rows.push_back(r);
        }
        rows.push_back(Saved("form", "Human or Hollow", "Character", { "Hollow=0", "Human=1" }, 1, [](int v) { if (Human() != (v != 0)) SetHuman(v != 0); },
            []() -> std::optional<double> { return Human(); }, "Changes your form without a bonfire. Saved with the game."));
        rows.push_back(Saved("covenant", "Covenant", "Character", { "None=0", "Way of White=1", "Princess's Guard=2", "Warrior of Sunlight=3", "Darkwraith=4", "Path of the Dragon=5",
            "Gravelord Servant=6", "Forest Hunter=7", "Darkmoon Blade=8", "Chaos Servant=9" }, 9, [](int v) { *(uint8_t*)(Stats() + 0x113) = (uint8_t)v; },
            []() -> std::optional<double> { return Vow(); }, "Joins or leaves without a penalty. Saved with the game."));
        rows.push_back(Saved("covenantpoints", "Covenant Points", "Character", {}, 250, [](int v) {
            if (Vow() < 3) throw se::InputError("this covenant has no points");
            SetVowPoints(v);
        }, []() -> std::optional<double> { return Vow() < 3 ? 0 : VowPoints(Vow()); }, "What you have offered to your current covenant. Saved with the game."));
        rows.push_back(Saved("journey", "Journey", "Character", { "NG=0", "NG+=1", "NG+2=2", "NG+3=3", "NG+4=4", "NG+5=5", "NG+6=6", "NG+7=7" }, 7, [](int v) { *(int*)(GameData() + 0x78) = v; },
            []() -> std::optional<double> { return I32(GameData() + 0x78); }, "Which playthrough this is. Enemies get stronger with each one. Saved with the game."));

        // ---- Combat ----
        rows.push_back(Switch(cOneHit, "onehit", "Combat", "Every hit of yours kills."));
        rows.push_back(Steps(cDealt, "dmgdealt", "Combat", "Scales the damage enemies take."));
        rows.push_back(Steps(cTaken, "dmgtaken", "Combat", "Scales the damage you take."));
        rows.push_back(Switch(cFreeze, "freeze", "Combat", "Enemies stop where they are."));
        rows.push_back(Switch(cInvisible, "invisible", "Combat", "Enemies neither see nor hear you."));
        rows.push_back(Switch(cNoStagger, "nostagger", "Combat", "Hits do not interrupt you."));
        rows.push_back(Act("killnearby", "Kill Nearby Enemies", "Combat", { "Kill" }, [](int) {
            int n = KillNearby(50); if (!n) throw se::InputError("no enemy within 50 m");
            return "Killed: " + std::to_string(n) + ".";
        }, "Every hostile enemy within 50 m, bosses too. You get their souls."));

        // ---- Items ----
        rows.push_back(Pick("items", "Items", "Items", { "Give 1", "Give 5", "Give 10", "Give 50", "Give 99" }, [] {
            std::vector<se::Entry> out;
            for (size_t i = 0; i < g_items.size(); ++i)
            {
                const Item& it = g_items[i]; if (it.group >= gGroups) continue; // gestures
                int held = HeldOf(it);
                out.push_back({ std::to_string(i), Utf8(it.name) + "  (" + Utf8(Tr(kGroups[it.group])) + ")" + (held ? "  - held " + Num(held) : "") });
            }
            return out;
        }, [](int verb, const std::string& key) {
            static const int kQty[] = { 1, 5, 10, 50, 99 };
            const Item& it = g_items[se::Index(key, g_items.size(), "pick an item")];
            int was = HeldOf(it); Give(it, kQty[verb]); int now = HeldOf(it);
            return Utf8(it.name) + (now > was ? ": " + Num(was) + " -> " + Num(now) + "." : ": you already carry the most you can (" + Num(now) + ").");
        }, "Every item with the game's names and how many you hold. Equipment comes one piece per slot, 10 at most."));
        {
            se::Row r = Make("upgrade", "Upgrade", "Items", se::Number, "The level new weapons and armor come with, as far as they have it.");
            r.min = 0; r.max = 15; r.def = 0;
            for (int i = 0; i < 16; ++i) r.options.push_back("+" + std::to_string(i) + "=" + std::to_string(i));
            r.run = [](double v) { g_level = (int)v; };
            rows.push_back(r);
            r = Make("path", "Path", "Items", se::Number, "The upgrade path new weapons come with, as far as they have it.");
            r.min = 0; r.max = _countof(kPaths) - 1; r.def = 0;
            for (int i = 0; i < (int)_countof(kPaths); ++i) r.options.push_back(Utf8(kPaths[i]) + "=" + std::to_string(i));
            r.run = [](double v) { g_path = (int)v; };
            rows.push_back(r);
        }
        rows.push_back(Pick("packs", "Quick Packs", "Items", { "Give all" }, [] {
            std::vector<se::Entry> out;
            for (int g : kPacks) out.push_back({ std::to_string(out.size()), Utf8(Tr(kGroups[g])) });
            for (auto n : { L"Weapons & Shields", L"Armor" }) out.push_back({ std::to_string(out.size()), Utf8(Tr(n)) });
            return out;
        }, [](int, const std::string& key) {
            size_t i = se::Index(key, _countof(kPacks) + 2, "pick a pack");
            return "Added: " + std::to_string(i < _countof(kPacks) ? GiveGroup(kPacks[i], 99) : i == _countof(kPacks) ? GiveWeapons() : GiveArmor()) + ".";
        }, "Everything of a kind you do not have yet; stacks are filled to 99."));
        rows.push_back(Pick("gear", "Reinforce Equipment", "Items", { "+1", "-1", "To the maximum", "Next path" }, [] {
            std::vector<se::Entry> out;
            ForInventory([&](int i, Entry& e) {
                if ((e.cat != kWeaponCat && e.cat != kArmorCat) || MaxLevel(e.cat, e.id) <= 0) return;
                out.push_back({ std::to_string(i) + ":" + std::to_string(e.cat) + ":" + std::to_string(e.id),
                    Utf8(ItemName(e.cat, e.id)) + "  (+" + std::to_string(Level(e.cat, e.id)) + " / +" + std::to_string(MaxLevel(e.cat, e.id)) + (HasPaths(e) ? ", " + Utf8(Tr(kPaths[e.id / 100 % 10])) : "") + ")" });
            });
            return out;
        }, [](int verb, const std::string& key) {
            int index = -1; Entry e = Owned(key, index);
            int l = Level(e.cat, e.id), max = MaxLevel(e.cat, e.id), want = verb == 0 ? l + 1 : verb == 1 ? l - 1 : max;
            if (verb == 3) { if (!HasPaths(e)) throw se::InputError("this item has no upgrade paths"); NextPath(index, e, 1); }
            else if (want < 0 || want > max || want == l) throw se::InputError(want < l ? "it is at +0 already" : "it is at the maximum already");
            else ChangeGear(index, AtLevel(e.cat, e.id, want));
            std::string name;
            ForInventory([&](int i, Entry& x) { if (i == index) name = Utf8(ItemName(x.cat, x.id)); });
            return "Now: " + name + ".";
        }, "Your weapons, shields and armor: level and path, free of charge. Saved with the game."));
        rows.push_back(Act("reinforceall", "Reinforce All to Max", "Items", { "Reinforce" }, [](int) { return "Reinforced: " + std::to_string(ReinforceAll()) + "."; }, "Every weapon, shield and armor piece you carry. Saved with the game."));

        // ---- Services ----
        rows.push_back(Switch(cFree, "freeshops", "Services", "Merchants and smiths ask for no souls and no materials."));
        rows.push_back(Act("repairall", "Repair All Equipment", "Services", { "Repair" }, [](int) { return "Repaired: " + std::to_string(RepairAll()) + "."; }, "Everything you carry."));
        rows.push_back(Pick("services", "Bonfire and Smith Menus", "Services", { "Open" }, [] {
            std::vector<se::Entry> out;
            for (int i = 0; i < (int)_countof(kServices); ++i) out.push_back({ std::to_string(i), Utf8(ServiceName(i)) });
            return out;
        }, [](int, const std::string& key) { int i = (int)se::Index(key, _countof(kServices)); Ready(); OpenService(i); return std::string("Opened in the game."); },
            "The game's own screens, anywhere: level up, spells, the Bottomless Box, repairs and the forge."));
        rows.push_back(Pick("merchants", "Merchants", "Services", { "Open" }, [] {
            std::vector<se::Entry> out;
            for (int i = 0; i < (int)_countof(kShops); ++i) out.push_back({ std::to_string(i), Utf8(Tr(kShops[i].name)) });
            return out;
        }, [](int, const std::string& key) { int i = (int)se::Index(key, _countof(kShops)); Ready(); OpenShop(i); return std::string("Opened in the game."); },
            "Opens a merchant's shop anywhere, also of one who is gone."));

        // ---- Travel ----
        rows.push_back(Act("lastbonfire", "Return to Last Bonfire", "Travel", { "Travel" }, [](int) {
            Ready(); if (LastBonfire() <= 0) throw se::InputError("you have not rested at a bonfire yet");
            Warp(LastBonfire()); return std::string("Travelling.");
        }, "To the bonfire where you rested last. You keep your souls."));
        rows.push_back(Pick("bonfires", "Bonfires", "Travel", { "Travel" }, [] {
            std::vector<se::Entry> out;
            for (int i = 0; i < (int)Bonfires().size(); ++i) out.push_back({ std::to_string(i), Utf8(BonfireName(i)) });
            return out;
        }, [](int, const std::string& key) { int i = (int)se::Index(key, Bonfires().size()); Ready(); WarpRow(i); return "Travelling to " + Utf8(BonfireName(i)) + "."; },
            "Travels to any bonfire, found or not."));
        rows.push_back(Act("unlockwarps", "Unlock All Warp Points", "Travel", { "Unlock all" }, [](int) { UnlockWarps(); return std::string("Every warp point is unlocked."); },
            "Every place is listed in the game's own warp menu. That menu still needs the Lordvessel. Saved with the game."));
        rows.push_back(Act("kindleall", "Kindle All Bonfires", "Travel", { "Kindle all" }, [](int) { KindleAll(); return std::string("Every bonfire is fully kindled."); }, "20 Estus at every bonfire. Saved with the game."));
        se::AddSavedPositions(rows, "ds1.savepos", "ds1.positions", "Travel", L"DS1Positions.txt",
            [] {
                uintptr_t a = PosOf(Player()); uint32_t map = MapId(); if (!a || !map) throw se::InputError("wait until the place is loaded");
                se::Spot s; s.area = std::to_string(Area(map)); s.areaLabel = Utf8(AreaName(map)); s.x = F32(a); s.y = F32(a + 4); s.z = F32(a + 8);
                return s;
            },
            [](const se::Spot& s) {
                Ready();
                if (s.area != std::to_string(Area(MapId()))) throw se::InputError("that position is in another area: travel to a bonfire there first"); // its ground is not loaded
                Teleport((float)s.x, (float)s.y, (float)s.z, Yaw(Player()));
                return std::string();
            });

        // ---- Movement ----
        rows.push_back(Switch(cNoclip, "noclip", "Movement", "Walk through walls. Up and down with RB and LB or Page Up and Page Down."));
        rows.push_back(Switch(cNoGravity, "nogravity", "Movement", "You do not fall."));
        rows.push_back(Steps(cWalk, "speed", "Movement", "How fast you move and act."));
        rows.push_back(Steps(cGame, "gamespeed", "Movement", "How fast the whole game runs."));

        // ---- World ----
        rows.push_back(Act("respawn", "Respawn Enemies", "World", { "Respawn" }, [](int) { RespawnEnemies(); return std::string("The enemies are back."); }, "As if you had rested at a bonfire."));
        rows.push_back(Pick("bosses", "Bosses", "World", { "Defeated", "Not defeated" }, [] {
            std::vector<se::Entry> out;
            for (int i = 0; i < (int)_countof(kBosses); ++i) out.push_back({ std::to_string(i), Utf8(BossName(i)) + (Flag(kBosses[i].flag) ? "  (" + Utf8(Tr(L"Defeated")) + ")" : "") });
            return out;
        }, [](int verb, const std::string& key) {
            int i = (int)se::Index(key, _countof(kBosses)); SetBoss(i, verb == 0);
            return Utf8(BossName(i)) + (verb ? ": not defeated" : ": defeated") + ". Shows after a warp or load.";
        }, "Fight a boss again or skip one. Shows after a warp or load. Saved with the game."));
        rows.push_back(Steps(cFov, "fov", "World", "How wide the camera sees."));
        rows.push_back(Switch(cFreeCam, "freecamera", "World", "The camera flies, you stand still and cannot be hurt. W, A, S, D and the mouse, or both sticks; up and down as with Noclip."));
        return rows;
    }

    // ---- Start and frame ----
    bool g_online = false, g_changed = false, g_hooked = false;
    HANDLE g_play = nullptr; // the hub's Play button waits for this

    bool GameOnline() { uint8_t on = 0; uintptr_t m = GameMan(); return m && Read(m + 0xB7D, on) && on; }

    // The three spots the menu patches. Any other bytes there mean the menu (or another mod) is loaded.
    bool CodeUntouched()
    {
        static const uint8_t flag[] = { 0x88, 0x88, 0x7D, 0x0B, 0x00, 0x00, 0xC3 }, step[] = { 0xF3, 0x0F, 0x10, 0x35, 0xA7, 0xFD, 0x16, 0x01 };
        const uint8_t* fall = VA(0x14037c1ea);
        return !memcmp(VA(0x1402cb0c7), flag, sizeof flag) && !memcmp(VA(0x14015cec9), step, sizeof step) && fall[0] == 0xE8 && fall + 5 + *(const int32_t*)(fall + 1) == VA(0x140328130);
    }

    void HookGame() // on the game's own thread: its protection layer has run by then
    {
        if (!CodeUntouched()) { g_changed = true; se::Log("the DS1 Cheat Menu or another mod changed the game's code: cheats stay off"); return; }
        ForceOffline();
        PatchOnlineFlag();
        if (uintptr_t m = GameMan()) *(uint8_t*)(m + 0xB7D) = 0;    // startup sets it to 1 (0x14025d3e9) long before any login
        PatchGameStep();
        if (!RedirectCall(0x14037c1ea, 0x140328130, (void*)&Hook_FallDamage)) throw std::runtime_error("the game's fall damage could not be hooked");
        HookImport("USER32.dll", "GetAsyncKeyState", 0, (void*)&Hook_GetAsyncKeyState);
        HookImport("USER32.dll", "GetKeyboardState", 0, (void*)&Hook_GetKeyboardState);
        g_realXInputGetState = (FnXInputGetState)HookImport("XINPUT1_3.dll", nullptr, 2, (void*)&Hook_XInputGetState);
        se::Log(*VA(0x1402cb0c7) == 0x20 ? "the game stays offline" : "the online flag could not be patched: network block only");
        if (g_play) { SetEvent(g_play); CloseHandle(g_play); g_play = nullptr; }
    }

    std::string GameState()
    {
        if (g_changed) return "The DS1 Cheat Menu is loaded: take its dinput8.dll out and restart the game";
        if (g_online || (!g_hooked && GameOnline())) return "Online: cheats only work offline. Quit and start the game with Play.";
        return InGame() ? "Running" : "Main menu or loading";
    }

    void HubTick(const std::string&)
    {
        static int undo = 60;
        if (!g_hooked)
        {
            if (GameOnline() && !g_play) return;                    // online, or still starting: hooked once the flag says offline
            g_hooked = true; HookGame();
        }
        if (g_changed) return;
        if (!g_online && GameOnline()) { g_online = true; se::Log("the game went online: cheats off until it is restarted"); }
        if (g_online)
        {
            if (!undo) return;                                      // everything is back already
            --undo; for (int c = 0; c < cCount; ++c) g_val[c] = kCheats[c].def;
        }
        else if (InGame())
        {
            static bool language; if (!language) { language = true; DetectLanguage(); }
            LoadItems();
        }
        else g_attrUndo = false;                                    // the next load can be another character
        if (!g_padRise) g_rise = KeyDown(VK_PRIOR) ? 1.f : KeyDown(VK_NEXT) ? -1.f : 0.f;
        CheatsTick();
        CameraTick();
    }

    // The game's main loop calls this once per frame on its logic thread (see Hook_RunCallbacks). Hooked in Steam's dll, as the exe
    // repairs some of its own code.
    void* ResolveFrame() { HMODULE m = GetModuleHandleW(L"steam_api64.dll"); return m ? (void*)GetProcAddress(m, "SteamAPI_RunCallbacks") : nullptr; }

    const se::Refuse REFUSE = { { L"1.3.1.0" }, {} };
}

se::Game DS1Make()
{
    se::Game g;
    g.name = "Dark Souls Remastered";
    g.version = [] { return std::string("1.03.1"); };
    g.state = GameState;
    g.rows = MakeRows();
    g.frame = { { "tick", { "*" }, HubTick } };
    return g;
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    static bool ready = false;
    if (!ready)
    {
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const wchar_t* name = wcsrchr(exe, L'\\') ? wcsrchr(exe, L'\\') + 1 : exe;
        if (_wcsicmp(name, L"DarkSoulsRemastered.exe")) { se::Log("refused: not DarkSoulsRemastered.exe"); return 2; }
        g_base = (uint8_t*)GetModuleHandleW(nullptr);
        auto nt = (IMAGE_NT_HEADERS*)(g_base + ((IMAGE_DOS_HEADER*)g_base)->e_lfanew);
        if (!se::VersionAllowed(se::ExeVersion(), REFUSE) || nt->FileHeader.TimeDateStamp != kGameStamp)
        { se::Log("refused: this DarkSoulsRemastered.exe is version " + se::Narrow(se::ExeVersion()) + ", not the Steam build of 2022-10-11 (1.3.1.0)"); return 2; }
        if (!CodeUntouched()) { se::Log("refused: the DS1 Cheat Menu (dinput8.dll) or another mod changed the game's code: use its F8 menu, or remove it to use the hub"); return 2; }
        if (!g_log) g_log = _fsopen((se::ModuleDir() + "DS1.Module.cheats.log").c_str(), "w", _SH_DENYNO); // the menu's own log lines
        for (int c = 0; c < cCount; ++c) g_val[c] = kCheats[c].def;
        // This per-process request exists only during a fresh launch from the hub's Play button.
        g_play = OpenEventW(EVENT_MODIFY_STATE, FALSE, (L"Local\\K78.DS1.Play." + std::to_wstring(GetCurrentProcessId())).c_str());
        ready = true;
    }
    return se::Start(pipeName, DS1Make, ResolveFrame, REFUSE);
}
