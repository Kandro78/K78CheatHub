// FNV.Module.dll: the FNV Cheat Menu's tabs (Player, Character, Perks, Items, Reputation, World, Tweaks, Debug) as app
// rows over its own cheat code (Tabs.cpp and Game.cpp, compiled with TRAINER), on SeHost, without xNVSE.
// Game.cpp under TRAINER runs console lines through the game's own Script functions (xNVSE's RunScriptLine2 source)
// and reads the values the tabs evaluate straight from the engine; Tabs.cpp's per-frame cheats run without xNVSE
// script functions. Per frame: the main-loop call site 0x0086B386 xNVSE hooks itself (Hooks_Gameplay.cpp), so the
// module refuses to start with xNVSE in the process (blocked nvse_*.dll) or when another hook sits there.
// Rows only record what the app wants; the engine toggles are synced on the second consecutive frame in the world,
// so a loading screen switches nothing in the game off and on.
#include "Tabs.cpp" // the mod's tab internals (its anonymous namespace), compiled once, here
#include "host.h"
#ifdef HUB_PROBE
#include "../Fallout/probe_load.h" // test build only: loads a save from the main menu
#endif
#include <cstring>

std::string FNVPatchAchievements(unsigned char* site); // below; also called by the test DLL

namespace
{
    // ---- state ----
    // shortcut: the main menu and loading screens are read from engine bytes (task report); untested in the game
    bool Loading()
    {
        if (((UInt8*)0x11F308F)[0x3EF]) return true;  // MENU_VISIBILITY[kMenuType_Loading] (xNVSE GameUI.cpp)
        auto saveLoad = *(UInt8**)0x11DDF38;            // BGSSaveLoadGame (xNVSE GameAPI.h): +244 bit 2 = a load is under way
        return saveLoad && (*(UInt32*)(saveLoad + 0x244) & 2);
    }

    std::string State()
    {
        PlayerCharacter* player = Game::Player();
        if (Loading()) { Game::SetLeaving(false); return "Loading"; } // a load ends the quit to the main menu
        if (!player || !player->parentCell || Game::Leaving()) return "TitleScreen";
        return "Running";
    }

#define SE_ROW_PREFIX "fnv."
#include "../Fallout/rows.h" // Sync, Rows, ApplyCarry, CarryTweak, Hex, HexOf, FormOf, ModuleDir, Narrow (shared with FO3)

    // ---- achievement guard ----
    std::string g_achievementWarning; // set when the console-use check could not be patched
    bool g_clientSeen = false;        // the host asked for the version: a client sent "connected"

    std::vector<se::Step> Steps(const std::vector<std::string>& syncRows)
    {
        const std::vector<std::string> tickRows{ "fnv.unlimitedAp", "fnv.unlimitedAmmo", "fnv.ammoSkipsThrown", "fnv.noReload", "fnv.noRadiation", "fnv.noNeeds" };
        const std::vector<std::string> settingRows{ "fnv.baseCarryWeight", "fnv.jumpHeight", "fnv.levelCap", "fnv.levelsPerPerk",
            "fnv.skillPointsPerLevel", "fnv.resetSettings", "fnv.unlimitedCarry" }; // the rows s_vanilla serves
        return {
            { "spawned", { "fnv.spawn", "fnv.removeSpawned" }, [](const std::string& state) {
                if (state == "Loading" || state == "TitleScreen") s_spawned.clear(); // runtime ids are reused in another save
            } },
            { "settings", settingRows, [](const std::string& state) {
                if (state == "Running") for (const auto& s : SETTINGS) s_vanilla.try_emplace(s.gmst, GetSetting(s.gmst)); // launch values
            } },
            // the patch goes in on the first frame, so only after the hook is live (a failed hook leaves the game unpatched);
            // no row runs before it: the app sends nothing before the hello, which this frame's pipe lines answer at the earliest.
            // shortcut: the warning reaches only the first client (a failing step is dropped); per connection needs a host hook
            { "achievement guard", {}, [](const std::string&) {
                static bool patched = false;
                if (!patched)
                {
                    patched = true;
                    g_achievementWarning = FNVPatchAchievements(reinterpret_cast<unsigned char*>(0x005D3B69));
                    se::Log(g_achievementWarning.empty() ? "achievement check at 0x5D3B69 patched (console use keeps Steam achievements)" : g_achievementWarning);
                }
                if (!g_achievementWarning.empty() && g_clientSeen) throw std::runtime_error(g_achievementWarning);
            } },
            { "apply", syncRows, [](const std::string& state) { if (state == "Running" && g_wasLive) ApplySyncs(); } },
            { "tick", tickRows, [](const std::string& state) { if (state == "Running" && g_wasLive) Tabs::OnFrame(); } },
#ifdef HUB_PROBE
            { "probe load", {}, [](const std::string& state) { ProbeLoad(state, [](const char* l) { return Game::Run("%s", l); }); } },
#endif
            { "track", {}, [](const std::string& state) { g_wasLive = state == "Running"; } },
        };
    }

