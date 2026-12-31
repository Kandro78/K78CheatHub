// Cyberpunk.Module.dll: Cyberpunk 2077 (Steam, patch 2.5 and 2.51) rows on SeHost, injected after the game started; no RED4ext,
// redscript, Codeware or mod needed, and no game file is touched. The rows port the Cyberpunk 2077 Cheat Menu's cheats
// (src\CheatMenu.reds) to calls of the game's own script functions through its RTTI (rtti.cpp, the RED4ext SDK headers),
// with addresses from the game's own bin\x64\cyberpunk2077_addresses.json (addresses.cpp), so a patch needs no new offsets
// as long as CDPR ships the matching file and keeps the functions (2.51 inlined two: the stand-ins in addresses.cpp). The frame is red::GameAppRunningState::OnTick (main thread, every frame in
// the main menu and in play). The mod's five @wrapMethod cheats (5x damage, half damage, one-hit kills, Double XP, free
// crafting) are one detour on the game's script runner ("script hooks" below). Left out: the mod's menu-key settings.
#include "addresses.h"
#include "host.h"
#include "rtti.h"
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <climits>
#include <cmath>
#include <map>
#include <mutex>
#include <set>

using namespace cp;
using RED4ext::CName;
using RED4ext::TweakDBID;
using RED4ext::ItemID;
using RED4ext::ScriptGameInstance;
using StatsID = RED4ext::game::StatsObjectID;

namespace
{
    constexpr uint32_t FRAME_HASH = 3592689218; // red::GameAppRunningState::OnTick
    const CName SOURCE = "K78CheatHub";        // our god mode, time dilation and police lock source

    // ---- game state ----
    bool inPlay = false;
    int frameNo = 0;

    struct Me
    {
        ScriptGameInstance gi;
        Obj player;
        WObj weak;
        uint64_t eid = 0;
        StatsID stats{};
    };

    Obj PlayerOrNull()
    {
        auto gi = Game();
        return Glob("GetPlayer", { &gi }).obj();
    }

    Me P()
    {
        if (!inPlay) throw se::InputError("Load a save first.");
        Me m;
        m.player = Glob("GetPlayer", { &m.gi }).obj();
        if (!m.player) throw se::InputError("Load a save first.");
        m.weak = WObj(m.player);
        m.eid = Method(m.player, "GetEntityID").as<uint64_t>();
        m.stats.entityHash = m.eid;
        m.stats.idType = RED4ext::game::StatIDType::EntityID;
        return m;
    }

    Obj Sys(const char* getter)
    {
        auto gi = Game();
        auto s = Static("GameInstance", getter, { &gi }).obj();
        if (!s) throw std::runtime_error(std::string("GameInstance.") + getter + " gave nothing");
        return s;
    }

    // An enum value into a property, by the property type's size.
    void SetEnum(CClass* cls, void* inst, const char* prop, const char* enumName, const char* value)
    {
        auto p = cls->GetProperty(prop);
        if (!p) throw std::runtime_error(std::string("no property ") + prop);
        int64_t v = Enum(enumName, value);
        memcpy(Prop(cls, inst, prop), &v, p->type->GetSize());
    }

    StatsID StatsOf(uint64_t entity)
    {
        StatsID s{};
        s.entityHash = entity;
        s.idType = RED4ext::game::StatIDType::EntityID;
        return s;
    }

    bool IsA(const Obj& o, const char* cls) { return o && o.instance->GetType()->IsA(Class(cls)); }

    template<class T> T Get(const Val& v) { return v.as<T>(); }

    // ---- stat modifiers the module added, by key: removed on off, dropped with the session ----
    std::map<std::string, std::pair<StatsID, Obj>> mods;

    void Mod(const std::string& key, StatsID obj, const char* stat, const char* type, float value, bool on)
    {
        auto ss = Sys("GetStatsSystem");
        auto it = mods.find(key);
        if (it != mods.end())
        {
            Method(ss, "RemoveModifier", { &it->second.first, &it->second.second });
            mods.erase(it);
        }
        if (!on) return;
        int64_t st = Enum("gamedataStatType", stat), ty = Enum("gameStatModifierType", type);
        Obj m = Static("RPGManager", "CreateStatModifier", { &st, &ty, &value }).obj();
        Method(ss, "AddModifier", { &obj, &m });
        mods[key] = { obj, m };
    }

    // ---- player development ----
    Obj DevData(const Me& m) { return Static("PlayerDevelopmentSystem", "GetData", { (void*)&m.player }).obj(); }

    void Queue(const Me& m, const Obj& req)
    {
        Obj sys = Static("PlayerDevelopmentSystem", "GetInstance", { (void*)&m.player }).obj();
        Method(sys, "QueueRequest", { (void*)&req });
    }

    int ProfLevel(const Obj& dev, const char* type)
    {
        int64_t t = Enum("gamedataProficiencyType", type);
        return Get<int32_t>(Method(dev, "GetProficiencyLevel", { &t }));
    }

    int ProfMax(const Obj& dev, const char* type)
    {
        int64_t t = Enum("gamedataProficiencyType", type);
        return Get<int32_t>(Method(dev, "GetProficiencyAbsoluteMaxLevel", { &t }));
    }

    void SetProf(const Me& m, const char* type, int level)
    {
        Obj req = New("SetProficiencyLevel");
        int64_t t = Enum("gamedataProficiencyType", type), why = Enum("telemetryLevelGainReason", "Ignore");
        int32_t lvl = level;
        Method(req, "Set", { (void*)&m.weak, &lvl, &t, &why });
        Queue(m, req);
    }

    std::string RaiseProf(const char* type, int max, const std::string& name)
    {
        auto m = P();
        auto dev = DevData(m);
        int lvl = ProfLevel(dev, type);
        if (max < 0) max = ProfMax(dev, type);
        if (lvl >= max) return name + " is already at the maximum (" + std::to_string(max) + ")";
        SetProf(m, type, lvl + 1);
        return name + " " + std::to_string(lvl) + " -> " + std::to_string(lvl + 1);
    }

    std::string AddPoints(const char* type, const std::string& done)
    {
        auto m = P();
        Obj req = New("AddDevelopmentPoints");
        int32_t one = 1;
        int64_t t = Enum("gamedataDevelopmentPointType", type);
        Method(req, "Set", { (void*)&m.weak, &one, &t });
        Queue(m, req);
        return done;
    }

    int AttributeLevel(const Obj& dev, int64_t stat)
    {
        Val list = Method(dev, "GetAttributes");
        auto arr = (RED4ext::CRTTIArrayType*)list.type;
        auto cls = Class("SAttribute");
        for (uint32_t i = 0; i < arr->GetLength(list.p); i++)
        {
            void* e = arr->GetElement(list.p, i);
            if (*(int32_t*)Prop(cls, e, "attributeName") == (int32_t)stat) return *(int32_t*)Prop(cls, e, "value");
        }
        return 0;
    }

    std::string RaiseAttribute(const char* stat, const std::string& name)
    {
        auto m = P();
        int64_t st = Enum("gamedataStatType", stat);
        int lvl = AttributeLevel(DevData(m), st);
        if (lvl >= 20) return name + " is already at the maximum (20)";
        Obj req = New("SetAttribute");
        float to = (float)(lvl + 1);
        Method(req, "Set", { (void*)&m.weak, &to, &st });
        Queue(m, req);
        return name + " " + std::to_string(lvl) + " -> " + std::to_string(lvl + 1);
    }

