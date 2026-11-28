// EU4.Module: Europa Universalis IV 1.37.5 rows on SeHost, injected after the game started; no mod, no launch options.
// Every row is a vanilla console command, run through the game's own console executor on the main thread. In Ironman the
// module lifts the console's restriction for its own commands (and leaves no "console used" mark); in multiplayer the
// game's refusal stays ("Command not available in multiplayer or ironman mode."), and developer-only commands need debug_mode. No PDB; addresses read from eu4.exe (PE stamp 0x66FE6AB9) with capstone:
//   Execute 0x1721320: void(Console*, Result* out, const std::vector<std::string>* words), words[0] = the command name.
//     Result = { bool ok; std::string text; } (the text is the game's own answer, e.g. the error above). The same call
//     the console window makes (callers 0x758430, 0xE8D290, 0x116D6C0, 0x166DE20).
//   Console getter 0x6E74C0 (creates the singleton on first use; the callers above use it).
//   The words are built with the game's own std::string assign 0x95110, allocate 0x950B0, string free 0x95660 and
//   operator delete 0x17394F0, so the game's heap owns every byte the executor might touch.
// FRAME = the game's SDL event poll 0x1569C70 (vtable 0x1D95020 slot 0x50, loops over SDL_PollEvent): on the main thread,
// where the console window runs its commands too. (SDL's own WIN_PumpEvents 0x173AB00 is never called: no SDL video.)
#include "host.h"
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <map>

