// KCD.Module (KCD2 first): Kingdom Come: Deliverance II rows on SeHost, injected after the game started; no -devmode, no mod.
// CryEngine (Warhorse fork) linked into Bin\Win64MasterMasterSteamPGO\WHGame.dll, no PDB, no Lua exports. Lua runs through the
// engine's own script system, the way the console runs a line that starts with '#':
//   the console = `this` of CXConsole::ExecuteDeferredCommands (hooked; checked by its vtable), its system = console+0x200,
//   script system = system->vtbl[+0x278](), ExecuteBuffer = script->vtbl[+0x30](buf, len, description, env=null)
//   (both read from CXConsole::ExecuteStringInternal's '#' branch, RVA 0x79ECBA in KCD2).
// Answers come back through the console: the Lua ends with System.ExecuteCommand("k78ret ..."), which reaches the
// console's virtual ExecuteString (vtbl +0x118, RVA 0x79EB88); the hook keeps that line and runs nothing.
// FRAME = CXConsole::Update (vtbl +0xF0, RVA 0x52F3FC), once a frame on the main thread; it runs the deferred commands.
#include "host.h"
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>

namespace
{
    struct Site { uint32_t rva; unsigned char bytes[16]; };
    struct Table
    {
        const char* name; const char* version;
        Site frame, execString, hashBranch, deferred;
        uint32_t consoleVtbl; // CXConsole's vtable RVA: the captured `this` must have it
        uint32_t getScript;   // ISystem vtable offset of GetIScriptSystem (hashBranch calls it)
        const char* prelude;  // Lua locals each chunk starts with: the game's names and helpers, from the Cheat Menus
    };

    // From the KCD2 Cheat Menu (cheat_menu.lua: MONEY, MONEY_UNIT 10, MAX_LEVEL, STATS, SKILLS, AddItem).
    constexpr const char* KCD2_LUA =
        "local MONEY, MAX = '5ef63059-322e-4e1b-abe8-926e100c770e', 30\n"
        "local STATS = { 'strength', 'agility', 'vitality', 'speech' }\n"
        "local SKILLS = { 'weapon_sword', 'heavy_weapons', 'marksmanship', 'weapon_shield', 'weapon_dagger', 'weapon_large', 'weapon_unarmed',"
        " 'defense', 'fencing', 'stealth', 'thievery', 'horse_riding', 'alchemy', 'cooking', 'craftsmanship', 'first_aid', 'drinking',"
        " 'survival', 'scholarship', 'houndmaster', 'bard' }\n"
        "local function AddItem(g, n) if not pcall(function() player.inventory:CreateItem(g, 1, n) end) then player.inventory:AddItem(ItemManager.CreateItem(g, 1, n)) end end\n";
    // From the KCD1 Cheat Menu (the same names; AddItem as the game's AddMoneyToInventory).
    constexpr const char* KCD1_LUA =
        "local MONEY, MAX = '5ef63059-322e-4e1b-abe8-926e100c770e', 20\n"
        "local STATS = { 'str', 'agi', 'vit', 'spc' }\n"
        "local SKILLS = { 'weapon_sword', 'weapon_axe', 'weapon_mace', 'weapon_bow', 'weapon_unarmed', 'defense', 'fencing', 'stealth',"
        " 'lockpicking', 'pickpocketing', 'horse_riding', 'alchemy', 'herbalism', 'drinking', 'hunter', 'reading', 'repairing', 'houndmaster' }\n"
        "local function AddItem(g, n) player.inventory:AddItem(ItemManager.CreateItem(g, 1, n)) end\n";