    // ---- items ----
    ItemID ItemOf(TweakDBID id) { return Get<ItemID>(Static("ItemID", "FromTDBID", { &id })); }

    int Quantity(const Me& m, const Obj& ts, ItemID item)
    {
        return Get<int32_t>(Method(ts, "GetItemQuantity", { (void*)&m.player, &item }));
    }

    void Give(const Me& m, const Obj& ts, ItemID item, int32_t n)
    {
        auto f = Fn(ts.instance->GetType(), "GiveItem", 4);
        Val tags = Param(f, 3);
        Call(ts.instance, f, { (void*)&m.player, &item, &n, tags.p });
    }

    // Everything carried of one record (non-stacking items have one entry each).
    int Carried(const Me& m, const Obj& ts, TweakDBID id)
    {
        auto f = Fn(ts.instance->GetType(), "GetItemList", 2);
        Val list = Param(f, 1);
        Call(ts.instance, f, { (void*)&m.player, list.p });
        auto arr = (RED4ext::CRTTIArrayType*)list.type;
        int n = 0;
        for (uint32_t i = 0; i < arr->GetLength(list.p); i++)
        {
            Obj d = ((WObj*)arr->GetElement(list.p, i))->Lock();
            if (!d) continue;
            if (Get<ItemID>(Method(d, "GetID")).tdbid == id) n += Get<int32_t>(Method(d, "GetQuantity"));
        }
        return n;
    }

    struct Item { TweakDBID id; std::string name, cat, quality; };
    std::vector<Item> catalog;
    bool catalogBuilt = false;

    // The mod's CategoryOf: "" = not offered (keys, quest shards, money shards, internal types).
    std::string CategoryOf(const std::string& t)
    {
        auto starts = [&](const char* p) { return t.rfind(p, 0) == 0; };
        if (starts("Wea_") || starts("Fla_")) return "Weapons";
        if (starts("Clo_")) return "Clothing";
        if (t == "Prt_Program") return "Quickhacks";
        if (starts("Cyb") || starts("Cyberware")) return "Cyberware";
        if (starts("Prt_")) return "Weapon mods";
        if (t == "Con_Ammo") return "Ammo";
        if (starts("Con_")) return "Consumables";
        if (t == "Gad_Grenade" || starts("Grenade")) return "Grenades";
        if (t == "Gen_CraftingMaterial") return "Crafting";
        if (t == "Gen_Junk" || t == "Gen_Jewellery" || t == "Gen_Misc" || t == "Gen_Tarot") return "Other";
        return "";
    }

    std::string QualityName(std::string q)
    {
        bool plus = q.size() > 4 && q.compare(q.size() - 4, 4, "Plus") == 0;
        if (plus) q.resize(q.size() - 4);
        static const char* tiers[] = { "Common", "Uncommon", "Rare", "Epic", "Legendary" };
        for (int i = 0; i < 5; i++) if (q == tiers[i]) return "Tier " + std::to_string(i + 1) + (plus ? "+" : "");
        return "";
    }

    std::string NameOrString(const Val& v)
    {
        if (!v.p) return "";
        if (v.type->GetName() == CName("String")) return Str(v);
        if (v.type->GetName() == CName("CName")) return v.as<CName>().ToString();
        return "";
    }

    // TweakDB's item records of the six item record types (each type lists only its own records, as TweakXL's GetRecords).
    void BuildCatalog()
    {
        if (catalogBuilt) return;
        auto tdb = RED4ext::TweakDB::Get();
        std::vector<Obj> records;
        for (auto type : { "gamedataItem_Record", "gamedataWeaponItem_Record", "gamedataGadget_Record", "gamedataGrenade_Record",
                           "gamedataClothing_Record", "gamedataConsumableItem_Record" })
        {
            RED4ext::rtti::IType* t = Class(type);
            std::shared_lock<RED4ext::SharedSpinLock> _(tdb->mutex01);
            if (auto list = tdb->recordsByType.Get(t))
                for (auto& h : *list) records.push_back(h);
        }
        CName quest("Quest");
        for (auto& r : records)
        {
            Obj itype = Method(r, "ItemType").obj();
            if (!itype) continue;
            auto cat = CategoryOf(EnumName("gamedataItemType", Get<int32_t>(Method(itype, "Type"))));
            if (cat.empty()) continue;
            auto name = Loc(Get<CName>(Method(r, "DisplayName")));
            if (name.empty()) continue;
            if (Get<bool>(Method(r, "TagsContains", { &quest }))) continue;
            Obj q = Method(r, "Quality").obj();
            catalog.push_back({ Get<TweakDBID>(Method(r, "GetID")), name, cat, q ? QualityName(NameOrString(Method(q, "Name"))) : "" });
        }
        std::sort(catalog.begin(), catalog.end(), [](const Item& a, const Item& b) { return a.name < b.name; });
        catalogBuilt = true;
        se::Log("item catalog: " + std::to_string(catalog.size()) + " of " + std::to_string(records.size()) + " records");
    }

    std::string Hex(uint64_t v) { char b[24]; sprintf_s(b, "%llX", v); return b; }

    std::string GiveFromList(const std::string& key, int qty)
    {
        if (key.empty()) throw se::InputError("Pick an item first.");
        BuildCatalog();
        TweakDBID id(strtoull(key.c_str(), nullptr, 16));
        auto it = std::find_if(catalog.begin(), catalog.end(), [&](const Item& i) { return i.id == id; });
        if (it == catalog.end()) throw se::InputError("Unknown item.");
        auto m = P();
        auto ts = Sys("GetTransactionSystem");
        int before = Carried(m, ts, id);
        Give(m, ts, ItemOf(id), qty);
        int got = Carried(m, ts, id) - before;
        // non-stacking items (weapons) arrive once per call
        for (int tries = 0; got > 0 && got < qty && tries < 100; tries++) { Give(m, ts, ItemOf(id), 1); got++; }
        got = Carried(m, ts, id) - before;
        return got > 0 ? "Added " + std::to_string(got) + " x " + it->name : "Could not add " + it->name;
    }

    // ---- combat helpers ----
    bool Protected(const Obj& npc)
    {
        auto gm = Sys("GetGodModeSystem");
        uint64_t id = Get<uint64_t>(Method(npc, "GetEntityID"));
        int64_t inv = Enum("gameGodModeType", "Invulnerable"), imm = Enum("gameGodModeType", "Immortal");
        return Get<bool>(Method(gm, "HasGodMode", { &id, &inv })) || Get<bool>(Method(gm, "HasGodMode", { &id, &imm }));
    }

    bool KillableAny(const Obj& npc)
    {
        if (!IsA(npc, "ScriptedPuppet")) return false;
        if (Get<bool>(Method(npc, "IsPlayer")) || Get<bool>(Method(npc, "IsDead"))) return false;
        return !Protected(npc);
    }

    bool Killable(const Obj& npc)
    {
        if (!KillableAny(npc)) return false;
        WObj w(npc);
        return Get<bool>(Glob("IsHostileTowardsPlayer", { &w }));
    }

