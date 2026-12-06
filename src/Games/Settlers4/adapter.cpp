// Settlers4.Module.dll: the Settlers IV Cheat Menu's tabs (Goods, Settlers, Military, Magic & Map, Buildings) as app rows
// over its own cheat code (src\main.cpp, compiled with TRAINER), on SeHost.
// S4ModApi: the mod calls the S4ModApi interface and its Lua exports. The module never loads S4ModApi.dll: it binds the copy
// Settlers United's loader already put in the process (GetModuleHandle + GetProcAddress of S4CreateInterface and the 8
// lua_* exports main.cpp uses), checks its file version (2.3.2.0, the sdk header's ABI) and refuses without it.
// Per frame: S4_Main.exe 2.50.1516's GameTick (RVA 0x103390), the body of `do {} while (GameTick());` in CreateApplication
// (RVA 0x5CC00), which pumps the window messages (IEventEngine::DispatchSystemMessages) and runs the current game state.
// The host runs before it on the main thread; the mod ran its cheats in S4ModApi's tick listener instead (task-2 report).
// Rows call the mod's functions directly, each inside lua_beginblock/endblock as its OnTick did, and answer with the mod's
// status line; the mod's OnTick upkeep (tribe, network flag, god mode heals, coal snapshot, strike player) runs as a frame step.
#include "main.cpp" // the mod's cheats (TRAINER), compiled once, here
#include "host.h"
#include <cstring>
#pragma comment(lib, "version.lib")

// main.cpp's Lua calls go to the loaded S4ModApi.dll's exports (cdecl, as its sdk header declares them)
namespace api
{
    void (*beginblock)();
    void (*endblock)();
    void (*pushnumber)(double);
    void (*pushobject)(lua_Object);
    void (*pushstring)(char*);
    lua_Object (*getglobal)(char*);
    lua_Object (*gettable)();
    int (*callfunction)(lua_Object);
}
extern "C"
{
    void lua_beginblock(void) { api::beginblock(); }
    void lua_endblock(void) { api::endblock(); }
    void lua_pushnumber(double n) { api::pushnumber(n); }
    void lua_pushobject(lua_Object o) { api::pushobject(o); }
    void lua_pushstring(char* s) { api::pushstring(s); }
    lua_Object lua_getglobal(char* name) { return api::getglobal(name); }
    lua_Object lua_gettable(void) { return api::gettable(); }
    int lua_callfunction(lua_Object f) { return api::callfunction(f); }
}

namespace
{
    BYTE* Base() { return (BYTE*)GetModuleHandleW(nullptr); } // the exe is ASLR-relocated: RVAs from its load address

    // S4_Main.exe 2.50.1516 (task-2 report): GameTick entry `push ebp; mov ebp,esp; push -1; push <SEH scope table>`;
    // MinHook copies the first 5 bytes. The pushed address (VA 0xEB2D98 at base 0x400000) is relocated, so it is
    // compared against the load address.
    constexpr DWORD GAMETICK = 0x103390;
    constexpr unsigned char GAMETICK_ENTRY[6]{ 0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68 };
    constexpr DWORD GAMETICK_SCOPE = 0xAB2D98;
    constexpr DWORD STATE_GAME = 0x10540C8; // [0x14540C8] = the running CStateGame (its constructor, RVA 0x11335B)

    std::string U8(const std::wstring& w)
    {
        if (w.empty()) return "";
        int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string s(n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
        return s;
    }
    std::string L(tx::S s) { return U8(tx::T(s)); } // the mod's English column (g_col 0; tx::Init is never called)

    std::string FileVersion(const wchar_t* path)
    {
        DWORD size = GetFileVersionInfoSizeW(path, nullptr);
        if (!size) return "(none)";
        std::vector<char> data(size);
        VS_FIXEDFILEINFO* fi = nullptr;
        UINT len = 0;
        if (!GetFileVersionInfoW(path, 0, size, data.data()) || !VerQueryValueW(data.data(), L"\\", (void**)&fi, &len) || !fi) return "(none)";
        char v[48];
        sprintf_s(v, "%u.%u.%u.%u", HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS), HIWORD(fi->dwFileVersionLS), LOWORD(fi->dwFileVersionLS));
        return v;
    }

