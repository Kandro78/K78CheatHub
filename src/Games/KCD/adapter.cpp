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
#include <sstream>
#include "data.inl"
#include "lua.inl"

#ifdef SE_TEST
std::vector<std::string>& KcdTestChunks() { static std::vector<std::string> c; return c; } // every chunk a row would run
#endif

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
        "local K2, MONEY, MAX = true, '5ef63059-322e-4e1b-abe8-926e100c770e', 30\n"
        "local STATS = { 'strength', 'agility', 'vitality', 'speech' }\n"
        "local SKILLS = { 'weapon_sword', 'heavy_weapons', 'marksmanship', 'weapon_shield', 'weapon_dagger', 'weapon_large', 'weapon_unarmed',"
        " 'defense', 'fencing', 'stealth', 'thievery', 'horse_riding', 'alchemy', 'cooking', 'craftsmanship', 'first_aid', 'drinking',"
        " 'survival', 'scholarship', 'houndmaster', 'bard' }\n"
        "local function AddItem(g, n) if not pcall(function() player.inventory:CreateItem(g, 1, n) end) then player.inventory:AddItem(ItemManager.CreateItem(g, 1, n)) end end\n";
    // From the KCD1 Cheat Menu (the same names; AddItem as the game's AddMoneyToInventory).
    constexpr const char* KCD1_LUA =
        "local K2, MONEY, MAX = false, '5ef63059-322e-4e1b-abe8-926e100c770e', 20\n"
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
#ifndef SE_TEST
        void* ss = ScriptSystem();
        if (!ss) return { false, "the script system is not up yet" };
#endif
        std::string buf = std::string(T->prelude) + "local k78ok, k78r = pcall(function()\n" + body +
            "\nend)\nSystem.ExecuteCommand('k78ret ' .. (k78ok and '1' or '0') .. (k78r == nil and '' or tostring(k78r)))";
#ifdef SE_TEST
        KcdTestChunks().push_back(buf);
        return { true, "" };
#else
        capturing = true; got = false; reply.clear();
        bool ran = ((ExecBufFn)VFn(ss, 0x30))(ss, buf.c_str(), buf.size(), "k78", nullptr);
        capturing = false;
        if (!got) return { false, ran ? "no answer from the game" : "the Lua did not compile" };
        return { reply.size() && reply[0] == '1', reply.substr(1) };