    std::vector<Obj> HostilesNearby(const Me& m, float radius)
    {
        auto targeting = Sys("GetTargetingSystem");
        Val q = Glob("TSQ_EnemyNPC");
        auto qc = Class("TargetSearchQuery");
        Set<float>(qc, q.p, "maxDistance", radius);
        Set<bool>(qc, q.p, "filterObjectByDistance", true);
        auto f = Fn(targeting.instance->GetType(), "GetTargetParts", 3);
        Val parts = Param(f, 2);
        Call(targeting.instance, f, { (void*)&m.weak, q.p, parts.p });
        auto arr = (RED4ext::CRTTIArrayType*)parts.type;
        std::vector<Obj> out;
        for (uint32_t i = 0; i < arr->GetLength(parts.p); i++)
        {
            Obj comp = Static("TS_TargetPartInfo", "GetComponent", { arr->GetElement(parts.p, i) }).obj();
            if (!comp) continue;
            Obj npc = Method(comp, "GetEntity").obj();
            if (!npc || std::any_of(out.begin(), out.end(), [&](const Obj& o) { return o.instance == npc.instance; })) continue;
            if (Killable(npc)) out.push_back(npc);
        }
        return out;
    }

    void Kill(const Obj& npc, const Me& m)
    {
        bool no = false;
        Method(npc, "Kill", { (void*)&m.weak, &no, &no });
    }

    Obj ActiveWeapon(const Me& m) { return Static("ScriptedPuppet", "GetActiveWeapon", { (void*)&m.player }).obj(); }

    // ---- toggles: run(1) comes every frame while on; applied once, upkeep 4 times a second ----
    std::set<std::string> applied;
    bool Upkeep() { return frameNo % 15 == 0; }

    se::Row Toggle(const char* id, const char* label, const char* tab, const char* desc,
                   std::function<void(bool on)> apply, std::function<void()> keep = nullptr)
    {
        se::Row r;
        r.id = std::string("cp.") + id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Toggle;
        std::string key = id;
        r.run = [key, apply, keep](double) {
            if (!inPlay) return;
            if (!applied.count(key)) { applied.insert(key); apply(true); }
            if (keep && Upkeep()) keep();
        };
        r.off = [key, apply] {
            if (!applied.erase(key) || !inPlay) return; // out of play the session took the effect with it
            apply(false);
        };
        return r;
    }

    se::Row Action(const char* id, const char* label, const char* tab, const char* desc, std::function<std::string()> run, bool confirm = false)
    {
        se::Row r;
        r.id = std::string("cp.") + id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Action;
        std::string key = r.id, name = label;
        r.act = [run, confirm, key, name](double, const std::string&, const std::string&) -> std::string {
            static std::string pending;
            static ULONGLONG pendingAt = 0;
            if (confirm)
            {
                if (pending != key || GetTickCount64() - pendingAt > 5000) { pending = key; pendingAt = GetTickCount64(); return "Press again to confirm: " + name; }
                pending.clear();
            }
            return run();
        };
        return r;
    }

    // ---- per-toggle state ----
    std::vector<uint64_t> frozen;
    uint64_t recoilWeapon = 0;
    const char* AMMO[] = { "Ammo.HandgunAmmo", "Ammo.RifleAmmo", "Ammo.ShotgunAmmo", "Ammo.SniperRifleAmmo" };
    int ammoAdded[4] = {}, ammoTop[4] = {};
    const char* RECOIL[] = { "RecoilKickMin", "RecoilKickMax", "SpreadDefaultX", "SpreadDefaultY", "SpreadMaxX", "SpreadMaxY" };

    void TopUpPool(const Me& m, const char* pool)
    {
        auto pools = Sys("GetStatPoolsSystem");
        int64_t t = Enum("gamedataStatPoolType", pool);
        bool perc = true, noLimit = false;
        if (Get<float>(Method(pools, "GetStatPoolValue", { (void*)&m.stats, &t, &perc })) < 100.f)
        {
            float full = 100.f;
            Method(pools, "RequestSettingStatPoolValue", { (void*)&m.stats, &t, &full, (void*)&m.weak, &perc, &noLimit });
        }
    }

    void TopUpAmmo()
    {
        auto m = P();
        auto ts = Sys("GetTransactionSystem");
        for (int i = 0; i < 4; i++)
        {
            ItemID id = ItemOf(TweakDBID(AMMO[i]));
            int have = Quantity(m, ts, id);
            int target = ammoTop[i] > 0 ? ammoTop[i] : 500; // the game caps each type (shotgun 200, sniper 175)
            if (have < target)
            {
                Give(m, ts, id, target - have);
                int now = Quantity(m, ts, id);
                ammoAdded[i] += now - have;
                ammoTop[i] = now;
            }
            else if (ammoTop[i] == 0) ammoTop[i] = have;
        }
    }

    void TakeBackAmmo()
    {
        auto m = P();
        auto ts = Sys("GetTransactionSystem");
        for (int i = 0; i < 4; i++)
        {
            if (ammoAdded[i] > 0)
            {
                ItemID id = ItemOf(TweakDBID(AMMO[i]));
                int32_t take = (std::min)(ammoAdded[i], Quantity(m, ts, id));
                if (take > 0) Method(ts, "RemoveItem", { (void*)&m.player, &id, &take });
            }
            ammoAdded[i] = ammoTop[i] = 0;
        }
    }

    void ClearRecoil()
    {
        for (auto st : RECOIL) Mod(std::string("recoil.") + st, StatsOf(recoilWeapon), st, "Multiplier", 0, false);
        recoilWeapon = 0;
    }

    void KeepRecoil()
    {
        auto m = P();
        Obj held = ActiveWeapon(m);
        uint64_t id = held ? Get<uint64_t>(Method(held, "GetEntityID")) : 0;
        if (id == recoilWeapon) return;
        ClearRecoil();
        if (!held) return;
        recoilWeapon = id;
        for (auto st : RECOIL) Mod(std::string("recoil.") + st, StatsOf(id), st, "Multiplier", 0, true);
    }

    void KeepMagazine()
    {
        auto m = P();
        Obj wpn = ActiveWeapon(m);
        if (!wpn) return;
        uint32_t cap = Get<uint32_t>(Static("WeaponObject", "GetMagazineCapacity", { &wpn }));
        if (Get<uint32_t>(Static("WeaponObject", "GetMagazineAmmoCount", { &wpn })) >= cap) return;
        WObj w(wpn);
        auto f = Class("WeaponObject");
        CBaseFunction* ammoType = nullptr; // two one-parameter overloads: (wref<WeaponObject>) and (ItemID)
        for (auto s : f->staticFuncs)
            if (s->shortName == CName("GetAmmoType") && s->params.Size() == 1 && s->params[0]->type->GetType() == RED4ext::ERTTIType::WeakHandle) ammoType = s;
        if (!ammoType) throw std::runtime_error("game has no WeaponObject.GetAmmoType(wref)");
        ItemID ammo = Get<ItemID>(Call(nullptr, ammoType, { &w }));
        Obj evt = New("SetAmmoCountEvent");
        auto ec = Class("SetAmmoCountEvent");
        Set<ItemID>(ec, evt.instance, "ammoTypeID", ammo);
        Set<uint32_t>(ec, evt.instance, "count", cap);
        Method(wpn, "QueueEvent", { &evt });
    }

