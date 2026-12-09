// DS3.Module.dll: Dark Souls III 1.15.2 (Steam, DarkSoulsIII.exe, x64) rows on SeHost, injected after the game started; no mod
// installed. It compiles the DS3 Cheat Menu's own CheatMenu.cpp with TRAINER (its cheats, item list, shop browser, online
// check and version check, without its dinput8 loader, F8 key and native dialog) and serves those cheats as hub rows.
// Frame: IDXGISwapChain::Present, which the game calls every frame also while in the background (the mod's keyboard read
// stops then); the DS3 Practice Tool calls the same game functions (item spawn, game menus) from its Present hook.
#include "host.h"
#include "CheatMenu.cpp" // winsock2.h before windows.h: the mod includes them in that order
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

    ::Row* ModRow(::Row* rows, size_t n, const wchar_t* name)
    {
        for (size_t i = 0; i < n; ++i) if (!wcscmp(rows[i].name, name)) return &rows[i];
        throw std::logic_error("the DS3 Cheat Menu has no row " + Utf8(name)); // the mod renamed a row: rebuild fails the row test
    }

    // ---- toggles: the mod's own rows (address and bit), kept on every frame while on ----
    se::Row Toggle(::Row* mr, const char* id, const char* tab, const char* desc)
    {
        se::Row r;
        r.id = std::string("ds3.") + id; r.label = Utf8(mr->name); r.tab = tab; r.desc = desc; r.kind = se::Toggle;
        r.run = [mr](double) {
            uint8_t* p = mr->addr();
            if (!p) return; // the character is being rebuilt (load, area change): set again next frame
            mr->want = true;
            if (!(*p & mr->mask)) *p |= mr->mask;
        };
        r.off = [mr] {
            bool was = mr->want;
            mr->want = false;
            if (uint8_t* p = mr->addr()) *p &= ~mr->mask;
            if (was && mr->addr == EmberFlag) EndEmber(); // only an ember the hub gave, as the mod's online cut-off
        };
        r.read = [mr]() -> std::optional<double> { uint8_t* p = mr->addr(); if (!p) return std::nullopt; return (*p & mr->mask) ? 1 : 0; };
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

    std::string Num(long long v) // 1234567 -> "1,234,567"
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

    std::vector<int> g_itemSub; // kItems index -> kItemSubs index (its group)

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> rows;
        const size_t np = _countof(g_player), nw = _countof(g_world);
        rows.push_back(Toggle(ModRow(g_player, np, L"No Damage"), "nodamage", "Player", "Nothing can hurt you (the game's debug switch)."));
        rows.push_back(Toggle(ModRow(g_player, np, L"No Death"), "nodeath", "Player", "Health never drops below 1."));
        rows.push_back(Toggle(ModRow(g_player, np, L"Infinite Stamina"), "stamina", "Player", "Stamina stays full."));
        rows.push_back(Toggle(ModRow(g_player, np, L"Infinite FP"), "fp", "Player", "FP stays full."));
        rows.push_back(Toggle(ModRow(g_player, np, L"Infinite Consumables"), "consumables", "Player", "Estus and other items you use are not used up."));
        rows.push_back(Toggle(ModRow(g_player, np, L"Embered"), "ember", "Player", "Embered (+30% max HP) without an Ember. Switching it off ends the ember the hub gave."));
        rows.push_back(Act("souls", "Add souls", "Player", { "+10,000", "+100,000", "+1,000,000" }, [](int verb) {
            uint32_t* s = SoulsPtr();
            if (!s) throw se::InputError("load a save first");
            uint64_t add = verb == 2 ? 1000000 : verb == 1 ? 100000 : 10000;
            *s = (uint32_t)(*s + add > 999999999ull ? 999999999ull : *s + add); // the game's cap
            return "Souls: " + Num(*s);
        }));
        se::Row info;
        info.id = "ds3.character"; info.label = "Character"; info.tab = "Player"; info.kind = se::Info;
        info.entries = [](const std::string&) {
            uint32_t* s = SoulsPtr();
            return std::vector<se::Entry>{ { "", "Soul level " + std::to_string(SoulLevel()) + ", souls " + Num(s ? *s : 0) } };
        };
        rows.push_back(info);

        // Stats: set directly (1-99); the soul level follows the stats, as the mod's +1 rows do.
        for (const wchar_t* name : { L"Vigor", L"Attunement", L"Endurance", L"Vitality", L"Strength", L"Dexterity", L"Intelligence", L"Faith", L"Luck" })
        {
            ::Row* mr = ModRow(g_player, np, name);
            int stat = mr->arg;
            se::Row r;
            std::string id = Utf8(name);
            for (auto& c : id) c = (char)tolower((unsigned char)c);
            r.id = "ds3." + id; r.label = Utf8(name); r.tab = "Stats"; r.kind = se::Number; r.min = 1; r.max = 99;
            r.desc = "Sets the stat; your soul level is recalculated from all nine stats. Saved with the game.";
            r.run = [stat](double v) {
                int32_t* s = StatPtr(stat);
                if (!s || !StatPtr(11)) throw se::InputError("load a save first");
                *s = (int32_t)v;
                int sum = 0;
                for (int k : { 0, 1, 2, 3, 4, 5, 6, 7, 10 }) sum += *StatPtr(k);
                *StatPtr(11) = sum - 89;
            };
            r.read = [stat]() -> std::optional<double> { int32_t* s = StatPtr(stat); if (!s) return std::nullopt; return *s; };
            rows.push_back(r);
        }

        rows.push_back(Toggle(ModRow(g_world, nw, L"One-Hit Kills"), "onehit", "Enemies and World", "Every hit kills (the game's debug switch)."));
        rows.push_back(Toggle(ModRow(g_world, nw, L"Freeze Enemies"), "freeze", "Enemies and World", "Enemies stop acting (the game's debug switch for enemy AI)."));
        rows.push_back(Toggle(ModRow(g_world, nw, L"No Gravity"), "nogravity", "Enemies and World", "Gravity is off for you."));
        rows.push_back(Toggle(ModRow(g_world, nw, L"No Collision"), "nocollision", "Enemies and World", "Your character has no collision."));
        se::Row sp;
        sp.id = "ds3.speed"; sp.label = "Speed"; sp.tab = "Enemies and World"; sp.kind = se::Number; sp.min = 0.5; sp.max = 3;
        sp.desc = "Your animation speed. Back to 1x after a load or area change.";
        sp.options = { "0.5x=0.5", "1x=1", "1.5x=1.5", "2x=2", "3x=3" };
        sp.def = 1;
        sp.run = [](double v) { float* s = SpeedPtr(); if (!s) throw se::InputError("load a save first"); *s = (float)v; };
        sp.off = [] { if (float* s = SpeedPtr()) *s = 1.f; };
        sp.read = []() -> std::optional<double> { float* s = SpeedPtr(); if (!s) return std::nullopt; return *s; };
        rows.push_back(sp);

        rows.push_back(Act("travel", "Travel", "Travel", { "Open" }, [](int) { OpenGameMenu(0xbecff0); return std::string("Opened the game's Travel menu."); },
            "The bonfire Travel menu, anywhere."));
        rows.push_back(Act("attune", "Attune Magic", "Travel", { "Open" }, [](int) { OpenGameMenu(0xbec4e0); return std::string("Opened the game's Attune Magic menu."); },
            "The bonfire Attune Magic menu, anywhere."));
        rows.push_back(Act("savepos", "Save position", "Travel", { "Save" }, [](int) {
            if (!DoRow(*ModRow(g_travel, _countof(g_travel), L"Save Position"))) throw se::InputError("load a save first");
            return std::string("Position saved.");
        }, "One slot, kept until the game exits."));
        rows.push_back(Act("loadpos", "Load position", "Travel", { "Go" }, [](int) {
            if (!g_hasPos) throw se::InputError("save a position first");
            if (!DoRow(*ModRow(g_travel, _countof(g_travel), L"Load Position"))) throw se::InputError("load a save first");
            return std::string("Moved to the saved position.");
        }, "Back to the saved position. A position from another area puts you in the void."));

        rows.push_back(Act("browse", "Browse all items", "Items", { "Open" }, [](int) {
            OpenShop();
            return std::string("Opened the game's shop screen: every item for 0 souls (Infusion and Upgrade below apply).");
        }, "The game's own Purchase screen with every item for 0 souls."));
        se::Row inf;
        inf.id = "ds3.infusion"; inf.label = "Infusion"; inf.tab = "Items"; inf.kind = se::Number; inf.min = 0; inf.max = _countof(kInfusions) - 1;
        inf.desc = "For weapons you give or buy below; weapons that cannot be infused come as they are.";
        for (int i = 0; i < (int)_countof(kInfusions); ++i) inf.options.push_back(Utf8(kInfusions[i]) + "=" + std::to_string(i));
        inf.def = 0;
        inf.run = [](double v) { g_infusion = (int)v; };
        inf.read = []() -> std::optional<double> { return g_infusion; };
        rows.push_back(inf);
        se::Row up;
        up.id = "ds3.upgrade"; up.label = "Upgrade"; up.tab = "Items"; up.kind = se::Number; up.min = 0; up.max = 10;
        up.desc = "Upgrade level for weapons you give or buy below (unique weapons stop at +5).";
        for (int i = 0; i <= 10; ++i) up.options.push_back("+" + std::to_string(i) + "=" + std::to_string(i));
        up.def = 0;
        up.run = [](double v) { g_upgrade = (int)v; };
        up.read = []() -> std::optional<double> { return g_upgrade; };
        rows.push_back(up);
        se::Row it;
        it.id = "ds3.items"; it.label = "Items"; it.tab = "Items"; it.kind = se::List;
        it.desc = "Every item with the game's names and how many you hold. Amounts apply to stackable items; the game caps each item at its carry limit.";
        it.verbs = { "Give 1", "Give 5", "Give 10", "Give 99" };
        it.entries = [](const std::string&) {
            std::vector<se::Entry> out;
            for (int i = 0; i < (int)_countof(kItems); ++i)
            {
                const wchar_t* n = GameItemName(kItems[i].id);
                if (!n) continue; // debug rings and cut items, as the mod hides them
                int held = HeldCount(kItems[i].id);
                out.push_back({ std::to_string(i), Utf8(n) + "  (" + Utf8(kItemSubs[g_itemSub[i]].en) + ")" + (held > 0 ? "  - held " + std::to_string(held) : "") });
            }
            return out;
        };
        it.act = [](double verb, const std::string&, const std::string& key) {
            size_t i = se::Index(key, _countof(kItems), "pick an item");
            uint32_t id = kItems[i].id, fid = FinalItemId(id), qty = IsStack(id) ? kQtys[min(3, max(0, (int)verb))] : 1;
            if (!SpawnItem(fid, qty)) throw se::InputError("the game's item routine is not reachable");
            const wchar_t* n = GameItemName(IsWeapon(id) ? fid - fid % 100 : fid);
            return "Given: " + (n ? Utf8(n) : Utf8(kItems[i].en)) + (IsWeapon(id) && fid % 100 ? " +" + std::to_string(fid % 100) : "") + (qty > 1 ? " x" + std::to_string(qty) : "");
        };
        rows.push_back(it);

        se::Row wp;
        wp.id = "ds3.weapons"; wp.label = "Reinforce weapon"; wp.tab = "Reinforce Weapon"; wp.kind = se::List;
        wp.desc = "Every carried weapon, shield and catalyst that can be reinforced, with its level. Free, no materials. Saved with the game.";
        wp.verbs = { "+1", "To max" };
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
            uint32_t id = e[1], top = id - id % 100 + MaxLevel(id), want = verb >= 1 ? top : min(id + 1, top);
            if (want == id) return WeaponLabel(id) + " is at its maximum already.";
            if (!SetWeaponId(h, want)) throw se::InputError("the game's item instance was not found");
            return "Now " + WeaponLabel(want);
        };
        rows.push_back(wp);
        rows.push_back(Act("upgradeall", "Upgrade all to max", "Reinforce Weapon", { "Upgrade all" }, [](int) {
            int n = 0;
            uint8_t* pgd = PlayerGameData(); uint32_t cap; uint32_t* a = pgd ? ItemArray(pgd, 0, cap) : nullptr;
            for (uint32_t* e = a; a && e < a + 4 * cap; e += 4)
                if (IsWeapon(e[1]) && e[0] >> 24 == 0x80)
                {
                    uint32_t id = e[1], top = id - id % 100 + MaxLevel(id);
                    if (id != top && SetWeaponId(e[0], top)) ++n;
                }
            return "Upgraded " + std::to_string(n) + (n == 1 ? " weapon." : " weapons.");
        }, "Every carried weapon to its maximum level (+10, unique weapons +5)."));
        return rows;
    }

    std::string GameState()
    {
        if (g_online) return "Online: cheats are off until the game is restarted";
        return InGame() ? "Running" : "Main menu or loading";
    }

    // Online check, as the mod's main thread: every 3 s until it sees the game online, then cheats off for good (latched).
    DWORD WINAPI OnlineWatch(LPVOID)
    {
        while (!OnlineNow()) Sleep(3000);
        InterlockedExchange(&g_online, 1);
        CheatsOff(); // now, not at the next frame; the host also switches every row off as the state leaves Running
        Log("online: cheats off until the game exits");
        se::Log("online: cheats off until the game exits");
        return 0;
    }

    // The process's IDXGISwapChain::Present (dxgi.dll), from a throwaway device's swapchain: all swapchains share the function.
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

    // The DS3 Cheat Menu in the process (as the game's dinput8.dll or through a loader): it would hook the same shop functions.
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

    const se::Refuse REFUSE = { { L"1.15.2.0" }, {} };
}