    // the mod's AVRow change: base value in steps, skills measured without the S.P.E.C.I.A.L. bonus
    std::string StepAV(const char* av, const std::string& name, int dir, int step, int lo, int hi)
    {
        int v = int(Eval("GetBaseAV %s", av));
        int target = (std::max)(lo, (std::min)(hi, v + dir * step));
        Run("player.SetAV %s 0", av);
        int bonus = int(Eval("GetBaseAV %s", av));
        Run("player.SetAV %s %d", av, (std::max)(0, target - bonus));
        return name + ": " + Num(Eval("GetBaseAV %s", av));
    }

    std::vector<se::Entry> AVEntries(const char* const* avs, const char* const* names, int n)
    {
        std::vector<se::Entry> out;
        for (int i = 0; i < n; ++i) out.push_back({ avs[i], AVName(avs[i], names[i]) + "  " + Num(Eval("GetBaseAV %s", avs[i])) });
        return out;
    }

    // the mod's BuildPerkList filter and labels
    std::vector<BGSPerk*> PerkList(bool traits)
    {
        std::vector<BGSPerk*> perks;
        for (auto it = DataHandler::Get()->perkList.Begin(); !it.End(); ++it)
            if (BGSPerk* perk = it.Get(); perk && perk->data.isPlayable && bool(perk->data.isTrait) == traits && !Game::Name(perk).empty())
                perks.push_back(perk);
        std::sort(perks.begin(), perks.end(), [](BGSPerk* a, BGSPerk* b) { return Game::Name(a) < Game::Name(b); });
        return perks;
    }

    std::vector<se::Entry> PerkEntries(bool traits)
    {
        std::vector<se::Entry> out;
        for (BGSPerk* perk : PerkList(traits))
        {
            int rank = Game::Player()->GetPerkRank(perk, false), max = perk->data.numRanks;
            out.push_back({ HexOf(perk->refID), Game::Name(perk) + "  " + (max > 1 ? Num(rank) + "/" + Num(max) : T(rank > 0 ? "Have" : "-")) });
        }
        return out;
    }

    std::string PerkVerb(int verb, const std::string& key)
    {
        auto perk = DYNAMIC_CAST(FormOf(key), TESForm, BGSPerk);
        if (!perk) throw se::InputError("that is not a perk");
        int rank = Game::Player()->GetPerkRank(perk, false);
        if (verb == 0 && rank >= perk->data.numRanks) throw se::InputError(Game::Name(perk) + ": already at the top rank");
        if (verb == 1 && rank <= 0) throw se::InputError(Game::Name(perk) + ": you don't have it");
        Run(verb == 0 ? "player.AddPerk %08X" : "player.RemovePerk %08X", perk->refID);
        return Game::Name(perk) + T(": done");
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
        auto add = [&](TESBoundObject* o) {
            if (!IsItemType(o->typeID) || !IsPlayable(o)) return;
            std::string name = Game::Name(o);
            if (!name.empty()) items.push_back({ name, o });
        };
        for (TESBoundObject* o = DataHandler::Get()->boundObjectList->first; o; o = o->next) add(o);
        for (auto it = DataHandler::Get()->noteList.Begin(); !it.End(); ++it) if (it.Get()) add(it.Get()); // notes aren't bound objects
        std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<se::Entry> out;
        for (auto& [name, form] : items) out.push_back({ HexOf(form->refID), name + "  (" + T(TypeName(form->typeID)) + ")" });
        return out;
    }

    std::string Rep(TESForm* rep, int fame) { return Num(Eval("GetReputation %s %d", FormArg(rep).c_str(), fame)); }