    // "" when bound, else why not. Never loads anything: S4ModApi.dll must already be in the process.
    std::string BindModApi()
    {
        HMODULE m = GetModuleHandleW(L"S4ModApi.dll");
        if (!m) return "S4ModApi.dll is not loaded (it comes with Settlers United: start the game with it installed)";
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(m, path, MAX_PATH);
        if (auto v = FileVersion(path); v != "2.3.2.0") return "S4ModApi " + v + " is loaded, the module is built for 2.3.2.0";
        auto get = [&](auto& fn, const char* name) { return (fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(GetProcAddress(m, name))) != nullptr; };
        HRESULT(S4HCALL* create)(const GUID*, S4API*) = nullptr;
        for (auto [ok, name] : { std::pair{ get(create, "S4CreateInterface"), "S4CreateInterface" },
                                 { get(api::beginblock, "lua_beginblock"), "lua_beginblock" }, { get(api::endblock, "lua_endblock"), "lua_endblock" },
                                 { get(api::pushnumber, "lua_pushnumber"), "lua_pushnumber" }, { get(api::pushobject, "lua_pushobject"), "lua_pushobject" },
                                 { get(api::pushstring, "lua_pushstring"), "lua_pushstring" }, { get(api::getglobal, "lua_getglobal"), "lua_getglobal" },
                                 { get(api::gettable, "lua_gettable"), "lua_gettable" }, { get(api::callfunction, "lua_callfunction"), "lua_callfunction" } })
            if (!ok) return std::string("S4ModApi.dll has no export ") + name;
        S4API api = nullptr;
        if (FAILED(create(&IID_ISettlers4Api2, &api)) || !api) return "S4ModApi gave no ISettlers4Api2 interface";
        s4 = api;
        return "";
    }

    bool InMap() { return s4->IsCurrentlyOnScreen(S4_SCREEN_INGAME) != 0; }
    const BYTE* StateGame() { return *(const BYTE* const*)(Base() + STATE_GAME); }
}

// Not Running in a network game (the mod's CStateGame+0xA4, as its OnTick reads it), outside a map, or while the map's
// CStateGame isn't there yet. Exported to the test DLL (stand-in CStateGame bytes).
std::string S4StateFor(bool inGame, const unsigned char* stateGame)
{
    if (!inGame) return "TitleScreen";
    if (!stateGame) return "Loading";
    return stateGame[0xA4] ? "Multiplayer" : "Running";
}

namespace
{
    std::string State() { return S4StateFor(InMap(), StateGame()); }
    bool Running() { return State() == "Running"; }

    // one of the mod's actions: inside a Lua block (the mod's OnTick), its status line as the reply
    std::string Do(const std::function<void()>& fn)
    {
        g_status[0] = 0;
        struct Block { Block() { lua_beginblock(); } ~Block() { lua_endblock(); } } block;
        fn();
        return U8(g_status);
    }

    int Index(const std::string& key, size_t count)
    {
        char* end = nullptr;
        long i = strtol(key.c_str(), &end, 10);
        if (key.empty() || *end || i < 0 || (size_t)i >= count) throw se::InputError("pick an entry first");
        return (int)i;
    }

    template <class T> std::vector<se::Entry> Entries(const T* list, size_t n)
    {
        std::vector<se::Entry> out;
        for (size_t i = 0; i < n; ++i) out.push_back({ std::to_string(i), U8(Name(list[i])) });
        return out;
    }

    const char* const PERMANENT = " Permanent: the game saves it.";