    void Unfreeze()
    {
        if (!inPlay) { frozen.clear(); return; }
        auto gi = Game();
        CName none;
        for (auto id : frozen)
        {
            Obj npc = Static("GameInstance", "FindEntityByID", { &gi, &id }).obj();
            if (npc && Get<bool>(Method(npc, "HasIndividualTimeDilation", { (void*)&SOURCE }))) Method(npc, "UnsetIndividualTimeDilation", { &none });
        }
        frozen.clear();
    }

    void KeepFrozen()
    {
        auto m = P();
        auto gi = Game();
        std::vector<uint64_t> live;
        for (auto id : frozen)
        {
            Obj npc = Static("GameInstance", "FindEntityByID", { &gi, &id }).obj();
            if (npc && IsA(npc, "ScriptedPuppet") && !Get<bool>(Method(npc, "IsDead"))) live.push_back(id);
        }
        frozen = live;
        for (auto& npc : HostilesNearby(m, 40.f))
        {
            if (frozen.size() >= 50 || Get<bool>(Method(npc, "HasIndividualTimeDilation", { (void*)&SOURCE }))) continue;
            float d = 0.01f, dur = 0;
            CName none;
            bool no = false;
            Method(npc, "SetIndividualTimeDilation", { (void*)&SOURCE, &d, &dur, &none, &none, &no, &no });
            frozen.push_back(Get<uint64_t>(Method(npc, "GetEntityID")));
        }
    }

    void God(bool on)
    {
        auto m = P();
        auto gm = Sys("GetGodModeSystem");
        int64_t t = Enum("gameGodModeType", "Invulnerable");
        Method(gm, on ? "AddGodMode" : "RemoveGodMode", { &m.eid, &t, (void*)&SOURCE });
    }

    void Police(bool active)
    {
        Obj req = New("TogglePreventionSystem");
        auto c = Class("TogglePreventionSystem");
        Set<CName>(c, req.instance, "sourceName", SOURCE);
        Set<bool>(c, req.instance, "isActive", active);
        auto gi = Game();
        float delay = 0;
        Static("PreventionSystem", "QueueRequest", { &gi, &req, &delay });
    }

    // ---- world ----
    int GameSeconds()
    {
        Val t = Method(Sys("GetTimeSystem"), "GetGameTime");
        return Get<int32_t>(Static("GameTime", "GetSeconds", { t.p }));
    }

    std::string AdvanceTime(int seconds)
    {
        P();
        auto ts = Sys("GetTimeSystem");
        int32_t to = GameSeconds() + seconds;
        Method(ts, "SetGameTimeBySeconds", { &to });
        Val t = Method(ts, "GetGameTime");
        int h = Get<int32_t>(Static("GameTime", "Hours", { t.p })), mi = Get<int32_t>(Static("GameTime", "Minutes", { t.p }));
        char b[32];
        sprintf_s(b, "Time is now %d:%02d", h, mi);
        return b;
    }

    int SecondsUntil(int hour)
    {
        Val t = Method(Sys("GetTimeSystem"), "GetGameTime");
        int now = Get<int32_t>(Static("GameTime", "Hours", { t.p })) * 3600 + Get<int32_t>(Static("GameTime", "Minutes", { t.p })) * 60
            + Get<int32_t>(Static("GameTime", "Seconds", { t.p }));
        int wait = hour * 3600 - now;
        return wait <= 0 ? wait + 86400 : wait;
    }

    std::string TeleportToMarker()
    {
        auto m = P();
        auto mappins = Sys("GetMappinSystem");
        auto f = Fn(mappins.instance->GetType(), "GetMappins", 2);
        int64_t target = Enum("gamemappinsMappinTargetType", "Map");
        Val pins = Param(f, 1);
        Call(mappins.instance, f, { &target, pins.p });
        auto arr = (RED4ext::CRTTIArrayType*)pins.type;
        int64_t custom = Enum("gamedataMappinVariant", "CustomPositionVariant");
        RED4ext::Vector4 pin{};
        bool found = false;
        for (uint32_t i = 0; i < arr->GetLength(pins.p) && !found; i++)
        {
            Obj p = *(Obj*)arr->GetElement(pins.p, i);
            if (p && Get<int32_t>(Method(p, "GetVariant")) == (int32_t)custom) { pin = Get<RED4ext::Vector4>(Method(p, "GetWorldPosition")); found = true; }
        }
        if (!found) return "No map marker: place one on the map first";
        // walkable ground near the marker (human navmesh), tried from several heights; without any, 2 m above it
        auto nav = Sys("GetNavigationSystem");
        auto rc = Class("NavigationFindPointResult");
        int64_t human = Enum("NavGenAgentSize", "Human"), ok = Enum("worldNavigationRequestStatus", "OK");
        RED4ext::Vector4 dest = pin;
        dest.Z += 2.f;
        for (float dz : { 0.f, 30.f, 80.f, -30.f })
        {
            RED4ext::Vector4 probe = pin;
            probe.Z += dz;
            float radius = 20.f;
            bool detail = false;
            Val r = Method(nav, "FindPointInSphereOnlyHumanNavmesh", { &probe, &radius, &human, &detail });
            if (*(int32_t*)Prop(rc, r.p, "status") == (int32_t)ok) { dest = *(RED4ext::Vector4*)Prop(rc, r.p, "point"); dest.Z += 0.5f; break; }
        }
        Val q = Method(m.player, "GetWorldOrientation");
        CBaseFunction* toEuler = nullptr; // (Quaternion) and (Transform) overloads
        for (auto s : Class("Quaternion")->staticFuncs)
            if (s->shortName == CName("ToEulerAngles") && s->params.Size() == 1 && s->params[0]->type == q.type) toEuler = s;
        if (!toEuler) throw std::runtime_error("game has no Quaternion.ToEulerAngles(Quaternion)");
        Val euler = Call(nullptr, toEuler, { q.p });
        Method(Sys("GetTeleportationFacility"), "Teleport", { (void*)&m.player, &dest, euler.p });
        return "Teleported to your map marker";
    }

    void TeleportPlayer(double x, double y, double z)
    {
        auto m = P();
        RED4ext::Vector4 dest{ (float)x, (float)y, (float)z + 0.1f, 1.f };
        Val q = Method(m.player, "GetWorldOrientation");
        CBaseFunction* toEuler = nullptr;
        for (auto s : Class("Quaternion")->staticFuncs)
            if (s->shortName == CName("ToEulerAngles") && s->params.Size() == 1 && s->params[0]->type == q.type) toEuler = s;
        if (!toEuler) throw std::runtime_error("game has no Quaternion.ToEulerAngles(Quaternion)");
        Val euler = Call(nullptr, toEuler, { q.p });
        Method(Sys("GetTeleportationFacility"), "Teleport", { (void*)&m.player, &dest, euler.p });
    }

    int UnlockedVehicles()
    {
        auto vs = Sys("GetVehicleSystem");
        auto f = Fn(vs.instance->GetType(), "GetPlayerUnlockedVehicles", 1);
        Val list = Param(f, 0);
        Call(vs.instance, f, { list.p });
        return (int)((RED4ext::CRTTIArrayType*)list.type)->GetLength(list.p);
    }

