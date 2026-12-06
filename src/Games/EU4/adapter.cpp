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

    // The player's own tag ("VIJ"), for the commands that only act with a tag (add_missionary, add_colonist).
    std::string MyTag()
    {
        BYTE* p = *(BYTE**)(Base() + PLAYER_GLOBAL);
        uint32_t letters = p ? (uint32_t)*(uint64_t*)(p + 0x1E60) & 0xFFFFFF : 0;
        return std::string((const char*)&letters, 3);
    }

    // An input field of a Con row: 'n' whole number min..max, 't' country tag (3 letters or digits), 'p' province id.
    struct Field { const char* label; char key; long long min = 0, max = 0; };

    std::string Value(const std::map<std::string, std::string>& f, const Field& fd)
    {
        std::string k(1, fd.key);
        if (fd.key == 'n') return std::to_string(Int(f, k.c_str(), fd.min, fd.max));
        if (fd.key == 'p') return std::to_string(Int(f, k.c_str(), 1, 99999));
        auto it = f.find(k);
        std::string v = it == f.end() ? "" : it->second;
        while (!v.empty() && isspace((unsigned char)v.back())) v.pop_back();
        while (!v.empty() && isspace((unsigned char)v.front())) v.erase(v.begin());
        for (auto& c : v) c = (char)toupper((unsigned char)c);
        if (v.size() != 3 || !isalnum((unsigned char)v[0]) || !isalnum((unsigned char)v[1]) || !isalnum((unsigned char)v[2]))
            throw se::InputError("enter a country tag, three letters like FRA");
        return v;
    }

    // Vanilla commands with input fields: one command template per verb, "{n}" "{t}" "{p}" take the fields and "{me}"
    // the player's tag. All checked in the game without debug_mode (2026-11-30). lenient: vassalize and golden_age
    // report failure although they worked (their answer text says so), so their answer is shown as the result.
    se::Row Con(const char* id, const char* label, const char* tab, const char* desc, std::vector<std::string> verbs,
        std::vector<std::string> cmds, std::vector<Field> fields = {}, bool lenient = false)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Action; r.verbs = verbs;
        for (auto& f : fields) r.argsHint += (r.argsHint.empty() ? "" : ";") + std::string(f.label) + "=" + f.key;
        r.act = [cmds, fields, lenient](double verb, const std::string& args, const std::string&) {
            std::string line = cmds[verb >= 0 && (size_t)verb < cmds.size() ? (size_t)verb : 0];
            auto f = Fields(args);
            auto put = [&line](const std::string& what, const std::string& with) {
                for (size_t at; (at = line.find(what)) != std::string::npos;) line.replace(at, what.size(), with);
            };
            for (auto& fd : fields)
            {
                std::string tok = std::string("{") + fd.key + "}";
                if (line.find(tok) != std::string::npos) put(tok, Value(f, fd));
            }
            put("{me}", MyTag());
            if (!lenient) return Run(line);
            auto a = Console(line);
            return a.text.empty() ? std::string(a.ok ? "Done." : "The game refused the command.") : a.text;
        };
        return r;
    }

    void MoreRows(std::vector<se::Row>& rows)
    {
        const Field N100{ "Amount", 'n', -100, 100 }, SET100{ "Value", 'n', 0, 100 }, TAG{ "Country tag", 't' }, PROV{ "Province ID", 'p' };
        auto add = [&rows](se::Row r) { rows.push_back(std::move(r)); };
        // Country
        add(Con("eu4.allpower", "All monarch power", "Country", "Vanilla powerpoints: adds that much ADM, DIP and MIL.", { "Add" }, { "powerpoints {n}" }, { { "Amount", 'n', -10000, 10000 } }));
        add(Con("eu4.corruption", "Corruption", "Country", "Vanilla corrupt: sets corruption.", { "Set" }, { "corrupt {n}" }, { SET100 }));
        add(Con("eu4.exhaustion", "War exhaustion", "Country", "Vanilla exhaust: adds war exhaustion (negative lowers it).", { "Add" }, { "exhaust {n}" }, { { "Amount", 'n', -20, 20 } }));
        add(Con("eu4.absolutism", "Absolutism", "Country", "Vanilla absolutism: adds absolutism.", { "Add" }, { "absolutism {n}" }, { N100 }));
        add(Con("eu4.splendor", "Splendor", "Country", "Vanilla splendor: adds splendor for age abilities.", { "Add" }, { "splendor {n}" }, { { "Amount", 'n', -10000, 10000 } }));
        add(Con("eu4.professionalism", "Army professionalism", "Country", "Vanilla army_professionalism: sets it, in percent.", { "Set" }, { "army_professionalism {n}" }, { SET100 }));
        add(Con("eu4.drill", "Army drill", "Country", "Vanilla army_drill: sets the drill of all your regiments.", { "Set" }, { "army_drill {n}" }, { SET100 }));
        add(Con("eu4.innovativeness", "Innovativeness", "Country", "Vanilla innovativeness: sets it.", { "Set" }, { "innovativeness {n}" }, { SET100 }));
        add(Con("eu4.tech", "Technology", "Country", "Vanilla tech: that many levels in all three technologies.", { "Add" }, { "tech {n}" }, { { "Levels", 'n', 1, 32 } }));
        add(Con("eu4.envoys", "Extra envoy", "Country", "Vanilla add_diplo, add_missionary, add_colonist: one more of that envoy.", { "Diplomat", "Missionary", "Colonist" },
            { "add_diplo", "add_missionary {me}", "add_colonist {me}" }));
        add(Con("eu4.golden", "Golden age", "Country", "Vanilla golden_age: starts your golden age now.", { "Start" }, { "golden_age {me}" }, {}, true));
        add(Con("eu4.lucky", "Lucky nation on/off", "Country", "Vanilla lucky: switches the lucky nation bonuses for your country.", { "Toggle" }, { "lucky" }));
        // Government
        add(Con("eu4.republic", "Republican tradition", "Government", "Vanilla add_republican_tradition: adds republican tradition.", { "Add" }, { "add_republican_tradition {n}" }, { N100 }));
        add(Con("eu4.devotion", "Devotion", "Government", "Vanilla devotion: sets a theocracy's devotion.", { "Set" }, { "devotion {n}" }, { SET100 }));
        add(Con("eu4.unity", "Horde unity", "Government", "Vanilla horde_unity: sets a horde's unity.", { "Set" }, { "horde_unity {n}" }, { SET100 }));
        add(Con("eu4.meritocracy", "Meritocracy", "Government", "Vanilla meritocracy: sets meritocracy.", { "Set" }, { "meritocracy {n}" }, { SET100 }));
        add(Con("eu4.govpower", "Government power", "Government", "Vanilla government_power: adds to all your government powers (e.g. militarization).", { "Add" }, { "government_power {n}" }, { N100 }));
        add(Con("eu4.crownland", "Crownland", "Government", "Vanilla crownland: adds crownland, in percent.", { "Add" }, { "crownland {n}" }, { N100 }));
        add(Con("eu4.ia", "Imperial authority", "Government", "Vanilla imperial_authority: adds imperial authority (as the Emperor).", { "Add" }, { "imperial_authority {n}" }, { N100 }));
        add(Con("eu4.liberty", "Liberty desire", "Government", "Vanilla add_liberty_desire: adds liberty desire to your country as a subject (negative lowers it).", { "Add" }, { "add_liberty_desire {n}" }, { N100 }));
        // Religion
        add(Con("eu4.piety", "Piety", "Religion", "Vanilla piety: adds piety.", { "Add" }, { "piety {n}" }, { N100 }));
        add(Con("eu4.karma", "Karma", "Religion", "Vanilla karma: adds karma.", { "Add" }, { "karma {n}" }, { N100 }));
        add(Con("eu4.church", "Church power", "Religion", "Vanilla church_power: adds church power.", { "Add" }, { "church_power {n}" }, { { "Amount", 'n', -1000, 1000 } }));
        add(Con("eu4.fervor", "Fervor", "Religion", "Vanilla fervor: adds fervor.", { "Add" }, { "fervor {n}" }, { N100 }));
        add(Con("eu4.harmony", "Harmony", "Religion", "Vanilla harmony: adds harmony.", { "Add" }, { "harmony {n}" }, { N100 }));
        add(Con("eu4.doom", "Doom", "Religion", "Vanilla doom: adds doom (negative lowers it).", { "Add" }, { "doom {n}" }, { N100 }));
        add(Con("eu4.authority", "Authority", "Religion", "Vanilla authority: adds Inti authority.", { "Add" }, { "authority {n}" }, { N100 }));
        add(Con("eu4.patriarch", "Patriarch authority", "Religion", "Vanilla add_pa: adds patriarch authority, in percent.", { "Add" }, { "add_pa {n}" }, { N100 }));
        add(Con("eu4.papal", "Papal influence", "Religion", "Vanilla add_pi: adds papal influence.", { "Add" }, { "add_pi {n}" }, { N100 }));
        // Court
        add(Con("eu4.ruler", "Ruler", "Court", "Vanilla add_monarch, die: a new random ruler, or the ruler dies.", { "New ruler", "Kill" }, { "add_monarch", "die" }));
        add(Con("eu4.heir", "Heir", "Court", "Vanilla add_heir, kill_heir: a new random heir, or the heir dies.", { "New heir", "Kill" }, { "add_heir", "kill_heir" }));
        add(Con("eu4.age", "Age", "Court", "Vanilla age_ruler, age_heir: sets the age in years.", { "Ruler", "Heir" }, { "age_ruler {n}", "age_heir {n}" }, { { "Age", 'n', 0, 100 } }));
        add(Con("eu4.advisors", "Kill all advisors", "Court", "Vanilla kill_advisors: kills every advisor at court and in the pool.", { "Kill" }, { "kill_advisors" }));
        // Diplomacy
        add(Con("eu4.relations", "Relations with a country", "Diplomacy", "Vanilla add_opinion, trust, favors, spynetwork with that country (opinion is always +100).",
            { "Opinion +100", "Trust", "Favors", "Spy network" }, { "add_opinion {t}", "trust {t} {n}", "favors {t} {n}", "spynetwork {t} {n}" }, { TAG, N100 }));
        add(Con("eu4.discover", "Discover a country", "Diplomacy", "Vanilla discover: reveals that country's capital.", { "Discover" }, { "discover {t}" }, { TAG }));
        add(Con("eu4.cb", "Casus belli: conquest", "Diplomacy", "Vanilla add_cb cb_conquest: a conquest casus belli against that country.", { "Add" }, { "add_cb cb_conquest {t}" }, { TAG }));
        add(Con("eu4.subject", "Take over a country", "Diplomacy", "Vanilla vassalize, annex, integrate. Permanent once you save.", { "Vassalize", "Annex", "Integrate" },
            { "vassalize {t}", "annex {t}", "integrate {t}" }, { TAG }, true));
        add(Con("eu4.playas", "Play as another country", "Diplomacy", "Vanilla tag: you switch to that country.", { "Switch" }, { "tag {t}" }, { TAG }));
        add(Con("eu4.winwars", "Win all wars", "Diplomacy", "Vanilla winwars: maximum war score in all your wars.", { "Win" }, { "winwars" }));
        add(Con("eu4.clearae", "Clear aggressive expansion", "Diplomacy", "Vanilla clearae: removes your aggressive expansion.", { "Clear" }, { "clearae" }));
        // Provinces
        add(Con("eu4.own", "Take a province", "Provinces", "Vanilla own, own_core, control: you own it (with a core), or only control it. The ID shows in the province view's tooltip with debug info, or on the EU4 wiki.",
            { "Own", "Own + core", "Control" }, { "own {p}", "own_core {p}", "control {p}" }, { PROV }));
        add(Con("eu4.claim", "Core and claims", "Provinces", "Vanilla add_core, add_claim, add_permanent_claim on that province.", { "Core", "Claim", "Permanent claim" },
            { "add_core {p}", "add_claim {p}", "add_permanent_claim {p}" }, { PROV }));
        add(Con("eu4.siege", "Win the siege", "Provinces", "Vanilla siege: wins the siege running in that province.", { "Win" }, { "siege {p}" }, { PROV }));
        add(Con("eu4.embrace", "Embrace institutions", "Provinces", "Vanilla embrace: every institution fully present in that province.", { "Embrace" }, { "embrace {p}" }, { PROV }));
        add(Con("eu4.culture", "Culture to yours", "Provinces", "Vanilla culture: the province gets your primary culture.", { "Change" }, { "culture {p}" }, { PROV }));
        add(Con("eu4.dev", "Development", "Provinces", "Vanilla set_base_tax, set_base_production, set_base_manpower: sets that development.", { "Tax", "Production", "Manpower" },
            { "set_base_tax {p} {n}", "set_base_production {p} {n}", "set_base_manpower {p} {n}" }, { PROV, { "Value", 'n', 1, 999 } }));
        add(Con("eu4.autonomy", "Local autonomy", "Provinces", "Vanilla add_local_autonomy: adds autonomy (negative lowers it).", { "Add" }, { "add_local_autonomy {p} {n}" }, { PROV, N100 }));
        add(Con("eu4.prosperity", "Prosperity", "Provinces", "Vanilla add_prosperity: adds prosperity to the province's state.", { "Add" }, { "add_prosperity {p} {n}" }, { PROV, N100 }));
        add(Con("eu4.colony", "Colony population", "Provinces", "Vanilla population: adds settlers to a colony.", { "Add" }, { "population {p} {n}" }, { PROV, { "Amount", 'n', 1, 1000 } }));
        // World: the game's own switches; each answer says whether it is now on or off
        add(Con("eu4.fow", "Fog of war on/off", "World", "Vanilla fow.", { "Toggle" }, { "fow" }));
        add(Con("eu4.ti", "Terra incognita on/off", "World", "Vanilla ti.", { "Toggle" }, { "ti" }));
        add(Con("eu4.yesman", "AI accepts every offer on/off", "World", "Vanilla yesman.", { "Toggle" }, { "yesman" }));
        add(Con("eu4.nowar", "AI war declarations on/off", "World", "Vanilla nowar.", { "Toggle" }, { "nowar" }));
        add(Con("eu4.norevolts", "Revolts on/off", "World", "Vanilla norevolts.", { "Toggle" }, { "norevolts" }));
        add(Con("eu4.god", "God mode on/off", "World", "Vanilla god: the game's own godmode switch.", { "Toggle" }, { "god" }));
        add(Con("eu4.fastdiplo", "Instant diplomats on/off", "World", "Vanilla fast_diplo.", { "Toggle" }, { "fast_diplo" }));
        add(Con("eu4.fastcolonize", "Fast colonization on/off", "World", "Vanilla fast_colonize.", { "Toggle" }, { "fast_colonize" }));
        add(Con("eu4.repair", "Repair all ships", "World", "Vanilla repair.", { "Repair" }, { "repair" }));
        add(Con("eu4.mandate", "Mandate of the Emperor of China", "World", "Vanilla mandate: adds mandate to whoever holds the Mandate of Heaven.", { "Add" }, { "mandate {n}" }, { N100 }));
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
        MoreRows(rows);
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
