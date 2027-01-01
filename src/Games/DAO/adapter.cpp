// DAO.Module.dll: Dragon Age: Origins (Steam Ultimate Edition, DAOrigins.exe build 21245176, x86) rows on SeHost,
// injected after the game started; no mod installed. It runs the DAO Cheat Menu's own game script (cm_cmd.nss, its
// compiled bytes embedded from the mod's build, written to Documents\BioWare\Dragon Age\packages\core\override) through
// the engine's runscript console handler, and reads the script's answers through a console command "cmlog" it registers,
// both with the mod's own code (DAO CheatMenu\modbase\engine.h). Frame: the system dinput8's IDirectInputDevice8::
// GetDeviceState, which the game calls on its main thread every frame while its window is active (the mod ticks there too).
#include "host.h"
#include <windows.h>
#include <shlobj.h>
#include <cstdarg>
#include <cstdio>
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>
#pragma comment(lib, "shell32.lib")

namespace
{
    void Log(const char* fmt, ...)
    {
        char buf[512];
        va_list a; va_start(a, fmt); vsnprintf(buf, sizeof buf, fmt, a); va_end(a);
        se::Log(buf);
    }
#include "engine.h"

    wchar_t g_dir[MAX_PATH]; // bin_ship: the exe's folder (itemdb.inl reads the game's files from beside it)
    wchar_t *const g_own = g_dir; // itemdb.inl's own files (DAOModBase.ini, translations): also bin_ship here
#include "itemdb.inl"

    // ---- answers: every "cmlog <text>" the script sends while a command runs ----
    std::vector<std::string> lines;
    const wchar_t* ScriptLog(const wchar_t* args)
    {
        if (args)
        {
            int n = WideCharToMultiByte(CP_UTF8, 0, args, -1, nullptr, 0, nullptr, nullptr);
            std::string s(n > 0 ? n - 1 : 0, '\0');
            if (n > 1) WideCharToMultiByte(CP_UTF8, 0, args, -1, s.data(), n, nullptr, nullptr);
            static std::string lastState; // state reports come with every command: logged when they change
            if (s.rfind("state ", 0) != 0 || s != lastState) Log("script: %s", s.c_str());
            if (s.rfind("state ", 0) == 0) lastState = s;
            lines.push_back(s);
        }
        return nullptr; // no output text; the dispatcher reads this as a string pointer
    }

    // One "runscript <line>" on the main thread; the lines the script logged meanwhile.
    std::vector<std::string> Run(const std::string& line)
    {
        if (!g_runScript) throw std::runtime_error("runscript not found");
        lines.clear();
        std::wstring w(line.begin(), line.end()); // commands are ASCII
        g_runScript(w.c_str());
        return std::move(lines);
    }

    struct State { bool expansion = false; long long gold = -1, xp = 0, level = 0, attr = 0, skill = 0, talent = 0, persuade = 0, inventory = 0; } state;

    void ReadState()
    {
        for (auto& l : Run("cm_cmd state"))
            if (l.rfind("state ", 0) == 0) {
                state.expansion = l.find(" ep=1 ") != std::string::npos;
                sscanf_s(l.c_str(), "state gold=%lld xp=%lld level=%lld attr=%lld skill=%lld talent=%lld immortal=%*d mode=%*d persuade=%lld inventory=%lld",
                         &state.gold, &state.xp, &state.level, &state.attr, &state.skill, &state.talent, &state.persuade, &state.inventory);
            }
    }

    // ---- override files: the script and the item table (itemdb.inl), written in trainer_start ----
    // The game registers 2DA tables only at start (the mod writes them from DllMain for that reason), so items can be
    // given only when cm_items.gda and m2da_base_cm.gda were already on disk, unchanged, when this game process started.
    bool itemsLive = false;

