// ER.Module.dll: Elden Ring 1.17.2 (Steam, eldenring.exe 2.7.2.0 or the Japanese edition's 2.7.2.1, x64) rows on SeHost, injected after the game started; no mod
// installed. The cheats are the Elden Ring Cheat Menu's own sources. Only for the game started without Easy Anti-Cheat (the
// hub's Play does that); it is offline then, and the cheats stay off should it ever report an online session.
#include "host.h"
#include "pages.h"

static void TestTick() {}

namespace
{
    constexpr uintptr_t kFrame = 0x766ef0; // the main menu's tick: every frame, in play and in the background too

    std::string Num(long long v)
    {
        std::string s = std::to_string(v);
        for (int i = (int)s.size() - 3; i > (v < 0 ? 1 : 0); i -= 3) s.insert(i, ",");
        return s;
    }

    se::Row Make(const char* id, const std::string& label, const char* tab, int kind, const char* desc)
    {
        se::Row r;
        r.id = std::string("er.") + id; r.label = label; r.tab = tab; r.kind = kind; r.desc = desc;
        return r;
    }

    se::Row Toggle(int i, const char* id, const char* tab, const char* desc) // GameTick switches the game
    {
        se::Row r = Make(id, Utf8(g_t[i].name), tab, se::Toggle, desc);
        r.run = [i](double) { g_t[i].on = true; };
        r.off = [i] { g_t[i].on = false; };
        return r;
    }

    se::Row Multiplier(int i, const char* id, const char* tab, const char* desc)
    {
        se::Row r = Make(id, Utf8(g_m[i].name), tab, se::Number, desc);
        r.min = 0; r.max = (double)g_m[i].steps.size() - 1; r.def = g_m[i].def;
        for (size_t k = 0; k < g_m[i].steps.size(); ++k) { char b[24]; sprintf_s(b, "%gx=%d", g_m[i].steps[k], (int)k); r.options.push_back(b); }
        r.run = [i](double v) { SetMult(g_m[i], (int)v); };
        r.off = [i] { SetMult(g_m[i], g_m[i].def); };
        r.read = [i]() -> std::optional<double> { return g_m[i].k; };
        return r;
    }

    se::Row Act(const char* id, const char* label, const char* tab, std::vector<std::string> verbs, std::function<std::string(int)> fn, const char* desc)
    {
        se::Row r = Make(id, label, tab, se::Action, desc);
        r.verbs = std::move(verbs);
        r.act = [fn](double verb, const std::string&, const std::string&) { return fn((int)verb); };
        return r;
    }

    // A value of the save (attributes, flasks, journey): a Number without a default, so a disconnect does not change it back.
    se::Row Saved(const char* id, const std::string& label, const char* tab, int min, int max, const char* desc, std::function<void(int)> set, std::function<std::optional<double>()> get)
    {
        se::Row r = Make(id, label, tab, se::Number, desc);
        r.min = min; r.max = max;
        r.run = [set, get, min, max](double v) { if (!get()) throw se::InputError("load a save first"); set(std::clamp((int)v, min, max)); };
        r.read = std::move(get);
        return r;
    }

    std::optional<double> ByteOf(int off) { auto p = Pgd(); if (!p) return std::nullopt; return Rd<uint8_t>(p + off); }

    se::Row Blessing(const char* id, const char* label, int off, int max, const char* desc)
    {
        return Saved(id, label, "Stats", 0, max, desc,
            [off](int v) { if (!HasDlc()) throw se::InputError("needs Shadow of the Erdtree"); Wr<uint8_t>(Pgd() + off, (uint8_t)v); }, [off] { return ByteOf(off); });
    }

    const std::vector<std::string> kTargetVerbs = { "Kill", "1 HP", "Heal", "Go to", "Bring here" };
    std::string OnTarget(uint8_t* c, int verb)
    {
        if (!c) throw se::InputError("no living enemy near you");
        std::string who = Utf8(Named(c));
        switch (verb)
        {
        case 0: SetHp(c, 0); return "Killed " + who + ".";
        case 1: SetHp(c, 1); return "Health at 1: " + who + ".";
        case 2: SetHp(c, Rd<int>(Data(c) + 0x13c)); return "Healed " + who + ".";
        case 3: MoveNextTo(Player(), c); return "Went to " + who + ".";
        default: MoveNextTo(c, Player()); return "Brought here: " + who + ".";
        }
    }

