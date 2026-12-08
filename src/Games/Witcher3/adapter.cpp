// Witcher3.Module.dll: The Witcher 3 (Steam, witcher3.exe 5.0.0.1145604, bin\x64_dx12) rows on SeHost, injected after
// the game started; no launch options and no game files touched. The rows run vanilla console exec functions (god(),
// addmoney(n), ...) through the engine's own command runner, the one its script debug port uses for "Remote" commands:
//   RUN  (RVA 0x24ED0F0) bool Run(void*, const String* command, String* log)  -- runs one console line, returns the
//        LogChannel lines it printed in *log (the debug port answers with them); rcx is not read.
//   FREE (RVA 0x0BCC4D0) the engine's free, for the log string's buffer.
//   FRAME (RVA 0x225F160) the engine tick (this, float dt): it runs the debug port's queued commands through RUN on the
//        main thread when the port is open (-net); the host runs before it, also on the main thread.
// String = { char* data; uint32 size incl. the 0 }. First found 2026-11-21 (build 1090142) from the "Spam: Command executed
// without errors" reply code; every site is checked byte for byte before anything is hooked.
#include "host.h"
#include <windows.h>
#include <cstdint>
#include <algorithm>
#include <cstring>
#include <map>
#include <memory>

namespace
{
    struct GString { const char* data; uint32_t size; };
    using RunFn = bool(__fastcall*)(void*, const GString*, GString*);
    using FreeFn = void(__fastcall*)(void*);