namespace
{
    struct Site { uint32_t rva; unsigned char bytes[16]; };
    constexpr Site FRAME{ 0x1569C70, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x4C, 0x89, 0x4C, 0x24, 0x20, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41 } };
    constexpr Site EXEC{ 0x1721320, { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x4C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41 } };
    constexpr Site CONSOLE{ 0x6E74C0, { 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x8D, 0x06, 0xC7, 0x01, 0x48, 0x85, 0xC0, 0x75, 0x3D } };
    constexpr Site ASSIGN{ 0x95110, { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x57, 0x48, 0x83 } };
    constexpr Site FREE_STR{ 0x95660, { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x51, 0x18, 0x48, 0x8B, 0xD9, 0x48, 0x83, 0xFA } };
    constexpr Site ALLOC{ 0x950B0, { 0x48, 0x83, 0xEC, 0x28, 0x48, 0x81, 0xF9, 0x00, 0x10, 0x00, 0x00, 0x72, 0x2A, 0x48, 0x8D, 0x41 } };
    constexpr Site DEL{ 0x17394F0, { 0xE9, 0x2B, 0x45, 0x02, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC } };
    // Multiplayer test 0x6EAA10(session+0x1E00): true when the network session holds other human players.
    constexpr Site MP_TEST{ 0x6EAA10, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0xF9 } };
    // Player session object: 0xE42B00 (the commands' "target country, else the player") reads it at 0xE42C64.
    constexpr uint32_t PLAYER_GLOBAL = 0x233FE78;
    // Console bytes: +0x19 "restricted" = MP_TEST || session+0x24D0 (Ironman), set at game start (0x6E9164); while set the
    // executor refuses every command but enable_all_commands and stats. +0x44 "console used": set by every command but
    // stats, cleared on game start (0x74B282), folded into a state hash at 0x743B4E.
    constexpr int CON_RESTRICTED = 0x19, CON_USED = 0x44, SES_NET = 0x1E00, SES_IRONMAN = 0x24D0;

    BYTE* Base() { return (BYTE*)GetModuleHandleW(nullptr); }

    std::string Identity(BYTE* base)
    {
        auto nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
        if (nt->FileHeader.TimeDateStamp != 0x66FE6AB9 || nt->OptionalHeader.SizeOfImage != 0x25E0000)
            return "this is not eu4.exe 1.37.5 (PE stamp 66FE6AB9)";
        for (auto* s : { &FRAME, &EXEC, &CONSOLE, &ASSIGN, &FREE_STR, &ALLOC, &DEL, &MP_TEST })
            if (memcmp(base + s->rva, s->bytes, sizeof s->bytes) != 0)
            {
                char b[96];
                sprintf_s(b, "eu4.exe+0x%X holds other bytes (hooked, or another build)", s->rva);
                return b;
            }
        return "";
    }

    // MSVC std::string / std::vector layouts, as the game's release build has them (0x20 / 0x18 bytes).
    struct GStr { union { char buf[16]; char* ptr; }; size_t size, cap; };
    struct GVec { GStr *first, *last, *end; };
    struct GResult { bool ok; GStr text; };
    static_assert(sizeof(GStr) == 0x20 && offsetof(GResult, text) == 8);

    using ExecFn = void(__fastcall*)(void*, GResult*, const GVec*);
    using ConsoleFn = void* (__fastcall*)();
    using AssignFn = GStr* (__fastcall*)(GStr*, const char*, size_t);
    using FreeStrFn = void(__fastcall*)(GStr*);
    using AllocFn = void* (__fastcall*)(size_t);
    using DelFn = void(__fastcall*)(void*, size_t);

    std::string Text(const GStr& s) { return std::string(s.cap >= 16 ? s.ptr : s.buf, s.size); }

    struct Answer { bool ok; std::string text; };

    // Runs one console line (words split at spaces) and returns the game's answer.
    Answer Console(const std::string& line)
    {
        std::vector<std::string> words;
        size_t p = 0;
        while (p < line.size())
        {
            size_t q = line.find(' ', p);
            if (q == std::string::npos) q = line.size();
            if (q > p) words.push_back(line.substr(p, q - p));
            p = q + 1;
        }
        if (words.empty() || words.size() > 8) return { false, "type a command (at most 8 words)" };
        BYTE* b = Base();
        size_t bytes = words.size() * sizeof(GStr);
        auto* buf = (GStr*)((AllocFn)(b + ALLOC.rva))(bytes);
        for (size_t i = 0; i < words.size(); i++)
        {
            buf[i] = {}; buf[i].cap = 15;
            ((AssignFn)(b + ASSIGN.rva))(&buf[i], words[i].data(), words[i].size());
        }
        GVec v{ buf, buf + words.size(), buf + words.size() };
        GResult r{};
        r.text.cap = 15;
        // Ironman (not multiplayer): lift the restriction for this one command and put both bytes back, so the game
        // records no console use. Multiplayer keeps the game's refusal.
        auto* con = (BYTE*)((ConsoleFn)(b + CONSOLE.rva))();
        BYTE* ses = *(BYTE**)(b + PLAYER_GLOBAL);
        void* net = ses ? *(void**)(ses + SES_NET) : nullptr;
        bool lift = con[CON_RESTRICTED] && ses && ses[SES_IRONMAN] && net && !((bool(__fastcall*)(void*))(b + MP_TEST.rva))(net);
        BYTE used = con[CON_USED];
        if (lift) con[CON_RESTRICTED] = 0;
        ((ExecFn)(b + EXEC.rva))(con, &r, &v);
        if (lift) { con[CON_RESTRICTED] = 1; con[CON_USED] = used; }
        Answer a{ r.ok, Text(r.text) };
        ((FreeStrFn)(b + FREE_STR.rva))(&r.text);
        for (size_t i = 0; i < words.size(); i++) ((FreeStrFn)(b + FREE_STR.rva))(&buf[i]);
        ((DelFn)(b + DEL.rva))(buf, bytes);
        return a;
    }

    // ---- state ----
    // The player's country tag sits at session+0x1E60 (low 3 bytes the tag letters, index from bit 32): "---" in the main
    // menu, e.g. "KUB" with index 0x1A9 in a loaded save (probed 2026-11-21). Read every 60 frames.
    int sinceCheck = 1000;
    bool inGame = false;
    void CheckGame()
    {
        if (++sinceCheck < 60) return;
        sinceCheck = 0;
        BYTE* p = *(BYTE**)(Base() + PLAYER_GLOBAL);
        uint64_t tag = p ? *(uint64_t*)(p + 0x1E60) : 0;
        uint32_t letters = (uint32_t)tag & 0xFFFFFF;
        bool now = letters != 0 && letters != 0x2D2D2D && (int16_t)(tag >> 32) >= 0;
        if (now != inGame)
            se::Log(std::string(now ? "in a game as " : "no game (") + std::string((const char*)&letters, 3) + (now ? "" : ")") +
                (now ? std::string(", ironman ") + std::to_string(p[SES_IRONMAN]) + ", console restricted " +
                    std::to_string(((BYTE*)((ConsoleFn)(Base() + CONSOLE.rva))())[CON_RESTRICTED]) : ""));
        inGame = now;
    }

    std::map<std::string, std::string> Fields(const std::string& args)
    {
        std::map<std::string, std::string> f;
        size_t p = 0;
        while (p <= args.size())
        {
            size_t e = args.find(';', p);
            if (e == std::string::npos) e = args.size();
            auto part = args.substr(p, e - p);
            if (auto eq = part.find('='); eq != std::string::npos) f[part.substr(0, eq)] = part.substr(eq + 1);
            p = e + 1;
        }
        return f;
    }

    long long Int(const std::map<std::string, std::string>& f, const char* key, long long min, long long max)
    {
        auto it = f.find(key);
        std::string s = it == f.end() ? "" : it->second;
        while (!s.empty() && isspace((unsigned char)s.back())) s.pop_back();
        while (!s.empty() && isspace((unsigned char)s.front())) s.erase(s.begin());
        char* end = nullptr;
        long long v = s.empty() ? 0 : strtoll(s.c_str(), &end, 10);
        if (s.empty() || *end || v < min || v > max)
            throw se::InputError("enter a whole number from " + std::to_string(min) + " to " + std::to_string(max));
        return v;
    }

    std::string Run(const std::string& line)
    {
        auto a = Console(line);
        if (!a.ok) throw se::InputError(a.text.empty() ? "the game refused the command" : a.text);
        return a.text.empty() ? std::string("Done.") : a.text;
    }

    // One vanilla command with a whole-number amount (field "n"); verbs pick the command when there are several.
    se::Row Cmd(const char* id, const char* label, std::vector<std::string> cmds, long long min, long long max, const char* desc,
        std::vector<std::string> verbs)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = "Country"; r.desc = desc; r.kind = se::Action; r.argsHint = "Amount=n";
        r.verbs = verbs;
        r.act = [cmds, min, max](double verb, const std::string& args, const std::string&) {
            size_t i = verb >= 0 && (size_t)verb < cmds.size() ? (size_t)verb : 0;
            return Run(cmds[i] + " " + std::to_string(Int(Fields(args), "n", min, max)));
        };
        return r;
    }

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> rows;
        rows.push_back(Cmd("eu4.cash", "Ducats", { "cash" }, -1000000, 1000000, "Vanilla cash: adds ducats (negative takes them).", { "Add" }));
        rows.push_back(Cmd("eu4.manpower", "Manpower", { "manpower" }, -1000000, 1000000, "Vanilla manpower: adds men.", { "Add" }));
        rows.push_back(Cmd("eu4.sailors", "Sailors", { "sailors" }, -1000000, 1000000, "Vanilla sailors: adds sailors.", { "Add" }));
        rows.push_back(Cmd("eu4.power", "Monarch power", { "adm", "dip", "mil" }, -10000, 10000, "Vanilla adm, dip, mil: adds points.",
            { "ADM", "DIP", "MIL" }));
        rows.push_back(Cmd("eu4.stability", "Stability", { "stability" }, -6, 6, "Vanilla stability: adds that much (the game keeps it in -3..3).", { "Add" }));
        rows.push_back(Cmd("eu4.prestige", "Prestige", { "prestige" }, -200, 200, "Vanilla prestige: adds prestige.", { "Add" }));
        rows.push_back(Cmd("eu4.legitimacy", "Legitimacy", { "legitimacy" }, 0, 100, "Vanilla legitimacy: sets the ruler's legitimacy.", { "Set" }));
        rows.push_back(Cmd("eu4.tradition", "Tradition", { "army_tradition", "navy_tradition" }, -100, 100,
            "Vanilla army_tradition, navy_tradition: adds tradition.", { "Army", "Navy" }));
        rows.push_back(Cmd("eu4.reform", "Reform progress", { "reformprogress" }, -10000, 10000, "Vanilla reformprogress: adds government reform progress.", { "Add" }));
        se::Row c;
        c.id = "eu4.console"; c.label = "Console command"; c.tab = "Debug"; c.kind = se::Action; c.argsHint = "Command=name";
        c.desc = "Runs a vanilla console command, e.g. add_core 151. The answer is the game's own console text.";
        c.act = [](double, const std::string& args, const std::string&) { return Run(Fields(args)["name"]); };
        rows.push_back(c);
        return rows;
    }

    std::string State() { return inGame ? "Running" : "Main menu or loading"; }
    const se::Refuse REFUSE = { { L"*" }, {} };
    void* ResolveFrame() { return Base() + FRAME.rva; }
}

se::Game Eu4Make()
{
    se::Game g;
    g.name = "Europa Universalis IV";
    g.version = [] { return std::string("1.37.5"); };
    g.state = State;
    g.rows = MakeRows();
    g.frame = { { "game", {}, [](const std::string&) { CheckGame(); } } };
    return g;
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    static bool checked = false; // once hooked the frame bytes differ: a second start goes straight to se::Start ("already running")
    if (!checked)
    {
        std::string why = Identity(Base());
        if (!why.empty()) { se::Log("refused: " + why); return 2; }
        checked = true;
    }
    return se::Start(pipeName, Eu4Make, ResolveFrame, REFUSE);
}