    // The item list's key is the place in Wares(), which is built once: all kinds in a row.
    std::pair<const Kind*, const Ware*> WareAt(size_t i)
    {
        for (auto& k : Wares()) { if (i < k.w.size()) return { &k, &k.w[i] }; i -= k.w.size(); }
        throw se::InputError("pick an item");
    }
    std::string WareName(const Ware& x)
    {
        static const int fmg[] = { fWeapon, fArmor, fRing, fGoods, 35 };
        return Utf8(Text(fmg[x.type], x.id, HasDlc()));
    }
    const Kind& KindAt(const std::string& key) { return Wares()[se::Index(key, Wares().size(), "pick a kind of item")]; }

    const BossAt& BossOf(const std::string& key)
    {
        auto flag = se::Index(key, 0x100000000ull, "pick a boss");
        for (auto& kv : Bosses()) for (auto& b : kv.second) if (b.b->flag == flag) return b;
        throw se::InputError("pick a boss");
    }

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> rows;

        // ---- Player ----
        rows.push_back(Toggle(tDamage, "nodamage", "Player", "Nothing can hurt you."));
        rows.push_back(Toggle(tDeath, "nodeath", "Player", "Your HP never drops below 1. Falling into the void still kills."));
        rows.push_back(Toggle(tStamina, "stamina", "Player", "Attacks, rolls and sprints use no stamina."));
        rows.push_back(Toggle(tFp, "fp", "Player", "Spells and skills use no FP."));
        rows.push_back(Toggle(tGoods, "infitems", "Player", "Consumables are not used up."));
        rows.push_back(Toggle(tArrows, "arrows", "Player", "Arrows and bolts are not used up."));
        rows.push_back(Toggle(tStatus, "status", "Player", "Poison, rot, bleeding, frost, sleep, madness and death do not build up."));
        rows.push_back(Toggle(tHidden, "hidden", "Player", "Enemies neither see nor hear you."));
        rows.push_back(Toggle(tTorrent, "torrent", "Player", "Your steed survives everything."));
        rows.push_back(Act("restore", "Restore HP, FP and Stamina", "Player", { "Restore" }, [](int) {
            RestoreAll(); return std::string("HP, FP and stamina restored.");
        }, "Fills all three bars and clears status build-up."));
        rows.push_back(Act("runes", "Runes", "Player", { "+1,000", "+10,000", "+100,000", "+1,000,000", "Clear to 0" }, [](int verb) {
            static const int kAdd[] = { 1000, 10000, 100000, 1000000 };
            AddRunes(verb == 4 ? -Stat(0x6c) : kAdd[verb]);
            return "Runes: " + Num(Stat(0x6c)) + ".";
        }, "The runes you carry. Saved with the game."));
        {
            se::Row r = Saved("runearc", "Rune Arc", "Player", 0, 1, "The effect of a Rune Arc, which wakes your equipped Great Rune. Saved with the game.",
                [](int v) { auto p = Pgd() + 0xff; Wr<uint8_t>(p, (uint8_t)((Rd<uint8_t>(p) & ~1) | v)); },
                []() -> std::optional<double> { if (!Pgd()) return std::nullopt; return RuneArc(); });
            r.options = { "Off=0", "On=1" };
            rows.push_back(r);
        }
        rows.push_back(Multiplier(mSpeed, "speed", "Player", "How fast you move and act."));
        rows.push_back(Toggle(tGravity, "nogravity", "Player", "You no longer fall."));
        rows.push_back(Toggle(tCollision, "nocollision", "Player", "You pass through walls, and through the ground unless No Gravity is on too."));
        {
            se::Row r = Make("character", "Character", "Player", se::Info, "");
            r.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                if (auto d = Data(Player())) out.push_back({ "", "Level " + std::to_string(Stat(0x68)) + ", HP " + Num(Rd<int>(d + 0x138)) + "/" + Num(Rd<int>(d + 0x13c)) + ", FP " + Num(Rd<int>(d + 0x148)) + "/" + Num(Rd<int>(d + 0x14c))
                    + ", stamina " + Num(Rd<int>(d + 0x154)) + "/" + Num(Rd<int>(d + 0x158)) + ", runes " + Num(Stat(0x6c)) });
                return out;
            };
            rows.push_back(r);
        }

        // ---- Stats ----
        static const char* const kStatId[8] = { "vigor", "mind", "endurance", "strength", "dexterity", "intelligence", "faith", "arcane" };
        for (int i = 0; i < 8; ++i)
            rows.push_back(Saved(kStatId[i], Utf8(kStatName[i]), "Stats", 1, 99, "Your level follows. Saved with the game.",
                [i](int v) { SetStat(i, v); }, [i]() -> std::optional<double> { if (!Pgd()) return std::nullopt; return Stat(kStat[i]); }));
        for (int kind : { 0, 1 })
            rows.push_back(Saved(kind ? "cerulean" : "crimson", kind ? "Cerulean Flask Charges" : "Crimson Flask Charges", "Stats", 0, 14, "Charges per rest at a Site of Grace. Saved with the game.",
                [kind](int v) { At<void (*)(int, int)>(0xea3600)(kind, v); }, [kind] { return ByteOf(0x101 + kind); }));
        rows.push_back(Blessing("scadutree", "Scadutree Blessing", 0xfc, 20, "Needs Shadow of the Erdtree. Saved with the game."));
        rows.push_back(Blessing("spiritash", "Revered Spirit Ash Blessing", 0xfd, 10, "Needs Shadow of the Erdtree. Saved with the game."));

        // ---- Combat ----
        rows.push_back(Toggle(tOneHit, "onehit", "Combat", "Every hit of yours kills."));
        rows.push_back(Toggle(tAi, "freeze", "Combat", "Enemies stop acting."));
        rows.push_back(Toggle(tAttack, "noattack", "Combat", "Enemies come close but never strike."));
        rows.push_back(Toggle(tMove, "nomove", "Combat", "Enemies fight from where they stand."));
        rows.push_back(Toggle(tImmortal, "immortal", "Combat", "Enemies take damage but keep at least 1 HP, for practice."));
        rows.push_back(Multiplier(mEnemySpeed, "enemyspeed", "Combat", "How fast enemies move and act."));
        rows.push_back(Act("target", "Target", "Combat", kTargetVerbs, [](int verb) { g_target = 0; return OnTarget(Target(), verb); }, "The enemy you are locked on to, or the nearest one."));
        {
            se::Row r = Make("enemies", "Nearby enemies", "Combat", se::List, "Living enemies within 200 m, nearest first.");
            r.verbs = kTargetVerbs;
            r.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto c : Near()) { auto d = Data(c); out.push_back({ std::to_string(Rd<uint64_t>(c + 8)), Utf8(Named(c)) + "  (" + std::to_string((int)Dist(c)) + " m, " + Num(Rd<int>(d + 0x138)) + "/" + Num(Rd<int>(d + 0x13c)) + ")" }); }
                return out;
            };
            r.act = [](double verb, const std::string&, const std::string& key) {
                auto c = ByHandle(se::Index(key, SIZE_MAX, "pick an enemy"));
                if (!c) throw se::InputError("that enemy is no longer alive or loaded");
                return OnTarget(c, (int)verb);
            };
            rows.push_back(r);
        }
        rows.push_back(Act("killnearby", "Kill Nearby Enemies", "Combat", { "Kill" }, [](int) {
            auto v = Mob(); for (auto c : v) SetHp(c, 0);
            if (v.empty()) throw se::InputError("no ordinary enemy within 60 m");
            return "Killed: " + std::to_string(v.size()) + ".";
        }, "Every ordinary enemy within 60 m. Bosses and enemies with a name are left out."));

        // ---- Balance ----
        {
            se::Row r = Make("preset", "Preset", "Balance", se::Number, "Sets damage, stamina cost, FP cost and runes together.");
            r.min = 0; r.max = 4; r.def = 0;
            for (int i = 0; i < 5; ++i) r.options.push_back(Utf8(kPresetName[i]) + "=" + std::to_string(i));
            r.run = [](double v) { ApplyPreset(std::clamp((int)v, 0, 4)); se::RefreshValues(); };
            r.read = []() -> std::optional<double> { int k = Preset(); if (k < 0) return std::nullopt; return k; };
            rows.push_back(r);
        }
        rows.push_back(Multiplier(mDealt, "dmgdealt", "Balance", "Scales the damage enemies take."));
        rows.push_back(Multiplier(mTaken, "dmgtaken", "Balance", "Scales the damage you take."));
        rows.push_back(Multiplier(mStamina, "stamcost", "Balance", "Scales the stamina you use."));
        rows.push_back(Multiplier(mFp, "fpcost", "Balance", "Scales the FP you use."));
        rows.push_back(Multiplier(mRunes, "runegain", "Balance", "Scales the runes you earn."));
        {
            se::Row r = Saved("journey", "Journey", "Balance", 0, 7, "Which playthrough this is. Enemies get stronger with each one. Saved with the game.",
                [](int v) { Wr<int>(Static(sGameDataMan) + 0x120, v); }, []() -> std::optional<double> { auto g = Static(sGameDataMan); if (!g) return std::nullopt; return Rd<int>(g + 0x120); });
            for (int i = 0; i < 8; ++i) r.options.push_back((i ? "NG+" + std::to_string(i) : std::string("NG")) + "=" + std::to_string(i));
            rows.push_back(r);
        }

        // ---- Items ----
        {
            se::Row r = Make("items", "Items", "Items", se::List, "Every item with the game's names and how many you carry. Weapons come with the affinity and level set below.");
            r.verbs = { "Give 1", "Give 5", "Give 10", "Give 50" };
            r.entries = [](const std::string&) {
                std::map<uint32_t, int> held; EachHeld([&](Held& h, Held*) { held[h.id] += h.qty; });
                std::vector<se::Entry> out; size_t i = 0;
                for (auto& k : Wares()) for (auto& x : k.w) {
                    auto h = held.find(ItemId(x));
                    out.push_back({ std::to_string(i++), WareName(x) + "  (" + Utf8(L_(k.name)) + ")" + (h != held.end() ? "  - held " + std::to_string(h->second) : "") });
                }
                return out;
            };
            r.act = [](double verb, const std::string&, const std::string& key) {
                static const int kQtys[] = { 1, 5, 10, 50 };
                auto& x = *WareAt(se::Index(key, SIZE_MAX, "pick an item")).second; auto id = ItemId(x); int was = HeldCount(id);
                if (!Give(id, Several(x) ? kQtys[(int)verb] : 1)) throw se::InputError("you already carry the most you can of " + WareName(x));
                return WareName(x) + ": " + std::to_string(was) + " -> " + std::to_string(HeldCount(id)) + ".";
            };
            rows.push_back(r);
        }
        {
            se::Row r = Make("affinity", "Affinity", "Items", se::Number, "For the weapons you give or browse. Weapons without affinities stay standard.");
            r.min = 0; r.max = 12; r.def = 0;
            for (int i = 0; i < 13; ++i) r.options.push_back(Utf8(kAffinity[i]) + "=" + std::to_string(i));
            r.run = [](double v) { g_affinity = std::clamp((int)v, 0, 12); };
            r.read = []() -> std::optional<double> { return g_affinity; };
            rows.push_back(r);
            r = Make("upgrade", "Upgrade Level", "Items", se::Number, "For the weapons you give or browse. Somber weapons get the matching level up to +10.");
            r.min = 0; r.max = 25; r.def = 0;
            r.run = [](double v) { g_upgrade = std::clamp((int)v, 0, 25); };
            r.read = []() -> std::optional<double> { return g_upgrade; };
            rows.push_back(r);
        }
        {
            se::Row r = Make("kinds", "Item kinds", "Items", se::List, "Opens the game's own shop screen with every item of a kind for free, or gives you all of them at once.");
            r.verbs = { "Open", "Give all", "Give 10 of each", "Give 99 of each" };
            r.entries = [](const std::string&) { std::vector<se::Entry> out; for (auto& k : Wares()) out.push_back({ std::to_string(out.size()), Utf8(L_(k.name)) + "  (" + std::to_string(k.w.size()) + ")" }); return out; };
            r.act = [](double verb, const std::string&, const std::string& key) {
                auto& k = KindAt(key);
                if (verb == 0) { Browse(k.w); return std::string("Opened in the game."); }
                int n = 0; for (auto& x : k.w) n += Give(ItemId(x), Several(x) && verb > 1 ? verb == 2 ? 10 : 99 : 1);
                return "Added: " + std::to_string(n) + ".";
            };
            rows.push_back(r);
        }
        {
            se::Row r = Make("freeshops", Utf8(L"Free Shops and Smithing"), "Items", se::Toggle, "Shops, smithing and crafting cost nothing.");
            r.run = [](double) { g_freeOn = true; };
            r.off = [] { g_freeOn = false; };
            rows.push_back(r);
        }

        // ---- Travel ----
        {
            se::Row r = Make("graces", "Sites of Grace", "Travel", se::List, "Travels to any Site of Grace, found or not.");
            r.verbs = { "Travel" };
            r.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto& g : Graces()) if (HasDlc() || !IsDlc(g.at)) out.push_back({ std::to_string(g.entity), Utf8(Text(fPlace, g.name)) + "  (" + Utf8(RegionName(g.tab)) + ")" + (Flag(g.flag) ? "" : "  - not found yet") });
                return out;
            };
            r.act = [](double, const std::string&, const std::string& key) {
                auto id = se::Index(key, 0x80000000ull, "pick a Site of Grace");
                for (auto& g : Graces()) if ((size_t)g.entity == id && (HasDlc() || !IsDlc(g.at))) { Warp(g.entity); return "Travelling to " + Utf8(Text(fPlace, g.name)) + "."; }
                throw se::InputError("pick a Site of Grace");
            };
            rows.push_back(r);
        }
        se::AddSavedPositions(rows, "er.savepos", "er.positions", "Travel", L"EldenRingPositions.txt",
            [] {
                Place p = Here(); if (!p.map || p.map == ~0u) throw se::InputError("wait until the place is loaded");
                auto g = NearestGrace(p); se::Spot s; s.area = std::to_string(p.map); if (g) s.areaLabel = Utf8(Text(fPlace, g->name)); s.x = p.x; s.y = p.y; s.z = p.z;
                return s;
            },
            [](const se::Spot& s) {
                Place p{ (uint32_t)se::Index(s.area, 0x100000000ull, "this position has no place"), (float)s.x, (float)s.y, (float)s.z };
                if (!NearestGrace(p)) throw se::InputError("no Site of Grace near that position");
                GoTo(p); return std::string();
            });
        {
            se::Row r = Make("menus", "Grace and Merchant Menus", "Travel", se::List, "Opens the game's own menus of graces, smiths and merchants anywhere.");
            r.verbs = { "Open" };
            r.entries = [](const std::string&) { std::vector<se::Entry> out; for (auto& e : kServices) out.push_back({ std::to_string(out.size()), Utf8(L_(e.name)) }); return out; };
            r.act = [](double, const std::string&, const std::string& key) { OpenService(kServices[se::Index(key, _countof(kServices), "pick a menu")]); return std::string("Opened in the game."); };
            rows.push_back(r);
        }

        // ---- World ----
        {
            se::Row r = Make("bosses", "Bosses", "World", se::List, "Travels to the grace nearest to a boss, or brings a defeated boss back first. Saved with the game.");
            r.verbs = { "Travel", "Bring back" };
            r.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto& kv : Bosses()) for (auto& b : kv.second) out.push_back({ std::to_string(b.b->flag), Utf8(BossName(*b.b)) + "  (" + Utf8(RegionName(kv.first)) + ")  - " + Utf8(L_(Flag(b.b->flag) ? L"Defeated" : L"Alive")) });
                return out;
            };
            r.act = [](double verb, const std::string&, const std::string& key) {
                auto& b = BossOf(key); std::string name = Utf8(BossName(*b.b));
                if (verb == 1) { if (!Flag(b.b->flag)) throw se::InputError(name + " is alive"); BringBack(*b.b); }
                WarpNear(b.at);
                return (verb == 1 ? "Alive again: " : "Travelling to ") + name + ".";
            };
            rows.push_back(r);
        }
        {
            se::Row r = Make("unlocks", "Unlocks", "World", se::List, "Unlocks everything of a kind. Can unlock an achievement and can't be undone. Saved with the game.");
            r.verbs = { "Unlock all" };
            r.entries = [](const std::string&) { std::vector<se::Entry> out; for (auto& u : kUnlocks) out.push_back({ std::to_string(out.size()), Utf8(L_(u.name)) }); return out; };
            r.act = [](double, const std::string&, const std::string& key) { auto& u = kUnlocks[se::Index(key, _countof(kUnlocks), "pick what to unlock")]; u.run(); return "Unlocked: " + Utf8(L_(u.name)) + "."; };
            rows.push_back(r);
        }
        {
            std::vector<std::string> verbs; for (auto& t : kTimes) verbs.push_back(Utf8(t.n));
            rows.push_back(Act("time", "Time of Day", "World", verbs, [](int verb) { SetHour(kTimes[verb].h); return "Time of Day: " + Utf8(L_(kTimes[verb].n)) + "."; }, "Moves the clock forward to that time."));
        }
        rows.push_back(Act("savegame", "Save Game", "World", { "Save" }, [](int) { Talk(50, { 3 }); return std::string("Game saved."); }, "Saves now, as the game does at a Site of Grace."));
        return rows;
    }

    std::string GameState()
    {
        if (!InGame()) return "Main menu or loading";
        return Offline() ? "Running" : "Online: cheats stay off until the game restarts. Start it with Play.";
    }

    void* ResolveFrame() { return At<void*>(kFrame); }

    const se::Refuse REFUSE = { { L"2.7.2.0", L"2.7.2.1" }, { L"EasyAntiCheat*" } };
}

