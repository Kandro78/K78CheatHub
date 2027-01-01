// Kenshi.Cheats.dll (v100, x64): the Kenshi Cheat Menu's cheats (CheatMenu.cpp included here with TRAINER, Items.cpp
// and Money.cpp beside it) without RE_Kenshi or KenshiLib. The game's classes have the VS2010 std layout, so this DLL is
// built with the VS2010 toolset like the mod; Kenshi.Module.dll (VS 2022, SeHost) loads it and talks to it through the
// plain C API in cheats_api.h only.
// What KenshiLib gave the cheats, stood in for here: its function exports are the stubs in stubs.asm (slots filled from
// addresses.h, the 1.0.68 table), its data exports ou/con/shou point at the game's static objects, AddHook goes to
// the module's se::Detour, GetRealAddress reads a stub's slot, DebugLog/ErrorLog go to the module log, and
// ResearchFn's Steam 1.0.65 RVAs are looked up in the same table (TrainerRva). gui, au and key have no address:
// Edit appearance, Free camera and the menu key are not built (and the level editor, which is game UI).
#include "klib_shim.h" // also force-included into Items.cpp and Money.cpp (build.cmd)
#include "CheatMenu.cpp"
#include "addresses.h"
#include "stubnames.h"
#include "cheats_api.h"
#include <math.h>
#include <string.h>
#include <stdexcept>

void ListedData(itemType type, std::vector<GameData*>& out); // Items.cpp (TRAINER)
int ArmourLevel(const std::string& typed, int grade);
int SpawnItem(Character* c, GameData* data, GameData* maker, GameData* model, int level, int category, int quantity);
bool SpawnSquad(GameData* squad);

extern "C"
{
    extern void* kt_slots[]; // stubs.asm
    GameWorld* kt_ou = NULL;
    GlobalConstants* kt_con = NULL;
    SharedKing* kt_shou = NULL;
    GameWorld** kt_imp_ou = &kt_ou;
    GlobalConstants** kt_imp_con = &kt_con;
    SharedKing** kt_imp_shou = &kt_shou;
}
// Globals.h declares them dllimport: the import slots resolve to these pointers.
#pragma comment(linker, "/alternatename:__imp_?ou@@3PEAVGameWorld@@EA=kt_imp_ou")
#pragma comment(linker, "/alternatename:__imp_?con@@3PEAVGlobalConstants@@EA=kt_imp_con")
#pragma comment(linker, "/alternatename:__imp_?shou@@3PEAVSharedKing@@EA=kt_imp_shou")

static uintptr_t g_base = 0;
static KcDetourFn g_detour = NULL;
static KcLogFn g_log = NULL;
static int g_hookFails = 0;

// ---- KenshiLib stand-ins ----
void DebugLog(const std::string& m) { if (g_log) g_log(0, m.c_str()); }
void DebugLog(const char* m) { if (g_log) g_log(0, m); }
void ErrorLog(const std::string& m) { if (g_log) g_log(1, m.c_str()); }
void ErrorLog(const char* m) { if (g_log) g_log(1, m); }

// A stub is `jmp qword ptr [rip+disp32]` (FF 25): the real address is in its slot. Anything else is taken as it is.
intptr_t KenshiLib::GetRealAddress(void* fn)
{
    unsigned char* p = (unsigned char*)fn;
    if (p && p[0] == 0xFF && p[1] == 0x25)
        return *(intptr_t*)(p + 6 + *(int*)(p + 2));
    return (intptr_t)fn;
}

KenshiLib::HookStatus KenshiLib::AddHook(void* target, void* detour, void** original)
{
    if (target && g_detour && g_detour(target, detour, original))
        return KenshiLib::SUCCESS;
    ++g_hookFails;
    return KenshiLib::FAIL;
}

void* TrainerRva(uintptr_t steam65Rva)
{
    if (steam65Rva == 0x212F3C0)
        return (void*)(g_base + K_CLOCK);
    for (size_t i = 0; i < sizeof(K_RAW) / sizeof(K_RAW[0]); ++i)
        if (K_RAW[i].rva65 == steam65Rva)
            return (void*)(g_base + K_RAW[i].rva);
    return NULL;
}

