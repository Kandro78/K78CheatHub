// Shared by the FNV and FO3 modules (both are ports of one cheat menu): the row builders, the engine-toggle sync, the
// carry-weight setting and small helpers. Included inside each adapter's anonymous namespace, after the mod's Tabs.cpp,
// so T(), Run, LookupFormByID, s_cheat, s_vanilla, GetSetting and SetSetting are the including mod's own. The adapter
// defines SE_ROW_PREFIX ("fnv.", "fo3.") first.
#pragma once
#ifndef SE_ROW_PREFIX
#error define SE_ROW_PREFIX before including rows.h
#endif

// ---- engine toggles: rows set g_want, the apply step syncs the game ----
// No g_want entry: no opinion, the game's state stays (a tgm typed in the console is not undone); an "off" is applied
// once and then dropped, as FO4's Engine::want -1.
struct Sync
{
    std::string id;
    std::function<bool()> now;     // the game's (or the mod's applied) state
    std::function<void(bool)> set; // switch it
    int last = -100;               // frame of the last switch: console toggles take effect at once, never twice
};
std::vector<Sync> g_sync;
std::map<std::string, bool> g_want; // only ids a row has set
int g_frame = 0;
bool g_wasLive = false;

bool Pending(const std::string& id)
{
    auto want = g_want.find(id);
    if (want == g_want.end()) return false;
    for (auto& s : g_sync) if (s.id == id) return want->second != s.now();
    return false;
}

void ApplySyncs()
{
    ++g_frame;
    for (auto& s : g_sync)
    {
        auto it = g_want.find(s.id);
        if (it == g_want.end()) continue;
        bool want = it->second;
        if (want != s.now())
        {
            if (g_frame - s.last < 10) continue;
            s.last = g_frame;
            s.set(want);
        }
        if (!want) g_want.erase(it); // switched back: the game's again
    }
}

#ifdef SE_TEST
// For the test DLL: a Sync no row has set never writes; on, then off, writes twice and then leaves the game's state
// (a console tgm after the off) alone. "" = pass, else the failed check. Runs on stand-in state, no game.
std::string SyncSelfTest()
{
    auto sync = std::move(g_sync); auto want = std::move(g_want); int frame = g_frame;
    g_sync.clear(); g_want.clear();
    bool engine = true; // the user typed tgm
    std::vector<bool> writes;
    g_sync.push_back({ "t.god", [&] { return engine; }, [&](bool on) { writes.push_back(on); engine = on; } });
    std::string fail;
    for (int i = 0; i < 30; ++i) ApplySyncs();
    if (!writes.empty()) fail = "untouched sync wrote";
    else if (Pending("t.god")) fail = "untouched sync pending";
    engine = false;
    g_want["t.god"] = true;
    for (int i = 0; i < 30 && fail.empty(); ++i) ApplySyncs();
    if (fail.empty() && (writes != std::vector<bool>{ true } || !engine)) fail = "on not applied once";
    g_want["t.god"] = false;
    for (int i = 0; i < 30 && fail.empty(); ++i) ApplySyncs();
    if (fail.empty() && (writes != std::vector<bool>{ true, false } || engine || g_want.count("t.god"))) fail = "off not applied once and dropped";
    engine = true; // tgm in the console after the off
    for (int i = 0; i < 30 && fail.empty(); ++i) ApplySyncs();
    if (fail.empty() && (writes.size() != 2 || !engine)) fail = "a console switch after the off was undone";
    g_sync = std::move(sync); g_want = std::move(want); g_frame = frame;
    return fail;
}
#endif

// ---- carry weight through the game setting (game settings are not saved: the mod's comment at ApplyVats) ----
// Unlimited carry and Tweaks > Base carry weight share fAVDCarryWeightsBase: the setting is the Tweaks value (or
// the launch value) plus 10,000 while the toggle is on, so neither row undoes the other and no save keeps the bonus.
constexpr auto CARRY_GMST = "fAVDCarryWeightsBase";
std::optional<float> g_carryTweak; // the Tweaks row's value while the app sets it

void ApplyCarry()
{
    float base = g_carryTweak ? *g_carryTweak : s_vanilla.at(CARRY_GMST);
    SetSetting(CARRY_GMST, base + (s_cheat.carry ? 10000.0f : 0.0f), false);
}

// the Tweaks > Base carry weight row: through ApplyCarry, shown without the toggle's 10,000
void CarryTweak(se::Row& carry)
{
    carry.run = [](double v) { g_carryTweak = float(v); ApplyCarry(); };
    carry.read = [] () -> std::optional<double> { return GetSetting(CARRY_GMST) - (s_cheat.carry ? 10000 : 0); };
    carry.off = [] { g_carryTweak.reset(); if (s_vanilla.count(CARRY_GMST)) ApplyCarry(); };
}

// ---- rows ----
struct Rows
{
    std::vector<se::Row> all;
    std::vector<std::string> syncs;

    se::Row& Add(const std::string& id, const char* label, const char* info, const char* tab, int kind)
    {
        se::Row r;
        r.id = SE_ROW_PREFIX + id; r.label = T(label); r.desc = T(info); r.tab = tab; r.kind = kind;
        all.push_back(std::move(r));
        return all.back();
    }

    // a flag Tabs::OnFrame reads (Unlimited AP, ammo...)
    void Flag(const std::string& id, const char* label, const char* info, bool& flag)
    {
        auto& r = Add(id, label, info, "Player", se::Toggle);
        r.run = [&flag](double) { flag = true; };
        r.off = [&flag] { flag = false; };
    }

