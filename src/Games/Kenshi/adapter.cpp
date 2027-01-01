// Kenshi.Module.dll: the Kenshi Cheat Menu's windows as app rows, on SeHost, without RE_Kenshi or KenshiLib.
// The cheats run in Kenshi.Cheats.dll (v100, the mod's own sources with TRAINER, KenshiLib calls stubbed to the
// 1.0.68 addresses in addresses.h), loaded from this DLL's folder on the first frame and driven through cheats_api.h.
// Per frame: GameWorld::_NV_mainLoop_GPUSensitiveStuff (0x788A00), the function the mod's main-loop hook used; it runs
// only in a loaded game. Identity: the root exe's PE stamp and image size, then the bytes at every address used.
#include <windows.h>
#include "host.h"
#include "addresses.h"
#include "cheats_api.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

namespace
{
    uintptr_t Base() { return (uintptr_t)GetModuleHandleW(nullptr); }

    // RE_Kenshi (its own exe is 1.0.65 and fails the stamp check too), KenshiLib and the mod's plugin, which would run
    // every cheat twice. The exe has no version resource (ExeVersion ""), so the version list allows any and the
    // stamp check below stands in for it.
    const se::Refuse REFUSE = { { L"*" }, { L"RE_Kenshi.dll", L"KenshiLib.dll", L"CheatMenu.dll" } };

    std::string Hex(unsigned v) { char b[16]; sprintf_s(b, "0x%X", v); return b; }