// ---- helpers for the C API ----
static int Put(char* out, int n, const std::string& s)
{
    if (!out || n <= 0)
        return -(int)s.size() - 1;
    if ((int)s.size() >= n)
        return -(int)s.size() - 1;
    memcpy(out, s.c_str(), s.size() + 1);
    return (int)s.size();
}

static std::string Num(double v) { char b[32]; sprintf_s(b, "%g", v); return b; }
static std::string Int(int v) { char b[16]; sprintf_s(b, "%d", v); return b; }
static std::string Hex(const void* p) { char b[32]; sprintf_s(b, "%llX", (unsigned long long)(uintptr_t)p); return b; }
static const void* FromHex(const std::string& s) { return (const void*)(uintptr_t)_strtoui64(s.c_str(), NULL, 16); }

// "name=value;name=value"
static std::string Arg(const char* args, const char* name)
{
    std::string a(args ? args : ""), key = std::string(name) + "=";
    size_t at = 0;
    while (at < a.size())
    {
        size_t end = a.find(';', at);
        if (end == std::string::npos)
            end = a.size();
        if (a.compare(at, key.size(), key) == 0)
            return a.substr(at + key.size(), end - at - key.size());
        at = end + 1;
    }
    return std::string();
}

struct Bad { std::string why; Bad(const std::string& w) : why(w) {} }; // bad input, reported as such

static Character* NeedOwn() { Character* c = SelectedOwn(); if (!c) throw Bad("select a squad member first"); return c; }
static Character* NeedAny() { Character* c = SelectedAny(); if (!c) throw Bad("select a character first"); return c; }
static Character* NeedNpc()
{
    Character* c = ou && ou->player ? ou->player->selectedObject.getCharacter() : NULL;
    if (!c || c->isPlayerCharacter())
        throw Bad("click an NPC first");
    return c;
}
static Faction* NeedFaction()
{
    Faction* f = ou && ou->player ? ou->player->getFaction() : NULL;
    if (!f)
        throw Bad("load a save first");
    return f;
}

struct Toggle { const char* id; bool* flag; };
static const Toggle TOGGLES[] = {
    { "god", &g_god }, { "noHunger", &g_noHunger }, { "noEncumbrance", &g_noEncumbrance },
    { "weatherImmune", &g_weatherImmune }, { "perfectStealth", &g_perfectStealth }, { "weightless", &g_weightless }, { "infiniteSupplies", &g_infiniteSupplies },
    { "instantResearch", &g_instantResearch }, { "freeResearch", &g_freeResearch }, { "freeConstruction", &g_freeConstruction },
    { "freePower", &g_freePower }, { "npcBeasts", &g_npcBeasts }, { "npcWeaklings", &g_npcWeaklings },
    { "npcInvincible", &g_npcInvincible }, { "npcFast", &g_npcFast }, { "npcStrong", &g_npcStrong },
    { "chaos", &g_chaos }, { "raids", &g_raids }, { "freezeTime", &g_freezeTime },
};

struct Mult { const char* id; Multiplier* m; };
static const Mult MULTS[] = {
    { "moveSpeed", &g_speedMult }, { "damage", &g_damageMult }, { "damageTaken", &g_damageTakenMult }, { "xp", &g_xpMult },
    { "buildSpeed", &g_buildMult }, { "productionSpeed", &g_productionMult }, { "researchSpeed", &g_researchMult },
    { "gameSpeed", &g_gameSpeed },
    { "bleeding", &g_rules[0].m }, { "bloodRecovery", &g_rules[1].m }, { "woundHealing", &g_rules[2].m },
    { "knockoutTime", &g_rules[3].m }, { "starving", &g_rules[4].m }, { "itemPrices", &g_rules[5].m },
    { "carryWeight", &g_rules[6].m }, { "prisonTime", &g_rules[7].m },
};

static int NearestStep(const float* steps, int count, double v)
{
    int best = 0;
    for (int i = 1; i < count; ++i)
        if (fabs(steps[i] - v) < fabs(steps[best] - v))
            best = i;
    return best;
}

