// Sekiro.Module.dll: Sekiro 1.06 (Steam, sekiro.exe, x64) rows on SeHost, injected after the game started; no mod installed.
// Play requests the offline start. A normal Connect leaves the game's login options alone; cheats only run while the game is offline.
#include "host.h"
#include "CheatMenu.cpp"
#include <string>
#ifdef SE_TEST
#include "../steam_ach_block.h"
#endif

namespace
{
    constexpr uint32_t kFrame = 0x11699a0; // the game's input step: main thread, every frame, also in the background; the menu's own Tick runs inside it

    std::string Utf8(const wchar_t* w)
    {
        if (!w || !*w) return "";
        int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
        std::string s(n > 0 ? n - 1 : 0, '\0');
        if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
        return s;
    }

    std::string Num(long long v)
    {
        std::string s = std::to_string(v);
        for (int i = (int)s.size() - 3; i > (v < 0 ? 1 : 0); i -= 3) s.insert(i, ",");
        return s;
    }

    se::Row Make(const char* id, const std::string& label, const char* tab, int kind, const char* desc)
    {
        se::Row r;
        r.id = std::string("sekiro.") + id; r.label = label; r.tab = tab; r.kind = kind; r.desc = desc;
        return r;
    }

    se::Row Toggle(int i, const char* id, const char* tab, const char* desc) // the frame step (ApplyCheats) switches the game
    {
        se::Row r = Make(id, Utf8(g_sw[i].name), tab, se::Toggle, desc);
        r.run = [i](double) { g_sw[i].on = true; };
        r.off = [i] { g_sw[i].on = false; };
        return r;
    }

    se::Row Multiplier(int i, const char* id, const char* tab, const char* desc)
    {
        se::Row r = Make(id, Utf8(g_ch[i].name), tab, se::Number, desc);
        r.min = 0; r.max = g_ch[i].n - 1; r.def = g_ch[i].def;
        for (int k = 0; k < g_ch[i].n; ++k) { char b[24]; sprintf_s(b, "%gx=%d", g_ch[i].v[k], k); r.options.push_back(b); }
        r.run = [i](double v) { g_ch[i].k = (int)v; };
        r.off = [i] { g_ch[i].k = g_ch[i].def; };
        r.read = [i]() -> std::optional<double> { return g_ch[i].k; };
        return r;
    }

    se::Row Act(const char* id, const char* label, const char* tab, std::vector<std::string> verbs, std::function<std::string(int)> fn, const char* desc)
    {
        se::Row r = Make(id, label, tab, se::Action, desc);
        r.verbs = std::move(verbs);
        r.act = [fn](double verb, const std::string&, const std::string&) { return fn((int)verb); };
        return r;
    }

    se::Row Stat(int which, const char* id, const char* label, int shown, const char* desc) // shown: the status screen's number minus the stored one
    {
        se::Row r = Make(id, label, "Player", se::Number, desc);
        r.min = 1 + shown; r.max = 99 + shown;
        r.run = [which, shown](double v) {
            int* s = BaseStat(which);
            if (!s || !PlayerIns()) throw se::InputError("load a save first");
            *s = (int)v - shown;
            int bonus[11] = {}; At<void (*)(void*, int*)>(kRecalc)(PlayerIns(), bonus); // as in ActStat
        };
        r.read = [which, shown]() -> std::optional<double> { int* s = BaseStat(which); if (!s) return std::nullopt; return *s + shown; };
        return r;
    }

    se::Row Screen(const char* id, const char* label, const char* tab, int which, const char* desc)
    {
        return Act(id, label, tab, { "Open" }, [which, label](int) { RunScreen(which, 0); return std::string("Opened ") + label + "."; }, desc);
    }

    // A boss memory rolls progress back at every load until the game's own Quit battle, so the menu offers no travel there either.
    void NotInMemory() { if (InMemory()) throw se::InputError("you are in a boss memory: use Quit battle first"); }

    std::string NameOf(uint8_t* chr) { const wchar_t* n = EnemyName(chr); return n ? Utf8(n) : "Enemy"; }

    const std::vector<std::string> kTargetVerbs = { "Kill", "1 HP", "Heal", "Go to", "Bring here" }; // the order of ActOnTarget
    std::string OnTarget(uint32_t handle, int verb)
    {
        g_target = handle; Enemy e;
        if (!FindTarget(&e) || (handle && e.handle != handle)) { g_target = 0; throw se::InputError(handle ? "that enemy is no longer alive or loaded" : "no enemy within 100 m"); }
        std::string who = NameOf(e.chr); bool ok = ActOnTarget(verb, 0);
        g_target = 0;
        if (!ok) throw se::InputError("your position is not reachable");
        static const char* const kDone[] = { "Killed ", "Health at 1: ", "Healed ", "Went to ", "Brought here: " };
        return kDone[verb] + who + ".";
    }

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> rows;