    // "" when this is the 1.0.68 root exe with every site as the probe saw it, else why not
    std::string Identity(uintptr_t base)
    {
        auto* dos = (const IMAGE_DOS_HEADER*)base;
        auto* nt = (const IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
        if (nt->FileHeader.TimeDateStamp != K_TIMESTAMP || nt->OptionalHeader.SizeOfImage != K_IMAGESIZE)
            return "exe stamp " + Hex(nt->FileHeader.TimeDateStamp) + ", size " + Hex(nt->OptionalHeader.SizeOfImage) +
                " is not Kenshi 1.0.68 (Steam, kenshi_x64.exe in the game root)";
        auto check = [&](const KSite* sites, size_t count) -> std::string {
            for (size_t i = 0; i < count; ++i)
                if (std::memcmp((const void*)(base + sites[i].rva), sites[i].bytes, sites[i].n) != 0)
                    return std::string(sites[i].name) + " at " + Hex(sites[i].rva) + " is already hooked or is not 1.0.68's";
            return "";
        };
        std::string why = check(K_CHECKS, sizeof(K_CHECKS) / sizeof(K_CHECKS[0]));
        if (why.empty()) why = check(K_FUNCS, K_FUNC_COUNT);
        if (why.empty()) why = check(K_RAW, sizeof(K_RAW) / sizeof(K_RAW[0]));
        return why;
    }

    void* ResolveFrame() { return (void*)(Base() + K_CHECKS[0].rva); }

    std::vector<std::wstring> (*g_modules)() = se::LoadedModules; // the test DLL swaps in a stand-in list
    using se::Narrow;

    // ---- Kenshi.Cheats.dll ----
    struct Api
    {
        KcInitFn init = nullptr; KcLiveFn live = nullptr; KcTickFn tick = nullptr; KcSetFn set = nullptr;
        KcReadFn read = nullptr; KcActFn act = nullptr; KcEntriesFn entries = nullptr;
    } g_api;
    bool g_loaded = false;

    int __cdecl DetourCb(void* target, void* detour, void** original) { return se::Detour(target, detour, original) ? 1 : 0; }
    void __cdecl LogCb(int error, const char* line) { se::Log(std::string(error ? "cheats error: " : "cheats: ") + (line ? line : "")); }

    // From the first frame step (se::Detour works only there): load by full path, fill its stubs, install its hooks.
    void LoadCheats()
    {
        HMODULE m = LoadLibraryExW((se::ModuleDirW() + L"Kenshi.Cheats.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (!m) throw std::runtime_error("could not load Kenshi.Cheats.dll (error " + std::to_string(GetLastError()) + ")");
        auto get = [m](const char* name) {
            FARPROC f = GetProcAddress(m, name);
            if (!f) throw std::runtime_error(std::string("Kenshi.Cheats.dll has no ") + name);
            return f;
        };
        g_api.init = (KcInitFn)get("kc_init"); g_api.live = (KcLiveFn)get("kc_live"); g_api.tick = (KcTickFn)get("kc_tick");
        g_api.set = (KcSetFn)get("kc_set"); g_api.read = (KcReadFn)get("kc_read"); g_api.act = (KcActFn)get("kc_act");
        g_api.entries = (KcEntriesFn)get("kc_entries");
        int failed = g_api.init(Base(), DetourCb, LogCb);
        if (failed < 0) throw std::runtime_error("the cheats' start threw (see the cheats error line)");
        se::Log("cheats loaded" + (failed ? ", " + std::to_string(failed) + " hooks failed" : std::string(", all hooks in")));
        g_loaded = true;
    }

    std::string State()
    {
        if (!g_loaded) return "Starting";
        return g_api.live() ? "Running" : "No game loaded";
    }

    void Set(const char* id, double v)
    {
        if (!g_loaded) throw se::InputError("the cheats are not loaded yet");
        int r = g_api.set(id, v);
        if (r == 1) throw se::InputError("load a save first");
        if (r == 2) throw std::runtime_error(std::string(id) + " threw in Kenshi.Cheats.dll (see the log)");
        if (r != 0) throw std::runtime_error(std::string("Kenshi.Cheats.dll does not know ") + id);
    }

    // Off before the cheats DLL is loaded (a disconnect in the main menu): nothing was ever set, nothing to undo.
    void Unset(const char* id, double v) { if (g_loaded) Set(id, v); }

    std::string Act(const std::string& id, int verb, const std::string& args, const std::string& key)
    {
        if (!g_loaded) throw se::InputError("the cheats are not loaded yet");
        char out[2048] = "";
        int r = g_api.act(id.c_str(), verb, args.c_str(), key.c_str(), out, sizeof out);
        if (r == 0) return out;
        if (r == 1) throw se::InputError(out);
        if (r == -1) throw std::runtime_error("Kenshi.Cheats.dll does not know " + id);
        throw std::runtime_error(out[0] ? out : "failed");
    }

    std::vector<se::Entry> Entries(const std::string& id, const std::string& key)
    {
        if (!g_loaded) return {};
        std::string buf(1 << 16, '\0');
        int r = g_api.entries(id.c_str(), key.c_str(), buf.data(), (int)buf.size());
        if (r < -2) { buf.assign(-r + 1, '\0'); r = g_api.entries(id.c_str(), key.c_str(), buf.data(), (int)buf.size()); }
        if (r == -1) throw std::runtime_error("Kenshi.Cheats.dll does not know " + id);
        if (r < 0) throw std::runtime_error(buf.c_str()[0] ? buf.c_str() : "list failed");
        std::vector<se::Entry> out;
        for (size_t at = 0; at < (size_t)r;)
        {
            size_t end = buf.find('\n', at), tab = buf.find('\t', at);
            if (end == std::string::npos || end > (size_t)r) end = r;
            if (tab < end) out.push_back({ buf.substr(at, tab - at), buf.substr(tab + 1, end - tab - 1) });
            at = end + 1;
        }
        return out;
    }

    // ---- rows ----
    const char* const PERMANENT = "Permanent: stays in the save.";

    struct Rows
    {
        std::vector<se::Row> all;

        se::Row& Add(const char* id, const char* label, const char* tab, int kind, const char* desc = nullptr)
        {
            se::Row r;
            r.id = std::string("kenshi.") + id; r.label = label; r.tab = tab; r.kind = kind;
            if (desc) r.desc = desc;
            all.push_back(std::move(r));
            return all.back();
        }

        void Toggle(const char* id, const char* label, const char* tab, const char* desc = nullptr)
        {
            auto& r = Add(id, label, tab, se::Toggle, desc);
            r.run = [id](double) { Set(id, 1); };
            r.off = [id] { Unset(id, 0); };
        }

        // the mod's cycling multiplier button as a pick list of its steps; x1 (step 0) is normal
        void Mult(const char* id, const char* label, const char* tab, std::vector<double> steps, double normal = 1, const char* desc = nullptr)
        {
            auto& r = Add(id, label, tab, se::Number, desc);
            for (double s : steps)
            {
                std::string n = se::NumStr(s);
                r.options.push_back(s == 0 && normal == 0 ? "Off=0" : "x" + n + "=" + n);
            }
            r.min = *std::min_element(steps.begin(), steps.end());
            r.max = *std::max_element(steps.begin(), steps.end());
            r.def = normal;
            // off (disconnect calls it on every Number row) undoes only a value the trainer set: an untouched Game speed
            // must not unpause the game or drop the player's own 3x
            auto set = std::make_shared<bool>(false);
            r.run = [id, set](double v) { Set(id, v); *set = true; };
            r.off = [id, normal, set] { if (*set) { Unset(id, normal); *set = false; } };
            r.read = [id]() -> std::optional<double> { double v = 0; return g_loaded && g_api.read(id, &v) ? std::optional<double>(v) : std::nullopt; };
        }

        se::Row& Act(const char* id, const char* label, const char* tab, std::vector<std::string> verbs, const char* desc = nullptr,
            const char* argsHint = nullptr, int kind = se::Action)
        {
            auto& r = Add(id, label, tab, kind, desc);
            r.verbs = std::move(verbs);
            if (argsHint) r.argsHint = argsHint;
            std::string name = id;
            r.act = [name](double verb, const std::string& args, const std::string& key) { return ::Act(name, int(verb), args, key); };
            if (kind == se::List) r.entries = [name](const std::string& key) { return Entries(name, key); };
            return r;
        }

        se::Row& List(const char* id, const char* label, const char* tab, std::vector<std::string> verbs, const char* desc = nullptr,
            const char* argsHint = nullptr)
        {
            return Act(id, label, tab, std::move(verbs), desc, argsHint, se::List);
        }
    };

    // the mod's step arrays (CheatMenu.cpp): both ways since 2.0.0
    const std::vector<double> BOTH = { 1, 2, 5, 10, 50, 100, 0.25, 0.5 };
    const std::vector<double> SHORTER = { 1, 0.5, 0.25, 0.1, 2, 5 };
    const std::vector<double> MORE = { 1, 2, 5, 10, 0.5, 0.25 };

    std::vector<se::Row> MakeRows()
    {
        Rows r;
        const char* Q = "Quick cheats";
        r.Toggle("god", "God mode (squad)", Q);
        r.Toggle("noHunger", "No hunger", Q);
        r.Toggle("noEncumbrance", "No encumbrance", Q);
        r.Act("healSquad", "Heal squad", Q, { "Heal" });
        r.Act("addCats", "+10,000 cats", Q, { "Add" }, PERMANENT);
        r.Act("setCats", "Set cats", Q, { "Set" }, PERMANENT, "Amount=amount");

        const char* S = "Squad";
        r.Toggle("weatherImmune", "Weather immunity (squad)", S);
        r.Toggle("perfectStealth", "Perfect stealth (squad)", S);
        r.Toggle("weightless", "Weightless items (squad)", S);
        r.Toggle("infiniteSupplies", "Infinite consumables (squad)", S);
        r.List("xpSkill", "XP per skill", S, { "x1", "x2", "x5", "x10", "x50", "x100" },
            "The higher of this and Skill XP (squad) counts.").off = [] { Unset("xpSkill", 0); };
        r.Act("restoreLimbs", "Restore lost limbs", S, { "Restore" }, PERMANENT);
        r.Act("wakeUp", "Wake up squad", S, { "Wake up" });
        r.Act("fillHunger", "Fill hunger (squad)", S, { "Fill" });
        r.Act("clearBounties", "Clear bounties", S, { "Clear" }, PERMANENT);
        r.Act("freeSlaves", "Free slaves, remove shackles", S, { "Free" }, PERMANENT);
        r.Mult("squadSize", "Max squad size", S, { 0, 50, 100, 200 }, 0, "Off keeps the game's own limit.");

        const char* C = "Selected character";
        r.Act("maxSkills", "Max skills (selected)", C, { "Max" }, PERMANENT);
        r.List("skills", "Edit skills (selected)", C, { "-100", "-10", "-1", "+1", "+10", "+100" }, PERMANENT); // order: the mod's SKILL_STEPS
        r.Act("renameCharacter", "Rename character", C, { "Rename" }, PERMANENT, "Name=name");
        r.Act("renameSquad", "Rename squad", C, { "Rename" }, PERMANENT, "Name=name");
        r.Act("noHungerSelected", "No hunger: toggle selected", C, { "Toggle" });
        r.Act("teleport", "Teleport selected to camera", C, { "Teleport" });
        r.Act("clone", "Clone selected character", C, { "Clone" }, PERMANENT);
        r.Act("animalAge", "Animal: next age stage", C, { "Next" });
        r.Act("recruitSelected", "Recruit selected NPC", C, { "Recruit" }, PERMANENT);
        r.Act("recruitNewSquad", "Recruit selected, new squad", C, { "Recruit" }, PERMANENT);
        r.Act("knockOut", "Knock out selected", C, { "Knock out" });
        r.Act("removeLimbs", "Remove limbs (selected)", C, { "Remove" }, PERMANENT);
        r.Act("kill", "Kill selected NPC", C, { "Kill" });
        r.Act("restockTrader", "Restock selected trader", C, { "Restock" }, PERMANENT);
        r.Act("despawn", "Despawn selected NPC", C, { "Despawn" });

        const char* B = "Base and research";
        r.Toggle("instantResearch", "Instant research", B);
        r.Toggle("freeResearch", "Free research (no artifacts)", B);
        r.Act("learnBlueprints", "Learn all blueprints", B, { "Learn" }, PERMANENT);
        r.List("research", "Learn one research", B, { "Learn" }, PERMANENT);
        r.Toggle("freeConstruction", "Free construction (no materials)", B);
        r.Toggle("freePower", "Generators: full power, no fuel", B);
        r.Act("fillStorages", "Fill storages near camera", B, { "Fill" }, PERMANENT);
        r.Act("finishBuildings", "Finish buildings near camera", B, { "Finish" }, PERMANENT);
        r.Act("growFarms", "Grow farms near camera", B, { "Grow" }, PERMANENT);

        const char* G = "Balance";
        r.Mult("damage", "Damage (squad)", G, BOTH);
        r.Mult("damageTaken", "Damage taken (squad)", G, { 1, 0.5, 0.25, 0.1, 0, 2, 5, 10 });
        r.Mult("moveSpeed", "Move speed (squad)", G, { 1, 2, 5, 10, 0.5 }); // the mod stops at x10: faster breaks pathing
        r.Mult("xp", "Skill XP (squad)", G, { 1, 2, 5, 10, 50, 100, 0, 0.25, 0.5 });
        r.Mult("buildSpeed", "Construction speed", G, BOTH);
        r.Mult("productionSpeed", "Production speed", G, BOTH);
        r.Mult("researchSpeed", "Research speed", G, BOTH);
        r.Mult("bleeding", "Bleeding", G, { 1, 0.5, 0.25, 0.1, 0, 2, 5 });
        r.Mult("bloodRecovery", "Blood recovery", G, MORE);
        r.Mult("woundHealing", "Wound healing", G, MORE);
        r.Mult("knockoutTime", "Knockout time", G, SHORTER);
        r.Mult("starving", "Time until starving", G, MORE);
        r.Mult("itemPrices", "Item prices", G, { 1, 0.5, 0.25, 0.1, 2, 5, 10 }, 1, "Only items made while it is on (e.g. a trader restock). Permanent: those items keep their price in the save.");
        r.Mult("carryWeight", "Carry weight", G, MORE);
        r.Mult("prisonTime", "Prison time", G, SHORTER);
        r.List("presets", "Presets", G, { "Apply" }, "Sets every Balance row at once; Vanilla puts them all back to x1.");

        const char* W = "World and travel";
        r.List("travel", "Travel to town", W, { "Travel" });
        r.Act("revealTowns", "Reveal all towns", W, { "Reveal" }, PERMANENT);
        r.Mult("gameSpeed", "Game speed", W, { 1, 5, 10, 20 });
        r.Act("skipMorning", "Skip to morning (7:00)", W, { "Skip" });
        r.Act("skipNight", "Skip to night (21:00)", W, { "Skip" });
        r.Act("nextWeather", "Next weather here", W, { "Next" });
        r.Act("unlockDoors", "Unlock doors near camera", W, { "Unlock" }, PERMANENT);
        r.List("spots", "Saved spots (selected)", W, { "Save", "Go to" }, "Five spots, kept across saves (the mod's CheatMenu_spots.cfg). Nothing selected: the whole squad.");

        const char* E = "Experimental";
        const char* RISK = "Experimental: can break your save, back it up first.";
        r.Act("nextSeason", "Next season here", E, { "Next" }, RISK);
        r.Act("setHour", "Set time to hour", E, { "Set" }, RISK, "Hour=hour");
        r.Toggle("freezeTime", "Freeze time of day", E, RISK);
        r.Act("removeAllLimbs", "Remove every NPC's limbs", E, { "Remove" }, "Experimental. Permanent: stays in the save.");
        r.Act("takeOverTown", "Take over town of selected", E, { "Take over" }, "Experimental. Permanent: stays in the save.");
        r.Act("alarmOn", "Town alarm on (selected)", E, { "Raise" }, RISK);
        r.Act("alarmOff", "Town alarm off (selected)", E, { "Calm" }, RISK);
        r.Act("ruinBuildings", "Ruin buildings near camera", E, { "Ruin" }, "Experimental. Permanent: stays in the save.");
        r.Act("repairRuins", "Repair ruins near camera", E, { "Repair" }, "Experimental. Permanent: stays in the save.");

        const char* F = "Factions";
        r.Act("allyAll", "Ally with all factions", F, { "Ally" }, PERMANENT);
        r.List("factions", "Relations", F, { "+25", "-25" }, PERMANENT);

        const char* U = "Fun modes";
        r.Toggle("npcBeasts", "Every NPC is a 100-skill beast", U, "Permanent: the NPCs' new skills stay in the save.");
        r.Toggle("npcWeaklings", "Every NPC is a weakling", U, "Permanent: the NPCs' new skills stay in the save.");
        r.Toggle("npcInvincible", "Invincible NPCs", U);
        r.Toggle("npcFast", "Fast NPCs (x3 run speed)", U);
        r.Toggle("npcStrong", "Strong NPCs (x10 damage)", U);
        r.Act("randomSkills", "Random skills for every NPC", U, { "Randomize" }, PERMANENT);
        r.Toggle("chaos", "Chaos: random relations", U, "Permanent: the changed relations stay in the save.");
        r.Toggle("raids", "Raids: random squad every 3 min", U, "Permanent: the squads it spawns stay in the save.");
        r.Act("factionWar", "All factions at war", U, { "War" }, PERMANENT);
        r.Act("hatesYou", "Everyone hates you", U, { "Go" }, PERMANENT);
        r.Act("healNearby", "Heal everyone near camera", U, { "Heal" });
        r.Act("recruitNearby", "Recruit everyone near camera", U, { "Recruit" }, PERMANENT);
        r.Act("knockOutNearby", "Knock out everyone near camera", U, { "Knock out" });
        r.Act("killNearby", "Kill everyone near camera", U, { "Kill" });
        r.Act("removeLimbsNearby", "Remove limbs near camera", U, { "Remove" }, PERMANENT);

        r.List("items", "Spawn items (selected)", "Spawn items", { "Give 1", "Give 10" },
            "Permanent: the items stay in the save. Level 1-99 for armour, limbs and crossbows (empty: Prototype, level 5).", "Level (1-99)=level");
        r.List("weaponMaker", "Weapon manufacturer", "Spawn items", { "Select" },
            "The manufacturer Spawn weapons uses; marked (in use). Until you pick one: the first in the list.");
        r.List("weaponModel", "Weapon model", "Spawn items", { "Select" },
            "The model Spawn weapons uses, from the picked manufacturer; marked (in use). Until you pick one: the first in the list.");
        r.List("weapons", "Spawn weapons (selected)", "Spawn items", { "Give 1", "Give 10" },
            "Permanent: the items stay in the save. Uses the manufacturer and model picked above.");
        r.List("squads", "Spawn squad at camera", "Spawn squad", { "Spawn" }, "Permanent: the spawned squad stays in the save.");
        return r.all;
    }

    std::vector<se::Step> Steps()
    {
        return {
            { "cheats", { "*" }, [](const std::string& state) {
                // RE_Kenshi can load after trainer_start (auto-connect injects during the launcher dialog): check again
                // before the cheats DLL loads and then every 300 frames (a module list per frame costs too much). A hit
                // drops this step, so every row breaks and the cheats never run beside it (fail-closed).
                static unsigned frames = 0;
                if (frames++ % 300 == 0)
                    if (auto b = se::BlockedModuleLoaded(g_modules(), REFUSE))
                        throw std::runtime_error(Narrow(*b) + " is loaded (RE_Kenshi or the Cheat Menu plugin): cheats stopped");
                if (!g_loaded) { LoadCheats(); return; }
                if (state == "Running" && g_api.tick(*(const float*)(Base() + K_FRAMETIME)) != 0) // the frame time the game passes
                    throw std::runtime_error("the cheats' tick threw (see the cheats error line)");
            } },
        };
    }
}

#ifdef SE_TEST // Kenshi.Module.Test.dll only
std::optional<std::wstring> KenshiBlocked(const std::wstring& name) { return se::BlockedModuleLoaded({ name }, REFUSE); }

// The cheats step's first frame with RE_Kenshi in the module list: 0 when it threw naming the DLL and nothing loaded.
int KenshiBlockedLate()
{
    g_modules = [] { return std::vector<std::wstring>{ L"kenshi_x64.exe", L"OgreMain_x64.dll", L"RE_Kenshi.dll" }; };
    int result = 1; // did not throw
    try { Steps()[0].run("Starting"); }
    catch (const std::exception& e) { result = std::string(e.what()).find("RE_Kenshi.dll") == std::string::npos ? 2 : 0; }
    g_modules = se::LoadedModules;
    if (g_loaded || GetModuleHandleW(L"Kenshi.Cheats.dll")) result = 3;
    return result;
}

// Game speed's off untouched, then after a set: the kc_set calls a stand-in cheats API saw. 0 = none, then 5 and 1.
int KenshiSpeedOff()
{
    static std::vector<double> calls;
    calls.clear();
    g_api.set = [](const char* id, double v) { if (!strcmp(id, "gameSpeed")) calls.push_back(v); return 0; };
    g_loaded = true;
    auto rows = MakeRows();
    auto& speed = *std::find_if(rows.begin(), rows.end(), [](const se::Row& r) { return r.id == "kenshi.gameSpeed"; });
    speed.off();
    int result = calls.empty() ? 0 : 1;
    speed.run(5);
    speed.off();
    if (result == 0 && calls != std::vector<double>{ 5, 1 }) result = 2;
    g_loaded = false;
    g_api = {};
    return result;
}

// "stamp\tsize\n", then "name\trva\thex\n" for every site Identity() checks
std::string KenshiSites()
{
    auto hex = [](unsigned v) { char b[16]; sprintf_s(b, "%X", v); return std::string(b); };
    std::string out = hex(K_TIMESTAMP) + "\t" + hex(K_IMAGESIZE) + "\n";
    auto add = [&](const KSite* s, size_t count) {
        for (size_t i = 0; i < count; ++i)
        {
            out += std::string(s[i].name) + "\t" + hex(s[i].rva) + "\t";
            for (unsigned j = 0; j < s[i].n; ++j) { char b[4]; sprintf_s(b, "%02X", s[i].bytes[j]); out += b; }
            out += "\n";
        }
    };
    add(K_FUNCS, K_FUNC_COUNT);
    add(K_RAW, sizeof(K_RAW) / sizeof(K_RAW[0]));
    add(K_CHECKS, sizeof(K_CHECKS) / sizeof(K_CHECKS[0]));
    return out;
}

// A disconnect before the cheats DLL loaded: every row's off and read with g_loaded false (the DLL is never loaded
// here). Returns how many threw (SeHost would mark those rows broken).
int KenshiOffBeforeLoad()
{
    int threw = 0;
    for (auto& r : MakeRows())
        try { if (r.off) r.off(); if (r.read && r.read()) ++threw; }
        catch (...) { ++threw; }
    return threw;
}
#endif

// Used by trainer_start's first frame and by the test DLL's row table; touches no game data.
se::Game KenshiMake()
{
    se::Game g;
    g.name = "Kenshi";
    g.version = [] { return std::string("1.0.68"); }; // the stamp check let only that exe through
    g.state = State;
    g.rows = MakeRows();
    g.frame = Steps();
    return g;
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    static bool checked = false; // once hooked the sites differ: a second start goes straight to se::Start ("already running")
    if (!checked)
    {
        if (auto b = se::BlockedModuleLoaded(se::LoadedModules(), REFUSE))
        {
            se::Log("refused: " + Narrow(*b) + " is loaded (RE_Kenshi or the Cheat Menu plugin)");
            return 2;
        }
        std::string why = Identity(Base());
        if (!why.empty()) { se::Log("refused: " + why); return 2; }
        checked = true;
    }
    return se::Start(pipeName, KenshiMake, ResolveFrame, REFUSE);
}