// the side effects of the mod's OnToggle (its button handler)
static void SetToggle(bool* flag, bool on)
{
    if (*flag == on)
        return;
    *flag = on;
    if (flag == &g_noHunger)
        g_hunger.clear();
    if (flag == &g_weightless && !on)
        RestoreAllWeights();
    if (flag == &g_npcFast)
        RecalcNpcRunSpeed();
}

// the side effects of the mod's OnMultiplier
static void SetMultiplier(Multiplier* m, double v)
{
    int step = NearestStep(m->steps, m->count, v);
    Rule* rule = NULL;
    for (int i = 0; i < RULE_COUNT; ++i)
        if (m == &g_rules[i].m)
            rule = &g_rules[i];
    if (rule && con && m->step == 0)
        ApplyRules(); // keep the game's values before scaling them (the mod read them once a second while off)
    m->step = step;
    if (m == &g_gameSpeed && ou)
        ou->setGameSpeed(m->value(), false);
    if (m == &g_speedMult)
        RecalcRunSpeed();
    if (rule && con)
    {
        if (m->step == 0)
            RestoreRule(*rule);
        ApplyRules();
    }
}

static void SetSquadSize(double v)
{
    if (!con)
        throw Bad("load a save first");
    int step = 0;
    for (int i = 0; i < 4; ++i)
        if (fabs(SQUAD_SIZES[i] - v) < fabs(SQUAD_SIZES[step] - v))
            step = i;
    if (g_squadSizeStep == 0 && step != 0)
        g_defaultSquadSize = con->MAX_SQUAD_SIZE;
    g_squadSizeStep = step;
    ApplySquadSize();
}

static std::string Done(const char* what, int n) { return std::string(what) + ": " + Int(n); }

static GameData* NeedData(const std::string& key)
{
    GameData* d = key.empty() || !ou ? NULL : ou->gamedata.getData(key);
    if (!d)
        throw Bad("pick an entry first");
    return d;
}

void KeepMakerModels(GameData* maker, std::vector<GameData*>& models); // Items.cpp
static GameData* Picked(itemType type, const std::string& id, const char* what);
// Weapon manufacturer and model picked in their own list rows (stringID; empty: the first, as the mod's spawner).
static std::string g_maker, g_model;

// The spawner's choices: every weapon manufacturer, and the picked one's models except crossbow ones (they only fit crossbows).
static void WeaponParts(itemType type, std::vector<GameData*>& all)
{
    ListedData(type, all);
    if (type != MATERIAL_SPECS_WEAPON)
        return;
    std::vector<GameData*> crossbows, keep;
    ListedData(CROSSBOW, crossbows);
    for (size_t i = 0; i < all.size(); ++i)
    {
        bool isCrossbow = all[i]->name.find("Crossbow") != std::string::npos;
        for (size_t k = 0; k < crossbows.size() && !isCrossbow; ++k)
            isCrossbow = crossbows[k]->name == all[i]->name;
        if (!isCrossbow)
            keep.push_back(all[i]);
    }
    all = keep;
    KeepMakerModels(Picked(WEAPON_MANUFACTURER, g_maker, "manufacturer"), all);
}

static GameData* Picked(itemType type, const std::string& id, const char* what)
{
    std::vector<GameData*> all;
    WeaponParts(type, all);
    for (size_t i = 0; i < all.size(); ++i)
        if (id.empty() || all[i]->stringID == id)
            return all[i];
    throw Bad(std::string("the picked ") + what + " is gone, pick again");
}

static Faction* PickedFaction(const std::string& key)
{
    const lektor<Faction*>* all = ou && ou->factionMgr ? ou->factionMgr->getAllFactions() : NULL;
    for (uint32_t i = 0; all && i < all->size(); ++i)
        if ((const void*)(*all)[i] == FromHex(key))
            return (*all)[i];
    throw Bad("the faction list changed, pick again");
}