    std::vector<se::Entry> FactionEntries()
    {
        std::vector<TESForm*> reps;
        for (auto it = DataHandler::Get()->reputationList.Begin(); !it.End(); ++it)
            if (it.Get() && !Game::Name(it.Get()).empty()) reps.push_back(it.Get());
        std::sort(reps.begin(), reps.end(), [](TESForm* a, TESForm* b) { return Game::Name(a) < Game::Name(b); });
        std::vector<se::Entry> out;
        for (TESForm* rep : reps) out.push_back({ HexOf(rep->refID), Game::Name(rep) + "  " + Rep(rep, 1) + " / " + Rep(rep, 0) });
        return out;
    }

    // the mod's BuildFaction buttons: Fame +-10, Infamy +-10, Idolized, Vilified, Neutral
    std::string FactionVerb(int verb, const std::string& key)
    {
        TESForm* rep = FormOf(key);
        if (rep->typeID != kFormType_TESReputation) throw se::InputError("that is not a faction");
        UInt32 id = rep->refID;
        int fame = int(Eval("GetReputation %s 1", FormArg(rep).c_str())), infamy = int(Eval("GetReputation %s 0", FormArg(rep).c_str()));
        auto set = [id](int f, int i) { Run("SetReputation %08X 1 %d", id, (std::max)(0, f)); Run("SetReputation %08X 0 %d", id, (std::max)(0, i)); };
        switch (verb)
        {
        case 0: set(fame + 10, infamy); break;
        case 1: set(fame - 10, infamy); break;
        case 2: set(fame, infamy + 10); break;
        case 3: set(fame, infamy - 10); break;
        case 4: set(100, 0); break;
        case 5: set(0, 100); break;
        default: set(0, 0); break;
        }
        return Game::Name(rep) + ": " + Rep(rep, 1) + " / " + Rep(rep, 0);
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
        for (TESBoundObject* o = DataHandler::Get()->boundObjectList->first; o; o = o->next)
        {
            if (o->typeID != kFormType_TESNPC && o->typeID != kFormType_TESCreature) continue;
            std::string name = Game::Name(o);
            if (name.empty() || !name.compare(0, 13, "AudioTemplate")) continue;
            actors.try_emplace(name, o->refID);
        }
        std::vector<se::Entry> out;
        for (auto& [name, id] : actors) out.push_back({ HexOf(id), name });
        return out;
    }

    std::string OnCrosshair(const char* cmd)
    {
        UInt32 id = Target();
        if (!id) throw se::InputError(T("Look at something first (crosshair)."));
        Run("%08X.%s", id, cmd);
        return std::string(cmd) + T(": done");
    }