    struct Rows
    {
        std::vector<se::Row> all;
        std::string tab;
        se::Row& Add(const char* id, const std::string& label, std::string desc, int kind)
        {
            se::Row r;
            r.id = std::string("s4.") + id; r.label = label; r.tab = tab; r.desc = std::move(desc); r.kind = kind;
            if (kind == se::Toggle) r.max = 1;
            all.push_back(std::move(r));
            return all.back();
        }
        void Action(const char* id, const std::string& label, const std::string& desc, std::vector<std::string> verbs, std::function<std::string(int)> fn)
        {
            auto& r = Add(id, label, desc + PERMANENT, se::Action);
            r.verbs = std::move(verbs);
            r.act = [fn](double verb, const std::string&, const std::string&) { return fn((int)verb); };
        }
        // a list of the mod's entries; fn(verb, index)
        void List(const char* id, const std::string& label, const std::string& desc, std::vector<std::string> verbs,
            std::function<std::vector<se::Entry>()> entries, std::function<std::string(int, const std::string&)> fn)
        {
            auto& r = Add(id, label, desc + PERMANENT, se::List);
            r.verbs = std::move(verbs);
            r.entries = [entries](const std::string&) { return entries(); };
            r.act = [fn](double verb, const std::string&, const std::string& key) { return fn((int)verb, key); };
        }
        void Toggle(const char* id, const std::string& label, const std::string& desc, std::function<void()> on, std::function<void()> off)
        {
            auto& r = Add(id, label, desc, se::Toggle);
            r.run = [on](double v) { if (v) on(); };
            r.off = off;
        }
    };

    constexpr int GOODS[]{ 8, 40, 200 };   // whole piles (8 each); the mod's stepper goes 1..200
    constexpr int UNITS[]{ 1, 10, 50 };    // the mod's settler/soldier stepper 1..50
    constexpr int MANA[]{ 100, 500, 1000 }; // the mod's mana stepper 10..1000
    template <size_t N> int PickVerb(const int (&a)[N], int verb) { return a[verb >= 0 && (size_t)verb < N ? verb : 0]; }

    bool s_oreTried; // Show ore places its signs once per switch-on (a scan costs many Lua calls)