static std::string Act(const std::string& id, int verb, const char* args, const std::string& key)
{
    if (id == "healSquad") { OnHealSquad(NULL); return "Squad healed"; }
    if (id == "addCats") { AddFactionMoney(NeedFaction(), 10000); return "+10,000 cats"; }
    if (id == "setCats")
    {
        NeedFaction();
        std::string v = Arg(args, "amount");
        if (!SetCats(v)) throw Bad("type a whole number from 0 to 1,000,000,000");
        return "Cats set to " + v;
    }
    if (id == "restoreLimbs") { OnRestoreLimbs(NULL); return "Limbs restored"; }
    if (id == "wakeUp") { OnWakeUp(NULL); return "Squad awake"; }
    if (id == "fillHunger") { OnFillHunger(NULL); return "Hunger filled"; }
    if (id == "clearBounties") { OnClearBounties(NULL); return "Bounties cleared"; }
    if (id == "freeSlaves") { OnFreeSlaves(NULL); return "Slaves freed, shackles removed"; }
    if (id == "maxSkills") { SetAllSkills(NeedOwn(), 100.0f); return "Skills at 100"; }
    if (id == "renameCharacter")
    {
        std::string name = Arg(args, "name");
        Character* c = NeedOwn();
        if (name.empty()) throw Bad("type a name first");
        c->setName(name);
        return "Renamed to " + name;
    }
    if (id == "renameSquad")
    {
        std::string name = Arg(args, "name");
        if (name.empty()) throw Bad("type a name first");
        if (!SetSquadName(NeedOwn(), name)) throw Bad("the selected character has no squad");
        return "Squad renamed to " + name;
    }
    if (id == "noHungerSelected")
    {
        Character* c = NeedOwn();
        OnNoHungerSelected(NULL);
        return std::string("No hunger ") + (g_noHungerChars.count(KeyOf(c)) ? "on" : "off") + " for " + c->getName();
    }
    if (id == "teleport") { NeedOwn(); OnTeleport(NULL); return "Teleported to the camera"; }
    if (id == "clone") { Character* n = CloneCharacter(NeedOwn()); if (!n) throw Bad("could not clone"); return "Cloned " + n->getName(); }
    if (id == "animalAge")
    {
        Character* c = NeedAny();
        if (!c->isAnimal()) throw Bad("select an animal first");
        OnAnimalNextAge(NULL);
        return "Age: " + c->isAnimal()->getAgeString();
    }
    if (id == "recruitSelected") { Character* c = NeedNpc(); ou->player->recruit(c, false); return "Recruited " + c->getName(); }
    if (id == "recruitNewSquad") { Character* c = NeedNpc(); OnRecruitNewSquad(NULL); return "Recruited " + c->getName() + " into a new squad"; }
    if (id == "knockOut") { NeedAny()->medical.knockoutForceTimer(60.0f); return "Knocked out"; }
    if (id == "removeLimbs") { RemoveLimbs(NeedAny()); return "Limbs removed"; }
    if (id == "kill") { KillCharacter(NeedNpc()); return "Killed"; }
    if (id == "restockTrader") { if (!RestockTrader(NeedNpc())) throw Bad("click a trader first"); return "Trader restocked"; }
    if (id == "despawn") { NeedNpc(); OnDespawn(NULL); return "Despawned"; }
    if (id == "learnBlueprints") { NeedFaction(); return Done("Blueprints learned", LearnAllBlueprints()); }
    if (id == "fillStorages") { NeedFaction(); return Done("Storage slots filled", FillStoragesNearCamera()); }
    if (id == "finishBuildings") { NeedFaction(); return Done("Buildings finished", FinishBuildingsNearCamera()); }
    if (id == "growFarms") { NeedFaction(); return Done("Farms grown", GrowFarmsNearCamera()); }
    if (id == "unlockDoors") { NeedFaction(); return Done("Doors unlocked", UnlockDoorsNearCamera()); }
    if (id == "revealTowns") { OnRevealTowns(NULL); return "Towns revealed"; }
    if (id == "skipMorning" || id == "skipNight")
    {
        if (!SkipToHour(id == "skipMorning" ? 7.0f : 21.0f)) throw Bad("load a save first");
        return id == "skipMorning" ? "Skipped to 7:00" : "Skipped to 21:00";
    }
    if (id == "nextWeather") { GameData* w = NextWeather(); if (!w) throw Bad("no weather to change here"); return "Weather: " + w->name; }
    if (id == "nextSeason") { GameData* s = NextSeason(); if (!s) throw Bad("no season to change here"); return "Season: " + s->name; }
    if (id == "setHour")
    {
        std::string h = Arg(args, "hour");
        if (!SetHour(h)) throw Bad("type an hour from 0 to 23.99");
        return "Time set to " + h;
    }
    if (id == "removeAllLimbs") { OnRemoveLimbsEveryone(NULL); return "Every NPC's limbs removed"; }
    if (id == "takeOverTown") { TownBase* t = TakeOverTown(); if (!t) throw Bad("the selected character is in no town"); return "Took over " + t->getName(); }
    if (id == "alarmOn" || id == "alarmOff")
    {
        TownBase* t = SetTownAlarm(id == "alarmOn" ? ALARM_INTRUDER : ALARM_NONE);
        if (!t) throw Bad("the selected character is in no town");
        return std::string("Alarm ") + (id == "alarmOn" ? "on" : "off") + " in " + t->getName();
    }
    if (id == "ruinBuildings") { NeedFaction(); return Done("Buildings ruined", SetBuildingsDestroyed(true)); }
    if (id == "repairRuins") { NeedFaction(); return Done("Buildings repaired", SetBuildingsDestroyed(false)); }
    if (id == "allyAll") { NeedFaction(); OnAllyAll(NULL); return "Allied with every faction"; }
    if (id == "randomSkills") { OnRandomSkills(NULL); return "Random skills for every NPC"; }
    if (id == "factionWar") { NeedFaction(); OnFactionWar(NULL); return "All factions at war"; }
    if (id == "hatesYou") { NeedFaction(); OnEveryoneHatesYou(NULL); return "Everyone hates you"; }
    if (id == "healNearby") { OnHealNearby(NULL); return "Healed everyone near the camera"; }
    if (id == "recruitNearby") { NeedFaction(); OnRecruitNearby(NULL); return "Recruited everyone near the camera"; }
    if (id == "knockOutNearby") { OnKnockOutNearby(NULL); return "Knocked out everyone near the camera"; }
    if (id == "killNearby") { OnKillNearby(NULL); return "Killed everyone near the camera"; }
    if (id == "removeLimbsNearby") { OnRemoveLimbsNearby(NULL); return "Limbs removed near the camera"; }

    // lists
    if (id == "xpSkill")
    {
        int s = atoi(key.c_str());
        if (key.empty() || s < STAT_STRENGTH || s >= STAT_END || !g_skillXp[s].steps) throw Bad("pick a skill first");
        g_skillXp[s].step = verb < 0 || verb >= MULT_COUNT ? 0 : verb;
        return CharStats::getStatName((StatsEnumerated)s) + ": x" + Num(g_skillXp[s].value());
    }
    if (id == "skills")
    {
        Character* c = NeedOwn();
        int s = atoi(key.c_str());
        if (key.empty() || s < STAT_STRENGTH || s >= STAT_END) throw Bad("pick a skill first");
        if (verb < 0 || verb >= SKILL_STEP_COUNT) throw Bad("pick a step first");
        StepSkill(c, (StatsEnumerated)s, SKILL_STEPS[verb]);
        return CharStats::getStatName((StatsEnumerated)s) + ": " + Num(c->getStats()->getStat((StatsEnumerated)s, true));
    }
    if (id == "factions")
    {
        Faction* me = NeedFaction();
        Faction* f = PickedFaction(key);
        float v = me->relations->getFactionRelation(f) + (verb == 0 ? 25.0f : -25.0f); // the mod's StepFaction
        v = v > 100.0f ? 100.0f : (v < -100.0f ? -100.0f : v);
        me->relations->setRelation(f, v);
        f->relations->setRelation(me, v);
        return f->getName() + ": " + Num(v);
    }
    if (id == "research")
    {
        NeedFaction();
        GameData* tech = NeedData(key);
        if (!LearnResearch(tech)) throw Bad("already known, or it needs another research first");
        return "Learned " + tech->name;
    }
    if (id == "presets") // the mod's ApplyPreset, row by row through the same side effects as a single row
    {
        int p = key.empty() ? -1 : atoi(key.c_str());
        if (p < 0 || p >= PRESET_COUNT) throw Bad("pick a preset first");
        for (int i = 0; i < BALANCE_COUNT; ++i)
            SetMultiplier(BALANCE[i], PRESETS[p].v[i]);
        return std::string("Preset: ") + PRESETS[p].name;
    }
    if (id == "spots")
    {
        int n = key.empty() ? 0 : atoi(key.c_str());
        if (n < 1 || n > SPOT_COUNT) throw Bad("pick a spot first");
        if (verb == 0)
        {
            if (!SaveSpot(n)) throw Bad("load a save first");
            return "Spot " + Int(n) + " saved";
        }
        int moved = GoToSpot(n);
        if (!moved) throw Bad("spot " + Int(n) + " is empty");
        return "Moved to spot " + Int(n) + ": " + Int(moved);
    }
    if (id == "travel")
    {
        if (key.empty()) throw Bad("pick a town first");
        TownBase* t = (TownBase*)FromHex(key);
        if (!TravelTo(t)) throw Bad("the town list changed, pick again");
        return "Travelled to " + t->getName();
    }
    if (id == "items" || id == "weapons")
    {
        Character* c = NeedOwn();
        GameData* d = NeedData(key);
        int quantity = verb == 1 ? 10 : 1;
        int given;
        if (id == "weapons")
            given = SpawnItem(c, d, Picked(WEAPON_MANUFACTURER, g_maker, "manufacturer"),
                Picked(MATERIAL_SPECS_WEAPON, g_model, "model"), 0, 1, quantity);
        else
        {
            bool level = d->type == ARMOUR || d->type == LIMB_REPLACEMENT || d->type == CROSSBOW;
            given = SpawnItem(c, d, NULL, NULL, level ? ArmourLevel(Arg(args, "level"), 0) : 0, d->type == ITEM ? 0 : 2, quantity);
        }
        if (!given) throw Bad("the game made no item from " + d->name);
        return "Gave " + Int(given) + " x " + d->name;
    }
    if (id == "weaponMaker" || id == "weaponModel")
    {
        bool maker = id == "weaponMaker";
        GameData* d = Picked(maker ? WEAPON_MANUFACTURER : MATERIAL_SPECS_WEAPON, NeedData(key)->stringID, maker ? "manufacturer" : "model");
        (maker ? g_maker : g_model) = d->stringID;
        if (maker)
            g_model.clear(); // the old model may not be one of this manufacturer's
        return std::string(maker ? "Manufacturer: " : "Model: ") + d->name;
    }
    if (id == "squads")
    {
        GameData* d = NeedData(key);
        if (!SpawnSquad(d)) throw Bad("the game spawned no squad from " + d->name);
        return "Spawned " + d->name;
    }
    throw std::invalid_argument("unknown");
}