se::Game DS3Make()
{
    g_itemSub.assign(_countof(kItems), 0);
    for (int s = 0; s < (int)_countof(kItemSubs); ++s)
        for (int k = 0; k < kItemSubs[s].count; ++k) g_itemSub[kItemSubs[s].first + k] = s;
    se::Game g;
    g.name = "Dark Souls III";
    g.version = [] { return std::string("1.15.2"); };
    g.state = GameState;
    g.rows = MakeRows();
    g.frame = { { "tick", { "*" }, [](const std::string& s) {
        static bool lang;
        if (s == "Running" && !lang) { lang = true; DetectLang(); }
        if (InterlockedExchange(&g_endEmber, 0)) EndEmber();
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
        if (!se::VersionAllowed(se::ExeVersion(), REFUSE)) { se::Log("refused: DarkSoulsIII.exe " + se::Narrow(se::ExeVersion()) + " is not 1.15.2.0"); return 2; }
        if (auto m = ModLoaded(); !m.empty())
        { se::Log("refused: the DS3 Cheat Menu is loaded (" + m + "): use its F8 menu, or remove it to use the hub"); return 2; }
        if (!g_log) g_log = _fsopen((se::ModuleDir() + "\\DS3.Module.cheats.log").c_str(), "w", _SH_DENYNO); // the mod's own log lines
        if (!(g_baseA = ScanStatic(kBaseAPat)) || !(g_wcm = ScanStatic(kWcmPat))) { se::Log("refused: GameDataMan or WorldChrMan pattern not found"); return 2; }
        InitNative(); // the prologue check before any hook: hooks the shop functions only when every one matches
        if (!g_nativeOk) { se::Log("refused: game functions differ from 1.15.2 (another hook or another build)"); return 2; }
        CloseHandle(CreateThread(nullptr, 0, OnlineWatch, nullptr, 0, nullptr));
#ifdef SE_TEST
        se::Log(achblock::Install());
#endif
        ready = true;
    }
    return se::Start(pipeName, DS3Make, ResolveFrame, REFUSE);
}