        // ---- Player ----
        rows.push_back(Toggle(tNoDeath, "nodeath", "Player", "Health never drops below 1."));
        rows.push_back(Toggle(tNoDamage, "nodamage", "Player", "Nothing can hurt you."));
        rows.push_back(Toggle(tPosture, "posture", "Player", "Your posture does not break."));
        rows.push_back(Toggle(tStatus, "status", "Player", "Burn, poison, shock, terror and enfeeble do not build up."));
        rows.push_back(Toggle(tEmblems, "emblems", "Player", "Prosthetic tools and combat arts use no spirit emblems."));
        rows.push_back(Toggle(tItems, "infitems", "Player", "Items are not used up."));
        rows.push_back(Toggle(tRevive, "revive", "Player", "Resurrecting uses up no charge."));
        rows.push_back(Toggle(tUnseen, "unseen", "Player", "Enemies neither see nor hear you."));
        rows.push_back(Act("restore", "Restore Health and Posture", "Player", { "Restore" }, [](int) {
            if (!ActHeal(0, 0)) throw se::InputError("load a save first");
            return std::string("Health and posture restored.");
        }, "Fills health and posture to the maximum."));
        rows.push_back(Act("gourd", "Refill Healing Gourd", "Player", { "Refill" }, [](int) {
            if (!ActGourd(0, 0)) throw se::InputError("the Healing Gourd is full or not found yet");
            return "Healing Gourd: " + std::to_string(Held(kGourd)) + ".";
        }, "All sips back without resting."));
        rows.push_back(Act("sen", "Sen", "Player", { "+1,000", "+10,000", "+100,000", "Clear to 0" }, [](int verb) {
            uint8_t* p = GameData(); if (!p) throw se::InputError("load a save first");
            int* sen = (int*)(p + 0x7c); static const int kAdd[] = { 1000, 10000, 100000 };
            g_addSen(p, verb == 3 ? -*sen : kAdd[verb], 0);
            return "Sen: " + Num(*sen) + ".";
        }, "The money you carry. Saved with the game."));
        rows.push_back(Act("skillpoints", "Skill Points", "Player", { "+1", "+5", "+10", "+50", "-1" }, [](int verb) {
            static const int kAdd[] = { 1, 5, 10, 50 };
            if (verb == 4 ? !Take(kSkillPoint, 1) : !Give(kSkillPoint, kAdd[verb])) throw se::InputError(verb == 4 ? "you have no skill points" : "load a save first");
            return "Skill Points: " + Num(Held(kSkillPoint)) + ".";
        }, "For the skill trees. Saved with the game."));
        rows.push_back(Stat(0, "vitality", "Vitality", 9, "Sets Vitality as the status screen shows it (10 at the start), with the health and posture that go with it. Saved with the game."));
        rows.push_back(Stat(1, "attackpower", "Attack Power", 0, "Sets Attack Power (1 at the start). Saved with the game."));
        rows.push_back(Multiplier(oSpeed, "speed", "Player", "How fast you move and act."));
        rows.push_back(Multiplier(oSen, "sengain", "Player", "Multiplies the sen you pick up or earn."));
        rows.push_back(Multiplier(oExp, "expgain", "Player", "Multiplies the skill experience you earn."));
        {
            se::Row r = Make("character", "Character", "Player", se::Info, "");
            r.entries = [](const std::string&) {
                uint8_t* p = GameData(); uint8_t* d = PlayerData(); std::vector<se::Entry> out;
                if (p && d) out.push_back({ "", "Health " + Num(*(int*)(d + 0x130)) + "/" + Num(*(int*)(d + 0x134)) + ", sen " + Num(*(int*)(p + 0x7c)) + ", skill points " + Num(Held(kSkillPoint)) + ", gourd " + std::to_string(Held(kGourd)) + "/" + std::to_string(p[0x10e]) });
                return out;
            };
            rows.push_back(r);
        }