    // witcher3.exe 5.0.0.1145604 (Steam update of 2026-11-26, Steam build 26940956). Found 2026-11-29 in the new exe:
    // RUN and FREE from the debug port's reply code (RVA 0x24ED9A2: "Spam: Command executed without errors" / "Warn:
    // Failed to process command" chosen by RUN's result, the reply buffer freed with FREE), RELOAD by its unchanged
    // prologue 0x700 before RUN, FRAME as the function whose chained chunk calls RELOAD(engine+0x105618) (unchanged
    // prologue), FLAGREAD by its unchanged code. 1090142 (the build before) was at 0x2251EB0/0x24DBA50/0xBCB6F0/
    // 0x27BD6FF/0x24DB350, scripting pointer 0x5A7BA70.
    struct Site { uint32_t rva; unsigned char bytes[16]; };
    constexpr Site FRAME{ 0x225F160, { 0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x58 } };
    constexpr Site RUN{ 0x24ED0F0, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89, 0x7C, 0x24, 0x18, 0x4C } };
    constexpr Site FREE{ 0x0BCC4D0, { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xD9, 0x48, 0x89, 0x4C } };
    // Script log lines are only produced in -debugscripts mode: the scripting system's constructor sets byte +0x17C to 1
    // when the option is missing. Its pointer lives at RVA 0x5AF8490; this site (a reader of the flag, RVA 0x27D48BF:
    // mov rax,[rip+0x3323BCA] ... cmp byte [rax+0x17C],0) checks both the global and the offset.
    constexpr Site FLAGREAD{ 0x27D48BF, { 0x48, 0x8B, 0x05, 0xCA, 0x3B, 0x32, 0x03, 0x49, 0x8D, 0x68, 0x10, 0x4D, 0x8B, 0xF0, 0x4C, 0x8B } };
    constexpr uint32_t SCRIPTING = 0x5AF8490, NODEBUG = 0x17C;
    // The flag is read when scripts COMPILE (calls to Log/LogChannel are dropped while it is 1), so after clearing it the
    // scripts must be compiled again. The engine tick calls RELOAD(engine+0x105618) every frame; byte +0x15 of that object
    // is the debug port's "scripts reload" request (the same recompile the port's hot reload does, ~1 s in play).
    constexpr Site RELOAD{ 0x24EC9F0, { 0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x55 } };

    BYTE* Base() { return (BYTE*)GetModuleHandleW(nullptr); }

    // "" when every site matches, else what differs
    std::string Identity(BYTE* base)
    {
        auto nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
        for (auto* s : { &FRAME, &RUN, &FREE, &FLAGREAD, &RELOAD })
            if (s->rva + sizeof s->bytes > nt->OptionalHeader.SizeOfImage || memcmp(base + s->rva, s->bytes, sizeof s->bytes) != 0)
            {
                char t[96];
                sprintf_s(t, "witcher3.exe is not 5.0.0.1145604 (bytes at 0x%X differ)", s->rva);
                return t;
            }
        return "";
    }

    struct Answer { bool ok; std::string text; };

    // One console line on the main thread, as the debug port runs it.
    Answer Exec(const std::string& line)
    {
        GString in{ line.c_str(), (uint32_t)line.size() + 1 }, out{ nullptr, 0 };
        bool ok = ((RunFn)(Base() + RUN.rva))(nullptr, &in, &out);
        std::string text = out.data && out.size > 1 ? std::string(out.data, out.size - 1) : "";
        if (out.data) ((FreeFn)(Base() + FREE.rva))((void*)out.data);
        return { ok, text };
    }

    bool Has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

    // ---- logging: once per game process, as a -debugscripts start would have it ----
    using ReloadFn = void(__fastcall*)(BYTE*);
    ReloadFn reloadOrig = nullptr;
    volatile bool reloadWanted = false;
    bool logsReady = false;

    void __fastcall ReloadHook(BYTE* request)
    {
        if (reloadWanted) { reloadWanted = false; request[0x15] = 1; }
        reloadOrig(request);
    }

    // frame step: clears the compile flag and asks for one recompile; stays off afterwards (a second inject finds it 0)
    void EnableLogs()
    {
        if (logsReady) return;
        BYTE* scripting = *(BYTE**)(Base() + SCRIPTING);
        if (!scripting) return; // not created yet
        if (reloadOrig)
        {
            if (!reloadWanted) { logsReady = true; se::Log("scripts recompiled"); }
            return;
        }
        if (scripting[NODEBUG] == 0) { logsReady = true; se::Log("script logging already on"); return; }
        {
            if (!se::Detour(Base() + RELOAD.rva, (void*)&ReloadHook, (void**)&reloadOrig)) throw std::runtime_error("reload hook failed");
            scripting[NODEBUG] = 0;
            reloadWanted = true;
            se::Log("script logging on: recompiling the scripts");
        }
    }

    // ---- game state ----
    // printstate() logs "Current player state is <<Exploration>>"; with no player (main menu, loading) the name is empty.
    // telltime() is no use here: the main menu's background world has a game clock too. Checked every 60 frames.
    int sinceCheck = 1000;
    bool inWorld = false;
    std::string gameTime;

    static std::string PlayerState(const std::string& text)
    {
        auto a = text.find("Current player state is <<");
        if (a == std::string::npos) return "";
        a += 26;
        auto b = text.find(">>", a);
        auto s = text.substr(a, b == std::string::npos ? 0 : b - a);
        return s == "None" ? "" : s;
    }

    void CheckWorld()
    {
        if (!se::Connected()) { sinceCheck = 1000; return; }
        if (++sinceCheck < 60) return;
        sinceCheck = 0;
        auto a = Exec("printstate()");
        bool now = a.ok && !PlayerState(a.text).empty();
        if (now != inWorld) se::Log(std::string("world ") + (now ? "loaded" : "gone") + ": " + a.text);
        inWorld = now;
        if (!now) return;
        auto t = Exec("telltime()");
        auto p = t.text.find("Current game time : ");
        if (p != std::string::npos) gameTime = t.text.substr(p + 20); // "Minutes: 7, Seconds: 46" or with days/hours
    }

    // ---- toggles: god() and staminaboy() only flip, so read the state back from their log lines ----
    bool god = false, stamina = false;
    int godTry = 0, staminaTry = 0; // frames until the next attempt (a toggle's run() comes every frame while on)

    bool ReadStamina() { return Has(Exec("printfact(\"debug_fact_stamina_boy\")").text, "has val of"); }
    bool FlipGod() { return Has(Exec("god()").text, "God is now ON"); }

    void SetGod(bool on)
    {
        if (god == on) return;
        god = FlipGod();
        if (god != on) god = FlipGod(); // it was the other way round already
        stamina = ReadStamina();
    }

    void SetStamina(bool on)
    {
        if (stamina == on) return;
        Exec("staminaboy()");
        stamina = ReadStamina();
    }

    // ---- actions ----
    using se::Fields;
    using se::Int;
    using se::Trim;


    std::vector<std::string> Lines(const std::string& text)
    {
        std::vector<std::string> out;
        size_t p = 0;
        while (p < text.size())
        {
            size_t e = text.find('\n', p);
            if (e == std::string::npos) e = text.size();
            if (e > p) out.push_back(text.substr(p, e - p));
            p = e + 1;
        }
        return out;
    }

    std::string Run(const std::string& cmd)
    {
        auto a = Exec(cmd);
        if (!a.ok) throw se::InputError("the game refused the command");
        return a.text;
    }

    se::Row Act(const char* id, const char* label, const char* tab, const char* hint, std::function<std::string(double, const std::map<std::string, std::string>&)> fn, const char* desc = "")
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Action;
        if (hint) r.argsHint = hint;
        r.act = [fn](double verb, const std::string& args, const std::string&) { return fn(verb, Fields(args)); };
        return r;
    }

    // A vanilla cheat that is one fact in the game's facts database (read in the scripts, 2026-11-30): switched with the
    // game's own addfact / removefact, state read back with printfact. The facts are saved with the game, so the row
    // goes off on disconnect.
    bool FactOn(const std::string& fact) { return Has(Exec("printfact(\"" + fact + "\")").text, "has val of"); }

    se::Row FactToggle(const char* id, const char* label, const char* tab, const char* fact, const char* desc)
    {
        auto wait = std::make_shared<int>(0);
        std::string f = fact;
        se::Row r;
        r.id = id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Toggle;
        r.run = [f, wait](double) { if (--*wait <= 0) { *wait = 120; if (!FactOn(f)) Exec("addfact(\"" + f + "\")"); } };
        r.off = [f, wait] { *wait = 0; if (FactOn(f)) Exec("removefact(\"" + f + "\")"); };
        r.read = [f]() -> std::optional<double> { return FactOn(f) ? 1 : 0; };
        return r;
    }

    // One pick list of fixed vanilla calls: options "Label=key", the key picks the command (never sent as code).
    se::Row Pick(const char* id, const char* label, const char* tab, const char* verb, std::vector<std::pair<const char*, const char*>> items, const char* desc)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Action; r.verbs = { verb };
        std::map<std::string, std::string> cmds;
        for (size_t i = 0; i < items.size(); i++) { r.options.push_back(std::string(items[i].first) + "=" + std::to_string(i)); cmds[std::to_string(i)] = items[i].second; }
        r.act = [cmds](double, const std::string& args, const std::string&) {
            auto it = cmds.find(Trim(args));
            if (it == cmds.end()) throw se::InputError("pick an entry");
            Run(it->second);
            return std::string("Done.");
        };
        return r;
    }

    // Buttons that each run one fixed vanilla call.
    se::Row Buttons(const char* id, const char* label, const char* tab, std::vector<std::pair<const char*, const char*>> verbs, const char* desc)
    {
        se::Row r;
        r.id = id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Action;
        std::vector<std::string> cmds;
        for (auto& v : verbs) { r.verbs.push_back(v.first); cmds.push_back(v.second); }
        r.act = [cmds](double verb, const std::string&, const std::string&) {
            Run(cmds[verb >= 0 && (size_t)verb < cmds.size() ? (size_t)verb : 0]);
            return std::string("Done.");
        };
        return r;
    }

    void MoreRows(std::vector<se::Row>& rows)
    {
        rows.push_back(FactToggle("w3.boss", "Heavy hits", "Player", "player_is_the_boss", "Vanilla likeaboss: each of your hits takes 40% of the target's full health."));
        rows.push_back(FactToggle("w3.crit", "Always critical hit", "Player", "debug_fact_critical_boy", "Vanilla criticalboy."));
        rows.push_back(FactToggle("w3.bombs", "Unlimited bombs", "Player", "debug_fact_inf_bombs", "Bombs are not used up."));
        rows.push_back(FactToggle("w3.bolts", "Unlimited bolts", "Player", "debug_fact_inf_bolts", "Crossbow bolts are not used up."));
        rows.push_back(FactToggle("w3.pony", "Infinite horse stamina", "Player", "debug_fact_stamina_pony", "Vanilla staminapony."));
        rows.push_back(Buttons("w3.focus", "Fill adrenaline", "Player", { { "Fill", "addFocus()" } }, "Vanilla addFocus."));
        rows.push_back(Buttons("w3.cat", "Cat vision", "Player", { { "On", "Cat(true)" }, { "Off", "Cat(false)" } }, "Vanilla Cat: the Cat potion's view without the potion."));
        rows.push_back(Buttons("w3.beard", "Beard", "Looks", { { "Shave", "shave()" }, { "Full beard", "setbeard(true)" } }, "Vanilla shave, setbeard."));
        rows.push_back(Buttons("w3.tattoo", "Neck tattoo", "Looks", { { "On", "settattoo(true)" }, { "Off", "settattoo(false)" } }, "Vanilla settattoo."));
        rows.push_back(Pick("w3.packs", "Add an item pack", "Inventory", "Add", {
            { "Potions", "addpotions()" }, { "Oils", "addoils()" }, { "Bombs", "addbombs(true)" }, { "Crossbow bolts", "addbolts()" },
            { "Food and drink", "addfood()" }, { "Herbs (20 each)", "addherbs(20, true)" }, { "Crafting materials (20 each)", "addcraftingingre(20)" },
            { "Repair kits", "addrepairkits()" }, { "Mutagens", "addmutagens()" }, { "Runes and glyphs", "addupgrades(1, true)" },
            { "Horse gear", "addhorseitems()" }, { "Dyes", "adddye()" }, { "Steel swords", "addsteelswords()" }, { "Silver swords", "addsilverswords(true)" },
            { "Bear school armour", "addBearArmors()" }, { "Griffin school armour", "addGryphonArmors()" }, { "Cat school armour", "addLynxArmors()" },
            { "Viper school armour", "addViperArmors()" }, { "Wolf school gear", "addwolfdlc(true)" } },
            "The game's own debug item packs. Some open the inventory."));
        rows.push_back(Pick("w3.recipes", "Learn recipes", "Inventory", "Learn", {
            { "Potion recipes", "addrecipespotions()" }, { "Oil recipes", "addrecipesoils()" }, { "Bomb recipes", "addrecipesbombs()" },
            { "Mutagen recipes", "addmutagenrecipes()" }, { "All crafting diagrams", "learnallschematics()" } },
            "The game's own debug recipe packs."));
        rows.push_back(Buttons("w3.weather", "Weather", "World", { { "Clear", "stoprain()" }, { "Rain", "makeitrain()" } }, "Vanilla stoprain, makeitrain."));
        rows.push_back(Buttons("w3.ftanywhere", "Fast travel from anywhere", "World", { { "On", "AllowFT(true)" }, { "Off", "AllowFT(false)" } }, "Vanilla AllowFT: open the map and pick a signpost, without standing at one."));
        rows.push_back(Buttons("w3.ftall", "Show all signposts", "World", { { "On", "ShowAllFT(true)" }, { "Off", "ShowAllFT(false)" } }, "Vanilla ShowAllFT: every fast travel point on the map."));
        rows.push_back(Buttons("w3.pins", "Show all map markers", "World", { { "On", "ShowPins(true)" }, { "Off", "ShowPins(false)" } }, "Vanilla ShowPins."));
        rows.push_back(Pick("w3.region", "Travel to a region", "World", "Travel", {
            { "White Orchard", "gotoProlog()" }, { "Velen and Novigrad", "gotoNovigrad()" }, { "Skellige", "gotoSkellige()" },
            { "Kaer Morhen", "gotoKaerMorhen()" }, { "Vizima", "gotoWyzima()" }, { "Toussaint", "gotoBob()" } },
            "The game's own debug travel: loads that region. The game autosaves when you travel."));
        rows.push_back(Act("w3.teleport", "Teleport to map position", "World", "X=x;Y=y", [](double, auto& f) {
            Run("xy(" + std::to_string(Int(f, "x", -100000, 100000)) + ", " + std::to_string(Int(f, "y", -100000, 100000)) + ")");
            return std::string("Done."); }, "Vanilla xy: puts you on the ground at that world position. Where am I? shows yours."));
        rows.push_back(Buttons("w3.pos", "Where am I?", "World", { { "Show", "pos()" } }, "Vanilla pos: shows your position as a message in the game."));
        {
            // Vanilla spawn only knows the aliases in gameplay\globals\resources\gameplay.xml (xml.bundle, read 2026-12-08;
            // its fallback path lacks a backslash, so any other name spawns nothing and logs nothing). One alias per
            // template, creatures, human test enemies and animals; effects and quest-only entities left out.
            static const std::vector<se::Entry> creatures = {
                { "alghoul", "Alghoul" }, { "alghoul_lvl2", "Alghoul (variant 2)" }, { "alghoul_lvl3", "Alghoul (variant 3)" }, { "alghoul_mh", "Alghoul (contract)" },
                { "lessog_lvl2__ancient", "Ancient leshen" }, { "arachas", "Arachas" }, { "arachas_armored", "Arachas (armored)" },
                { "arachas_poison", "Arachas (venomous)" }, { "arachas_mh__poison", "Arachas (venomous, contract)" }, { "basilisk", "Basilisk" },
                { "bear", "Bear (berserker)" }, { "bear_black", "Bear (black)" }, { "bear_grizzly", "Bear (grizzly)" }, { "bear_white", "Bear (white)" },
                { "botchling", "Botchling" }, { "cat", "Cat" }, { "chicken", "Chicken" }, { "czart", "Chort" }, { "czart_mh", "Chort (contract)" },
                { "cockatrice", "Cockatrice" }, { "cockatrice_mh", "Cockatrice (contract)" }, { "cow", "Cow" }, { "cyclops", "Cyclops" },
                { "deer", "Deer" }, { "dog", "Dog" }, { "drowned_dead", "Drowned dead" }, { "drowner", "Drowner" }, { "drowner_lvl2", "Drowner (variant 2)" },
                { "drowner_lvl3", "Drowner (variant 3)" }, { "dwarf_fists", "Dwarf brawler" }, { "dwarf_sword1h", "Dwarf swordsman" },
                { "dao", "Earth elemental" }, { "elemental_dao_lvl1", "Earth elemental (variant 1)" }, { "elemental_dao_mh", "Earth elemental (contract)" },
                { "ekimma", "Ekimmara" }, { "vampire_ekima_mh", "Ekimmara (contract)" }, { "endriaga_spikey", "Endrega (spiked)" },
                { "endriaga", "Endrega (tailed)" }, { "endriaga_worker", "Endrega worker" }, { "axe1h", "Enemy axeman" }, { "axe1h_hard", "Enemy axeman (hard)" },
                { "bow", "Enemy archer" }, { "bow_hard", "Enemy archer (hard)" }, { "fists", "Enemy brawler" }, { "fists_medium", "Enemy brawler (medium)" },
                { "fists_hard", "Enemy brawler (hard)" }, { "club1h", "Enemy clubman" }, { "club1h_hard", "Enemy clubman (hard)" }, { "xbow", "Enemy crossbowman" },
                { "halberd2h", "Enemy halberdier" }, { "hammer2h", "Enemy hammerman" }, { "hammer2h_hard", "Enemy hammerman (hard)" }, { "rider", "Enemy rider" },
                { "shield", "Enemy shield bearer" }, { "shield_axe", "Enemy shield bearer (axe)" }, { "shield_mace", "Enemy shield bearer (mace)" },
                { "shield_hard", "Enemy shield bearer (hard)" }, { "sorceress", "Enemy sorceress" }, { "spear2h", "Enemy spearman" },
                { "sword1h", "Enemy swordsman" }, { "sword1h_easy", "Enemy swordsman (easy)" }, { "sword1h_hard", "Enemy swordsman (hard)" },
                { "sword1h_super_hard", "Enemy swordsman (very hard)" }, { "axe2h", "Enemy two-handed axeman" }, { "sword2h", "Enemy two-handed swordsman" },
                { "witcher", "Enemy witcher" }, { "erynia", "Erynia" }, { "bies", "Fiend" }, { "bies_lvl1", "Fiend (variant 1)" }, { "bies_mh", "Fiend (contract)" },
                { "ifrit", "Fire elemental" }, { "fogling", "Foglet" }, { "fogling_lvl2", "Foglet (variant 2)" }, { "fogling_mh", "Foglet (contract)" },
                { "forktail_lvl1", "Forktail" }, { "forktail", "Forktail (variant 2)" }, { "forktail_mh", "Forktail (contract)" },
                { "fugas_lvl1", "Fugas" }, { "fugas", "Fugas (variant 2)" }, { "gargoyle", "Gargoyle" }, { "ghoul_lesser", "Ghoul" }, { "ghoul", "Ghoul (variant 2)" },
                { "ghoul_lvl3", "Ghoul (variant 3)" }, { "goat", "Goat" }, { "golem_lvl1", "Golem" }, { "golem", "Golem (variant 2)" }, { "golem_lvl3", "Golem (variant 3)" },
                { "goose", "Goose" }, { "gravehag", "Grave hag" }, { "hag_grave__mh", "Grave hag (contract)" }, { "gryphon", "Griffin" },
                { "gryphon_lvl2", "Griffin (variant 2)" }, { "volcanic_gryphon", "Griffin (volcanic)" }, { "gryphon_mh__volcanic", "Griffin (volcanic, contract)" },
                { "hare", "Hare" }, { "harpy", "Harpy" }, { "harpy_lvl2", "Harpy (variant 2)" }, { "horse", "Horse" }, { "wildhunt_minion_lvl1", "Hound of the Wild Hunt" },
                { "wildhunt_minion", "Hound of the Wild Hunt (variant 2)" }, { "wildhunt_minion_mh", "Hound of the Wild Hunt (contract)" },
                { "ice_golem", "Ice elemental" }, { "ice_giant", "Ice giant" }, { "troll_cave_lvl3__ice", "Ice troll" }, { "katakan", "Katakan" },
                { "katakan_large", "Katakan (contract)" }, { "lamia", "Lamia" }, { "siren_mh__lamia", "Lamia (contract)" }, { "leshen", "Leshen" },
                { "lessog_mh", "Leshen (contract)" }, { "nekker", "Nekker" }, { "nekker_lvl2", "Nekker (variant 2)" }, { "nekker_warrior", "Nekker warrior" },
                { "nekker_mh__warrior", "Nekker warrior (contract)" }, { "nightwraith", "Nightwraith" }, { "nightwraith_mh", "Nightwraith (contract)" },
                { "noonwraith", "Noonwraith" }, { "noonwraith_mh", "Noonwraith (contract)" }, { "pig", "Pig" }, { "ram", "Ram" }, { "rat", "Rat" },
                { "troll_cave_lvl1", "Rock troll" }, { "troll", "Rock troll (variant 2)" }, { "black_troll", "Rock troll (black)" }, { "rooster", "Rooster" },
                { "rotfiend", "Rotfiend" }, { "rotfiend_large", "Rotfiend (large)" }, { "sheep", "Sheep" }, { "siren", "Siren" }, { "succubus", "Succubus" },
                { "waterhag", "Water hag" }, { "hag_water_lvl2", "Water hag (variant 2)" }, { "hag_water_mh", "Water hag (contract)" },
                { "werewolf_lvl1", "Werewolf" }, { "werewolf", "Werewolf (variant 2)" }, { "lycan", "Werewolf (lycanthrope)" }, { "werewolf_lvl4__lycan", "Werewolf (lycanthrope 2)" },
                { "wild_dog", "Wild dog" }, { "willowisp", "Will-o'-the-wisp" }, { "wolf", "Wolf" }, { "wolf_alpha", "Wolf (alpha)" }, { "wolf_white", "Wolf (white)" },
                { "wolf_white_lvl3__alpha", "Wolf (white alpha)" }, { "wraith", "Wraith" }, { "wraith_mh", "Wraith (contract)" }, { "wyvern", "Wyvern" },
                { "wyvern_lvl2", "Wyvern (variant 2)" }, { "wyvern_mh", "Wyvern (contract)" },
            };
            static const int counts[] = { 1, 3, 5, 10 };
            se::Row r;
            r.id = "w3.spawn"; r.label = "Spawn creature"; r.tab = "World"; r.kind = se::List;
            r.desc = "Vanilla spawn: appears in front of you. Base game creatures only; the game's own list has no Blood and Wine or Hearts of Stone monsters.";
            for (int c : counts) r.verbs.push_back("Spawn " + std::to_string(c));
            r.entries = [](const std::string&) { return creatures; };
            r.act = [](double verb, const std::string&, const std::string& key) {
                if (verb < 0 || verb >= 4) throw se::InputError("unknown amount");
                if (std::none_of(creatures.begin(), creatures.end(), [&](const se::Entry& e) { return e.key == key; })) throw se::InputError("pick a creature");
                Run("spawn('" + key + "', " + std::to_string(counts[(int)verb]) + ")");
                return std::string("Done.");
            };
            rows.push_back(r);
        }
        rows.push_back(Buttons("w3.gwent", "Win the Gwent match", "World", { { "Win", "winGwent(true)" } }, "Vanilla winGwent: ends the running Gwent match as won."));
        rows.push_back(Buttons("w3.glossary", "Unlock glossary", "Character", { { "Bestiary", "activateAllGlossaryBeastiary()" }, { "Characters", "activateAllGlossaryCharacters()" } }, "The game's own debug unlocks."));
    }

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> rows;
        se::Row g;
        g.id = "w3.god"; g.label = "God mode"; g.tab = "Player"; g.kind = se::Toggle;
        g.desc = "Vanilla god(): no damage, no negative effects, infinite stamina.";
        g.run = [](double) { if (!god && --godTry <= 0) { godTry = 60; SetGod(true); } };
        g.off = [] { SetGod(false); };
        // no read: god() only flips, and the host reads after every action; a double flip right after a load (the hero is
        // briefly invulnerable then) left god mode on in the 2026-11-21 run. The row shows what the app switched.
        rows.push_back(g);
        se::Row s;
        s.id = "w3.stamina"; s.label = "Infinite stamina"; s.tab = "Player"; s.kind = se::Toggle;
        s.desc = "Vanilla staminaboy(). God mode switches it too.";
        s.run = [](double) { if (!stamina && --staminaTry <= 0) { staminaTry = 60; SetStamina(true); } };
        s.off = [] { SetStamina(false); };
        s.read = []() -> std::optional<double> { if (god) return std::nullopt; stamina = ReadStamina(); return stamina ? 1 : 0; };
        rows.push_back(s);
        rows.push_back(Act("w3.heal", "Full heal", "Player", nullptr, [](double, auto&) { Run("healme()"); return std::string("Done."); }));
        rows.push_back(Act("w3.restoreStamina", "Restore stamina", "Player", nullptr, [](double, auto&) { Run("RestoreStamina()"); return std::string("Done."); }));
        rows.push_back(Act("w3.killall", "Kill enemies nearby", "Player", nullptr, [](double, auto&) { Run("killall()"); return std::string("Done."); },
            "Vanilla killall(): everyone hostile within 20 m."));
        rows.push_back(Act("w3.levelup", "Level up", "Character", nullptr, [](double, auto&) { Run("levelup()"); return std::string("Done."); }));
        rows.push_back(Act("w3.setlevel", "Set level", "Character", "Level=n", [](double, auto& f) { Run("setlevel(" + std::to_string(Int(f, "n", 1, 100)) + ")"); return std::string("Done."); },
            "Raises the level only; it never lowers it."));
        rows.push_back(Act("w3.addexp", "Add experience", "Character", "XP=n", [](double, auto& f) { Run("addexp(" + std::to_string(Int(f, "n", 1, 10000000)) + ")"); return std::string("Done."); }));
        rows.push_back(Act("w3.skillpoints", "Add skill points", "Character", "Points=n", [](double, auto& f) { Run("addskillpoints(" + std::to_string(Int(f, "n", 1, 1000)) + ")"); return std::string("Done."); }));
        auto money = Act("w3.money", "Crowns", "Inventory", "Crowns=n", [](double verb, auto& f) {
            Run(std::string(verb == 1 ? "removemoney(" : "addmoney(") + std::to_string(Int(f, "n", 1, 10000000)) + ")");
            return std::string("Done."); });
        money.verbs = { "Add", "Remove" };
        rows.push_back(money);
        {
            // An unknown name makes vanilla additem stop on an empty array before its own error line, so the row only
            // offers the names in the game's item definitions (tools\build-w3-items.py).
            static const std::vector<se::Entry> items = {
#include "items.inl"
            };
            static const int counts[] = { 1, 10, 100 };
            se::Row r;
            r.id = "w3.additem"; r.label = "Add item"; r.tab = "Inventory"; r.kind = se::List;
            r.desc = "Every item in the game's own item lists, Hearts of Stone and Blood and Wine included. Type in the filter box to find one.";
            for (int c : counts) r.verbs.push_back("Give " + std::to_string(c));
            r.entries = [](const std::string&) { return items; };
            r.act = [](double verb, const std::string&, const std::string& key) {
                if (verb < 0 || verb >= 3) throw se::InputError("unknown amount");
                if (std::none_of(items.begin(), items.end(), [&](const se::Entry& e) { return e.key == key; })) throw se::InputError("pick an item");
                Run("additem('" + key + "', " + std::to_string(counts[(int)verb]) + ")");
                return std::string("Done.");
            };
            rows.push_back(r);
        }
        se::Row t;
        t.id = "w3.time"; t.label = "Game time"; t.tab = "World"; t.kind = se::Info;
        t.entries = [](const std::string&) { return std::vector<se::Entry>{ { "", "Game time: " + Trim(gameTime) } }; };
        rows.push_back(t);
        rows.push_back(Act("w3.wait", "Skip hours", "World", "Hours=n", [](double, auto& f) { Run("wait(0, " + std::to_string(Int(f, "n", 1, 240)) + ")"); return std::string("Done."); }));
        se::Row sp;
        sp.id = "w3.speed"; sp.label = "Game speed"; sp.tab = "World"; sp.kind = se::Number;
        sp.min = 0.1; sp.max = 4; sp.def = 1;
        sp.options = { "0.25x=0.25", "0.5x=0.5", "1x=1", "2x=2", "3x=3" };
        sp.run = [](double v) { Run("slow(" + se::NumStr(v) + ")"); };
        sp.off = [] { Exec("slow(1)"); };
        rows.push_back(sp);
        MoreRows(rows);
        rows.push_back(Act("w3.console", "Console command", "Debug", "Command=name", [](double, auto& f) {
            auto it = f.find("name");
            std::string c = it == f.end() ? "" : Trim(it->second);
            if (c.empty()) throw se::InputError("type a command");
            auto lines = Lines(Run(c));
            std::string joined;
            for (auto& l : lines) joined += (joined.empty() ? "" : "  ") + l;
            return joined.empty() ? std::string("Done.") : joined; },
            "Runs any exec function, e.g. spawn('nekker', 3). The answer shows the lines it logged."));
        return rows;
    }

    std::string State()
    {
        return inWorld ? "Running" : "Main menu or loading";
    }

    const se::Refuse REFUSE = { { L"*" }, {} };
    void* ResolveFrame() { return Base() + FRAME.rva; }
}

se::Game W3Make()
{
    se::Game g;
    g.name = "The Witcher 3";
    g.version = [] { return std::string("5.0.0.1145604"); };
    g.state = State;
    g.rows = MakeRows();
    g.frame = { { "logging", { "*" }, [](const std::string&) { EnableLogs(); } },
                { "world", {}, [](const std::string&) { if (logsReady) CheckWorld(); } } };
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
    return se::Start(pipeName, W3Make, ResolveFrame, REFUSE);
}