    std::vector<char> ReadAll(const std::wstring& path, FILETIME* written)
    {
        WIN32_FILE_ATTRIBUTE_DATA a;
        if (written) *written = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) ? a.ftLastWriteTime : FILETIME{};
        return ReadFileAll(path);
    }

    // true when the file already held `want`; else writes it. `before`: it was also written before the game started.
    bool Ensure(const std::wstring& path, const std::vector<char>& want, bool& before)
    {
        FILETIME written, created, exited, kernel, user;
        bool same = ReadAll(path, &written) == want;
        GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
        before = same && CompareFileTime(&written, &created) < 0;
        if (same) return true;
        std::wstring tmp = path + L".tmp";
        bool ok = WriteFileAll(tmp, want) && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
        if (!ok) DeleteFileW(tmp.c_str());
        Log("%ls %s", path.substr(path.find_last_of(L'\\') + 1).c_str(), ok ? "written" : "NOT written");
        return ok;
    }

    bool WriteFiles()
    {
        CreateDirectoryW(g_over.c_str(), nullptr);
        bool b1, b2, b3;
        if (!Ensure(g_over + L"\\cm_cmd.ncs", std::vector<char>(kCmCmdNcs, kCmCmdNcs + sizeof kCmCmdNcs), b1)) return false;
        bool ok = Ensure(g_over + L"\\cm_items.gda", ItemTableGda(), b2) & Ensure(g_over + L"\\m2da_base_cm.gda", ItemRegistryGda(), b3);
        itemsLive = ok && b2 && b3 && !g_items.empty();
        Log("item table %s", itemsLive ? "loaded by the game" : "new: the game loads it at its next start");
        return true; // the script is enough to start; items wait for a restart
    }

    // ---- toggles: the script's tick bits (cm_cmd.nss Tick), sent twice a second while any is on ----
    int wanted = 0;
    se::Row Toggle(const char* id, const char* label, const char* tab, int bit, const char* desc)
    {
        se::Row r;
        r.id = std::string("dao.") + id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Toggle;
        r.run = [bit](double) {
            if (!(wanted & bit) && bit == 1) Run("cm_cmd god 1"); // immortal at once, as the mod's row
            wanted |= bit;
        };
        r.off = [bit] {
            wanted &= ~bit;
            Run(bit == 1 ? "cm_cmd god 0" : "cm_cmd off " + std::to_string(bit));
        };
        return r;
    }

    // ---- actions ----
    long long Int(const std::string& args, const char* key, long long min, long long max)
    {
        return se::Int(se::Fields(args), key, min, max);
    }

    se::Row Act(const char* id, const char* label, const char* tab, const char* hint, std::function<std::string(const std::string&)> fn, const char* desc = "")
    {
        se::Row r;
        r.id = std::string("dao.") + id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Action;
        if (hint) r.argsHint = hint;
        r.act = [fn](double, const std::string& args, const std::string&) { return fn(args); };
        return r;
    }

    std::string Money(long long copper)
    {
        char t[64];
        sprintf_s(t, "%lld gold %lld silver %lld copper", copper / 10000, copper / 100 % 100, copper % 100);
        return t;
    }

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> rows;
        rows.push_back(Toggle("god", "God mode", "Player", 1, "The whole party cannot die and is healed to full health continually."));
        rows.push_back(Toggle("mana", "Unlimited mana and stamina", "Player", 2, "Mana and stamina of every party member stay full."));
        rows.push_back(Toggle("speed", "Faster movement", "Player", 64, "The party moves 1.5 times as fast (the Haste spell gives 1.3)."));
        se::Row p;
        p.id = "dao.persuade"; p.label = "Always pass persuasion and intimidation"; p.tab = "Player"; p.kind = se::Toggle;
        p.desc = "Every skill check in conversations succeeds, through the game's own debug switch. Saved with the game.";
        p.run = [](double) { if (state.persuade != 1) { Run("cm_cmd persuade 1"); state.persuade = 1; } };
        p.off = [] { Run("cm_cmd persuade 0"); state.persuade = 0; };
        p.read = []() -> std::optional<double> { ReadState(); return state.persuade == 1 ? 1 : 0; };
        rows.push_back(p);
        rows.push_back(Act("gold", "Add gold", "Player", "Gold=n", [](const std::string& a) {
            Run("cm_cmd gold " + std::to_string(Int(a, "n", 1, 100000) * 10000)); // copper; the script caps the purse below 2^31
            ReadState();
            return "Purse: " + Money(state.gold); }));
        rows.push_back(Act("xp", "Add experience", "Player", "XP=n", [](const std::string& a) {
            Run("addxp " + std::to_string(Int(a, "n", 1, 1000000))); // the game's own reward script
            ReadState();
            return "Level " + std::to_string(state.level) + ", experience " + std::to_string(state.xp); }));
        for (auto [id, label, verb] : { std::tuple{ "attr", "Add attribute points", "attr" }, std::tuple{ "skill", "Add skill points", "skill" },
                                        std::tuple{ "talent", "Add talent or spell points", "talent" } })
            rows.push_back(Act(id, label, "Player", "Points=n", [verb = std::string(verb)](const std::string& a) {
                Run("cm_cmd " + verb + " " + std::to_string(Int(a, "n", 1, 100)));
                ReadState();
                long long now = verb == "attr" ? state.attr : verb == "skill" ? state.skill : state.talent;
                return "Unspent now: " + std::to_string(now) + " (the game's cap is 100)"; }));
        rows.push_back(Act("inventory", "Inventory +10 slots", "Player", nullptr, [](const std::string&) {
            Run("cm_cmd inventory 10");
            ReadState();
            return "Inventory: " + std::to_string(state.inventory) + " slots (up to 125)"; }));
        se::Row info;
        info.id = "dao.character"; info.label = "Character"; info.tab = "Player"; info.kind = se::Info;
        info.entries = [](const std::string&) {
            ReadState();
            return std::vector<se::Entry>{ { "", "Level " + std::to_string(state.level) + ", experience " + std::to_string(state.xp) },
                                           { "", "Purse: " + Money(state.gold) },
                                           { "", "Unspent points: attributes " + std::to_string(state.attr) + ", skills " + std::to_string(state.skill) +
                                                 ", talents/spells " + std::to_string(state.talent) } };
        };
        rows.push_back(info);

        rows.push_back(Act("heal", "Heal the party", "Party", nullptr, [](const std::string&) { Run("cm_cmd heal"); return std::string("Done."); },
            "Brings fallen party members back and fills health, mana and stamina."));
        rows.push_back(Act("injuries", "Remove injuries", "Party", nullptr, [](const std::string&) {
            for (auto& l : Run("cm_cmd injuries")) if (l.rfind("injuries ", 0) == 0) return "Removed: " + l.substr(9);
            return std::string("Done."); }, "The injuries resting would heal, from every companion."));
        rows.push_back(Toggle("stacks", "Unlimited potions and ammunition", "Party", 512, "Potions, poultices, grenades, crafting ingredients, arrows and bolts stay at a full stack."));
        rows.push_back(Toggle("ammo", "Unlimited ammunition only", "Party", 1024, "Only arrows and bolts stay at a full stack. Potions and the rest are used up as normal."));
        se::Row ap;
        ap.id = "dao.approval"; ap.label = "Companion approval"; ap.tab = "Party"; ap.kind = se::List;
        ap.desc = "Each recruited companion's approval (-100 to 100). Max approval also grants the game's approval bonuses.";
        ap.verbs = { "Max approval" };
        ap.entries = [](const std::string&) {
            std::vector<se::Entry> out;
            for (auto& l : Run("cm_cmd comps"))
            {
                int index = 0, approval = 0, used = 0;
                if (sscanf_s(l.c_str(), "comp %d %d %n", &index, &approval, &used) >= 2 && used)
                    out.push_back({ std::to_string(index), l.substr(used) + " (" + std::to_string(approval) + ")" });
            }
            return out;
        };
        ap.act = [](double, const std::string&, const std::string& key) {
            size_t idx = se::Index(key, 30000, "pick a companion");
            Run("cm_cmd approval " + std::to_string(idx));
            return std::string("Done.");
        };
        rows.push_back(ap);

        rows.push_back(Act("killall", "Kill all hostiles", "Combat", nullptr, [](const std::string&) {
            for (auto& l : Run("cm_cmd killall")) if (l.rfind("killed ", 0) == 0) return "Killed: " + l.substr(7);
            return std::string("Done."); }, "Kills every hostile creature nearby. Cannot be undone; story bosses are skipped."));
        rows.push_back(Toggle("cooldowns", "Instant cooldowns", "Combat", 4, "Talents and spells of the whole party are ready again right after use."));
        rows.push_back(Toggle("onehit", "One-hit kills", "Combat", 8, "Nearby enemies take ten times the damage (the game's maximum)."));
        rows.push_back(Toggle("crit", "Party always lands critical hits", "Combat", 16, "Every weapon attack of the party is a critical hit."));
        rows.push_back(Toggle("miss", "Enemies always miss", "Combat", 32, "Weapon attacks of nearby enemies always miss."));
        rows.push_back(Toggle("noaggro", "Enemies ignore the party", "Combat", 128, "Enemies do not notice or target the party."));
        rows.push_back(Toggle("freeze", "Freeze enemies", "Combat", 256, "Nearby enemies stop acting until this is switched off."));
        rows.push_back(Act("revealmap", "Reveal the area map", "Combat", nullptr, [](const std::string&) { Run("cm_cmd revealmap"); return std::string("Done."); }));

        // ---- Items: the mod's item database (itemdb.inl: every item of Origins and its add-ins, names in the game's language) ----
        se::Row it;
        it.id = "dao.items"; it.label = "Items"; it.tab = "Items"; it.kind = se::List;
        it.desc = "Every item of Origins and its DLCs, in the game's language. Awakening items appear in that campaign. Save before using Debug items.";
        it.verbs = { "Give 1", "Give 10" };
        it.entries = [](const std::string&) {
            std::vector<se::Entry> out;
            ReadState();
            out.reserve(g_items.size());
            for (size_t i = 0; i < g_items.size(); ++i)
            {
                const ItemInfo& x = g_items[i];
                if (x.awakening && !state.expansion) continue;
                out.push_back({ std::to_string(i), x.name + "  (" + (x.category == 6 ? (x.prank ? "Prank gift: " : "Gift: ") + x.group : x.group) + ")" });
            }
            return out;
        };
        it.act = [](double verb, const std::string&, const std::string& key) {
            if (!itemsLive) throw se::InputError("The item list was just written: restart the game once, then items can be given.");
            size_t row = se::Index(key, g_items.size(), "pick an item");
            int qty = verb >= 1 ? 10 : 1;
            for (auto& l : Run("cm_cmd item " + std::to_string(row) + " " + std::to_string(qty)))
                if (l.rfind("added ", 0) == 0)
                {
                    if (l.back() != '1') throw se::InputError("The game could not create " + g_items[row].name + ".");
                    return "Added " + g_items[row].name + (qty > 1 ? " (up to 10, as far as the inventory has room)" : "");
                }
            return std::string("Done.");
        };
        rows.push_back(it);

        // ---- Abilities: pick a party member, then learn or remove from the mod's ability list (abi_base.gda) ----
        se::Row mem;
        mem.id = "dao.member"; mem.label = "Party member"; mem.tab = "Abilities"; mem.kind = se::List;
        mem.desc = "Pick whose talents, spells and skills the list below shows.";
        mem.entries = [](const std::string&) {
            std::vector<se::Entry> out;
            for (auto& l : Run("cm_cmd members"))
            {
                int index = 0, used = 0;
                if (sscanf_s(l.c_str(), "member %d %n", &index, &used) >= 1 && used)
                    out.push_back({ std::to_string(index), l.substr(used) });
            }
            return out;
        };
        rows.push_back(mem);
        se::Row ab;
        ab.id = "dao.abilities"; ab.label = "Talents, spells and skills"; ab.tab = "Abilities"; ab.kind = se::List;
        ab.listParent = "dao.member";
        ab.desc = "Every talent, spell, skill and specialization; learned ones are marked. Learning skips the requirements. "
                  "Specializations are an experiment: granted without the game's specialization screen.";
        ab.verbs = { "Learn", "Remove" };
        ab.entries = [](const std::string& member) {
            std::vector<se::Entry> out;
            if (member.empty()) return out;
            std::set<int> has;
            for (auto& l : Run("cm_cmd abilities " + member))
                if (l.rfind("abis ", 0) == 0)
                {
                    char* p = const_cast<char*>(l.c_str()) + 5;
                    strtol(p, &p, 10); // the member number
                    for (long id; *p && (id = strtol(p, &p, 10)) > 0;) has.insert((int)id);
                }
            for (auto& a : g_abilities)
                out.push_back({ member + "|" + std::to_string(a.id),
                                a.name + "  (" + kAbilityGroups[a.group].second + ")" + (has.count(a.id) ? "  - learned" : "") });
            return out;
        };
        ab.act = [](double verb, const std::string&, const std::string& key) {
            size_t bar = key.find('|');
            if (bar == std::string::npos) throw se::InputError("pick a party member, then a talent, spell or skill");
            size_t member = se::Index(key.substr(0, bar), 30000, "pick a party member, then a talent, spell or skill");
            size_t ability = se::Index(key.substr(bar + 1), 1000000, "pick a party member, then a talent, spell or skill");
            Run(std::string(verb >= 1 ? "cm_cmd unlearn " : "cm_cmd learn ") + std::to_string(member) + " " + std::to_string(ability));
            return std::string(verb >= 1 ? "Removed." : "Learned.");
        };
        rows.push_back(ab);
        return rows;
    }

    // ---- frame ----
    int frames = 0;
    void Tick()
    {
        ++frames;
        if (frames % 30 == 0 && wanted) Run("cm_cmd tick " + std::to_string(wanted));
        // undo what switched-off cheats marked on creatures (also marks left from the mod or another session), as the mod does
        int off = ~wanted & (1 | 16 | 32 | 256);
        if (frames % 120 == 60 && off) Run("cm_cmd cleanup " + std::to_string(off));
    }

    std::string GameState()
    {
        if (!g_runScript) return "Engine not found";
        return ModuleLoaded() ? "Running" : "Main menu or loading";
    }

    // The engine's functions at this build, checked before anything is hooked.
    std::string Identity()
    {
        static const unsigned char runScript[16] = {0x6a, 0xff, 0x68, 0xac, 0x50, 0xaa, 0x00, 0x64, 0xa1, 0x00, 0x00, 0x00, 0x00, 0x50, 0x81, 0xec};
        auto base = (unsigned char*)GetModuleHandleW(nullptr);
        auto nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
        DWORD rva = 0x006d8130 - 0x00400000;
        if (rva + 16 > nt->OptionalHeader.SizeOfImage || memcmp(base + rva, runScript, 16) != 0)
            return "DAOrigins.exe is not the Steam build 21245176 (runscript bytes differ)";
        // the DAO Cheat Menu (bin_ship\dinput8.dll with DAOModBase.ini beside it) registers the same command and ticks itself
        wchar_t path[MAX_PATH] = {};
        if (HMODULE di = GetModuleHandleW(L"dinput8.dll"); di && GetModuleFileNameW(di, path, MAX_PATH))
        {
            std::wstring ini(path);
            ini = ini.substr(0, ini.find_last_of(L'\\') + 1) + L"DAOModBase.ini";
            if (GetFileAttributesW(ini.c_str()) != INVALID_FILE_ATTRIBUTES)
                return "the DAO Cheat Menu is installed (bin_ship\\dinput8.dll): use its F8 menu, or remove it to use the hub";
        }
        // since mod 1.0.3 the same DLL also loads as a DAO Lib plugin under its own name
        if (GetModuleHandleW(L"DAOCheatMenu.dll"))
            return "the DAO Cheat Menu is installed as a DAO Lib plugin (bin_ship\\daolib\\plugins\\DAOCheatMenu): use its F8 menu, or remove it to use the hub";
        return "";
    }

    // Main-thread input/message pump (0x004147B0, runs even while unfocused); falls back to dinput8 GetDeviceState.
    void* ResolveFrame()
    {
        static const unsigned char pump[16] = { 0x83, 0xec, 0x1c, 0x53, 0x56, 0x57, 0x8b, 0xf1, 0xe8, 0x73, 0xe4, 0xfe, 0xff, 0x8b, 0xc8, 0xe8 };
        if (void* p = FindFn(0x004147b0, pump, "window pump")) { Log("frame: window pump"); return p; }
        wchar_t sys[MAX_PATH];
        GetSystemDirectoryW(sys, MAX_PATH);
        HMODULE di = LoadLibraryW((std::wstring(sys) + L"\\dinput8.dll").c_str());
        using CreateFn = HRESULT(WINAPI*)(HINSTANCE, DWORD, REFIID, void**, IUnknown*);
        auto create = di ? (CreateFn)GetProcAddress(di, "DirectInput8Create") : nullptr;
        static const GUID IID_IDirectInput8W = { 0xBF798031, 0x483A, 0x4DA2, { 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00 } };
        static const GUID GUID_SysKeyboard = { 0x6F1D2B61, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00 } };
        void* dinput = nullptr;
        if (!create || FAILED(create(GetModuleHandleW(nullptr), 0x0800, IID_IDirectInput8W, &dinput, nullptr))) { Log("DirectInput8Create failed"); return nullptr; }
        using CreateDeviceFn = HRESULT(__stdcall*)(void*, REFGUID, void**, IUnknown*);
        using ReleaseFn = ULONG(__stdcall*)(void*);
        void* device = nullptr;
        void* fn = nullptr;
        if (SUCCEEDED(((CreateDeviceFn)(*(void***)dinput)[3])(dinput, GUID_SysKeyboard, &device, nullptr)))
        {
            fn = (*(void***)device)[9];
            ((ReleaseFn)(*(void***)device)[2])(device);
        }
        ((ReleaseFn)(*(void***)dinput)[2])(dinput);
        Log(fn ? "frame: dinput8 GetDeviceState" : "no keyboard device");
        return fn;
    }

    const se::Refuse REFUSE = { { L"*" }, {} };
}

se::Game DAOMake()
{
    se::Game g;
    g.name = "Dragon Age: Origins";
    g.version = [] { return std::string("Steam build 21245176"); };
    g.state = GameState;
    g.rows = MakeRows();
    g.frame = { { "tick", { "*" }, [](const std::string& s) { if (s == "Running") Tick(); } } };
    return g;
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    static bool ready = false;
    if (!ready)
    {
        std::string why = Identity();
        if (!why.empty()) { se::Log("refused: " + why); return 2; }
        GetModuleFileNameW(nullptr, g_dir, MAX_PATH);
        *wcsrchr(g_dir, L'\\') = 0;
        BuildItemDb();
        if (g_over.empty() || !WriteFiles()) { se::Log("refused: cm_cmd.ncs could not be written to the override folder"); return 2; }
        FindEngine(ScriptLog);
        if (!g_runScript) { se::Log("refused: runscript not found"); return 2; }
        ready = true;
    }
    return se::Start(pipeName, DAOMake, ResolveFrame, REFUSE);
}