    // ---- script hooks: the mod's @wrapMethod cheats ----
    // One detour on the function that runs a script function's bytecode: rtti::Function::InternalCall (native callers) and
    // the VM's call opcode (script callers) both end in it (Cyberpunk2077.exe 2.5 and 2.51; no symbol in the address file, found by
    // its callers). Arguments are in the frame's params buffer at each parameter's valueOffset. The hook runs on whatever
    // thread runs the script, so it uses only what PrepareHooks resolved on the main thread, and any fault or error
    // switches all five cheats off instead of taking the game down.
    constexpr uint32_t RUN_SCRIPT_HASH = 588193222;
    using RunScript_t = bool (*)(CBaseFunction*, RED4ext::CStackFrame*, void*, RED4ext::rtti::IType*);
    RunScript_t runScript = nullptr;
    std::atomic<bool> hDmg5{ false }, hHalf{ false }, hOneHit{ false }, hXp2{ false }, hCraft{ false }, hGod{ false };

    struct
    {
        bool ready = false;
        CBaseFunction *modify = nullptr, *addXp = nullptr, *craft = nullptr, *upgrade = nullptr, *damaged = nullptr;
        CBaseFunction *addFlag = nullptr, *getInstigator = nullptr, *getValues = nullptr, *setValues = nullptr;
        RED4ext::CProperty *attackData = nullptr, *target = nullptr, *computed = nullptr, *evtHit = nullptr, *total = nullptr;
        CClass *hitEvent = nullptr, *damageEvent = nullptr, *player = nullptr;
        uint32_t xpAmount = 0, xpReason = 0;
    } H;

    std::mutex hookMutex;
    std::string hookError;
    std::vector<std::pair<WObj, WObj>> pendingKills;

    void HookStop(const char* why)
    {
        hDmg5 = hHalf = hOneHit = hXp2 = hCraft = hGod = false;
        {
            std::lock_guard<std::mutex> g(hookMutex);
            if (hookError.empty()) hookError = why;
            pendingKills.clear();
        }
        se::Log(std::string("script hooks switched off: ") + why);
    }

    void HookNote(int which, const std::string& text) // the first three uses of each cheat, for the log
    {
        static std::atomic<int> shown[6];
        if (shown[which]++ < 3) se::Log(text);
    }

