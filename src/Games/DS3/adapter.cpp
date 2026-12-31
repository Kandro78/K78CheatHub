// DS3.Module.dll: Dark Souls III 1.15.2 and 1.15.0 (Steam, DarkSoulsIII.exe, x64) rows on SeHost, injected after the game started;
// no mod installed. Play requests offline startup. A normal Connect leaves the game's login options alone.
#include "host.h"
#include "CheatMenu.cpp"
#include <d3d11.h>
#include <string>
#ifdef SE_TEST
#include "../steam_ach_block.h"
#endif
#include <vector>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "version.lib")

namespace
{
    std::string Utf8(const wchar_t* w)
    {
        if (!w || !*w) return "";
        int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
        std::string s(n > 0 ? n - 1 : 0, '\0');
        if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
        return s;
    }

    std::string FmtMult(float v)
    {
        char b[24]; sprintf_s(b, "%gx", v);
        return b;
    }

    ::Row* ModRow(::Row* rows, size_t n, const wchar_t* name)
    {
        for (size_t i = 0; i < n; ++i) if (!wcscmp(rows[i].name, name)) return &rows[i];
        throw std::logic_error("the DS3 Cheat Menu has no row " + Utf8(name));
    }

    se::Row Toggle(::Row* mr, const char* id, const char* tab, const char* desc)
    {
        se::Row r;
        r.id = std::string("ds3.") + id; r.label = Utf8(mr->name); r.tab = tab; r.desc = desc; r.kind = se::Toggle;
        r.run = [mr](double) {
            uint8_t* p = mr->addr();
            if (!p) return;
            mr->want = true;
            if (!(*p & mr->mask)) *p |= mr->mask;
            SyncPairedFlags(*mr, true);
        };
        r.off = [mr] {
            bool was = mr->want;
            mr->want = false;
            if (uint8_t* p = mr->addr()) *p &= ~mr->mask;
            SyncPairedFlags(*mr, false);
            if (was && mr->addr == EmberFlag) EndEmber();
        };
        r.read = [mr]() -> std::optional<double> { uint8_t* p = mr->addr(); if (!p) return std::nullopt; return (*p & mr->mask) ? 1 : 0; };
        return r;
    }

    se::Row BoolToggle(::Row* mr, const char* id, const char* tab, const char* desc)
    {
        se::Row r;
        int idx = mr->arg;
        r.id = std::string("ds3.") + id; r.label = Utf8(mr->name); r.tab = tab; r.desc = desc; r.kind = se::Toggle;
        r.run = [idx](double) {
            if (!InGame()) return;
            if (!*g_boolToggles[idx]) {
                *g_boolToggles[idx] = true;
                if (idx >= 2) Reapply(); // Enemies Brawl, No Enemies
            }
        };
        r.off = [idx] {
            if (*g_boolToggles[idx]) {
                *g_boolToggles[idx] = false;
                if (idx == 2) RestoreBrawlTeams();
                if (idx == 3) ShowEnemies();
            }
        };
        return r;
    }

    se::Row MultRow(::Row* mr, const char* id, const char* desc)
    {
        int idx = mr->arg;
        const MultSpec& sp = kMultSpecs[idx];
        se::Row r;
        r.id = std::string("ds3.") + id; r.label = Utf8(mr->name); r.tab = "Balance"; r.desc = desc; r.kind = se::Number;
        r.min = 0; r.max = sp.count - 1; r.def = sp.defIdx;
        for (int i = 0; i < sp.count; ++i) r.options.push_back(FmtMult(sp.vals[i]) + "=" + std::to_string(i));
        r.run = [idx, sp](double v) {
            int k = (int)v;
            if (k >= 0 && k < sp.count) { g_multK[idx] = k; SyncSoulTracker(); }
        };
        r.off = [idx, sp] { g_multK[idx] = sp.defIdx; SyncSoulTracker(); };
        r.read = [idx]() -> std::optional<double> { return g_multK[idx]; };
        return r;
    }

    se::Row Act(const char* id, const char* label, const char* tab, std::vector<std::string> verbs,
                std::function<std::string(int verb)> fn, const char* desc = "")
    {
        se::Row r;
        r.id = std::string("ds3.") + id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Action; r.verbs = std::move(verbs);
        r.act = [fn](double verb, const std::string&, const std::string&) { return fn((int)verb); };
        return r;
    }