    std::vector<se::Row> MakeRows(std::vector<std::string>& syncRows)
    {
        g_sync.clear();
        g_want.clear();
        Rows r;
        // Player: Cheats (the mod's order), Instant
        r.Synced("godMode", "God mode", "Take no damage, unlimited ammo in the clip and AP (the console's tgm).", "Player",
            [] { return *(UInt8*)0x11E07BA != 0; }, [](bool on) { Run("ToggleGodMode"); s_cheat.god = on; }); // tgm state byte (JIP GetDebugModeState)
        r.Flag("unlimitedAp", "Unlimited action points", "AP refill every frame, so VATS never runs dry.", s_cheat.ap);
        r.Flag("unlimitedAmmo", "Unlimited ammo", "Keeps at least 100 rounds of the ammo your weapon uses (2 grenades or mines).", s_cheat.ammo);
        r.Flag("ammoSkipsThrown", "Ammo skips throwables", "Unlimited ammo doesn't refill grenades, mines or thrown weapons.", s_cheat.noThrown);
        r.Flag("noReload", "No reload", "Keeps the clip of your weapon full.", s_cheat.noReload);
        r.Synced("perfectVats", "Perfect VATS accuracy", "Every VATS shot hits (100% on every body part in range).", "Player",
            [] { return s_cheat.vats; }, [](bool on) { ApplyVats(on); s_cheat.vats = on; });
        r.Flag("noRadiation", "No radiation", "Removes radiation as soon as you take it.", s_cheat.rads);
        r.Flag("noNeeds", "No hunger, thirst or sleep", "Hardcore needs stay at zero.", s_cheat.needs);
        // +10,000 on the base carry weight setting, not on the player (a save would keep a ModAV)
        r.Synced("unlimitedCarry", "Unlimited carry weight", "Adds 10,000 to your carry weight while on.", "Player",
            [] { return s_cheat.carry; }, [](bool on) { s_cheat.carry = on; ApplyCarry(); });
        r.Synced("walkThroughWalls", "Walk through walls", "No collision; you can also fly up and down (the console's tcl).", "Player",
            [] { return *(UInt8*)0x11C3C0D != 0; }, [](bool on) { Run("ToggleCollision"); s_cheat.noclip = on; }); // tcl state byte
        r.Do("healFully", "Heal fully", "Restores health and every crippled limb.", "Player", "Heal", Heal);
        r.Do("removeRadiation", "Remove radiation", "Sets your rads to zero.", "Player", "Remove", [] { Run("player.RestoreAV RadiationRads 10000"); });
        r.Do("resetNeeds", "Reset hunger, thirst and sleep", "Hardcore needs back to zero.", "Player", "Reset", [] {
            for (auto av : { "Dehydration", "Hunger", "SleepDeprevation" }) Run("player.RestoreAV %s 10000", av);
        });

        // Character ("+" verbs first: an action hotkey runs verb 0)
        r.Act("addXp", "Add XP", "Adds 1,000 or 10,000 XP. The level-up menu opens when you level.", "Character", { "+1,000", "+10,000" },
            [](int verb, const std::string&) { Run("player.RewardXP %d", verb ? 10000 : 1000); return std::string(verb ? "+10,000 XP" : "+1,000 XP"); });
        r.Act("caps", "Caps", "Adds or removes 1,000 caps.", "Character", { "+1,000", "-1,000" },
            [](int verb, const std::string&) { Run(verb ? "player.RemoveItem F 1000" : "player.AddItem F 1000"); return std::string("Caps: ") + (verb ? "-1,000" : "+1,000"); });
        r.Act("karma", "Karma", "Changes karma by 100.", "Character", { "+100", "-100" },
            [](int verb, const std::string&) { Run("player.RewardKarma %d", verb ? -100 : 100); return "Karma: " + Num(Eval("GetAV Karma")); });
        r.List("special", "S.P.E.C.I.A.L.", "Base value, 1 to 10.", "Character", { "+1", "-1" },
            [] { return AVEntries(SPECIAL, SPECIAL, 7); },
            [](int verb, const std::string& key) {
                for (int i = 0; i < 7; ++i) if (key == SPECIAL[i]) return StepAV(SPECIAL[i], AVName(SPECIAL[i], SPECIAL[i]), verb ? -1 : 1, 1, 1, 10);
                throw se::InputError("pick a S.P.E.C.I.A.L. value first");
            });
        r.List("skills", "Skills", "Base value in steps of 5, up to 100.", "Character", { "+5", "-5" },
            [] { return AVEntries(SKILLS, SKILL_NAMES, 13); },
            [](int verb, const std::string& key) {
                for (int i = 0; i < 13; ++i) if (key == SKILLS[i]) return StepAV(SKILLS[i], AVName(SKILLS[i], SKILL_NAMES[i]), verb ? -1 : 1, 5, 0, 100);
                throw se::InputError("pick a skill first");
            });
        r.Do("changeAppearance", "Change appearance", "Opens the character creation face editor (the console's showracemenu).", "Character", "Open", [] { Run("ShowRaceMenu"); });

        // Perks
        r.List("traits", "Traits", "Add or remove traits, e.g. Wild Wasteland.", "Perks", { "Add", "Remove" },
            [] { return PerkEntries(true); }, PerkVerb);
        r.List("perks", "Perks", "Add or remove a rank.", "Perks", { "Add rank", "Remove rank" },
            [] { return PerkEntries(false); }, PerkVerb);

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

        // Reputation
        r.List("factions", "Factions", "Fame / infamy. The buttons change the picked faction.", "Reputation",
            { "Fame +10", "Fame -10", "Infamy +10", "Infamy -10", "Idolized", "Vilified", "Neutral" }, FactionEntries, FactionVerb);

        // World
        r.List("teleport", "Teleport", "Every map marker in the Mojave and the DLC worlds.", "World", { "Teleport" }, MarkerEntries,
            [](int, const std::string& key) {
                for (const Marker& m : MapMarkers())
                    if (m.ref == Hex(key)) { Run("player.MoveTo %08X", m.ref); return T("Teleporting to ") + m.name; }
                throw se::InputError("that map marker is gone");
            });
        r.List("spawn", "Spawn people and creatures", "Every named person and creature, including the DLC and other mods. Spawns next to you.", "World",
            { "Spawn 1", "Spawn 5", "Spawn 10", "Spawn 50" }, ActorEntries,
            [](int verb, const std::string& key) {
                TESForm* form = FormOf(key);
                if (form->typeID != kFormType_TESNPC && form->typeID != kFormType_TESCreature) throw se::InputError("that is not a person or creature");
                static const int counts[] = { 1, 5, 10, 50 };
                int n = counts[(std::max)(0, (std::min)(3, verb))];
                for (int i = 0; i < n; ++i) PlaceActor(form);
                return T("Spawned: ") + Num(n) + " x " + Game::Name(form);
            });
        r.Act("removeSpawned", "Remove everything you spawned", "Deletes the people and creatures you spawned since you last loaded a save, alive or dead.", "World", { "Remove" },
            [](int, const std::string&) { return T("Removed: ") + Num(RemoveSpawned()); });
        r.Do("showMapMarkers", "Show all map markers", "Every location on the map, ready for fast travel (the console's tmm 1).", "World", "Show", [] { Run("tmm 1"); });
        r.Number("timeOfDay", "Time of day", "The hour, 0 to 23.", "World", 0, 23,
            [](double v) { Run("set GameHour to %d", int(v)); }, [] { return double(int(Eval("GameHour"))); });
        r.Number("timeScale", "Time scale", "Game minutes per real minute (default 30).", "World", 1, 1000,
            [](double v) { Run("set TimeScale to %d", int(v)); }, [] { return Eval("TimeScale"); }).def = 30;
        r.Act("unlockTarget", "Unlock", "Opens a locked door, container or terminal under the crosshair.", "World", { "Unlock" },
            [](int, const std::string&) { return OnCrosshair("Unlock"); });
        r.Act("killTarget", "Kill", "Kills the person or creature under the crosshair.", "World", { "Kill" },
            [](int, const std::string&) { return OnCrosshair("Kill"); });
        r.Act("resurrectTarget", "Resurrect", "Brings the dead person or creature under the crosshair back.", "World", { "Resurrect" },
            [](int, const std::string&) { return OnCrosshair("Resurrect 1"); });

        // Tweaks: game settings are not saved; off (disconnect) puts back the value the game had when the module first saw it
        static const char* const SETTING_IDS[] = { "baseCarryWeight", "jumpHeight", "levelCap", "levelsPerPerk", "skillPointsPerLevel" };
        for (int i = 0; i < 5; ++i)
        {
            const auto& s = SETTINGS[i];
            auto& row = r.Number(SETTING_IDS[i], s.name, s.info, "Tweaks", s.lo, s.hi,
                [gmst = s.gmst](double v) { SetSetting(gmst, float(v), false); }, [gmst = s.gmst] { return double(GetSetting(gmst)); });
            row.off = [gmst = s.gmst] { if (auto it = s_vanilla.find(gmst); it != s_vanilla.end()) SetSetting(gmst, it->second, false); };
        }
        CarryTweak(r.all[r.all.size() - 5]); // baseCarryWeight
        r.Do("resetSettings", "Reset game settings", "Back to the values of the game and DLC.", "Tweaks", "Reset", [] {
            for (const auto& [gmst, v] : s_vanilla) SetSetting(gmst.c_str(), v, false);
            g_carryTweak.reset();
            ApplyCarry(); // keeps Unlimited carry's 10,000 while it is on
        });
        r.Number("speedMult", "Movement speed %", "Stored in the save. Default 100.", "Tweaks", 50, 500,
            [](double v) { Run("player.SetAV SpeedMult %d", int(v)); }, [] { return Eval("GetBaseAV SpeedMult"); }).def = 100;

        // Debug
        auto& where = r.Add("whereAmI", "Where you are", "Cell, position and the crosshair target (base).", "Debug", se::Info);
        where.entries = [](const std::string&) {
            TESObjectCELL* cell = Game::Player()->parentCell;
            char ids[64] = "-";
            if (UInt32 id = Target(); TESObjectREFR* ref = id ? (TESObjectREFR*)LookupFormByID(id) : nullptr)
                snprintf(ids, sizeof ids, "%08X (%08X)", id, ref->baseForm ? ref->baseForm->refID : 0);
            return std::vector<se::Entry>{
                { "cell", std::string(T("Cell")) + ": " + (cell ? Game::Name(cell) : "-") },
                { "pos", std::string(T("Position")) + ": " + Num(int(Eval("GetPos X"))) + " / " + Num(int(Eval("GetPos Y"))) + " / " + Num(int(Eval("GetPos Z"))) },
                { "target", std::string(T("Crosshair target (base)")) + ": " + ids },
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

    // xNVSE's main-loop hook site (Hooks_Gameplay.cpp kMainLoopHookPatchAddr). xNVSE's stub replays it as
    // mov eax, [0x11F4748]; the Steam 1.4.0.525 exe (read in the running game 2026-11-28) holds call 0x43C4B0 there,
    // a getter that does exactly that: push ebp; mov ebp,esp; mov eax,[0x11F4748]; pop ebp; ret. Either form is vanilla;
    // MinHook's trampoline relocates the relative call.
    constexpr unsigned char MAIN_LOOP_SITE[5]{ 0xA1, 0x48, 0x47, 0x1F, 0x01 };
    constexpr unsigned char MAIN_LOOP_CALL[5]{ 0xE8, 0x25, 0x11, 0xBD, 0xFF };
    constexpr unsigned char MAIN_LOOP_GETTER[10]{ 0x55, 0x8B, 0xEC, 0xA1, 0x48, 0x47, 0x1F, 0x01, 0x5D, 0xC3 };

    // after the version and module checks passed (1.4.0.525, no xNVSE): the code is decrypted once the game runs
    void* ResolveFrame()
    {
        auto site = reinterpret_cast<unsigned char*>(0x0086B386);
        bool inlined = std::memcmp(site, MAIN_LOOP_SITE, sizeof MAIN_LOOP_SITE) == 0;
        bool called = std::memcmp(site, MAIN_LOOP_CALL, sizeof MAIN_LOOP_CALL) == 0
            && std::memcmp(reinterpret_cast<void*>(0x0043C4B0), MAIN_LOOP_GETTER, sizeof MAIN_LOOP_GETTER) == 0;
        if (!inlined && !called)
        {
            se::Log("refused: the main-loop call site 0x0086B386 is already hooked or is not 1.4.0.525's");
            return nullptr;
        }
        return site;
    }
}

// Vanilla withholds Steam achievements once the console was used, and nearly every row runs as a console line.
// JIP LN NVSE's fix (patches_game.h:5129-5130, "Earn Steam achievements even if the console has been used"):
// SafeWrite16(0x5D3B69, 0x9066), i.e. the bytes 66 90 (a 2-byte nop) over a 2-byte instruction there, a short
// conditional jump (74 jz / 75 jnz rel8). Patched only when the site holds one of those (66 90 already: nothing to do).
// Returns "" when the check is off, else the reason it was left alone. Also covers the user's own console use.
std::string FNVPatchAchievements(unsigned char* site)
{
    if (site[0] == 0x66 && site[1] == 0x90) return "";
    if (site[0] != 0x74 && site[0] != 0x75)
    {
        char why[200];
        snprintf(why, sizeof why, "achievement check not patched: 0x5D3B69 holds %02X %02X, not a short jz/jnz; Steam achievements may be disabled by the console rows", site[0], site[1]);
        return why;
    }
    DWORD old = 0;
    if (!VirtualProtect(site, 2, PAGE_EXECUTE_READWRITE, &old))
        return "achievement check not patched: VirtualProtect failed; Steam achievements may be disabled by the console rows";
    site[0] = 0x66;
    site[1] = 0x90;
    VirtualProtect(site, 2, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 2);
    return "";
}

// Used by trainer_start's first frame and by the test DLL's row table; touches no game data.
se::Game FNVMake()
{
    static bool logOpen = false;
    if (!logOpen) { logOpen = true; IDebugLog::Open((ModuleDir() + "FNV.Module.cheats.log").c_str()); } // the mod's _MESSAGE lines
    se::Game g;
    g.name = "Fallout: New Vegas";
    g.version = [] { g_clientSeen = true; return Narrow(se::ExeVersion()); }; // the host asks on each "connected"
    g.state = State;
    std::vector<std::string> syncRows;
    g.rows = MakeRows(syncRows);
    g.frame = Steps(syncRows);
    return g;
}

#ifdef SE_TEST
std::string FNVSyncSelfTest() { return SyncSelfTest(); } // FNV.Module.Test.dll only
#endif

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    // 1.4.0.525 only; never with xNVSE (it hooks the same call site, and the mod's own plugin would run every cheat twice)
    return se::Start(pipeName, FNVMake, ResolveFrame, { { L"1.4.0.525" }, { L"nvse_*.dll", L"FNVCheatMenu.dll" } });
}