    // KCD2 1.5.x (WHGame.dll PE stamp 0x6A350E20, image size 0x5B2D000).
    constexpr Table KCD2{ "Kingdom Come: Deliverance II", "WHGame.dll stamp 6A350E20",
        { 0x52F3FC, { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0xB9, 0x00, 0x02, 0x00, 0x00, 0x00, 0x48, 0x8B } },
        { 0x79EB88, { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x55 } },
        { 0x79ECBA, { 0x48, 0x8B, 0x8F, 0x00, 0x02, 0x00, 0x00, 0x48, 0x8B, 0x01, 0xFF, 0x90, 0x78, 0x02, 0x00, 0x00 } },
        { 0x52EDDC, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x8B } },
        0x3DCF850, 0x278, KCD2_LUA };
    // KCD1 1.9.8 (Bin\Win64\WHGame.dll PE stamp 0x69CCD815, image size 0x39EB000): the same functions, other places
    constexpr Table KCD1{ "Kingdom Come: Deliverance", "WHGame.dll stamp 69CCD815",
        { 0x649AAC, { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0xB9, 0x00, 0x02, 0x00, 0x00, 0x00, 0x48, 0x8B } },
        { 0xEC6920, { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41, 0x56, 0x48, 0x8B } },
        { 0xEC6B5C, { 0x49, 0x8B, 0x8E, 0x00, 0x02, 0x00, 0x00, 0x48, 0x8B, 0x01, 0xFF, 0x90, 0x18, 0x02, 0x00, 0x00 } },
        { 0x649B0C, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x8B } },
        0x26968C8, 0x218, KCD1_LUA };

    const Table* T = nullptr;

    BYTE* Base() { return (BYTE*)GetModuleHandleW(L"WHGame.dll"); }

    bool Matches(BYTE* base, const Table& t)
    {
        auto nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
        for (auto* s : { &t.frame, &t.execString, &t.hashBranch, &t.deferred })
            if (s->rva + sizeof s->bytes > nt->OptionalHeader.SizeOfImage || memcmp(base + s->rva, s->bytes, sizeof s->bytes) != 0)
                return false;
        return true;
    }

    // picks T; "" when one table matches every site
    std::string Identity(BYTE* base)
    {
        if (!base) return "WHGame.dll is not loaded";
        for (auto* t : { &KCD2, &KCD1 })
            if (Matches(base, *t)) { T = t; return ""; }
        return "this version of Kingdom Come is not supported (WHGame.dll is not KCD2 1.5 or KCD1 1.9.8)";
    }

    // ---- Lua through the script system ----
    using GetScriptFn = void* (__fastcall*)(void*);
    using ExecBufFn = bool(__fastcall*)(void*, const char*, size_t, const char*, void*);
    using ExecStringFn = void(__fastcall*)(void*, const char*, bool, bool);

    void* VFn(void* obj, size_t off) { return (*(void***)obj)[off / 8]; }

    // The console object: no global for gEnv could be confirmed offline (no PDB, the candidates were wrong at run time), so
    // it is taken from the call itself. CXConsole::Update calls ExecuteDeferredCommands(this) every frame (a direct call;
    // Update keeps nothing in volatile registers across it, checked in both builds), and a plain hook there records `this`.
    void* console = nullptr;
    using DeferredFn = void(__fastcall*)(void*);
    DeferredFn deferredOrig = nullptr;
    void __fastcall DeferredHook(void* c)
    {
        if (!console && *(BYTE**)c == Base() + T->consoleVtbl) console = c;
        deferredOrig(c);
    }
    void* ScriptSystem()
    {
        if (!console) return nullptr;
        void* system = *(void**)((BYTE*)console + 0x200);
        return ((GetScriptFn)VFn(system, T->getScript))(system);
    }
    ExecStringFn execOrig = nullptr;
    bool capturing = false, got = false;
    std::string reply;

    void __fastcall ExecStringHook(void* console, const char* cmd, bool silent, bool defer)
    {
        if (capturing && cmd && strncmp(cmd, "k78ret ", 7) == 0) { reply = cmd + 7; got = true; return; }
        execOrig(console, cmd, silent, defer);
    }

    struct Answer { bool ok; std::string text; };

    // Runs a Lua chunk body on the main thread; its `return x` comes back as text. ok=false: it did not compile,
    // raised an error (text = the message) or the answer never came.
    Answer Lua(const std::string& body)
    {
        void* ss = ScriptSystem();
        if (!ss) return { false, "the script system is not up yet" };
        std::string buf = std::string(T->prelude) + "local k78ok, k78r = pcall(function()\n" + body +
            "\nend)\nSystem.ExecuteCommand('k78ret ' .. (k78ok and '1' or '0') .. (k78r == nil and '' or tostring(k78r)))";
        capturing = true; got = false; reply.clear();
        bool ran = ((ExecBufFn)VFn(ss, 0x30))(ss, buf.c_str(), buf.size(), "k78", nullptr);
        capturing = false;
        if (!got) return { false, ran ? "no answer from the game" : "the Lua did not compile" };
        return { reply.size() && reply[0] == '1', reply.substr(1) };
    }

    bool hooked = false;
    void Hook()
    {
        if (hooked) return;
        static int tries = 0;
        if (!deferredOrig && !se::Detour(Base() + T->deferred.rva, (void*)&DeferredHook, (void**)&deferredOrig)) throw std::runtime_error("deferred hook failed");
        if (!console)
        {
            if (++tries > 600) throw std::runtime_error("the game's console was not found");
            return;
        }
        if (!se::Detour(Base() + T->execString.rva, (void*)&ExecStringHook, (void**)&execOrig)) throw std::runtime_error("console hook failed");
        hooked = true;
        auto a = Lua("return 'lua ok'");
        se::Log("console hook on, test: " + std::string(a.ok ? "ok " : "failed ") + a.text);
    }

    // ---- state ----
    // KCD1 runs a real world behind its main menu (player, soul, sv_map, CryAction.IsGameStarted() all look loaded;
    // probed 2026-11-21), but there the camera is far from the stand-in player (279 m at KCD1's menu, 1 m in a save).
    constexpr const char* IN_WORLD =
        "if not (player and player.soul) or (Game.IsLoadingEngineSaveGame and Game.IsLoadingEngineSaveGame()) then return 'no' end\n"
        "local p, c = player:GetWorldPos(), System.GetViewCameraPos()\n"
        "local d = math.floor(math.sqrt((p.x - c.x)^2 + (p.y - c.y)^2 + (p.z - c.z)^2))\n"
        "return (d < 50 and 'yes ' or 'far ') .. d";
    int sinceCheck = 1000;
    bool inWorld = false;
    void CheckWorld()
    {
        if (++sinceCheck < 60) return;
        sinceCheck = 0;
        auto a = Lua(IN_WORLD);
        bool now = a.ok && a.text.rfind("yes", 0) == 0;
        if (now != inWorld) se::Log(std::string("world ") + (now ? "loaded" : "gone") + " (" + a.text + ")");
        inWorld = now;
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

    // Runs a chunk for a row: a Lua error is the row's error text (bad state, not a broken row).
    std::string Run(const std::string& body)
    {
        auto a = Lua(body);
        if (!a.ok) throw se::InputError(a.text.empty() ? "failed" : a.text);
        return a.text.empty() ? std::string("Done.") : a.text;
    }

    se::Row Act(const char* id, const char* label, const char* tab, const char* hint, std::function<std::string(double, const std::map<std::string, std::string>&)> fn, const char* desc = "")
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Action;
        if (hint) r.argsHint = hint;
        r.act = [fn](double verb, const std::string& args, const std::string&) { return fn(verb, Fields(args)); };
        return r;
    }

    // A toggle that runs its Lua every 30 frames while on (the host calls run each frame); nothing to undo when off.
    // A Lua error (a load or cutscene starting between two world checks) is logged once and tried again next time: thrown,
    // it would mark the row broken for the rest of the session.
    se::Row Keep(const char* id, const char* label, const char* lua, const char* desc)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = "Player"; r.desc = desc; r.kind = se::Toggle;
        auto n = std::make_shared<int>(0);
        auto last = std::make_shared<std::string>();
        r.run = [n, last, id, lua](double)
        {
            if (--*n > 0) return;
            *n = 30;
            auto a = Lua(lua);
            if (!a.ok && a.text != *last) se::Log(std::string(id) + ": " + a.text);
            *last = a.ok ? "" : a.text;
        };
        return r;
    }

    constexpr const char* TIME =
        "local h = Calendar.GetWorldTime() % 86400 / 3600\n"
        "return string.format('Time: %02d:%02d, day %d', math.floor(h), math.floor((h % 1) * 60), math.floor(Calendar.GetWorldTime() / 86400) + 1)";

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> rows;
        rows.push_back(Keep("kcd.health", "Keep health full", "player.soul:SetState('health', 100)",
            "Sets health back to full twice a second. Not true invulnerability: a big enough hit still kills."));
        // KCD2's stamina can go above 100 (perks, buffs): refill to the highest value seen
        rows.push_back(Keep("kcd.stamina", "Infinite stamina",
            "local s = player.soul:GetState('stamina') K78_STAMINA = math.max(K78_STAMINA or 100, s)\n"
            "if s < K78_STAMINA then player.soul:SetState('stamina', K78_STAMINA) end", "Refills stamina twice a second."));
        rows.push_back(Keep("kcd.needs", "No hunger or tiredness",
            "player.soul:SetState('hunger', 100) player.soul:SetState('exhaust', 100)", "Keeps nourishment and energy full."));
        rows.push_back(Act("kcd.heal", "Heal", "Player", nullptr, [](double, auto&) {
            return Run("for _, s in ipairs({ 'health', 'stamina', 'hunger', 'exhaust' }) do player.soul:SetState(s, 100) end return 'Healed.'"); },
            "Health, stamina, nourishment and energy to full, as the Cheat Menu's Heal."));
        rows.push_back(Act("kcd.money", "Add groschen", "Player", "Groschen=n", [](double, auto& f) {
            long long n = Int(f, "n", 1, 10000000);
            return Run("AddItem(MONEY, " + std::to_string(n * 10) + ")\n"
                "local ok, m = pcall(function() return player.inventory:GetCountOfClass(MONEY) end)\n"
                "return 'Added " + std::to_string(n) + " groschen.' .. (ok and m and (' You have ' .. math.floor(m / 10) .. '.') or '')"); }));
        auto stats = Act("kcd.stats", "Stats", "Character", nullptr, [](double verb, auto&) {
            return Run(std::string("local up = ") + (verb == 1 ? "MAX" : "1") + "\n"
                "local t = {} for _, s in ipairs(STATS) do local cur = player.soul:GetStatLevel(s) local to = math.min(MAX, (up == MAX) and MAX or cur + 1)\n"
                "if to > cur then player.soul:AdvanceToStatLevel(s, to) end t[#t + 1] = s .. ' ' .. math.floor(player.soul:GetStatLevel(s)) end\n"
                "return table.concat(t, ', ')"); }, "Strength, agility, vitality and speech; levels never go down.");
        stats.verbs = { "All +1", "All max" };
        rows.push_back(stats);
        auto skills = Act("kcd.skills", "Skills", "Character", nullptr, [](double verb, auto&) {
            return Run(std::string("local up = ") + (verb == 1 ? "MAX" : "1") + "\n"
                "local n = 0 for _, s in ipairs(SKILLS) do local cur = player.soul:GetSkillLevel(s) local to = math.min(MAX, (up == MAX) and MAX or cur + 1)\n"
                "if to > cur then player.soul:AdvanceToSkillLevel(s, to) n = n + 1 end end\n"
                "return n .. ' skills raised.'"); }, "Every skill on the character sheet; levels never go down.");
        skills.verbs = { "All +1", "All max" };
        rows.push_back(skills);
        rows.push_back(Act("kcd.skip", "Skip hours", "World", "Hours=n", [](double, auto& f) {
            return Run("Calendar.SetWorldTime(Calendar.GetWorldTime() + " + std::to_string(Int(f, "n", 1, 240)) + " * 3600)\n" + TIME); }));
        // forward to the next hh:00, never backwards (the KCD1 Cheat Menu's SetHour, after the game's TimeUtils forwardTime)
        rows.push_back(Act("kcd.hour", "Set hour", "World", "Hour=n", [](double, auto& f) {
            return Run("local now = Calendar.GetWorldTime() local wait = (" + std::to_string(Int(f, "n", 0, 23)) + " * 3600 - now % 86400) % 86400\n"
                "if wait < 60 then wait = wait + 86400 end Calendar.SetWorldTime(now + wait)\n"
                "if XGenAIModule and XGenAIModule.SendMessageToEntity then pcall(XGenAIModule.SendMessageToEntity, player.this.id, 'timekeeper:recalculate', '') end\n" + TIME); },
            "Waits forward to that hour; a full day when it is that hour already."));
        se::Row c;
        c.id = "kcd.lua"; c.label = "Lua"; c.tab = "Debug"; c.kind = se::Action; c.argsHint = "Lua=name";
        c.desc = "Runs a Lua chunk in the game's script system; `return x` shows x.";
        c.act = [](double, const std::string& args, const std::string&) { return Run(args.rfind("name=", 0) == 0 ? args.substr(5) : Fields(args)["name"]); };
        rows.push_back(c);
        return rows;
    }

    std::string State() { return hooked && inWorld ? "Running" : "Main menu or loading"; }
    const se::Refuse REFUSE = { { L"*" }, {} };
    void* ResolveFrame() { return Base() + T->frame.rva; }
}

se::Game KcdMake()
{
    se::Game g;
    g.name = T ? T->name : "Kingdom Come"; // T is null only in the test DLL (rows without a game)
    g.version = [] { return std::string(T->version); };
    g.state = State;
    g.rows = MakeRows();
    g.frame = { { "console", { "*" }, [](const std::string&) { Hook(); } },
                { "world", {}, [](const std::string&) { if (hooked) CheckWorld(); } } };
    return g;
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    static bool checked = false;
    if (!checked)
    {
        std::string why = Identity(Base());
        if (!why.empty()) { se::Log("refused: " + why); return 2; }
        checked = true;
    }
    return se::Start(pipeName, KcdMake, ResolveFrame, REFUSE);
}