    std::vector<se::Row> MakeRows()
    {
        Rows r;
        const std::string target = " Where: the right-click target, else the first selected unit or building, else your castle.";

        r.tab = L(tx::sTabGoods);
        r.List("goods", L(tx::sGood), "Drops the good in piles of 8." + target, { "Drop 8", "Drop 40", "Drop 200" },
            [] { return Entries(kGoods, _countof(kGoods)); },
            [](int verb, const std::string& key) { g_good = Index(key, _countof(kGoods)); g_goodTotal = PickVerb(GOODS, verb); return Do(DropGoods); });
        r.Toggle("pickSpot", L(tx::sPickSpot), "While on, right-clicking the map sets the target for spawns, drops and spells instead of giving a move order.",
            [] { g_pickOn = true; }, [] { g_pickOn = false; });

        r.tab = L(tx::sTabSettlers);
        r.List("settlers", L(tx::sSettler), "Spawns settlers for you." + target, { "Spawn 1", "Spawn 10", "Spawn 50" },
            [] { return Entries(kSettlers, _countof(kSettlers)); },
            [](int verb, const std::string& key) { const Named& s = kSettlers[Index(key, _countof(kSettlers))]; int n = PickVerb(UNITS, verb);
                return Do([&] { SpawnSettlers(s.id, Name(s), n); }); });
        r.Toggle("noStrike", L(tx::sNoStrike), "No carrier goes on strike and strikers go back to work (a byte-checked patch of the game's strike routine)."
            " Permanent: the strikers sent back to work stay at work in a save.",
            [] { if (!g_noStrike) { ToggleNoStrike(); if (!g_noStrike) throw std::runtime_error(U8(T(tx::sUnsupported))); } },
            [] { g_noStrike = false; });
        {
            auto& m = r.Add("maxSelection", L(tx::sMaxSel), "How many units one selection can hold (S4ModApi's selection patch; the game's limit is 100). Not saved.", se::Number);
            m.min = 100; m.max = 500; m.step = 50; m.def = 100;
            m.run = [](double v) { g_maxSel = (int)v; s4->SetMaxSelection((DWORD)v); Log("max selection %d", g_maxSel); };
            m.off = [] { g_maxSel = 100; s4->SetMaxSelection(100); };
        }

        r.tab = L(tx::sTabMilitary);
        r.List("warriors", L(tx::sUnit), "Spawns soldiers of your tribe (others would end the game)." + target, { "Spawn 1", "Spawn 10", "Spawn 50" },
            [] {
                g_tribe = s4->GetPlayerTribe(0);
                std::vector<se::Entry> out;
                for (size_t i = 0; i < _countof(kWarriors); ++i)
                    if (TribeHas(kWarriors[i], g_tribe)) out.push_back({ std::to_string(i), U8(Name(kWarriors[i])) });
                return out;
            },
            [](int verb, const std::string& key) { const Warrior* w = &kWarriors[Index(key, _countof(kWarriors))]; int n = PickVerb(UNITS, verb);
                return Do([&] { SpawnWarriors(w, n); }); });
        r.List("vehicles", L(tx::sVehicle), "Spawns a vehicle for you." + target, { L(tx::sSpawn) },
            [] { return Entries(kVehicles, _countof(kVehicles)); },
            [](int, const std::string& key) { g_vehicle = Index(key, _countof(kVehicles)); return Do(SpawnVehicle); });
        r.Toggle("godMode", L(tx::sGodMode), "Heals all your soldiers to full again and again. Permanent: their health is saved.",
            [] { g_godMode = true; }, [] { g_godMode = false; });
        r.Action("killEnemies", L(tx::sKillEnemies), "Kills every other player's soldiers within 16 fields of the target (allies too)." + target, { "Kill" },
            [](int) { return Do(KillEnemiesNearby); });
        r.Action("healSelected", L(tx::sHealSel), "Heals the selected settlers and soldiers.", { "Heal" }, [](int) { return Do([] { ForSelected(false); }); });
        r.Action("killSelected", L(tx::sKillSel), "Kills the selected settlers and soldiers.", { "Kill" }, [](int) { return Do([] { ForSelected(true); }); });
        r.Action("maxStrength", L(tx::sMaxStrength), "Sets your fighting strength to 150% (Game.SetFightingStrength, the game's cap).", { "Set" },
            [](int) { return Do(MaxStrength); });

        r.tab = L(tx::sTabMagic);
        r.Action("mana", L(tx::sMana), "Adds mana for your priests.", { "+100", "+500", "+1000" }, [](int verb) {
            g_mana = PickVerb(MANA, verb);
            return Do([] { if (s4->MagicIncreaseMana(g_mana, 0)) Status(L"+%d %s", g_mana, T(tx::sMana)); else Status(T(tx::sManaFailed)); });
        });
        r.List("spells", L(tx::sSpell), "Casts one of your tribe's spells for free." + target, { L(tx::sCast) },
            [] {
                std::vector<se::Entry> out;
                auto names = SpellNames(s4->GetPlayerTribe(0));
                for (size_t i = 0; i < names.size(); ++i) out.push_back({ std::to_string(i), U8(names[i]) });
                return out;
            },
            [](int, const std::string& key) { g_spell = Index(key, 8); return Do(CastSelectedSpell); });
        r.Toggle("revealMap", L(tx::sRevealMap), "Lifts the fog of war (the tutorial's RevealWorldMap). Permanent if you save while it is on (not checked in the game).",
            [] { if (!g_revealed) { g_revealed = true; Do([] { s4->RevealWorldMap(TRUE); }); } },
            [] { if (g_revealed) { g_revealed = false; if (Running()) Do([] { s4->RevealWorldMap(FALSE); }); } });
        r.Toggle("enemyAiOff", L(tx::sEnemyAI) + " off", "Switches every other player's AI off (AI.Activate). Permanent if you save while it is on (not checked in the game).",
            [] { if (g_aiOn) Do([] { SetEnemyAI(false); }); },
            [] { if (!g_aiOn) { if (Running()) Do([] { SetEnemyAI(true); }); else g_aiOn = true; } });
        r.Toggle("showOre", L(tx::sShowOre), "Places the geologist's ore signs on the ore around the selection or the view; off removes them."
            " Permanent if you save while it is on: the signs are map objects.",
            [] { if (!s_oreTried) { s_oreTried = true; Do([] { ShowOre(true); }); } },
            [] { s_oreTried = false; if (g_oreShown && Running()) Do([] { ShowOre(false); }); else { g_oreSigns.clear(); g_oreShown = false; } });
        r.Action("refill", L(tx::sRefill), "Fills every ore, stone and fish spot within 12 fields of the selection or the view to full, mined-out mines too.", { "Refill" },
            [](int) { return Do(RefillResources); });
        r.Action("winMap", L(tx::sWinMap), "Defeats every other player (Game.EnemyPlayersLost + DefaultGameEndCheck). Press twice within 4 s.", { "Win" },
            [](int) {
                return Do([] {
                    if (GetTickCount() < g_winArmedUntil) { g_winArmedUntil = 0; WinMap(); }
                    else { g_winArmedUntil = GetTickCount() + 4000; Status(T(tx::sConfirm)); }
                });
            });

        r.tab = L(tx::sTabBuildings);
        r.List("buildings", L(tx::sBuilding), "Places a finished building of yours (the buildings every tribe has)." + target, { L(tx::sBuild) },
            [] { return Entries(kBuildings, _countof(kBuildings)); },
            [](int, const std::string& key) { g_building = Index(key, _countof(kBuildings)); return Do(BuildBuilding); });
        r.Action("crush", L(tx::sCrush), "Tears down the building within 4 fields of the right-click target or the selection.", { "Crush" },
            [](int) { return Do(CrushBuildingAtTarget); });
        r.Action("makeGreen", L(tx::sMakeGreen), "Turns Dark Land within 12 fields of the selection or the view green.", { "Remove" },
            [](int) { return Do([] { ChangeLand(true); }); });
        r.Action("makeDark", L(tx::sMakeDark), "Turns land within 12 fields of the selection or the view into Dark Land.", { "Spread" },
            [](int) { return Do([] { ChangeLand(false); }); });
        return r.all;
    }