        // ---- Combat ----
        rows.push_back(Toggle(tOneHit, "onehit", "Combat", "Every hit takes all health. Bosses still need the deathblow."));
        rows.push_back(Toggle(tOnePosture, "oneposture", "Combat", "Every hit breaks the enemy's posture."));
        rows.push_back(Toggle(tNoAttack, "noattack", "Combat", "Enemies come close but never strike."));
        rows.push_back(Toggle(tNoMove, "nomove", "Combat", "Enemies fight from where they stand."));
        rows.push_back(Toggle(tFreeze, "freeze", "Combat", "Enemies stop acting."));
        rows.push_back(Multiplier(oHurtDealt, "dmgdealt", "Combat", "Scales the damage enemies take."));
        rows.push_back(Multiplier(oHurtTaken, "dmgtaken", "Combat", "Scales the damage you take."));
        rows.push_back(Multiplier(oPostureDealt, "posturedealt", "Combat", "Scales the posture damage enemies take."));
        rows.push_back(Multiplier(oPostureTaken, "posturetaken", "Combat", "Scales the posture damage you take."));
        rows.push_back(Multiplier(oEnemySpeed, "enemyspeed", "Combat", "How fast enemies move and act."));
        rows.push_back(Act("target", "Target", "Combat", kTargetVerbs, [](int verb) { return OnTarget(0, verb); }, "The enemy you are locked on to, or the nearest one."));
        {
            se::Row r = Make("enemies", "Nearby enemies", "Combat", se::List, "Living enemies within 100 m, nearest first.");
            r.verbs = kTargetVerbs;
            r.entries = [](const std::string&) {
                std::vector<se::Entry> out; uint32_t locked = LockedHandle();
                for (auto& e : Targets()) out.push_back({ std::to_string(e.handle), NameOf(e.chr) + "  (" + std::to_string((int)e.dist) + " m, " + Num(*(int*)(e.data + 0x130)) + "/" + Num(*(int*)(e.data + 0x134)) + (e.handle == locked ? ", locked on)" : ")") });
                return out;
            };
            r.act = [](double verb, const std::string&, const std::string& key) { return OnTarget((uint32_t)se::Index(key, 0x100000000ull, "pick an enemy"), (int)verb); };
            rows.push_back(r);
        }
        rows.push_back(Act("killnearby", "Kill Nearby Enemies", "Combat", { "Kill" }, [](int) {
            if (!ActKillNearby(0, 0)) throw se::InputError("no enemy within 50 m");
            return std::string("Killed every enemy within 50 m.");
        }, "Every hostile enemy within 50 m, bosses too."));

        // ---- Progress ----
        rows.push_back(Screen("acquireskills", "Acquire Skills", "Progress", 0, "The Sculptor's Idol screen for skills, anywhere."));
        rows.push_back(Screen("upgradetools", "Upgrade Prosthetic Tools", "Progress", 1, "The Sculptor's screen for prosthetic tools, anywhere."));
        rows.push_back(Screen("changeform", "Change Form", "Progress", 2, "The game's screen for outfits, anywhere."));
        {
            se::Row r = Make("journey", "Journey", "Progress", se::Number, "Which playthrough this is. Enemies get stronger with each one. Saved with the game.");
            r.min = 0; r.max = 7;
            for (int i = 0; i < 8; ++i) r.options.push_back((i ? "NG+" + std::to_string(i) : std::string("NG")) + "=" + std::to_string(i));
            r.run = [](double v) { int* j = Journey(); if (!j) throw se::InputError("load a save first"); *j = (int)v; };
            r.read = []() -> std::optional<double> { int* j = Journey(); if (!j) return std::nullopt; return *j; };
            rows.push_back(r);
        }
        // Numbers, not toggles: they are part of the save, so a disconnect must not switch them back.
        for (int which : { 0, 1 })
        {
            se::Row r = Make(which ? "belldemon" : "charm", which ? "Bell Demon" : "Kuro's Charm", "Progress", se::Number,
                which ? "On: harder enemies, better drops. Saved with the game." : "Off: enemies hit harder and a block no longer stops all damage. Saved with the game.");
            r.min = 0; r.max = 1; r.options = { "Off=0", "On=1" };
            auto on = [which] { return which ? Harder(1) : !Harder(0); };
            r.run = [which, on](double v) { if (on() != (v != 0)) ActHarder(which, 0); };
            r.read = [on]() -> std::optional<double> { return on(); };
            rows.push_back(r);
        }
        struct { const char* id; const char* label; const char* verb; int cat; const char* desc; } all[] = {
            { "allskills", "Learn All Skills", "Learn all", cSkills, "Every skill you do not have yet. Saved with the game." },
            { "allarts", "Get All Combat Arts", "Get all", cArts, "Every combat art you do not have yet. Can unlock an achievement. Saved with the game." },
            { "alltools", "Get All Prosthetic Tools", "Get all", cTools, "Every prosthetic tool you do not have yet. Can unlock an achievement. Saved with the game." },
        };
        for (auto& a : all) rows.push_back(Act(a.id, a.label, "Progress", { a.verb }, [cat = a.cat](int) { return "Added: " + std::to_string(GiveAll(cat)) + "."; }, a.desc));