    std::string Num(long long v)
    {
        std::string s = std::to_string(v < 0 ? -v : v);
        for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, ",");
        return v < 0 ? "-" + s : s;
    }

    int SoulLevel() { int32_t* lv = StatPtr(11); return lv ? *lv : 0; }

    std::string WeaponLabel(uint32_t id)
    {
        const wchar_t* n = GameItemName(id - id % 100);
        return (n ? Utf8(n) : "?") + " +" + std::to_string(id % 100) + "/" + std::to_string(MaxLevel(id));
    }

    std::vector<int> g_itemSub;

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> rows;
        const size_t np = _countof(g_player), ns = _countof(g_stats), nw = _countof(g_world), nb = _countof(g_balance), nt = _countof(g_travel);

        // ---- Player ----
        rows.push_back(Toggle(ModRow(g_player, np, L"No Damage"), "nodamage", "Player", "Nothing can hurt you (player-only flag)."));
        rows.push_back(Toggle(ModRow(g_player, np, L"No Death"), "nodeath", "Player", "Health never drops below 1."));
        rows.push_back(Toggle(ModRow(g_player, np, L"Infinite Stamina"), "stamina", "Player", "Stamina stays full."));
        rows.push_back(Toggle(ModRow(g_player, np, L"Infinite FP"), "fp", "Player", "FP stays full."));
        rows.push_back(Toggle(ModRow(g_player, np, L"Infinite Consumables"), "consumables", "Player", "Estus, consumables, arrows and bolts are not used up."));
        rows.push_back(BoolToggle(ModRow(g_player, np, L"Status Immunity"), "statusimmune", "Player", "Clears Poison, Toxic, Bleed, Curse and Frost buildup every frame."));
        rows.push_back(Toggle(ModRow(g_player, np, L"Embered"), "ember", "Player", "Embered (+30% max HP) without an Ember. Switching it off ends the ember the hub gave."));
        rows.push_back(Toggle(ModRow(g_player, np, L"No Gravity"), "nogravity", "Player", "Gravity is off for you."));
        rows.push_back(Toggle(ModRow(g_player, np, L"No Collision"), "nocollision", "Player", "Your character has no collision."));
        {
            se::Row sp;
            sp.id = "ds3.speed"; sp.label = "Speed"; sp.tab = "Player"; sp.kind = se::Number; sp.min = 0; sp.max = _countof(kSpeedOrder) - 1;
            sp.desc = "Your animation speed, kept across loads while active.";
            for (int i = 0; i < (int)_countof(kSpeedOrder); ++i) sp.options.push_back(FmtMult(kSpeeds[kSpeedOrder[i]]) + "=" + std::to_string(i));
            sp.def = 2; // 1x
            sp.run = [](double v) {
                int ord = min((int)_countof(kSpeedOrder) - 1, max(0, (int)v));
                g_speedK = kSpeedOrder[ord];
                if (float* s = SpeedPtr()) *s = kSpeeds[g_speedK];
            };
            sp.off = [] { g_speedK = 0; if (float* s = SpeedPtr()) *s = 1.f; };
            sp.read = []() -> std::optional<double> {
                float cur = g_speedK ? kSpeeds[g_speedK] : (SpeedPtr() ? *SpeedPtr() : 1.f);
                for (int i = 0; i < (int)_countof(kSpeedOrder); ++i)
                    if (fabsf(kSpeeds[kSpeedOrder[i]] - cur) < 0.01f) return i;
                return 2;
            };
            rows.push_back(sp);
        }
        rows.push_back(Act("restore", "Restore HP/FP/Stam", "Player", { "Restore" }, [](int) {
            if (!RestorePlayerResources()) throw se::InputError("load a save first");
            return std::string("Restored HP, FP, stamina and status meters.");
        }, "Refills HP, FP and stamina to maximum and clears status buildup."));
        rows.push_back(Act("clearhollow", "Clear Hollowing", "Player", { "Clear" }, [](int) {
            int16_t* h = HollowingPtr();
            if (!h || !CommitPlayerStats(0)) throw se::InputError("load a save first");
            return std::string("Hollowing cleared to 0.");
        }, "Resets your character's Hollowing value to 0."));
        rows.push_back(Act("souls", "Add souls", "Player", { "+10,000", "+100,000", "+1,000,000", "Clear to 0" }, [](int verb) {
            uint32_t* s = SoulsPtr();
            if (!s) throw se::InputError("load a save first");
            if (verb == 3) *s = 0;
            else {
                uint64_t add = verb == 2 ? 1000000 : verb == 1 ? 100000 : 10000;
                *s = (uint32_t)(*s + add > 999999999ull ? 999999999ull : *s + add);
            }
            SyncSoulTracker();
            return "Souls: " + Num(*s);
        }));
        {
            se::Row info;
            info.id = "ds3.character"; info.label = "Character"; info.tab = "Player"; info.kind = se::Info;
            info.entries = [](const std::string&) {
                uint32_t* s = SoulsPtr();
                int16_t* h = HollowingPtr();
                int32_t* cc = ClearCountPtr();
                std::string line = "Soul level " + std::to_string(SoulLevel()) + ", souls " + Num(s ? *s : 0);
                if (h && *h > 0) line += ", hollowing " + std::to_string(*h);
                if (cc) line += ", journey " + std::to_string(max(0, *cc) + 1);
                return std::vector<se::Entry>{ { "", line } };
            };
            rows.push_back(info);
        }

        // ---- Stats ----
        for (const wchar_t* name : { L"Vigor", L"Attunement", L"Endurance", L"Vitality", L"Strength", L"Dexterity", L"Intelligence", L"Faith", L"Luck" })
        {
            ::Row* mr = ModRow(g_stats, ns, name);
            int stat = mr->arg;
            se::Row r;
            std::string id = Utf8(name);
            for (auto& c : id) c = (char)tolower((unsigned char)c);
            r.id = "ds3." + id; r.label = Utf8(name); r.tab = "Stats"; r.kind = se::Number; r.min = 1; r.max = 99;
            r.desc = "Sets the stat and recalculates live max HP, FP, stamina and soul level. Saved with the game.";
            r.run = [stat](double v) {
                int32_t* s = StatPtr(stat);
                if (!s || !StatPtr(11)) throw se::InputError("load a save first");
                *s = min(99, max(1, (int32_t)v));
                CommitPlayerStats();
            };
            r.read = [stat]() -> std::optional<double> { int32_t* s = StatPtr(stat); if (!s) return std::nullopt; return *s; };
            rows.push_back(r);
        }

        // ---- Enemies and Bosses ----
        {
            ::Row* mr = ModRow(g_world, nw, L"Control Target");
            se::Row r;
            r.id = "ds3.possess"; r.label = Utf8(mr->name); r.tab = "Enemies and Bosses"; r.kind = se::Toggle;
            r.desc = "Possesses your locked-on or nearest enemy/boss through the engine's character control. Left and right click (with or without Shift) and the keys 1 to 7 attack. Turn off to return to your character.";
            static bool s_possessArmed;
            r.run = [](double) {
                if (!InGame() || s_possessArmed) return;
                s_possessArmed = true;
                LoadedEnemy t = ResolveTarget();
                if (t.chr) SetControlledTarget(t.chr);
            };
            r.off = [] { s_possessArmed = false; ReleaseControl(); };
            rows.push_back(r);
        }
        {
            se::Row at;
            at.id = "ds3.attacks"; at.label = "Attacks"; at.tab = "Enemies and Bosses"; at.kind = se::List;
            at.desc = "Every attack of the enemy you control, by its animation number. Perform plays it and puts it on the middle mouse button. Some are weapon buffs, for example 3021 on the Lothric Knight with a sword.";
            at.verbs = { "Perform" };
            at.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                uint8_t* chr = InGame() ? ControlledChr() : nullptr;
                if (!chr) return out;
                auto list = AttackList(chr);
                if (list.empty()) for (int n = 3000; n <= 3050; ++n) list.push_back(n); // no list of its own: same range as the mod's row
                for (int n : list) out.push_back({ std::to_string(n), std::to_string(n) });
                return out;
            };
            at.act = [](double, const std::string&, const std::string& key) {
                int n = (int)se::Index(key, 4000, "pick an attack");
                if (!InGame() || !ControlledChr()) throw se::InputError("switch on Control Target first");
                if (!RequestAttack(n)) throw se::InputError("this enemy does not have that attack");
                g_attack = n;
                return "Attack " + std::to_string(n) + ".";
            };
            rows.push_back(at);
        }
        rows.push_back(Toggle(ModRow(g_world, nw, L"One-Hit Kills"), "onehit", "Enemies and Bosses", "Every hit kills (the game's debug switch)."));
        rows.push_back(BoolToggle(ModRow(g_world, nw, L"No Enemies"), "noenemies", "Enemies and Bosses", "Regular enemies vanish from the world. Bosses, invaders and NPCs stay. Turn off to bring them back."));
        rows.push_back(Toggle(ModRow(g_world, nw, L"Freeze Enemies"), "freeze", "Enemies and Bosses", "Enemies stop acting (the game's debug switch for enemy AI)."));
        rows.push_back(Toggle(ModRow(g_world, nw, L"No Enemy Attack"), "noenemyatk", "Enemies and Bosses", "Enemies track and move normally without starting attack animations."));
        rows.push_back(Toggle(ModRow(g_world, nw, L"No Enemy Move"), "noenemymove", "Enemies and Bosses", "Enemies can attack in place without moving."));
        rows.push_back(BoolToggle(ModRow(g_world, nw, L"Immortal Enemies"), "immortalenemies", "Enemies and Bosses", "Enemy and boss HP cannot drop below 1 (for combo and parry practice)."));
        rows.push_back(Toggle(ModRow(g_world, nw, L"Invisible"), "invisible", "Enemies and Bosses", "Hides and silences your character so enemies do not detect you."));
        rows.push_back(BoolToggle(ModRow(g_world, nw, L"Enemies Brawl"), "enemyffa", "Enemies and Bosses", "Switches loaded enemies to a free-for-all team so they fight each other."));
        {
            se::Row es;
            es.id = "ds3.enemyspeed"; es.label = "Enemy Speed"; es.tab = "Enemies and Bosses"; es.kind = se::Number;
            es.min = 0; es.max = _countof(kEnemySpeeds) - 1; es.def = 3;
            es.desc = "Independent animation speed for loaded enemies and bosses.";
            for (int i = 0; i < (int)_countof(kEnemySpeeds); ++i) es.options.push_back(FmtMult(kEnemySpeeds[i]) + "=" + std::to_string(i));
            es.run = [](double v) {
                g_enemySpeedK = min((int)_countof(kEnemySpeeds) - 1, max(0, (int)v));
                if (InGame()) ApplyEnemySpeeds(kEnemySpeeds[g_enemySpeedK]);
            };
            es.off = [] { g_enemySpeedK = 3; if (InGame()) ApplyEnemySpeeds(1.f); };
            es.read = []() -> std::optional<double> { return g_enemySpeedK; };
            rows.push_back(es);
        }
        rows.push_back(Act("killnearby", "Kill Nearby", "Enemies and Bosses", { "Kill" }, [](int) {
            if (!InGame()) throw se::InputError("load a save first");
            int n = KillNearbyEnemies();
            return "Killed " + std::to_string(n) + (n == 1 ? " enemy." : " enemies.");
        }, "Kills hostile enemies within 35 m (leaves allies alive)."));
        {
            se::Row el;
            el.id = "ds3.enemies"; el.label = "Loaded enemies"; el.tab = "Enemies and Bosses"; el.kind = se::List;
            el.desc = "Loaded alive enemies and bosses, nearest/boss first. Control possesses the enemy; Make ally toggles friendly team; 50% HP triggers boss phase 2.";
            el.verbs = { "Control", "Make ally", "50% HP", "1 HP", "Kill", "Warp to", "Pull here" };
            el.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                auto list = GetLoadedEnemies(true);
                uint8_t* lk = LockedTargetChr();
                uint8_t* ctrl = ControlledChr();
                for (const auto& e : list) {
                    const wchar_t* nm = EnemyName(e.chr);
                    std::string label = nm ? Utf8(nm) : "Enemy";
                    label += "  (HP " + Num(e.hp) + "/" + Num(e.maxHp) + ", " + std::to_string((int)(e.dist + 0.5f)) + " m";
                    if (e.chr == ctrl) label += ", controlled";
                    else if (e.chr == lk) label += ", locked-on";
                    if (e.team == kTeamAlly) label += ", ally";
                    label += ")";
                    out.push_back({ std::to_string(e.handle), label });
                }
                return out;
            };
            el.act = [](double verb, const std::string&, const std::string& key) {
                if (!InGame()) throw se::InputError("load a save first");
                uint32_t h = (uint32_t)se::Index(key, 0x100000000ull, "pick an enemy");
                auto list = GetLoadedEnemies(true);
                const LoadedEnemy* found = nullptr;
                for (const auto& e : list) if (e.handle == h) { found = &e; break; }
                if (!found) throw se::InputError("that enemy is no longer alive or loaded");
                g_targetHandle = h;
                const wchar_t* nm = EnemyName(found->chr);
                std::string who = nm ? Utf8(nm) : "Enemy";
                int v = (int)verb;
                if (v == 0) {
                    if (ControlledChr() == found->chr) { ReleaseControl(); return "Released control of " + who + "."; }
                    if (!SetControlledTarget(found->chr)) throw se::InputError("could not take control of " + who);
                    return "Controlling " + who + ".";
                }
                if (v == 1) {
                    if (found->team == kTeamAlly) {
                        int32_t orig = OrigTeamOf(found->handle, 6);
                        EraseSavedTeam(found->handle);
                        ApplyChrTeam(found->chr, orig == kTeamAlly ? 6 : orig);
                        return who + " restored to hostile team.";
                    }
                    OrigTeamOf(found->handle, found->team);
                    ApplyChrTeam(found->chr, kTeamAlly);
                    return who + " is now an ally.";
                }
                if (v == 2 || v == 3) {
                    int32_t want = v == 3 ? 1 : max(1, found->maxHp / 2);
                    DirectSetHp(found->dm, want);
                    return who + " HP: " + Num(*(int32_t*)(found->dm + 0xd8)) + "/" + Num(found->maxHp);
                }
                if (v == 4) {
                    if (ControlledChr() == found->chr) ReleaseControl();
                    DirectSetHp(found->dm, 0); DirectKillChr(found->chr);
                    return "Killed " + who + ".";
                }
                if (v == 5) {
                    if (!WarpPlayerToEnemy(*found)) throw se::InputError("player position not reachable");
                    return "Warped to " + who + ".";
                }
                if (!PullEnemyToPlayer(*found)) throw se::InputError("player position not reachable");
                return "Pulled " + who + " in front of you.";
            };
            rows.push_back(el);
        }

        // ---- Balance ----
        {
            se::Row pr;
            pr.id = "ds3.preset"; pr.label = "Preset"; pr.tab = "Balance"; pr.kind = se::Number;
            pr.min = 0; pr.max = _countof(kPresets) - 1; pr.def = 0;
            pr.desc = "Applies a combat and progression balance preset across damage, stamina/FP costs, souls and speed.";
            const char* names[] = { "Vanilla", "Story", "Boss Practice", "Glass Cannon", "Brutal", "Fast Action" };
            for (int i = 0; i < (int)_countof(names); ++i) pr.options.push_back(std::string(names[i]) + "=" + std::to_string(i));
            pr.run = [](double v) { ApplyPreset(min((int)_countof(kPresets) - 1, max(0, (int)v))); se::RefreshValues(); };
            pr.off = [] { ApplyPreset(0); se::RefreshValues(); };
            pr.read = []() -> std::optional<double> {
                for (int i = 0; i < (int)_countof(kPresets); ++i) if (PresetMatches(i)) return i;
                return g_presetK;
            };
            rows.push_back(pr);
        }
        rows.push_back(MultRow(ModRow(g_balance, nb, L"Damage Dealt"), "dmgdealt", "Scales all HP damage taken by enemies and bosses."));
        rows.push_back(MultRow(ModRow(g_balance, nb, L"Damage Taken"), "dmgtaken", "Scales all HP damage taken by your character."));
        rows.push_back(MultRow(ModRow(g_balance, nb, L"Stamina Cost"), "stamcost", "Scales your character's stamina consumption."));
        rows.push_back(MultRow(ModRow(g_balance, nb, L"FP Cost"), "fpcost", "Scales your character's FP consumption for skills and spells."));
        rows.push_back(MultRow(ModRow(g_balance, nb, L"Souls Gained"), "soulsmult", "Multiplies souls earned from enemy/boss kills and soul items (bloodstain recovery is untouched)."));
        {
            se::Row ng;
            ng.id = "ds3.ngcycle"; ng.label = "Journey (NG+)"; ng.tab = "Balance"; ng.kind = se::Number;
            ng.min = 1; ng.max = 8;
            ng.desc = "Sets the playthrough journey cycle (1 = NG, 2 = NG+1, up to 8 = NG+7 max scaling).";
            ng.run = [](double v) {
                int32_t* cc = ClearCountPtr();
                if (!cc) throw se::InputError("load a save first");
                *cc = min(7, max(0, (int)v - 1));
            };
            ng.read = []() -> std::optional<double> {
                int32_t* cc = ClearCountPtr();
                if (!cc) return std::nullopt;
                return min(8, max(1, *cc + 1));
            };
            rows.push_back(ng);
        }

        // ---- Travel ----
        auto menuRow = [&](const char* id, const wchar_t* modName, const char* desc) {
            ::Row* mr = ModRow(g_travel, nt, modName);
            LONG rva = mr->arg;
            std::string nm = Utf8(mr->name);
            rows.push_back(Act(id, nm.c_str(), "Travel", { "Open" }, [rva, nm](int) {
                if (!InGame()) throw se::InputError("load a save first");
                OpenGameMenu(rva);
                return "Opened " + nm + ".";
            }, desc));
        };
        menuRow("travel",        L"Travel",              "The bonfire Travel menu, anywhere.");
        menuRow("levelup",       L"Level Up",            "The Fire Keeper Level Up menu, anywhere.");
        menuRow("attune",        L"Attune Magic",        "The bonfire Attune Magic menu, anywhere.");
        menuRow("allotestus",    L"Allot Estus",         "Andre's Allot Estus menu, anywhere.");
        menuRow("burnshard",     L"Alter Appearance",    "The game's Alter Appearance screen, anywhere.");
        menuRow("storage",       L"Storage Box",         "The bonfire Organize Storage Box menu, anywhere.");
        menuRow("transposition", L"Begin Transposition", "Ludleth's Soul Transposition menu with all boss soul transpositions, anywhere.");
        menuRow("sell",          L"Sell Item",           "The merchant Sell Item screen, anywhere.");
        menuRow("repair",        L"Repair Equipment",    "Andre's Repair Equipment screen, anywhere.");
        menuRow("rebirth",       L"Reallocate Stats",    "Rosaria's Reallocate Attributes rebirth screen, anywhere.");
        {
            se::Row ps;
            ps.id = "ds3.posslot"; ps.label = "Position Slot"; ps.tab = "Travel"; ps.kind = se::Number;
            ps.min = 0; ps.max = 4; ps.def = 0;
            ps.desc = "Selects which of the 5 saved position slots Save position and Load position use.";
            for (int i = 0; i < 5; ++i) ps.options.push_back("Slot " + std::to_string(i + 1) + "=" + std::to_string(i));
            ps.run = [](double v) { g_posSlot = min(4, max(0, (int)v)); };
            ps.read = []() -> std::optional<double> { return g_posSlot; };
            rows.push_back(ps);
        }
        rows.push_back(Act("savepos", "Save position", "Travel", { "Save" }, [](int) {
            if (!DoRow(*ModRow(g_travel, _countof(g_travel), L"Save Position"))) throw se::InputError("load a save first");
            return "Position saved to slot " + std::to_string(g_posSlot + 1) + ".";
        }, "Saves your current position and facing angle into the active slot."));
        rows.push_back(Act("loadpos", "Load position", "Travel", { "Go" }, [](int) {
            if (!g_hasPosSlot[g_posSlot]) throw se::InputError("save a position to this slot first");
            if (!DoRow(*ModRow(g_travel, _countof(g_travel), L"Load Position"))) throw se::InputError("load a save first");
            return "Moved to saved slot " + std::to_string(g_posSlot + 1) + ".";
        }, "Back to the saved position. A position from another area puts you in the void."));
        {
            se::Row bs;
            bs.id = "ds3.bosses"; bs.label = "Bosses"; bs.tab = "Travel"; bs.kind = se::List;
            bs.desc = "Warps to any boss arena and optionally revives a defeated boss for an immediate rematch.";
            bs.verbs = { "Warp & refight", "Warp only" };
            bs.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                bool inGame = InGame() && SafeOffline() && *At<void**>(0x144752f68);
                for (int i = 0; i < (int)_countof(kBosses); ++i) {
                    if (!HasDlc(kBosses[i].dlc, kBosses[i].txt)) continue;
                    const wchar_t* gn = inGame ? GameText((uint32_t)(kBosses[i].txt >> 32), (uint32_t)kBosses[i].txt) : nullptr;
                    std::string label = gn ? Utf8(gn) : Utf8(kBosses[i].en);
                    if (inGame && GetFlag(kBosses[i].flag)) label += "  (defeated)";
                    out.push_back({ std::to_string(i), label });
                }
                return out;
            };
            bs.act = [](double verb, const std::string&, const std::string& key) {
                size_t i = se::Index(key, _countof(kBosses), "pick a boss");
                g_refight = ((int)verb == 0);
                if (!WarpToBoss((int)i)) throw se::InputError("load an offline save first");
                return std::string(g_refight ? "Warping (refight): " : "Warping: ") + Utf8(kBosses[i].en);
            };
            rows.push_back(bs);
        }
        rows.push_back(Act("revivebosses", "Revive All Bosses", "Travel", { "Revive all" }, [](int) {
            int n = ReviveAllBossesNow();
            if (n < 0) throw se::InputError("load an offline save first");
            return "Revived " + std::to_string(n) + (n == 1 ? " defeated boss." : " defeated bosses.");
        }, "Clears defeat flags for all defeated bosses (and sets Halflight's rematch flag) so every boss can be fought again."));

        // ---- Items ----
        rows.push_back(Act("browse", "Browse all items", "Items", { "Open" }, [](int) {
            if (!InGame()) throw se::InputError("load a save first");
            OpenShop();
            return std::string("Opened the game's shop screen: every item for 0 souls (Infusion and Upgrade below apply).");
        }, "The game's own Purchase screen with every item (including modded items) for 0 souls."));
        {
            se::Row inf;
            inf.id = "ds3.infusion"; inf.label = "Infusion"; inf.tab = "Items"; inf.kind = se::Number; inf.min = 0; inf.max = _countof(kInfusions) - 1;
            inf.desc = "For weapons you give or buy below; weapons that cannot be infused come as they are.";
            for (int i = 0; i < (int)_countof(kInfusions); ++i) inf.options.push_back(Utf8(kInfusions[i]) + "=" + std::to_string(i));
            inf.def = 0;
            inf.run = [](double v) { g_infusion = (int)v; };
            inf.read = []() -> std::optional<double> { return g_infusion; };
            rows.push_back(inf);
        }
        {
            se::Row up;
            up.id = "ds3.upgrade"; up.label = "Upgrade"; up.tab = "Items"; up.kind = se::Number; up.min = 0; up.max = 10;
            up.desc = "Upgrade level for weapons you give or buy below (unique weapons stop at +5).";
            for (int i = 0; i <= 10; ++i) up.options.push_back("+" + std::to_string(i) + "=" + std::to_string(i));
            up.def = 0;
            up.run = [](double v) { g_upgrade = (int)v; };
            up.read = []() -> std::optional<double> { return g_upgrade; };
            rows.push_back(up);
        }
        {
            se::Row it;
            it.id = "ds3.items"; it.label = "Items"; it.tab = "Items"; it.kind = se::List;
            it.desc = "Every vanilla and modded item with the game's names and how many you hold. Amounts apply to stackable items; the game caps each item at its carry limit.";
            it.verbs = { "Give 1", "Give 5", "Give 10", "Give 99" };
            it.entries = [](const std::string&) {
                DiscoverModdedItems();
                std::vector<se::Entry> out;
                for (int i = 0; i < (int)_countof(kItems); ++i) {
                    const wchar_t* n = GameItemName(kItems[i].id);
                    if (!n) continue;
                    int held = HeldCount(kItems[i].id);
                    out.push_back({ std::to_string(i), Utf8(n) + "  (" + Utf8(kItemSubs[g_itemSub[i]].en) + ")" + (held > 0 ? "  - held " + std::to_string(held) : "") });
                }
                for (size_t m = 0; m < g_modItems.size(); ++m) {
                    const wchar_t* n = GameItemName(g_modItems[m].id);
                    if (!n) continue;
                    int held = HeldCount(g_modItems[m].id);
                    out.push_back({ std::to_string(kModSpawnBase + m), Utf8(n) + "  (Modded)" + (held > 0 ? "  - held " + std::to_string(held) : "") });
                }
                return out;
            };
            it.act = [](double verb, const std::string&, const std::string& key) {
                DiscoverModdedItems();
                size_t raw = se::Index(key, kModSpawnBase + g_modItems.size() + 1, "pick an item");
                ItemDef d = raw >= kModSpawnBase
                    ? (raw - kModSpawnBase < g_modItems.size() ? g_modItems[raw - kModSpawnBase] : throw se::InputError("pick an item"))
                    : (raw < _countof(kItems) ? kItems[raw] : throw se::InputError("pick an item"));
                uint32_t id = d.id, fid = FinalItemId(id), qty = IsStack(id) ? kQtys[min(3, max(0, (int)verb))] : 1;
                if (!SpawnItem(fid, qty)) throw se::InputError("the game's item routine is not reachable");
                const wchar_t* n = GameItemName(IsWeapon(id) ? fid - fid % 100 : fid);
                return "Given: " + (n ? Utf8(n) : Utf8(d.en)) + (IsWeapon(id) && fid % 100 ? " +" + std::to_string(fid % 100) : "") + (qty > 1 ? " x" + std::to_string(qty) : "");
            };
            rows.push_back(it);
        }

        // ---- Reinforce Weapon ----
        {
            se::Row wp;
            wp.id = "ds3.weapons"; wp.label = "Reinforce weapon"; wp.tab = "Reinforce Weapon"; wp.kind = se::List;
            wp.desc = "Every carried weapon, shield and catalyst that can be reinforced, with its level. Free, no materials. Saved with the game.";
            wp.verbs = { "+1", "To max", "-1" };
            wp.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                uint8_t* pgd = PlayerGameData(); uint32_t cap; uint32_t* a = pgd ? ItemArray(pgd, 0, cap) : nullptr;
                for (uint32_t* e = a; a && e < a + 4 * cap; e += 4)
                    if (IsWeapon(e[1]) && e[0] >> 24 == 0x80 && MaxLevel(e[1]) > 0) out.push_back({ std::to_string(e[0]), WeaponLabel(e[1]) });
                return out;
            };
            wp.act = [](double verb, const std::string&, const std::string& key) {
                uint32_t h = (uint32_t)se::Index(key, 0x100000000ull, "pick a weapon");
                uint32_t* e = WeaponEntry(h);
                if (!e) throw se::InputError("that weapon is no longer carried");
                uint32_t id = e[1], base = id - id % 100, lv = id % 100, top = base + MaxLevel(id);
                int v = (int)verb;
                uint32_t want = v == 2 ? (lv > 0 ? id - 1 : id) : v == 1 ? top : min(id + 1, top);
                if (want == id) return WeaponLabel(id) + (v == 2 ? " is at +0 already." : " is at its maximum already.");
                if (!SetWeaponId(h, want)) throw se::InputError("the game's item instance was not found");
                return "Now " + WeaponLabel(want);
            };
            rows.push_back(wp);
        }
        rows.push_back(Act("upgradeall", "Upgrade all to max", "Reinforce Weapon", { "Upgrade all" }, [](int) {
            int n = UpgradeAllWeapons();
            return "Upgraded " + std::to_string(n) + (n == 1 ? " weapon." : " weapons.");
        }, "Every carried weapon to its maximum level (+10, unique weapons +5)."));
        return rows;
    }

    std::string GameState()
    {
        if (g_online || (InGame() && !SafeOffline())) return "Online: cheats are off until the game is restarted";
        return InGame() ? "Running" : "Main menu or loading";
    }

    DWORD WINAPI OnlineWatch(LPVOID offlineReady)
    {
        while (!OnlineNow()) {
            if (offlineReady && SafeOffline()) {
                se::Log("DS3 Play: game reports Offline");
                SetEvent(offlineReady);
                CloseHandle(offlineReady);
                offlineReady = nullptr;
            }
            Sleep(offlineReady ? 200 : 3000);
        }
        if (offlineReady) CloseHandle(offlineReady);
        InterlockedExchange(&g_online, 1);
        CheatsOff();
        Log("online: cheats off until the game exits");
        se::Log("online: cheats off until the game exits");
        return 0;
    }

    void* ResolveFrame()
    {
        WNDCLASSA wc = {}; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(nullptr); wc.lpszClassName = "K78DS3dummy";
        RegisterClassA(&wc);
        HWND w = CreateWindowA(wc.lpszClassName, "", WS_OVERLAPPED, 0, 0, 8, 8, nullptr, nullptr, wc.hInstance, nullptr);
        DXGI_SWAP_CHAIN_DESC sd = {}; sd.BufferCount = 1; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.OutputWindow = w; sd.SampleDesc.Count = 1; sd.Windowed = TRUE;
        IDXGISwapChain* sc = nullptr; ID3D11Device* dev = nullptr; ID3D11DeviceContext* ctx = nullptr;
        void* fn = nullptr;
        HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &sc, &dev, nullptr, &ctx);
        if (SUCCEEDED(hr)) { fn = (*(void***)sc)[8]; sc->Release(); ctx->Release(); dev->Release(); }
        else se::Log("Present: throwaway device failed 0x" + [&] { char b[16]; sprintf_s(b, "%08X", (unsigned)hr); return std::string(b); }());
        DestroyWindow(w);
        UnregisterClassA(wc.lpszClassName, wc.hInstance);
        return fn;
    }

    std::string ModLoaded()
    {
        static const char mark[] = "DS3CheatMenu.log";
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&ModLoaded, &self);
        wchar_t win[MAX_PATH]; GetWindowsDirectoryW(win, MAX_PATH);
        HMODULE mods[1024]; DWORD need = 0;
        if (!K32EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need)) return "";
        DWORD count = need / sizeof(HMODULE) < _countof(mods) ? need / sizeof(HMODULE) : _countof(mods);
        for (DWORD i = 0; i < count; ++i)
        {
            wchar_t path[MAX_PATH]; GetModuleFileNameW(mods[i], path, MAX_PATH);
            if (mods[i] == self || mods[i] == GetModuleHandleW(nullptr) || !_wcsnicmp(path, win, wcslen(win))) continue;
            auto base = (uint8_t*)mods[i];
            auto nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
            auto sec = IMAGE_FIRST_SECTION(nt);
            for (int s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++sec)
            {
                if (!(sec->Characteristics & IMAGE_SCN_MEM_READ) || (sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
                uint8_t* p = base + sec->VirtualAddress; size_t n = sec->Misc.VirtualSize;
                if (n < sizeof mark || !Readable(p, n)) continue;
                for (size_t k = 0; k + sizeof mark - 1 <= n; ++k)
                    if (p[k] == 'D' && !memcmp(p + k, mark, sizeof mark - 1)) return se::Narrow(path);
            }
        }
        return "";
    }

    const se::Refuse REFUSE = { { L"1.15.2.0", L"1.15.0.0" }, {} };
}