#endif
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
        "if d < 50 and not K2 and K78_Rain and K78_Rain.target then pcall(K78_Rain.apply, K78_Rain, K78_Rain.target) end\n"
        "return (d < 50 and 'yes ' or 'far ') .. d";
    constexpr int worldInterval = 60;
    int sinceCheck = worldInterval;
    bool inWorld = false;
    void CheckWorld()
    {
        if (!se::Connected())
        {
            // Action buttons have no toggle-off callback. Release our override once on disconnect.
            if (sinceCheck != worldInterval && T == &KCD1)
                Lua("if K78_Rain and K78_Rain.target then K78_Rain:apply(nil) end");
            sinceCheck = worldInterval;
            return;
        }
        if (++sinceCheck < worldInterval) return;
        sinceCheck = 0;
        auto a = Lua(IN_WORLD);
        bool now = a.ok && a.text.rfind("yes", 0) == 0;
        if (now != inWorld) se::Log(std::string("world ") + (now ? "loaded" : "gone") + " (" + a.text + ")");
        inWorld = now;
    }

    using se::Fields;
    using se::Int;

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

    // after a time jump: the game's quest timers take in the new hour, as its own forwardTime does (TimeUtils.lua)
    const std::string RECALC = "if XGenAIModule and XGenAIModule.SendMessageToEntity then pcall(XGenAIModule.SendMessageToEntity, player.this.id, 'timekeeper:recalculate', '') end\n";
    constexpr const char* TIME =
        "local h = Calendar.GetWorldTime() % 86400 / 3600\n"
        "return string.format('Time: %02d:%02d, day %d', math.floor(h), math.floor((h % 1) * 60), math.floor(Calendar.GetWorldTime() / 86400) + 1)";

    // ---- rows from the Cheat Menus that need nothing from the mods' paks (lua.inl, data.inl) ----
    bool Is1() { return T == &KCD1; }
    bool Is2() { return T == &KCD2; }
    // the test DLL has no game (T null): it lists both games' rows

    std::string RunK(const std::string& body) { return Run(std::string(LIB_A) + LIB_B + LIB_C + body); }

    using Named = std::vector<std::pair<std::string, std::string>>; // label, Lua

    // Buttons that each run one fixed chunk.
    se::Row Buttons(const char* id, const char* label, const char* tab, Named verbs, const char* desc)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Action;
        std::vector<std::string> lua;
        for (auto& v : verbs) { r.verbs.push_back(v.first); lua.push_back(v.second); }
        r.act = [lua](double verb, const std::string&, const std::string&) { return RunK(lua[verb >= 0 && (size_t)verb < lua.size() ? (size_t)verb : 0]); };
        return r;
    }

    // A pick list of fixed chunks: options "Label=index", the index picks the chunk (never sent as code).
    se::Row Pick(const char* id, const char* label, const char* tab, const char* verb, Named items, const char* desc)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Action; r.verbs = { verb };
        std::vector<std::string> lua;
        for (auto& i : items) { r.options.push_back(i.first + "=" + std::to_string(lua.size())); lua.push_back(i.second); }
        r.act = [lua](double, const std::string& args, const std::string&) {
            char* end = nullptr;
            unsigned long i = strtoul(args.c_str(), &end, 10);
            if (args.empty() || *end || i >= lua.size()) throw se::InputError("pick an entry");
            return RunK(lua[i]);
        };
        return r;
    }

    // Keep with a tab and a chunk that undoes it when the toggle goes off.
    se::Row Hold(const char* id, const char* label, const char* tab, const char* lua, const char* offLua, const char* desc)
    {
        se::Row r = Keep(id, label, lua, desc);
        r.tab = tab;
        if (offLua) r.off = [offLua] { Lua(offLua); };
        return r;
    }

    std::string Bundle(std::initializer_list<const char*> entries)
    {
        std::string s = "return K.bundle({ ";
        for (auto e : entries) s += std::string("{ ") + e + " }, ";
        return s + "})";
    }

    // KCD2: items other mods add { guid, name }, read from their tables once per game start (tables can't change later).
    std::vector<std::pair<std::string, std::string>> modItems;
    bool modItemsRead = false;
    void ReadModItems()
    {
        if (Is1() || modItemsRead) return;
        auto a = Lua(std::string(GAME_ITEM_TABLES) + "\n" + LIB_MODITEMS);
        if (!a.ok) { se::Log("mod items: " + a.text); return; }
        modItemsRead = true;
        std::istringstream in(a.text);
        for (std::string line; std::getline(in, line);)
        {
            auto bar = line.find('|');
            // the guid goes into Lua later, and this one comes from a mod's file
            if (bar != 36 || line.find_first_not_of("0123456789abcdefABCDEF-") != bar) continue;
            modItems.push_back({ line.substr(0, bar), line.substr(bar + 1) });
        }
        if (!modItems.empty()) se::Log("mod items: " + std::to_string(modItems.size()));
    }

    const KItem* FindItem(const std::string& guid)
    {
        if (!Is1()) for (auto& i : ITEMS_KCD2) if (guid == i.guid) return &i;
        if (!Is2()) for (auto& i : ITEMS_KCD1) if (guid == i.guid) return &i;
        return nullptr;
    }

    constexpr const char* NIGHTHAWK = "'fa2ad41e-5701-4fe7-8630-5cee49eb304f'"; // KCD1 potion_nighthawk, lasts 10 minutes

    void MoreRows(std::vector<se::Row>& rows)
    {
        const bool k1 = !Is2(), k2 = !Is1();

        rows.push_back(Buttons("kcd.cure", "Cure everything", "Player", { { "Cure", "return K.cure()" } },
            "Bleeding, injuries, poison, food poisoning, drunkenness, hangover and overeating."));
        rows.push_back(Buttons("kcd.wash", "Wash", "Player", { { "Wash", "return K.wash()" } }, "Dirt and blood off Henry and his clothes, as a bath does."));
        if (k2)
        {
            // weapons only hit the parts of Henry's skeleton that have these collision bits; a change of clothes sets them again.
            // The same call as the Cheat Menu's "Can't Be Hit". No K.* here: a switch runs without lua.inl.
            static const std::string bits = "for i = 0, 40 do player:SetCharacterPhysicParams(0, '', PHYSICPARAM_PART_FLAGS, "
                "{ partId = i, flags_mask = 65535, flags_collider_mask = 0, flags_collider = 0, flags = ";
            static const std::string on = bits + "0 }) end", off = bits + "65535 }) end";
            rows.push_back(Hold("kcd.nohit", "Can't be hit", "Player", on.c_str(), off.c_str(),
                "Enemies still fight Henry, but their blows pass through him."));
        }
        rows.push_back(Hold("kcd.reading", "Unlimited reading", "Player",
            "pcall(player.soul.RemoveAllBuffsByGuid, player.soul, '943bb91d-52a2-42e9-bbd5-66cf48179224')", nullptr,
            "Removes the game's \"read enough for today\" limit twice a second."));
        if (k1)
        {
            static const std::string on = std::string("K78_NV = (K78_NV or 0) + 1 if K78_NV % 60 == 1 then local s = player.soul\n"
                "pcall(s.RemoveAllBuffsByGuid, s, ") + NIGHTHAWK + ") s:AddBuff(" + NIGHTHAWK + ") end";
            static const std::string off = std::string("K78_NV = 0 pcall(player.soul.RemoveAllBuffsByGuid, player.soul, ") + NIGHTHAWK + ")";
            rows.push_back(Hold("kcd.night", "Night vision", "Player", on.c_str(), off.c_str(),
                "KCD1 only: the Nighthawk potion's effect, renewed while on."));
        }
        rows.push_back(Buttons("kcd.save", "Save now", "Player", { { "Save", "Game.SaveGameViaResting() return 'Saved.'" } },
            "Saves without Saviour Schnapps, the way sleeping in a bed does."));
        rows.push_back(Buttons("kcd.spot", "Marked spot", "Player", {
            { "Mark", "local p = player:GetWorldPos() K78_MARK = { x = p.x, y = p.y, z = p.z } return string.format('Spot marked (%.0f, %.0f).', p.x, p.y)" },
            { "Return", "if not K78_MARK then return 'No spot marked yet.' end K.tp(K78_MARK.x, K78_MARK.y, K78_MARK.z) return 'Back at the marked spot.'" } },
            "Mark where you stand and jump back to it later. The mark is forgotten when the game closes."));
        rows.push_back(Buttons("kcd.forgive", "Forgive crimes", "Player", { { "Forgive", "return K.forgive()" } },
            "KCD2: what the church's indulgence box does, and brand, pillory and beating effects removed. "
            "KCD1: wanted levels and the towns' anger cleared, jail penalties removed; guards who saw the crime may still remember it."));
        rows.push_back(Buttons("kcd.reputation", "Reputation", "Player", { { "Best", "return K.repBest()" }, { "Status", "return K.repStatus()" } },
            "Best makes the townsfolk of this region like you; Status shows the lowest and average value."));

        rows.push_back(Buttons("kcd.looks", "Hair and beard", "Character", { { "Next hairstyle", "return K.style(true)" }, { "Next beard", "return K.style(false)" } },
            "Steps through the barber's styles."));
        {
            Named perks;
            if (k2)
            {
                const std::string all = std::string("{ ") + PERKS_KCD2 + " }";
                perks = {
                    { "Unlock all perks", "return 'Perks unlocked: ' .. K.addPerks(" + all + ") .. '.'" },
                    { "Learn all recipes", std::string("return 'Recipes learned: ' .. K.addPerks({ ") + RECIPES_KCD2 + " }) .. '.'" },
                    { "Learn all combos", std::string("return 'Combos learned: ' .. K.addPerks({ ") + COMBOS_KCD2 + " }) .. '.'" },
                    { "Skill XP of all books", std::string("local n = 0 for skill, xp in pairs({ ") + BOOKS_KCD2 + " }) do player.soul:AddSkillXP(skill, xp) n = n + 1 end\n"
                        "return 'Book XP added to ' .. n .. ' skills.'" },
                    { "Reset perks", "return 'Perks removed: ' .. K.removePerks(" + all + ") .. '.'" },
                    { "Remove Hardcore perks", "return 'Perks removed: ' .. K.removePerks({ '568ac26e-276e-41e2-9863-cc4666503b89', '6212b0b4-35db-4919-bfcb-f383156c62e1',"
                        " '677e91f4-e4fc-4487-b69d-dcd44482c573', '740ff3bd-a154-477e-a53d-14e2de2d8ea5', '7ce6444f-78ab-454c-b008-cdf981b4df4b',"
                        " 'a126227b-a4b3-4a39-83db-e32d92ee5981', 'ba5379ad-a1f2-436f-af2e-df25af7c4fb5', 'd71dc3ef-fea8-4a2d-af2e-39ff44e421c9',"
                        " 'db8fd28b-4faa-455d-b99a-3040e16ff3bc', 'e0346fbc-1ba6-40c2-91dc-b88a186d5ec2' }) .. '.'" } };
            }
            else
                perks = {
                    // Revenant and Thickblooded have a normal and a Hardcore twin: only the save's own
                    { "Unlock all perks", std::string("local ok, hc = pcall(player.soul.HasPerk, player.soul, '01c3b32a-5751-4c98-b6ab-258d02370382', false)\n"
                        "local mode = (ok and hc) and { '305dd4f2-6923-42cb-a14d-2af07dff2863', 'f1f439cd-7636-4060-8a8b-233153f7f685' }"
                        " or { '170757df-5808-4ca4-b710-f646a823ed13', 'c85ac0b2-c7b9-49d1-9c82-267d8127fd33' }\n"
                        "return 'Perks unlocked: ' .. (K.addPerks({ ") + PERKS_KCD1 + " }) + K.addPerks(mode)) .. '.'" },
                    { "Learn all combos", std::string("return 'Combos learned: ' .. K.addPerks({ ") + COMBOS_KCD1 + " }) .. '.'" },
                    { "Learn to read", "if player.soul:GetSkillLevel('reading') >= 2 then return 'You can already read.' end\n"
                        "player.soul:AdvanceToSkillLevel('reading', 2) return 'You can read now.'" },
                    { "Learn all recipes", "return K.recipes()" },
                    { "Skill XP of all books", "local n = 0 for _, s in ipairs({ 'alchemy', 'drinking', 'herbalism', 'horse_riding', 'hunter', 'lockpicking', 'pickpocketing',"
                        " 'reading', 'repairing', 'stealth' }) do player.soul:AddSkillXP(s, 1120) n = n + 1 end\nreturn 'Book XP added to ' .. n .. ' skills.'" }, // document_required_skill.xml
                    // no count: HasPerk can't tell which ones Henry has
                    { "Reset perks", std::string("for _, g in ipairs({ ") + PERKS_KCD1 + " '305dd4f2-6923-42cb-a14d-2af07dff2863', 'f1f439cd-7636-4060-8a8b-233153f7f685',"
                        " '170757df-5808-4ca4-b710-f646a823ed13', 'c85ac0b2-c7b9-49d1-9c82-267d8127fd33' }) do\n"
                        "pcall(player.soul.RemovePerk, player.soul, g) if K78_PERKS then K78_PERKS[g] = nil end end return 'Perks removed.'" },
                    { "Remove Hardcore perks", "for _, g in ipairs({ '37433f7b-9c2e-48e2-bce7-af8d34b403c8', '5ef31fc4-244e-40ac-b088-03e5730ff5c1',"
                        " '6402905d-6cfa-4666-80bf-2a70b0b82bd1', 'aa725966-98eb-4db2-8cd5-ad3d43b13f14', 'b59a2f39-faf4-4a1d-88c2-c059dadc6abb',"
                        " 'b9aa28f1-ccbb-4c0c-9718-c218f01d749b', 'ce2fe289-4c26-45c0-803b-32627d288765', 'd2105041-120b-4c06-8e61-1948a5fdf65d',"
                        " 'fbedb426-410c-4614-952a-1086b6f6554f' }) do pcall(player.soul.RemovePerk, player.soul, g) end return 'Perks removed.'" } };
            rows.push_back(Pick("kcd.perks", "Perks and knowledge", "Character", "Do", perks, "Perks are saved with the game."));
        }

        {
            Named packs;
            if (k2)
                packs = {
                    { "Saviour Schnapps x5", Bundle({ "'928463d9-e21a-4f7c-b5d3-8378ed375cd1', 5" }) },
                    { "Lockpicks x20", Bundle({ "'8d76f58e-a521-4205-a7e8-9ac077eee5f0', 20" }) },
                    { "Arrows x100", Bundle({ "'ad6f0f01-aec4-44d1-982c-1210eb01b74a', 100, true" }) },
                    { "Repair kits x5 each", Bundle({ "'c707733a-c0a7-4f02-b684-9392b0b15b83', 5", "'167eb312-0e9d-4c2f-8ce3-56c32f5a84cb', 5",
                        "'9f7a0c0a-6458-4622-9cc5-2f4dd4898b50', 5", "'85310d06-2845-46ee-be8f-295503b35035', 5", "'87912053-8c20-4bee-9bb2-dbc3961e94ea', 5" }) },
                    { "Potions x5 each (Marigold, Digestive, Painkiller, Aqua Vitalis)", Bundle({ "'c7022225-70b4-4bde-afe0-1d42763a2ecd', 5",
                        "'e3023c6f-1293-49f1-8cd4-21cac3e3f604', 5", "'b6456b1c-ba84-4b3a-ba5b-47c388d3befb', 5", "'dec304dc-47f4-4bb2-8e4c-1c0a30203b6e', 5" }) },
                    { "Best weapons", Bundle({ "'204c1852-dd30-42ae-9317-bc3123a3e301'", "'366c6d07-8d42-460e-a66b-d6167f08e531'", "'8cfad378-f16e-418f-b8a7-2a23ae724932'",
                        "'214ffcdd-a7a7-4b7a-b484-f60c8d00b39b'", "'77262956-daee-4a0e-9035-517569f18ef4'", "'ad6f0f01-aec4-44d1-982c-1210eb01b74a', 100, true" }) },
                    { "Full plate armour", Bundle({ "'03ecf014-f5c4-4eaa-bb64-4a993ada4f0b'", "'0b383bf7-a67b-4caa-9db8-501ed8d6aa9f'", "'0f9950c7-cf30-4ab3-a8f1-08d9e2bc1351'",
                        "'34249f9e-e0b2-4bd2-a462-770dacda5833'", "'2c501caf-4279-4bdf-82ea-9ba4bfaa4677'", "'1b214a97-8aa8-4892-bcd0-461b12b34258'",
                        "'11b0fbff-28b9-409c-81ee-c9b5eda50921'", "'09ae6cbc-77d1-4686-801e-871b49440d7d'", "'078e439b-1a5b-40ca-b009-d4abf6fcf810'",
                        "'1972ac07-f8e1-41f0-9fb4-cf115b0088ec'", "'03523eb8-1db0-4e14-b76c-14877cc8fae8'" }) } };
            else
                packs = {
                    { "Saviour Schnapps x5", Bundle({ "'928463d9-e21a-4f7c-b5d3-8378ed375cd1', 5" }) },
                    { "Lockpicks x20", Bundle({ "'8d76f58e-a521-4205-a7e8-9ac077eee5f0', 20" }) },
                    { "Arrows x100", Bundle({ "'ad6f0f01-aec4-44d1-982c-1210eb01b74a', 100, true" }) },
                    { "Repair kits x5 each", Bundle({ "'c707733a-c0a7-4f02-b684-9392b0b15b83', 5", "'167eb312-0e9d-4c2f-8ce3-56c32f5a84cb', 5",
                        "'9f7a0c0a-6458-4622-9cc5-2f4dd4898b50', 5", "'85310d06-2845-46ee-be8f-295503b35035', 5" }) },
                    { "Potions x3 each (all 11)", Bundle({ "'b38c34b7-6016-4f64-9ba2-65e1ce31d4a1', 3", "'850d28d9-9d0a-4b2e-9feb-e6c48c5f1aad', 3",
                        "'567fc1b1-1424-4784-9da8-5104e2e7354d', 3", "'8b713d0c-9a04-4354-a53f-ffd384057fa6', 3", "'3157d51d-7461-4fdc-9601-93bd5ed42156', 3",
                        "'ab25a50a-7836-47a9-acb2-5fd93684b8c5', 3", "'6b955a9b-d8de-492c-a53e-a052fab4ff0a', 3", "'73ff1fde-ec8b-41e9-95e3-b5938c715bf1', 3",
                        "'34d9f446-e5a7-4af4-858a-e96473de814f', 3", "'2b24a290-ec3c-454c-901e-fea76aa76d74', 3", "'eca88106-4bab-4419-8772-4450739c193c', 3" }) },
                    { "Best weapons", Bundle({ "'db0725ac-c0e0-41db-b7a6-2887c57df612'", "'c316062a-5633-4e1e-bea3-f226717c0258'", "'e16b0af6-fb6a-43e2-9a9c-1b8c227e64b8'",
                        "'d5ca8f35-28ec-4bf3-b042-7c97ce4c4f14'", "'9bafcc7f-3931-4cc4-89ce-8f6ab205dfa8'", "'ad6f0f01-aec4-44d1-982c-1210eb01b74a', 100, true" }) },
                    { "Full plate armour", Bundle({ "'421f173c-99b2-f030-cedd-0ba2a25270ac'", "'4fbc8b16-6e58-af4e-8b95-59963da5ef96'", "'40edf98e-f577-4192-67cd-4f1776d14ea4'",
                        "'401ad7c8-4a34-0ef9-7117-9e4ce2044e9a'", "'401179d4-8a48-cc9a-ceac-eeaf7eb7b099'", "'42ed6b9c-19c5-0b8c-5feb-bfe0d7001997'",
                        "'42683028-2e61-4360-9f71-0ac198ca33a7'", "'4dc120cc-1a9c-aaf4-939a-c843e2ea2394'", "'44135951-cf1c-f2fd-15f0-0f0ea223a584'",
                        "'4a0dd944-824b-e3ed-620a-2d51d6732ba9'" }) } };
            rows.push_back(Pick("kcd.packs", "Add an item pack", "Items", "Add", packs, "The Cheat Menu's bundles."));
        }
        se::Row items;
        items.id = "kcd.items"; items.label = "Give item"; items.tab = "Items"; items.kind = se::List;
        items.desc = "The Cheat Menu's item browser as one list; the filter box searches.";
        items.verbs = { "Give 1", "Give 10" };
        items.entries = [](const std::string&) {
            std::vector<se::Entry> e;
            auto add = [&e](const KItem& i) { e.push_back({ i.guid, std::string(i.name) + "  (" + i.cat + ")" }); };
            if (!Is1()) for (auto& i : ITEMS_KCD2) add(i);
            if (Is1()) for (auto& i : ITEMS_KCD1) add(i);
            ReadModItems();
            for (auto& i : modItems) e.push_back({ i.first, i.second + "  (Mods)" });
            return e;
        };
        items.act = [](double verb, const std::string&, const std::string& key) {
            std::string name; // the key goes into Lua: only a guid from the lists
            if (auto* i = FindItem(key)) name = i->name;
            for (auto& i : modItems) if (i.first == key) name = i.second;
            if (name.empty()) throw se::InputError("pick an item");
            int n = verb >= 1 ? 10 : 1;
            RunK("K.add('" + key + "', " + std::to_string(n) + ")");
            return "Added " + std::to_string(n) + " x " + name + ".";
        };
        rows.push_back(items);
        if (k1)
        {
            rows.push_back(Buttons("kcd.stolen", "Stolen goods", "Items", { { "Make mine", "return K.unsteal()" } },
                "KCD1 only: everything Henry carries counts as his own, so any merchant buys it."));
            rows.push_back(Buttons("kcd.trunk", "Henry's trunk", "Items", { { "Open", "return K.trunk()" } }, "KCD1 only: opens his own trunk from anywhere."));
        }

        rows.push_back(Hold("kcd.freeze", "Freeze time", "World",
            "if K2 then local r = Calendar.GetWorldTimeRatio() if r ~= 0 then K78_RATIO = r Calendar.SetWorldTimeRatio(0) end return end\n"
            // KCD1: the calendar's own switch, not Utils.SetWorldTimePaused: its lock list is saved with the game
            "if not Calendar.IsWorldTimePaused() then Calendar.SetWorldTimePaused(true) end",
            "if K2 then if K78_RATIO then Calendar.SetWorldTimeRatio(K78_RATIO) K78_RATIO = nil end return end\n"
            "if #(player.WorldTimePausedReasons or {}) == 0 then Calendar.SetWorldTimePaused(false) end", // not while the game holds a pause of its own
            "The world clock stands still; you and everyone else keep moving."));
        rows.push_back(Buttons("kcd.weather", "Weather", "World", { { "Auto", "return K.weather(0)" }, { "Rain", "return K.weather(1)" }, { "Clear", "return K.weather(2)" } },
            Is1() ? "Clear stops rain but clouds can stay. Auto restores the game's weather." :
                    "Rain and Clear hold until you press Auto."));
        rows.push_back(Buttons("kcd.pos", "Where am I?", "World", {
            { "Show", "local p = player:GetWorldPos() return string.format('x %.0f, y %.0f, z %.0f', p.x, p.y, p.z)" } }, "Your world position."));
        rows.push_back(Act("kcd.teleport", "Teleport to position", "World", "X=x;Y=y", [](double, auto& f) {
            return RunK("K.tp(" + std::to_string(Int(f, "x", 0, 100000)) + ", " + std::to_string(Int(f, "y", 0, 100000)) + ") return 'Teleported.'"); },
            "Puts you on the ground at that world position. Where am I? shows yours."));
        se::AddSavedPositions(rows, "kcd.savepos", "kcd.saved", "World", L"KCD.positions.txt",
            []() -> se::Spot {
                std::string ans = RunK(
                    "local p = player:GetWorldPos() local ok, l = pcall(function() return CryAction.GetLevelName() end)\n"
                    "l = (ok and type(l) == 'string') and l or '' return string.format('%.2f %.2f %.2f\\t%s', p.x, p.y, p.z, l)");
#ifdef SE_TEST
                return { "trosky", "trosky", 1000, 2000, 100, "" };
#else
                double x = 0, y = 0, z = 0;
                int used = 0;
                if (sscanf_s(ans.c_str(), "%lf %lf %lf%n", &x, &y, &z, &used) != 3) throw se::InputError("could not read position");
                std::string lvl = (size_t)used < ans.size() && ans[used] == '\t' ? ans.substr((size_t)used + 1) : "";
                return { lvl, lvl, x, y, z, "" };
#endif
            },
            [](const se::Spot& s) -> std::string {
                std::string safeArea;
                for (char c : s.area) if (isalnum((unsigned char)c) || c == '_' || c == '-') safeArea += c;
                std::string res = RunK(
                    "local ok, l = pcall(function() return CryAction.GetLevelName() end) l = (ok and type(l) == 'string') and l or ''\n"
                    "local want = '" + safeArea + "' if want ~= '' and l ~= '' and l ~= want then return 'MAP:' .. want end\n"
                    "K.tp(" + se::NumStr(s.x) + ", " + se::NumStr(s.y) + ", " + se::NumStr(s.z) + ") return ''");
                if (res.rfind("MAP:", 0) == 0) throw se::InputError("travel to " + res.substr(4) + " first");
                return "";
            });
        {
            Named towns;
            if (k2) for (auto& t : TOWNS_KCD2) towns.push_back({ t.name, std::string("return K.town('") + t.key + "')" });
            else for (auto& t : TOWNS_KCD1)
                towns.push_back({ t.name, "K.tp(" + std::to_string(t.x) + ", " + std::to_string(t.y) + ", " + std::to_string(t.z) + ", true) return 'Teleported to " + t.name + ".'" });
            rows.push_back(Pick("kcd.town", "Teleport to town", "World", "Travel", towns,
                "KCD2: only the towns of the map you are on (Trosky or Kuttenberg region)."));
        }
        if (k1)
            rows.push_back(Buttons("kcd.marker", "Teleport to map marker", "World", { { "Travel",
                "local a = player:GetWorldPos() UIMap.GoToCheckpointMark() local b = player:GetWorldPos()\n"
                "if math.abs(a.x - b.x) + math.abs(a.y - b.y) < 0.5 then return 'Set a marker on the map first.' end return 'Teleported to the marker.'" } },
                "KCD1 only: to the custom marker you set on the map."));
        if (k1)
            rows.push_back(Buttons("kcd.unlock", "Unlock door or chest", "World", { { "Unlock", "return K.unlock()" } },
                "KCD1 only: the locked door or chest you look at, else the nearest within 3 m. Locks that need a key stay locked."));
        rows.push_back(Buttons("kcd.traders", "Traders' money", "World", { { "Refill", "return K.traders()" } },
            "KCD2: every trader within 30 m gets at least 5,000 groschen. KCD1: the merchant next to you is restocked."));

        {
            rows.push_back(Buttons("kcd.person", "Person in front of you", "NPCs", { { "Heal", "return K.person('heal')" }, { "Knock out", "return K.person('knockout')" },
                { "Kill", "return K.person('kill')" }, { "Befriend", "return K.person('befriend')" } }, "The person you look at, within 8 m."));
            rows.push_back(Buttons("kcd.scare", "Scare enemies", "NPCs", { { "Scare", "return K.scare()" } },
                "Everyone hostile to you within 40 m loses their nerve and surrenders."));
            if (k1) rows.push_back(Buttons("kcd.routines", "NPC routines", "NPCs", { { "Reset", "return K.routines()" } },
                "KCD1 only: everyone within 80 m starts their day over. For people who stay in bed after time was stopped or skipped."));
            Named animals = { { "Stag", "return K.animals('stag', 1)" }, { "Boar", "return K.animals('boar', 1)" } };
            if (k2) animals = { { "Roe deer", "return K.animals('deer', 1)" }, animals[0], animals[1],
                { "Wolf", "return K.animals('wolf', 1)" }, { "Wolf pack (3)", "return K.animals('wolf', 3)" } };
            rows.push_back(Pick("kcd.animals", "Spawn animals", "NPCs", "Spawn", animals,
                "10 m ahead of you. They stay in the world."));
        }
        {
            Named horse;
            horse.push_back({ "Summon", "local h = K.myHorse() if not h then return 'You have no horse.' end\n"
                "if K.ridden() then return 'You are already riding.' end h:SetWorldPos(K.near(4, 2)) return 'Your horse is here.'" });
            horse.push_back({ "Restore", "local h = K.myHorse() if not h then return 'You have no horse.' end\n"
                "K.restore(h) return 'Horse health and stamina restored.'" });
            horse.push_back({ "Wash", "local h = K.myHorse() if not h then return 'You have no horse.' end return K.wash(h)" });
            rows.push_back(Buttons("kcd.horse", "Horse", "Companions", horse, "Your own horse."));
        }
        rows.push_back(Buttons("kcd.dog", "Mutt", "Companions", {
                { "Summon", "local d = K.dog() if not d then return 'Mutt is not with you yet.' end d:SetWorldPos(K.near(2, -1.5)) return 'Mutt is here.'" },
                { "Restore", "local d = K.dog() if not d then return 'Mutt is not with you yet.' end K.restore(d) return 'Mutt restored.'" },
                { "Wash", "local d = K.dog() if not d then return 'Mutt is not with you yet.' end return K.wash(d)" } }, ""));
    }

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
            return Run("for _, s in ipairs({ 'health', 'stamina', 'hunger', 'exhaust' }) do player.soul:SetState(s, s == 'stamina' and 1000 or 100) end return 'Healed.'"); },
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
            return Run("Calendar.SetWorldTime(Calendar.GetWorldTime() + " + std::to_string(Int(f, "n", 1, 240)) + " * 3600)\n" + RECALC + TIME); }));
        // forward to the next hh:00, never backwards (the KCD1 Cheat Menu's SetHour, after the game's TimeUtils forwardTime)
        rows.push_back(Act("kcd.hour", "Set hour", "World", "Hour=n", [](double, auto& f) {
            return Run("local now = Calendar.GetWorldTime() local wait = (" + std::to_string(Int(f, "n", 0, 23)) + " * 3600 - now % 86400) % 86400\n"
                "if wait < 60 then wait = wait + 86400 end Calendar.SetWorldTime(now + wait)\n" + RECALC + TIME); },
            "Waits forward to that hour; a full day when it is that hour already."));
        MoreRows(rows);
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

#ifdef SE_TEST
void KcdTestGame(int game) { T = game == 2 ? &KCD2 : game == 1 ? &KCD1 : nullptr; }
#endif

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