        // ---- Travel ----
        {
            se::Row r = Make("idols", "Sculptor's Idols", "Travel", se::List, "Travels to any idol, found or not.");
            r.verbs = { "Travel" };
            r.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto& i : Idols()) out.push_back({ std::to_string(i.warp), Utf8(Text(200, i.text)) + (i.flag > 0 && !GetFlag(i.flag) ? "  (not found yet)" : "") });
                return out;
            };
            r.act = [](double, const std::string&, const std::string& key) {
                NotInMemory(); int warp = (int)se::Index(key, 0x7fffffff, "pick an idol");
                for (auto& i : Idols()) if (i.warp == warp) { std::string n = Utf8(Text(200, i.text)); RunIdol(warp, 0); return "Travelling to " + n + "."; }
                throw se::InputError("pick an idol");
            };
            rows.push_back(r);
        }
        rows.push_back(Act("unlockidols", "Unlock All Idols", "Travel", { "Unlock all" }, [](int) { NotInMemory(); ActIdols(0, 0); return std::string("Every idol is unlocked."); }, "Every idol is listed in the game's own travel screen. Saved with the game."));
        se::AddSavedPositions(rows, "sekiro.savepos", "sekiro.positions", "Travel", L"SekiroPositions.txt",
            [] { float* p = PosOf(PlayerIns()); if (!p) throw se::InputError("load a save first"); se::Spot s; s.x = p[0]; s.y = p[1]; s.z = p[2]; return s; },
            [](const se::Spot& s) {
                float* p = PosOf(PlayerIns()); if (!p) throw se::InputError("load a save first");
                if (std::hypot(p[0] - s.x, p[1] - s.y, p[2] - s.z) > 400) throw se::InputError("too far away (over 400 m): travel to an idol near it first"); // as in ActSpot
                p[0] = (float)s.x; p[1] = (float)s.y + .2f; p[2] = (float)s.z;
                return std::string();
            });
        {
            se::Row r = Make("refights", "Boss refights", "Travel", se::List, "The game's Reflection of Strength and Gauntlet of Strength screens, anywhere.");
            r.verbs = { "Open" };
            r.entries = [](const std::string&) {
                const wchar_t* s = Text(200, 220000);
                std::vector<se::Entry> out{ { "0", s ? Utf8(s) : "Reflection of Strength" } };
                for (int i = 0; i < 4; ++i) out.push_back({ std::to_string(i + 1), Utf8(Text(200, 220002 + i)) });
                return out;
            };
            r.act = [](double, const std::string&, const std::string& key) { NotInMemory(); RunScreen(3 + (int)se::Index(key, 5), 0); return std::string("Opened in the game."); };
            rows.push_back(r);
        }
        rows.push_back(Act("unlockrefights", "Unlock All Boss Refights", "Travel", { "Unlock all" }, [](int) { NotInMemory(); ActRefights(0, 0); return std::string("Every boss refight is unlocked."); }, "Gives you the remnants of the bosses you have not beaten yet. Saved with the game."));
        rows.push_back(Act("quitbattle", "Quit battle", "Travel", { "Quit" }, [](int) {
            if (!InMemory()) throw se::InputError("you are not in a boss refight or gauntlet");
            RunQuitBattle(0, 0); return std::string("Leaving the battle.");
        }, "Leaves a boss refight or gauntlet the way the game does."));

        // ---- Items ----
        {
            se::Row r = Make("items", "Items", "Items", se::List, "Every item with the game's names and how many you hold. Skills, combat arts and tools come once.");
            r.verbs = { "Give 1", "Give 5", "Give 10", "Give 50" };
            r.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                for (int c = 0; c < cCats; ++c) for (auto& it : ItemsOf(c)) {
                    int held = Held(it.id);
                    out.push_back({ std::to_string(it.id), Utf8(it.name) + "  (" + Utf8(T(kCatNames[c])) + ")" + (held > 0 ? "  - held " + std::to_string(held) : "") });
                }
                return out;
            };
            r.act = [](double verb, const std::string&, const std::string& key) {
                uint32_t id = (uint32_t)se::Index(key, 0x100000000ull, "pick an item"); static const int kQty[] = { 1, 5, 10, 50 };
                for (int c = 0; c < cCats; ++c) for (auto& it : ItemsOf(c)) if (it.id == id) {
                    bool once = !(id & kGoods); std::string name = Utf8(it.name); int was = Held(id);
                    if (once && was > 0) throw se::InputError("you already have " + name);
                    if (!Give(id, once ? 1 : kQty[(int)verb])) throw se::InputError("load a save first");
                    int now = Held(id);
                    return now > was ? name + ": " + std::to_string(was) + " -> " + std::to_string(now) + "." : name + ": you already carry the most you can (" + std::to_string(now) + ").";
                }
                throw se::InputError("pick an item");
            };
            rows.push_back(r);
        }
        {
            se::Row r = Make("itemscreens", "Item screens", "Items", se::List, "The game's own shop screen with every item of a kind for 0 sen.");
            r.verbs = { "Open" };
            r.entries = [](const std::string&) { std::vector<se::Entry> out; for (int c = 0; c < cCats; ++c) out.push_back({ std::to_string(c), Utf8(T(kCatNames[c])) }); return out; };
            r.act = [](double, const std::string&, const std::string& key) { OpenItems((int)se::Index(key, cCats)); return std::string("Opened in the game."); };
            rows.push_back(r);
        }
        return rows;
    }

    std::string GameState()
    {
        if (!InGame()) return "Main menu or loading";
        return Offline() ? "Running" : "Online: cheats only work offline. Quit and start the game with Play.";
    }

    DWORD WINAPI ConfirmOffline(LPVOID ready) // for Play: the game writes Offline itself at the title screen
    {
        while (!Offline()) Sleep(200);
        se::Log("Play: the game reports Offline");
        SetEvent(ready); CloseHandle(ready);
        return 0;
    }

    void* ResolveFrame() { return At<void*>(kFrame); }

    const se::Refuse REFUSE = { { L"1.6.0.0" }, {} };
}