    DWORD s_frame;

    // SeHost drops a faulting step without calling any off: the strike hook's player goes back to 0 (pass-through) as the
    // fault or exception passes, so Carriers never strike can't stay on for the rest of the session.
    int StrikeOff() { g_noStrikePlayer = 0; return EXCEPTION_CONTINUE_SEARCH; }

    void Tick(const std::string& state)
    {
        __try
        {
            if (state == "Running") OnTick(++s_frame, FALSE, FALSE);
            else g_noStrikePlayer = 0;
        }
        __except (StrikeOff()) {}
    }

    std::vector<se::Step> Steps()
    {
        return {
            // the mod's DllMain listeners, on the main thread: map start resets (OnMapInit) and the right-click target
            { "listeners", { "s4.pickSpot", "s4.showOre", "s4.revealMap" }, [](const std::string&) {
                static bool done = false;
                if (done) return;
                done = true;
                s4->AddMapInitListener(OnMapInit);
                s4->AddSettlerSendListener(OnSettlerSend);
                s4->AddMouseListener(OnMouse);
            } },
            // the mod's OnTick upkeep (its queue stays empty: rows call the cheats directly); the frame count stands in for its
            // tick (tribe every 10, god mode heals every 20). Outside Running the strike hook must not pick a player.
            { "tick", { "s4.godMode", "s4.noStrike", "s4.refill", "s4.warriors" }, Tick },
        };
    }