    // Double XP: experience the game awards (reason Ignore is a level set by a cheat, as in the mod).
    void DoubleXp(RED4ext::CStackFrame* frame)
    {
        __try
        {
            auto base = (uint8_t*)frame->params;
            int32_t* amount = (int32_t*)(base + H.xpAmount);
            if (*(int32_t*)(base + H.xpReason) != 0 && *amount > 0 && *amount < INT_MAX / 2) *amount *= 2;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { HookStop("fault in Double XP"); }
    }

    // The object of the function's first parameter when it is a live instance of cls, else null.
    IScriptable* FirstArg(CBaseFunction* f, RED4ext::CStackFrame* frame, CClass* cls)
    {
        __try
        {
            auto p = *(IScriptable**)((uint8_t*)frame->params + f->params[0]->valueOffset);
            return p && p->GetType()->IsA(cls) ? p : nullptr;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { HookStop("fault reading a hooked function's argument"); return nullptr; }
    }

    Obj ObjOf(IScriptable* p) { return p ? Obj(*(const WObj*)&p->ref) : Obj(); }
    bool IsPlayer(const Obj& o) { return o && o.instance->GetType()->IsA(H.player); }

    void AfterScript(CBaseFunction* f, IScriptable* self, const Obj& arg, void* result)
    {
        try
        {
            if (f == H.modify) // damage dealt and taken, where the game itself scales hits
            {
                Obj data = *H.attackData->GetValuePtr<Obj>(arg.instance), computed = *H.computed->GetValuePtr<Obj>(arg.instance);
                Obj target = H.target->GetValuePtr<WObj>(arg.instance)->Lock();
                if (!computed || !target) return;
                // Second Heart sets an Immortal override that hides our Invulnerable god mode: stop the hit itself too
                if (hGod && data && IsPlayer(target))
                {
                    int64_t flag = Enum("hitFlag", "DealNoDamage");
                    Call(data.instance, H.addFlag, { &flag, (void*)&SOURCE });
                    HookNote(5, "god mode: hit stopped");
                    return;
                }
                float mult = 1;
                if (IsPlayer(target)) { if (hHalf) mult = 0.5f; }
                else if (hDmg5 && data && IsPlayer(Call(data.instance, H.getInstigator).obj())) mult = 5;
                if (mult == 1) return;
                Val values = Call(computed.instance, H.getValues);
                float sum = 0;
                for (auto& v : values.as<RED4ext::DynArray<float>>()) { sum += v; v *= mult; }
                Call(computed.instance, H.setValues, { values.p });
                HookNote(mult > 1 ? 0 : 1, (mult > 1 ? "5x damage: " : "half damage: ") + std::to_string(sum) + " -> " + std::to_string(sum * mult));
            }
            else if (f == H.damaged) // one-hit kills: queued here, checked and killed on the main thread
            {
                if (!self || *H.total->GetValuePtr<float>(arg.instance) <= 0) return;
                Obj hit = *H.evtHit->GetValuePtr<Obj>(arg.instance);
                Obj data = hit ? *H.attackData->GetValuePtr<Obj>(hit.instance) : Obj();
                Obj by = data ? Call(data.instance, H.getInstigator).obj() : Obj();
                if (!IsPlayer(by)) return;
                std::lock_guard<std::mutex> g(hookMutex);
                if (pendingKills.size() < 64) pendingKills.emplace_back(*(const WObj*)&self->ref, WObj(by));
            }
            else if (result) // free crafting and upgrades: the cost list comes back empty
            {
                auto arr = (RED4ext::CRTTIBaseArrayType*)f->returnType->type;
                uint32_t n = arr->GetLength(result);
                if (!n) return;
                arr->Resize(result, 0);
                HookNote(3, "free crafting: " + std::to_string(n) + " ingredients dropped");
            }
        }
        catch (const std::exception& e) { HookStop(e.what()); }
    }

    void AfterGuarded(CBaseFunction* f, IScriptable* self, const Obj& arg, void* result)
    {
        __try { AfterScript(f, self, arg, result); }
        __except (EXCEPTION_EXECUTE_HANDLER) { HookStop("fault after a hooked function"); }
    }

    bool RunScriptHook(CBaseFunction* f, RED4ext::CStackFrame* frame, void* result, RED4ext::rtti::IType* type)
    {
        bool mine = f == H.modify ? hDmg5 || hHalf || hGod : f == H.damaged ? hOneHit.load() : f == H.addXp ? hXp2.load()
                  : (f == H.craft || f == H.upgrade) && hCraft;
        if (!mine) return runScript(f, frame, result, type);
        Obj arg;
        if (f == H.addXp) DoubleXp(frame);
        else if (f == H.modify) arg = ObjOf(FirstArg(f, frame, H.hitEvent));
        else if (f == H.damaged) arg = ObjOf(FirstArg(f, frame, H.damageEvent));
        IScriptable* self = frame->context;
        bool ok = runScript(f, frame, result, type);
        if (f != H.addXp && (arg || f == H.craft || f == H.upgrade)) AfterGuarded(f, self, arg, result);
        return ok;
    }

    // Main thread, when a hook cheat is first switched on: a missing name throws and marks that row broken.
    void PrepareHooks()
    {
        if (H.ready) return;
        auto own = [](const char* cls, const char* name, int params) {
            auto c = Class(cls);
            auto f = Fn(c, name, params);
            if (f->flags.isNative || f->GetParent() != c) throw std::runtime_error(std::string(cls) + "." + name + " is not that class's own script function");
            return f;
        };
        auto prop = [](CClass* c, const char* name) {
            auto p = c->GetProperty(name);
            if (!p) throw std::runtime_error(std::string("game has no ") + c->GetName().ToString() + "." + name);
            return p;
        };
        H.modify = own("DamageSystem", "ModifyHitData", 1);
        H.addXp = own("PlayerDevelopmentData", "AddExperience", 4);
        H.craft = own("CraftingSystem", "GetItemCraftingCost", 2);
        H.upgrade = own("CraftingSystem", "GetItemFinalUpgradeCost", 1);
        H.damaged = own("ScriptedPuppet", "OnDamageReceived", 1);
        for (auto f : { H.craft, H.upgrade })
            if (!f->returnType || f->returnType->type->GetType() != RED4ext::ERTTIType::Array) throw std::runtime_error("crafting cost is not a list any more");
        if (H.addXp->params[0]->type->GetSize() != 4 || H.addXp->params[2]->type->GetSize() != 4 || Enum("telemetryLevelGainReason", "Ignore") != 0)
            throw std::runtime_error("AddExperience has other parameters now");
        H.xpAmount = H.addXp->params[0]->valueOffset;
        H.xpReason = H.addXp->params[2]->valueOffset;
        H.hitEvent = Class("gameHitEvent");
        H.damageEvent = Class("gameDamageReceivedEvent");
        H.player = Class("PlayerPuppet");
        H.attackData = prop(H.hitEvent, "attackData");
        H.target = prop(H.hitEvent, "target");
        H.computed = prop(H.hitEvent, "attackComputed");
        H.evtHit = prop(H.damageEvent, "hitEvent");
        H.total = prop(H.damageEvent, "totalDamageReceived");
        H.addFlag = Fn(Class("AttackData"), "AddFlag", 2);
        H.getInstigator = Fn(Class("AttackData"), "GetInstigator", 0);
        H.getValues = Fn(Class("gameAttackComputed"), "GetAttackValues", 0);
        H.setValues = Fn(Class("gameAttackComputed"), "SetAttackValues", 1);
        void* target = (void*)Resolve(RUN_SCRIPT_HASH);
        if (!target) throw std::runtime_error("the address file has no script runner");
        if (!se::Detour(target, (void*)&RunScriptHook, (void**)&runScript)) throw std::runtime_error("the script hook could not be set");
        H.ready = true;
        se::Log("script hooks ready");
    }

    struct Attr { const char* id; const char* stat; const char* name; };
    const Attr ATTRS[] = { { "attr_body", "Strength", "Body" }, { "attr_reflexes", "Reflexes", "Reflexes" },
                           { "attr_tech", "TechnicalAbility", "Technical Ability" }, { "attr_int", "Intelligence", "Intelligence" },
                           { "attr_cool", "Cool", "Cool" } };
    struct Skill { const char* id; const char* type; const char* name; };
    const Skill SKILLS[] = { { "skill_solo", "StrengthSkill", "Solo" }, { "skill_shinobi", "ReflexesSkill", "Shinobi" },
                             { "skill_engineer", "TechnicalAbilitySkill", "Engineer" }, { "skill_netrunner", "IntelligenceSkill", "Netrunner" },
                             { "skill_headhunter", "CoolSkill", "Headhunter" } };

#ifdef CP_PROBE
#include "probe.inl"
#endif

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> rows;
        auto add = [&](se::Row r) { rows.push_back(std::move(r)); };
        // the mod's script-hook cheats: the flag is what the hook reads, cleared whenever the row goes off
        auto hook = [&](const char* id, const char* label, const char* tab, const char* desc, std::atomic<bool>* flag) {
            se::Row r = Toggle(id, label, tab, desc, [flag](bool on) { if (on) PrepareHooks(); *flag = on; });
            r.off = [flag, off = r.off] { off(); *flag = false; };
            add(std::move(r));
        };
        // Player
        add(Toggle("god", "God mode", "Player", "You take no damage.", [](bool on) {
            God(on);
            hGod = false;
            if (!on) return;
            try { PrepareHooks(); hGod = true; } // without the hook, god mode still works unless Second Heart is installed
            catch (const std::exception& e) { se::Log(std::string("god mode without the hit hook: ") + e.what()); }
        }));
        add(Toggle("stamina", "Unlimited stamina", "Player", "Stamina stays full.", [](bool) {}, [] { TopUpPool(P(), "Stamina"); }));
        add(Toggle("ram", "Unlimited RAM", "Player", "RAM stays full, so quickhacks cost nothing.", [](bool) {}, [] { TopUpPool(P(), "Memory"); }));
        add(Action("heal", "Refill health", "Player", "Sets your health to full.", [] {
            auto m = P();
            int64_t t = Enum("gamedataStatPoolType", "Health");
            Method(Sys("GetStatPoolsSystem"), "RequestSettingStatPoolMaxValue", { &m.stats, &t, &m.weak });
            return std::string("Health refilled"); }));
        add(Action("money", "+10,000 eddies", "Player", "Adds 10,000 eddies to your wallet.", [] {
            auto m = P();
            auto ts = Sys("GetTransactionSystem");
            ItemID money = ItemOf(TweakDBID("Items.money"));
            Give(m, ts, money, 10000);
            return "+10,000 eddies (now " + std::to_string(Quantity(m, ts, money)) + ")"; }));
        add(Action("level", "+1 level", "Player", "Raises your level by one, up to 60.", [] { return RaiseProf("Level", 60, "Level"); }));
        add(Action("attr", "+1 attribute point", "Player", "Adds one unspent attribute point.", [] { return AddPoints("Attribute", "+1 attribute point"); }));
        add(Action("perk", "+1 perk point", "Player", "Adds one unspent perk point.", [] { return AddPoints("Primary", "+1 perk point"); }));
        add(Action("cred", "+1 Street Cred level", "Player", "Raises your Street Cred by one level, up to 50.", [] { return RaiseProf("StreetCred", 50, "Street Cred"); }));
        add(Toggle("carry", "No carry limit", "Player", "You can carry any weight without being slowed down.",
            [](bool on) { Mod("carry", P().stats, "CarryCapacity", "Additive", 100000.f, on); }));
        add(Toggle("speed", "Faster movement", "Player", "You move 50% faster.", [](bool on) { Mod("speed", P().stats, "MaxSpeed", "Multiplier", 1.5f, on); }));
        add(Toggle("doublejump", "Double jump", "Player", "You can jump a second time in the air, without the leg cyberware.",
            [](bool on) { Mod("doublejump", P().stats, "HasDoubleJump", "Additive", 1.f, on); }));
        add(Toggle("capacity", "Ignore cyberware capacity", "Player", "Raises cyberware capacity to the game's maximum (450).",
            [](bool on) { Mod("capacity", P().stats, "Humanity", "Additive", 500.f, on); }));
        hook("xp2", "Double XP", "Player", "Level and skill experience you earn is doubled.", &hXp2);
        // Character
        for (auto& a : ATTRS)
            add(Action(a.id, (std::string("+1 ") + a.name).c_str(), "Character", (std::string("Raises ") + a.name + " by one, up to 20.").c_str(),
                [a] { return RaiseAttribute(a.stat, a.name); }));
        for (auto& s : SKILLS)
            add(Action(s.id, (std::string("+1 ") + s.name).c_str(), "Character", (std::string("Raises the ") + s.name + " skill by one level.").c_str(),
                [s] { return RaiseProf(s.type, -1, s.name); }));
        add(Action("skill_max", "Max all skills", "Character", "Raises all five skills to their highest level.", [] {
            auto m = P();
            auto dev = DevData(m);
            for (auto& s : SKILLS) SetProf(m, s.type, ProfMax(dev, s.type));
            return std::string("All skills set to their highest level"); }));
        add(Action("respec", "Refund all perks and attributes", "Character", "Takes back every perk and attribute point. Cannot be undone; press twice.", [] {
            auto dev = DevData(P());
            Method(dev, "ResetNewPerks");
            Method(dev, "ResetAttributes");
            return std::string("All perks and attributes refunded"); }, true));
        hook("freecraft", "Free crafting and upgrades", "Character", "Crafting and upgrading items costs no components.", &hCraft);
        // Combat
        hook("onehit", "One-hit kills", "Combat", "Enemies you hurt die at once. Characters the game protects are left alone.", &hOneHit);
        hook("dmg5", "Deal 5x damage", "Combat", "Your attacks do five times the damage.", &hDmg5);
        hook("halfdmg", "Take half damage", "Combat", "Damage you take is halved.", &hHalf);
        add(Toggle("ammo", "Infinite ammo", "Combat", "Keeps at least 500 rounds of each ammo type. Turning it off takes back what it added.",
            [](bool on) { if (on) TopUpAmmo(); else TakeBackAmmo(); }, TopUpAmmo));
        add(Toggle("norecoil", "No recoil or spread", "Combat", "The weapon in your hands has no recoil and no spread.",
            [](bool on) { if (on) KeepRecoil(); else ClearRecoil(); }, KeepRecoil));
        add(Toggle("breach", "Longer breach timer", "Combat", "Breach Protocol and other hacking minigames give you far more time.",
            [](bool on) { Mod("breach", P().stats, "MinigameTimeLimitExtension", "Additive", 50.f, on); }));
        add(Toggle("nocooldown", "No cooldowns", "Combat", "Cyberware, quickhack and ability cooldowns end at once.", [](bool) {}, [] {
            auto m = P();
            auto se = Sys("GetStatusEffectSystem");
            int64_t t = Enum("gamedataStatusEffectType", "PlayerCooldown");
            if (Get<bool>(Method(se, "HasStatusEffectOfType", { &m.eid, &t }))) Method(se, "RemoveAllStatusEffectOfType", { &m.eid, &t }); }));
        add(Toggle("charges", "Infinite healing items and grenades", "Combat", "Healing item, grenade and Projectile Launch System charges stay full.",
            [](bool) {}, [] {
            auto m = P();
            auto pools = Sys("GetStatPoolsSystem");
            bool perc = true;
            for (auto pool : { "HealingItemsCharges", "GrenadesCharges", "ProjectileLauncherCharges" })
            {
                int64_t t = Enum("gamedataStatPoolType", pool);
                if (Get<float>(Method(pools, "GetStatPoolValue", { &m.stats, &t, &perc })) < 100.f) Static("ConsumablesChargesHelper", "RefreshAllCharges", { &m.gi, &t });
            } }));
        add(Toggle("noreload", "No reload", "Combat", "The weapon in your hands keeps a full magazine.", [](bool) {}, KeepMagazine));
        add(Toggle("invisible", "Invisible to enemies", "Combat", "Enemies cannot see you, as with optical camo.",
            [](bool on) { auto m = P(); Method(m.player, "SetInvisible", { &on }); },
            [] { auto m = P(); if (!Get<bool>(Method(m.player, "IsInvisible"))) { bool t = true; Method(m.player, "SetInvisible", { &t }); } }));
        add(Toggle("freeze", "Freeze nearby enemies", "Combat", "Hostile enemies within 40 metres almost stop moving.",
            [](bool on) { if (on) KeepFrozen(); else Unfreeze(); }, KeepFrozen));
        add(Action("killtarget", "Kill target under crosshair", "Combat", "Kills the character you aim at. Characters the game protects are left alone.", [] {
            auto m = P();
            bool t = true;
            Obj target = Method(Sys("GetTargetingSystem"), "GetLookAtObject", { &m.weak, &t, &t }).obj();
            if (!KillableAny(target)) return std::string("No target under the crosshair");
            Kill(target, m);
            return std::string("Target killed"); }));
        add(Action("killhostile", "Kill hostile enemies nearby", "Combat", "Kills enemies hostile to you within 40 metres (at most 50).", [] {
            auto m = P();
            int n = 0;
            for (auto& npc : HostilesNearby(m, 40.f)) if (n < 50) { Kill(npc, m); n++; }
            return "Killed " + std::to_string(n) + " hostile enemies"; }));
#ifdef CP_PROBE
        add(ProbeRow());
#endif
        // Items
        se::Row items;
        items.id = "cp.items"; items.label = "Give item"; items.tab = "Items"; items.kind = se::List;
        items.desc = "Every item the game has, by name (quest items and keys left out). The filter box searches.";
        items.verbs = { "Give 1", "Give 10", "Give 100" };
        items.entries = [](const std::string&) {
            BuildCatalog();
            std::vector<se::Entry> e;
            e.reserve(catalog.size());
            for (auto& i : catalog) e.push_back({ Hex(i.id.value), i.name + "  (" + i.cat + (i.quality.empty() ? "" : ", " + i.quality) + ")" });
            return e;
        };
        items.act = [](double verb, const std::string&, const std::string& key) {
            return GiveFromList(key, verb >= 2 ? 100 : verb >= 1 ? 10 : 1);
        };
        add(items);
        // World
        add(Action("clearwanted", "Clear wanted level", "World", "Removes your wanted level and sends the police away.", [] {
            P();
            Obj req = New("PreventionConsoleInstructionRequest");
            SetEnum(Class("PreventionConsoleInstructionRequest"), req.instance, "instruction", "EPreventionSystemInstruction", "Safe");
            auto gi = Game();
            float delay = 0;
            Static("PreventionSystem", "QueueRequest", { &gi, &req, &delay });
            return std::string("Wanted level cleared"); }));
        add(Toggle("nopolice", "No police", "World", "The police do not react to crimes while this is on. Turn it off before you stop using the hub: the game saves it.",
            [](bool on) { Police(!on); }));
        add(Action("tpmarker", "Teleport to map marker", "World", "Takes you to the custom marker you placed on the map.", TeleportToMarker));
        se::AddSavedPositions(rows, "cp.savepos", "cp.saved", "World", L"Cyberpunk.positions.txt",
            []() -> se::Spot {
                auto m = P();
                auto v = Get<RED4ext::Vector4>(Method(m.player, "GetWorldPosition"));
                return { "", "", v.X, v.Y, v.Z, "" };
            },
            [](const se::Spot& s) -> std::string { TeleportPlayer(s.x, s.y, s.z); return ""; });
        add(Action("hour", "+1 hour", "World", "Moves the time of day forward by one hour.", [] { return AdvanceTime(3600); }));
        add(Action("morning", "Skip to morning (8:00)", "World", "Moves the time forward to the next 8:00.", [] { return AdvanceTime(SecondsUntil(8)); }));
        add(Action("night", "Skip to night (22:00)", "World", "Moves the time forward to the next 22:00.", [] { return AdvanceTime(SecondsUntil(22)); }));
        add(Toggle("slowmo", "Slow motion", "World", "Everything runs at half speed, you included.", [](bool on) {
            auto ts = Sys("GetTimeSystem");
            CName none;
            if (on)
            {
                float d = 0.5f, dur = 0;
                auto f = Fn(ts.instance->GetType(), "SetTimeDilation", 6);
                Val listener = Param(f, 5);
                Call(ts.instance, f, { (void*)&SOURCE, &d, &dur, &none, &none, listener.p });
            }
            else Method(ts, "UnsetTimeDilation", { (void*)&SOURCE, &none }); }));
        // Vehicles
        add(Action("repairveh", "Repair vehicle", "Vehicles", "Fully repairs the vehicle you are sitting in.", [] {
            auto m = P();
            Obj veh = Glob("GetMountedVehicle", { &m.player }).obj();
            if (!veh) return std::string("Get into a vehicle first");
            Obj evt = New("VehicleRepairEvent");
            Method(veh, "QueueEvent", { &evt });
            Method(veh, "DestructionResetGrid");
            return std::string("Vehicle repaired"); }));
        add(Action("unlockveh", "Unlock all vehicles", "Vehicles", "Adds every vehicle the game offers to your garage. Cannot be undone; press twice.", [] {
            P();
            int before = UnlockedVehicles();
            Method(Sys("GetVehicleSystem"), "EnableAllPlayerVehicles");
            int now = UnlockedVehicles();
            return "Unlocked " + std::to_string(now - before) + " vehicles (" + std::to_string(now) + " in your garage)"; }, true));
        return rows;
    }

    // ---- frame and state ----
    std::string stateText = "Starting";

    // Every 30 frames: in play = a player and the UI not in pre-game (main menu).
    void CheckState()
    {
        frameNo++;
        if (frameNo % 30 != 1) return;
        Obj player = PlayerOrNull();
        // the 2.5 main menu has a player too (record Character.Player_Puppet_Base, as in play): ask the UI's pre-game flag
        static Obj scenario;
        if (!scenario) scenario = New("inkMenuScenario");
        Obj handler = Method(scenario, "GetSystemRequestsHandler", {}).obj();
        bool preGame = !handler || Get<bool>(Method(handler, "IsPreGame", {}));
        bool now = player && !preGame;
#ifdef CP_PROBE
        // the probe build continues from the main menu by itself (as the menu's Continue), about 10 s after the first frame
        if (!now && handler && frameNo > 600) { static bool asked = false; if (!asked) { asked = true; bool no = false; Method(handler, "LoadLastCheckpoint", { &no }); se::Log("probe: loading the last save"); } }
#endif
        // another save loaded while in play: a new player object, so a new session
        static IScriptable* lastPlayer = nullptr;
        IScriptable* p = now ? player.instance : nullptr;
        if (p != lastPlayer)
        {
            se::Log(std::string("state: player ") + (player ? "yes" : "no") + ", handler " + (handler ? "yes" : "no") +
                    ", pre-game " + (preGame ? "yes" : "no"));
            if (now && inPlay) inPlay = false; // run the new-session cleanup below
            lastPlayer = p;
        }
        if (now == inPlay) return;
        inPlay = now;
        stateText = now ? "Running" : "Main menu or loading";
        se::Log(now ? "in play" : "not in play");
        // a new session: the old one's modifiers, frozen enemies and ammo counts are gone with it
        applied.clear();
        mods.clear();
        frozen.clear();
        recoilWeapon = 0;
        std::fill(std::begin(ammoAdded), std::end(ammoAdded), 0);
        std::fill(std::begin(ammoTop), std::end(ammoTop), 0);
        // god mode and the police lock are saved with the game: take ours away; a toggle still on adds it again
        if (now)
        {
            try { God(false); Police(true); }
            catch (const std::exception& e) { se::Log(std::string("cleanup on load failed: ") + e.what()); }
        }
    }

    std::string State() { return stateText; }

    void TickHooks(const std::string& state)
    {
        std::string err;
        std::vector<std::pair<WObj, WObj>> kills;
        {
            std::lock_guard<std::mutex> g(hookMutex);
            err = hookError;
            kills.swap(pendingKills);
        }
        if (!err.empty()) throw std::runtime_error(err);
        if (state != "Running" || !hOneHit.load()) return;
        for (auto& [npcWeak, byWeak] : kills)
        {
            Obj npc = npcWeak.Lock(), by = byWeak.Lock();
            if (!npc || !by || !Killable(npc)) continue;
            bool no = false;
            Method(npc, "Kill", { &byWeak, &no, &no });
            HookNote(2, "one-hit kill");
        }
    }

    void* ResolveFrame() { return (void*)Resolve(FRAME_HASH); }

    std::wstring AddressFile()
    {
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring p = exe;
        return p.substr(0, p.find_last_of(L"\\/") + 1) + L"cyberpunk2077_addresses.json";
    }
}

se::Game CPMake()
{
    se::Game g;
    g.name = "Cyberpunk 2077";
    g.version = [] {
        auto v = se::ExeVersion();
        if (v == L"3.0.88.46235") return std::string("2.5");
        if (v == L"3.0.88.65183") return std::string("2.51");
        std::string s = "build ";
        for (wchar_t c : v) s += (char)c; // digits and dots
        return s;
    };
    g.state = State;
    g.rows = MakeRows();
    g.frame = {
        { "state", { "*" }, [](const std::string&) { CheckState(); } },
        { "hooks", { "cp.xp2", "cp.freecraft", "cp.onehit", "cp.dmg5", "cp.halfdmg" }, TickHooks },
    };
    return g;
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    static bool loaded = false; // the table loads once per process (~1 s for the 150 MB file)
    if (!loaded)
    {
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring name = exe;
        name = name.substr(name.find_last_of(L"\\/") + 1);
        if (_wcsicmp(name.c_str(), L"Cyberpunk2077.exe") != 0) { se::Log("refused: not Cyberpunk2077.exe"); return 2; }
        AddressTable t;
        std::string why = ParseAddresses(AddressFile(), t);
        if (why.empty()) why = UseAddresses(std::move(t), (uintptr_t)GetModuleHandleW(nullptr));
        if (!why.empty()) { se::Log("refused: " + why); return 2; }
        loaded = true;
    }
    return se::Start(pipeName, CPMake, ResolveFrame, { { L"*" }, {} });
}