static void Line(std::string& out, const std::string& key, const std::string& label) { out += key + "\t" + label + "\n"; }

static void Records(std::string& out, const itemType* types, int count, const char* const* names)
{
    std::vector<std::pair<std::string, GameData*> > all;
    for (int t = 0; t < count; ++t)
    {
        std::vector<GameData*> part;
        ListedData(types[t], part);
        for (size_t i = 0; i < part.size(); ++i)
            all.push_back(std::make_pair(part[i]->name + (names ? std::string("  (") + names[t] + ")" : std::string()), part[i]));
    }
    std::sort(all.begin(), all.end());
    for (size_t i = 0; i < all.size(); ++i)
        Line(out, all[i].second->stringID, all[i].first);
}

static bool Entries(const std::string& id, std::string& out)
{
    if (id == "xpSkill" || id == "skills")
    {
        Character* c = id == "skills" ? SelectedOwn() : NULL;
        if (id == "skills" && !c)
            return true;
        for (int s = STAT_STRENGTH; s < STAT_END; ++s)
            if (s != STAT_HIVEMEDIC) // unused skill the game also names "Vet"
                Line(out, Int(s), CharStats::getStatName((StatsEnumerated)s) + "  " +
                    (c ? Num(c->getStats()->getStat((StatsEnumerated)s, true)) : "x" + Num(g_skillXp[s].value())));
        return true;
    }
    if (id == "research")
    {
        const itemType types[] = { RESEARCH };
        Records(out, types, 1, NULL);
        return true;
    }
    if (id == "presets")
    {
        for (int p = 0; p < PRESET_COUNT; ++p)
            Line(out, Int(p), PRESETS[p].name);
        return true;
    }
    if (id == "spots")
    {
        for (int n = 1; n <= SPOT_COUNT; ++n)
        {
            Ogre::Vector3 pos;
            Line(out, Int(n), "Spot " + Int(n) + (ReadSpot(n, pos) ? "" : "  (empty)"));
        }
        return true;
    }
    if (id == "factions")
    {
        Faction* me = ou && ou->player ? ou->player->getFaction() : NULL;
        const lektor<Faction*>* all = me && ou->factionMgr ? ou->factionMgr->getAllFactions() : NULL;
        for (uint32_t i = 0; all && i < all->size(); ++i)
        {
            Faction* f = (*all)[i];
            if (f != me && !f->getName().empty())
                Line(out, Hex(f), f->getName() + "  " + Num(me->relations->getFactionRelation(f)));
        }
        return true;
    }
    if (id == "travel") // the mod's FillTowns: sorted, repeated names numbered
    {
        if (!shou || !shou->townList)
            return true;
        lektor<RootObject*>& towns = shou->townList->getAllTowns();
        std::vector<TownBase*> rows;
        for (uint32_t i = 0; i < towns.size(); ++i)
            if (towns[i] && !towns[i]->getName().empty())
                rows.push_back(static_cast<TownBase*>(towns[i]));
        std::sort(rows.begin(), rows.end(), ByTownName);
        for (size_t i = 0, n = 1; i < rows.size(); ++i)
        {
            std::string name = rows[i]->getName();
            n = i > 0 && rows[i - 1]->getName() == name ? n + 1 : 1;
            if (n > 1 || (i + 1 < rows.size() && rows[i + 1]->getName() == name))
                name += " (" + Int((int)n) + ")";
            Line(out, Hex(rows[i]), name);
        }
        return true;
    }
    if (id == "items")
    {
        static const itemType types[] = { ITEM, ARMOUR, CROSSBOW, CONTAINER, LIMB_REPLACEMENT, MAP_ITEM };
        static const char* const names[] = { "Items", "Armour", "Other", "Other", "Other", "Other" };
        if (ou) Records(out, types, 6, names);
        return true;
    }
    if (id == "weapons" || id == "squads")
    {
        itemType t = id == "weapons" ? WEAPON : SQUAD_TEMPLATE;
        if (ou) Records(out, &t, 1, NULL);
        return true;
    }
    if (id == "weaponMaker" || id == "weaponModel")
    {
        bool maker = id == "weaponMaker";
        const std::string& picked = maker ? g_maker : g_model;
        std::vector<GameData*> all;
        if (ou) WeaponParts(maker ? WEAPON_MANUFACTURER : MATERIAL_SPECS_WEAPON, all);
        for (size_t i = 0; i < all.size(); ++i) // the list's order: the first is the spawner's default
            Line(out, all[i]->stringID, all[i]->name + ((picked.empty() ? i == 0 : all[i]->stringID == picked) ? "  (in use)" : ""));
        return true;
    }
    return false;
}