se::Game ERMake()
{
    se::Game g;
    g.name = "Elden Ring";
    g.version = [] { return std::string("1.17.2"); };
    g.state = GameState;
    g.rows = MakeRows();
    g.frame = { { "tick", { "*" }, [](const std::string&) {
        static bool hooked;
        if (!hooked && !Seamless()) { if (!InstallHooks()) throw std::runtime_error("the game's damage, rune and shop functions could not be hooked"); hooked = true; }
        GameTick();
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
        if (_wcsicmp(name, L"eldenring.exe")) { se::Log("refused: not eldenring.exe"); return 2; }
        if (!se::VersionAllowed(se::ExeVersion(), REFUSE)) { se::Log("refused: eldenring.exe " + se::Narrow(se::ExeVersion()) + " is not 2.7.2.0 or 2.7.2.1 (App Ver. 1.17.2)"); return 2; }
        g_exe = (uint8_t*)GetModuleHandleW(nullptr);
        if (!g_log) g_log = _fsopen((se::ModuleDir() + "ER.Module.cheats.log").c_str(), "w", _SH_DENYNO);
        // A jump at the damage function is the standalone menu; two of them would scale damage twice.
        if (*At<uint16_t*>(0x4374e0) == 0x25ff) { se::Log("refused: the Elden Ring Cheat Menu (dinput8.dll) is loaded: use its F8 menu, or remove it to use the hub"); return 2; }
        if (!CheckExe()) { se::Log("refused: this eldenring.exe differs from 1.17.2 (another mod or another build), see ER.Module.cheats.log"); return 2; }
        ready = true;
    }
    return se::Start(pipeName, ERMake, ResolveFrame, REFUSE);
}