    // the mod's own byte checks of its network-flag sites (GameNetworkFlag)
    bool NetSitesKnown()
    {
        BYTE* b = Base();
        static const BYTE kCheck[] = { 0x8A, 0x83, 0xA4, 0x00, 0x00, 0x00, 0x84, 0xC0 }; // mov al,[ebx+0A4h] / test al,al
        return !memcmp(b + 0x118836, kCheck, sizeof kCheck) && b[0x11335B] == 0x89 && b[0x11335C] == 0x3D &&
            *(DWORD*)(b + 0x11335D) == (DWORD)(b + STATE_GAME);
    }

    // after the version and module checks passed (2.50.1516, no S4CheatMenu.asi)
    void* ResolveFrame()
    {
        if (auto why = BindModApi(); !why.empty()) { se::Log("refused: " + why); return nullptr; }
        BYTE* fn = Base() + GAMETICK;
        if (memcmp(fn, GAMETICK_ENTRY, sizeof GAMETICK_ENTRY) || *(DWORD*)(fn + 6) != (DWORD)(Base() + GAMETICK_SCOPE))
        {
            se::Log("refused: GameTick (RVA 0x103390) is already hooked or is not 2.50.1516's");
            return nullptr;
        }
        if (!NetSitesKnown()) { se::Log("refused: the network-flag sites (RVA 0x118836, 0x11335B) are not 2.50.1516's"); return nullptr; }
        // the two code sites single rows use: their rows check them again before use and answer "not supported"
        if (!SignGridKnown()) se::Log("warning: the sign delete helper (RVA 0x164CC0) differs: Show ore can't remove its signs");
        if (memcmp(Base() + 0xDF3AE, kStrikeOrig, sizeof kStrikeOrig)) se::Log("warning: the strike routine (RVA 0xDF3AE) differs: Carriers never strike is off");
        if (InMap() && StateGame() && StateGame()[0xA4]) { se::Log("refused: a network game is running (CStateGame+0xA4)"); return nullptr; }
        return fn;
    }

    se::Refuse Checks()
    {
#ifdef SE_TEST
        return { { L"2.50.1516.0", L"1.2.3.4" }, { L"S4CheatMenu.asi" } }; // SeTarget's 1.2.3.4 gets to the S4ModApi check
#else
        return { { L"2.50.1516.0" }, { L"S4CheatMenu.asi" } };
#endif
    }
}

// Used by trainer_start's first frame and by the test DLL's row table; touches no game data.
se::Game S4Make()
{
    se::Game g;
    g.name = "The Settlers IV";
    g.version = [] { return U8(se::ExeVersion()); };
    g.state = State;
    g.rows = MakeRows();
    g.frame = Steps();
    return g;
}

bool S4Blocked(const wchar_t* module) { return se::BlockedModuleLoaded({ module }, Checks()).has_value(); }

#ifdef SE_TEST // Settlers4.Module.Test.dll only
static void RunTickStep() { Steps()[1].run("Running"); }
static bool TickFaults() { __try { RunTickStep(); } __except (EXCEPTION_EXECUTE_HANDLER) { return true; } return false; }

std::string S4StrikeAfterFailedTick()
{
    g_noStrikePlayer = 7; // set by an earlier good tick
    bool faulted = TickFaults(); // s4 is not bound here: OnTick faults on its first S4ModApi call
    return std::string(faulted ? "fault|" : "ok|") + std::to_string(g_noStrikePlayer);
}
#endif

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    // main.cpp's Log writes beside this module (<module>.cheats.log)
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&trainer_start, &g_module);
    // 2.50.1516 only; never beside the mod's own .asi (its menu would run every cheat twice)
    return se::Start(pipeName, S4Make, ResolveFrame, Checks());
}