// ---- the C API ----
extern "C" __declspec(dllexport) int __cdecl kc_init(uintptr_t base, KcDetourFn detour, KcLogFn log)
{
    g_base = base;
    g_detour = detour;
    g_log = log;
    for (unsigned i = 0; i < K_FUNC_COUNT; ++i)
        kt_slots[i] = (void*)(base + K_FUNCS[i].rva);
    kt_ou = (GameWorld*)(base + K_OU);
    kt_con = (GlobalConstants*)(base + K_CON);
    kt_shou = (SharedKing*)(base + K_SHOU);
    for (int s = STAT_STRENGTH; s < STAT_END; ++s) // the mod set these up with its XP window
    {
        Multiplier m = { "", 0, MULT_STEPS, MULT_COUNT };
        if (s != STAT_HIVEMEDIC)
            g_skillXp[s] = m;
    }
    g_hookFails = 0;
    try { StartCheats(); }
    catch (const std::exception& e) { g_log(1, (std::string("start failed: ") + e.what()).c_str()); return -1; }
    catch (...) { g_log(1, "start failed: unknown C++ exception"); return -1; }
    return g_hookFails;
}

extern "C" __declspec(dllexport) int __cdecl kc_live()
{
    try
    {
        const lektor<Character*>* s = Squad();
        return s && s->size() > 0 ? 1 : 0;
    }
    catch (...) { return 0; }
}