se::Game DS3Make()
{
    g_itemSub.assign(_countof(kItems), 0);
    for (int s = 0; s < (int)_countof(kItemSubs); ++s)
        for (int k = 0; k < kItemSubs[s].count; ++k) g_itemSub[kItemSubs[s].first + k] = s;
    se::Game g;
    g.name = "Dark Souls III";
    g.version = [] { return std::string(g_is1150 ? "1.15.0" : "1.15.2"); };
    g.state = GameState;
    g.rows = MakeRows();
    g.frame = { { "tick", { "*" }, [](const std::string& s) {
        static bool lang;
        if (s == "Running" && !lang) { lang = true; DetectLang(); }
        static LONG wasOnline;
        if (g_online != wasOnline) { wasOnline = g_online; if (wasOnline) CheatsOff(); }
        FrameSessionTick();
        // Play can start the module before the user chooses Connect. Leave saved pins alone until then.
        if (se::Connected() && !g_online && s == "Running") {
            PinTick();
            static int f;
            if (++f % 10 == 0) { Reapply(f % 30 == 0); if (g_fogBoss) PassFog(); }
        }
    } } };
    return g;
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    static bool ready = false;
    if (!ready)
    {
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const wchar_t* name = wcsrchr(exe, L'\\') ? wcsrchr(exe, L'\\') + 1 : exe;
        if (_wcsicmp(name, L"DarkSoulsIII.exe")) { se::Log("refused: not DarkSoulsIII.exe"); return 2; }
        if (!se::VersionAllowed(se::ExeVersion(), REFUSE)) { se::Log("refused: DarkSoulsIII.exe " + se::Narrow(se::ExeVersion()) + " is not 1.15.2.0 or 1.15.0.0"); return 2; }
        if (auto m = ModLoaded(); !m.empty())
        { se::Log("refused: the DS3 Cheat Menu is loaded (" + m + "): use its F8 menu, or remove it to use the hub"); return 2; }
        if (!g_log) g_log = _fsopen((se::ModuleDir() + "\\DS3.Module.cheats.log").c_str(), "w", _SH_DENYNO);
        if (!(g_baseA = ScanStatic(kBaseAPat)) || !(g_wcm = ScanStatic(kWcmPat))) { se::Log("refused: GameDataMan or WorldChrMan pattern not found"); return 2; }
        // This per-process request exists only during a fresh DS3 launch from the Hub.
        std::wstring request = L"Local\\K78.DS3.Play." + std::to_wstring(GetCurrentProcessId());
        HANDLE offlineReady = OpenEventW(EVENT_MODIFY_STATE, FALSE, request.c_str());
        InitNative(offlineReady != nullptr);
        if (!g_nativeOk) {
            if (offlineReady) CloseHandle(offlineReady);
            se::Log("refused: DS3 menu or login checks differ from 1.15.2 and 1.15.0 (another hook or another build)");
            return 2;
        }
        HANDLE watcher = CreateThread(nullptr, 0, OnlineWatch, offlineReady, 0, nullptr);
        if (!watcher) {
            if (offlineReady) CloseHandle(offlineReady);
            se::Log("refused: DS3 online guard did not start");
            return 2;
        }
        CloseHandle(watcher);
#ifdef SE_TEST
        se::Log(achblock::Install());
#endif
        ready = true;
    }
    return se::Start(pipeName, DS3Make, ResolveFrame, REFUSE);
}