    // a switch the apply step syncs; read shows the game's state unless a switch is still pending
    void Synced(const std::string& id, const char* label, const char* info, const char* tab, std::function<bool()> now, std::function<void(bool)> set)
    {
        auto& r = Add(id, label, info, tab, se::Toggle);
        std::string full = r.id;
        r.run = [full](double) { g_want[full] = true; };
        r.off = [full] { g_want[full] = false; };
        r.read = [full, now]() -> std::optional<double> { if (Pending(full)) return std::nullopt; return now() ? 1 : 0; };
        g_sync.push_back({ full, now, set });
        syncs.push_back(full);
    }

    // a console toggle without a readable state: the mod's own flag is the applied state (as in its Debug tab)
    void Console(const std::string& id, const char* label, const char* info, bool& flag, const char* cmd)
    {
        Synced(id, label, info, "Debug", [&flag] { return flag; }, [&flag, cmd](bool on) { Run(cmd); flag = on; });
    }

    se::Row& Act(const std::string& id, const char* label, const char* info, const char* tab, std::vector<std::string> verbs,
        std::function<std::string(int verb, const std::string& key)> act)
    {
        auto& r = Add(id, label, info, tab, se::Action);
        r.verbs = std::move(verbs);
        r.act = [act](double verb, const std::string&, const std::string& key) { return act(int(verb), key); };
        return r;
    }

    void Do(const std::string& id, const char* label, const char* info, const char* tab, const char* verb, std::function<void()> fn)
    {
        Act(id, label, info, tab, { verb }, [fn, label](int, const std::string&) { fn(); return std::string(T(label)) + T(": done"); });
    }

    se::Row& List(const std::string& id, const char* label, const char* info, const char* tab, std::vector<std::string> verbs,
        std::function<std::vector<se::Entry>()> entries, std::function<std::string(int verb, const std::string& key)> act)
    {
        auto& r = Act(id, label, info, tab, std::move(verbs), std::move(act));
        r.kind = se::List;
        r.entries = [entries](const std::string&) { return entries(); };
        return r;
    }

    se::Row& Number(const std::string& id, const char* label, const char* info, const char* tab, double lo, double hi,
        std::function<void(double)> set, std::function<double()> get)
    {
        auto& r = Add(id, label, info, tab, se::Number);
        r.min = lo; r.max = hi;
        r.run = std::move(set);
        r.read = [get]() -> std::optional<double> { return get(); };
        return r;
    }
};

UInt32 Hex(const std::string& key)
{
    char* end = nullptr;
    UInt32 v = strtoul(key.c_str(), &end, 16);
    if (key.empty() || *end) throw se::InputError("pick an entry first");
    return v;
}

std::string HexOf(UInt32 id)
{
    char buf[16];
    snprintf(buf, sizeof buf, "%08X", id);
    return buf;
}

TESForm* FormOf(const std::string& key)
{
    TESForm* form = LookupFormByID(Hex(key));
    if (!form) throw se::InputError("that entry is gone");
    return form;
}

const char* TypeName(UInt8 type)
{
    for (const auto& t : ITEM_TYPES) if (t.type == type) return t.name;
    return "";
}

std::vector<se::Entry> MarkerEntries()
{
    std::vector<se::Entry> out;
    for (const Marker& m : MapMarkers()) out.push_back({ HexOf(m.ref), m.name + "  (" + m.world + ")" });
    return out;
}

std::string StepAV(const char* av, const std::string& name, int dir, int step, int lo, int hi)
{
    int v = int(Eval(SE_GET_BASE_AV, av));
    int target = (std::max)(lo, (std::min)(hi, v + dir * step));
    Run("player.SetAV %s 0", av);
    int bonus = int(Eval(SE_GET_BASE_AV, av));
    Run("player.SetAV %s %d", av, (std::max)(0, target - bonus));
    return name + ": " + Num(Eval(SE_GET_BASE_AV, av));
}

template <typename Id>
std::vector<se::Entry> AVEntries(const char* const* avs, const Id* ids, int n)
{
    std::vector<se::Entry> out;
    for (int i = 0; i < n; ++i) out.push_back({ avs[i], AVName(avs[i], ids[i]) + "  " + Num(Eval(SE_GET_BASE_AV, avs[i])) });
    return out;
}

using se::ModuleDir;
using se::Narrow;

inline std::pair<std::string, std::string> FalloutArea()
{
    auto* p = Game::Player();
    TESObjectCELL* c = p ? p->parentCell : nullptr;
    if (!c) throw se::InputError("load a save first");
    if (c->worldSpace)
        return { "ws:" + HexOf(c->worldSpace->refID), Game::Name((TESForm*)c->worldSpace) };
    return { "cell:" + HexOf(c->refID), Game::Name((TESForm*)c) };
}

inline void AddFalloutSavedPositions(std::vector<se::Row>& all, const wchar_t* fileName, std::function<std::tuple<double, double, double>()> getPos)
{
    se::AddSavedPositions(all, std::string(SE_ROW_PREFIX) + "savepos", std::string(SE_ROW_PREFIX) + "saved", "World", fileName,
        [getPos]() -> se::Spot {
            auto [area, lbl] = FalloutArea();
            auto [x, y, z] = getPos();
            return { area, lbl, x, y, z, "" };
        },
        [](const se::Spot& s) -> std::string {
            auto [area, _] = FalloutArea();
            if (!s.area.empty() && area != s.area)
                throw se::InputError("enter " + (s.areaLabel.empty() ? s.area : s.areaLabel) + " first");
            Run("player.SetPos X %.0f", s.x);
            Run("player.SetPos Y %.0f", s.y);
            Run("player.SetPos Z %.0f", s.z);
            return "";
        });
}