extern "C" __declspec(dllexport) int __cdecl kc_tick(float dt)
{
    try { CheatTick(dt); return 0; }
    catch (const std::exception& e) { g_log(1, (std::string("tick failed: ") + e.what()).c_str()); }
    catch (...) { g_log(1, "tick failed: unknown C++ exception"); }
    return 2;
}

static int SetById(const char* id, double value)
{
    for (size_t i = 0; i < sizeof(TOGGLES) / sizeof(TOGGLES[0]); ++i)
        if (!strcmp(id, TOGGLES[i].id)) { SetToggle(TOGGLES[i].flag, value != 0); return 0; }
    for (size_t i = 0; i < sizeof(MULTS) / sizeof(MULTS[0]); ++i)
        if (!strcmp(id, MULTS[i].id)) { SetMultiplier(MULTS[i].m, value); return 0; }
    if (!strcmp(id, "xpSkill"))
    {
        for (int s = STAT_STRENGTH; s < STAT_END; ++s) g_skillXp[s].step = 0;
        return 0;
    }
    if (!strcmp(id, "squadSize"))
    {
        try { SetSquadSize(value); } catch (const Bad&) { return 1; }
        return 0;
    }
    return -1;
}

extern "C" __declspec(dllexport) int __cdecl kc_set(const char* id, double value)
{
    try { return SetById(id, value); }
    catch (const std::exception& e) { g_log(1, (std::string(id) + " failed: " + e.what()).c_str()); }
    catch (...) { g_log(1, (std::string(id) + " failed: unknown C++ exception").c_str()); }
    return 2;
}