se::Game SekiroMake()
{
    se::Game g;
    g.name = "Sekiro";
    g.version = [] { return std::string("1.06"); };
    g.state = GameState;
    g.rows = MakeRows();
    g.frame = { { "tick", { "*" }, [](const std::string&) {
        static bool hooked;
        if (!hooked) { if (!HookGame()) throw std::runtime_error("the game's damage and item functions could not be hooked"); hooked = true; }
        if (InGame()) ApplyCheats(Offline());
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
        if (_wcsicmp(name, L"sekiro.exe")) { se::Log("refused: not sekiro.exe"); return 2; }
        if (!se::VersionAllowed(se::ExeVersion(), REFUSE)) { se::Log("refused: sekiro.exe " + se::Narrow(se::ExeVersion()) + " is not 1.6.0.0"); return 2; }
        g_exe = (uint8_t*)GetModuleHandleW(nullptr);
        if (!g_log) g_log = _fsopen((se::ModuleDir() + "Sekiro.Module.cheats.log").c_str(), "w", _SH_DENYNO);
        // Any change to the damage function means another menu got there first; two of them would scale damage twice.
        if (*At<uint16_t*>(kHurt) == 0x25ff) { se::Log("refused: the Sekiro Cheat Menu (dinput8.dll) is loaded: use its F8 menu, or remove it to use the hub"); return 2; }
        uint32_t bad = 0;
        if (!(g_known = CheckExe()) || (bad = CheckNative())) { char b[16]; sprintf_s(b, "%x", bad); se::Log(std::string("refused: this sekiro.exe differs from 1.06 at ") + b + " (another mod or another build)"); return 2; }
        // This per-process request exists only during a fresh launch from the hub's Play button.
        if (HANDLE offline = OpenEventW(EVENT_MODIFY_STATE, FALSE, (L"Local\\K78.Sekiro.Play." + std::to_wstring(GetCurrentProcessId())).c_str()))
        {
            StartOffline();
            if (HANDLE t = CreateThread(nullptr, 0, ConfirmOffline, offline, 0, nullptr)) CloseHandle(t); else CloseHandle(offline);
        }
#ifdef SE_TEST
        se::Log(achblock::Install());
#endif
        ready = true;
    }
    return se::Start(pipeName, SekiroMake, ResolveFrame, REFUSE);
}