extern "C" __declspec(dllexport) int __cdecl kc_read(const char* id, double* value)
{
    for (size_t i = 0; i < sizeof(MULTS) / sizeof(MULTS[0]); ++i)
        if (!strcmp(id, MULTS[i].id)) { *value = MULTS[i].m->value(); return 1; }
    if (!strcmp(id, "squadSize")) { *value = SQUAD_SIZES[g_squadSizeStep]; return 1; }
    return 0; // reads only static tables: nothing to throw
}

extern "C" __declspec(dllexport) int __cdecl kc_act(const char* id, int verb, const char* args, const char* key, char* out, int n)
{
    try
    {
        Put(out, n, Act(id, verb, args, key ? key : ""));
        return 0;
    }
    catch (const Bad& b) { Put(out, n, b.why); return 1; }
    catch (const std::invalid_argument&) { return -1; }
    catch (const std::exception& e) { Put(out, n, e.what()); return 2; }
    catch (...) { Put(out, n, "unknown C++ exception"); return 2; }
}

extern "C" __declspec(dllexport) int __cdecl kc_entries(const char* id, const char*, char* out, int n)
{
    try
    {
        std::string text;
        if (!Entries(id, text))
            return -1;
        return Put(out, n, text);
    }
    catch (const std::exception& e) { Put(out, n, e.what()); return -2; }
    catch (...) { Put(out, n, "unknown C++ exception"); return -2; }
}
