// Skyrim.Module.dll: the Skyrim Cheat Menu's tabs as app rows over its own cheat code (Cheats.cpp), on SeHost.
// Frame function: the game's main-loop body (address library id 36564, called once per loop iteration from WinMain's
// PeekMessage loop; probe in the task report), so the pipe is served from the main menu on, on the main thread.
// SeHost's thunk runs the host (and these steps) before the original body, so the cheats run just before the game's
// own frame (PlayerCharacter::Update included); the mod ticks right after PlayerCharacter::Update (Main.cpp UpdateThunk).
// Rows only change the mod's State (and ask for an apply); the apply runs the mod's own OnGameLoaded() on a frame in
// the world, one frame after the world came back, so a door's loading screen switches nothing off and on in the game.
#include "host.h"
#include "json.h"
#include "shims.h"
#include "Cheats.h"
#include "Lang.h"
#include "bonus.h"
#include "../SkseShared/keys.h"
#ifdef HUB_PROBE
#include "../Fallout/probe_load.h"
#endif

bool SkyrimIsEnderalFolder(const wchar_t* gameDir);

namespace
{
    using Cheats::State;

    bool g_dirty = false;       // State changed: apply it on the next frame in the world
    bool g_wasLive = false;     // the previous frame was in the world
    bool g_dataRead = false;    // the mod's OnDataLoaded ran (first frame in a world)
    bool g_wantGod = false;       // God Mode as the app wants it (the game's flag is not saved and resets on load)
    bool g_wantNoClip = false;    // No-Clip as the app wants it (resets on load and disconnect)
    bool g_spawnAllies = false;   // Spawn as Allies toggle for Spawn NPC
    bool g_spawnEssential = false;// Spawn as Essential toggle for Spawn NPC
    bool g_weatherSet = false;
    std::uint64_t g_frames = 0;

    std::string Txt(std::string_view key) { return Lang::T(key); }
    std::string Info(std::string_view key)
    {
        std::string t = Lang::T(std::string(key) + "_Info");
        return t.starts_with('$') ? "" : t;
    }
    std::string F(std::string_view key, std::initializer_list<std::string> args) { return Lang::F(key, args); }

    using namespace Keys;

    // The previous world's permanent bonuses are not in the next one (another save, a new game; saves never hold
    // them, see SaveHook): forget them, so the next apply adds them again instead of taking back what it never got.
    void ForgetApplied()
    {
        auto& s = Cheats::Get();
        bool had = s.appliedCarry || s.appliedCarryBonus || s.appliedWaterWalk || s.appliedSpeed
            || s.appliedBreath || s.appliedUnarmed || s.appliedLeftSpeed
            || s.appliedRegen[0] || s.appliedRegen[1] || s.appliedRegen[2];
        for (float f : s.appliedTunedAv) if (f != 0.0f) had = true;
        if (had) g_dirty = true;
        s.appliedCarry = s.appliedCarryBonus = s.appliedWaterWalk = s.appliedSpeed = s.appliedBreath = s.appliedUnarmed = s.appliedLeftSpeed = 0.0f;
        s.appliedRegen = {};
        s.appliedTunedAv = {};
    }

    // ---- saves without the permanent bonuses ----
    // BGSSaveLoadManager::Save_Impl (AE id 35727, CommonLib's RELOCATION_ID(34818, 35727)): every save path found
    // calls it (the queued saves from the main loop body 36564 via 35772, and 22940, 35533; probe in the report).
    // The mod kept its bonuses in a co-save; without one, a save must not hold them or each load would stack another.
    Shims::SaveFn g_saveOrig = nullptr;
    DWORD g_mainTid = 0;
    bool g_saveHooked = false;

    void ApplyBonuses()
    {
        try
        {
            Cheats::ApplyCarry(); Cheats::ApplyWaterWalking(); Cheats::ApplySpeed(); Cheats::ApplyBreath();
            Cheats::ApplyRegen(); Cheats::ApplyUnarmed(); Cheats::ApplyTimeScale(); Cheats::ApplyPlayerScale();
            Cheats::ApplyTunedAvs(); Cheats::ApplyRules();
        }
        catch (const std::exception& e) { se::Log(std::string("save: bonus apply failed: ") + e.what()); }
    }

    bool SaveHook(void* mgr, std::int32_t device, std::uint32_t stats, const char* name)
    {
        // shortcut: a save from another thread keeps the bonuses (not seen in the probe), logged; then a sidecar
        if (GetCurrentThreadId() != g_mainTid) { se::Log("save on another thread: permanent bonuses stay in it"); return g_saveOrig(mgr, device, stats, name); }
        return Bonus::WithoutBonuses(Cheats::Get(), ApplyBonuses, [&] { return g_saveOrig(mgr, device, stats, name); });
    }

    void HookSaves()
    {
        Shims::HookSaveImpl(&SaveHook, g_saveOrig, g_mainTid, "id 35727 does not start like Save_Impl");
        g_saveHooked = true;
    }

    // ---- per-frame steps (SeHost drops a failing one and breaks its rows; the others keep running) ----
    std::vector<std::string> g_applyRows; // rows that only change State and wait for the apply
    std::vector<std::string> g_bonusRows{ "skyrim.unlimitedCarry", "skyrim.carryBonus", "skyrim.waterWalking",
        "skyrim.speed", "skyrim.waterBreathing", "skyrim.healthRegen", "skyrim.magickaRegen", "skyrim.staminaRegen",
        "skyrim.unarmedDamage", "skyrim.timeScale", "skyrim.playerScale" };
    const std::vector<std::string> TICK_ROWS{ "skyrim.unlimitedHealth", "skyrim.unlimitedMagicka", "skyrim.unlimitedStamina",
        "skyrim.noShoutCooldown", "skyrim.unlimitedArrows", "skyrim.unlimitedCharge", "skyrim.freezeSurvival" };
    const std::vector<std::string> CROSSHAIR_ROWS{ "skyrim.autoUnlock", "skyrim.unlockKeyLocks", "skyrim.openClawDoors", "skyrim.unlockMessages" };

    std::vector<se::Step> Steps()
    {
        auto live = [](const std::string& state) { return state == "Running"; };
        return {
            { "world", { "*" }, [live](const std::string& state) {
                if (state == "TitleScreen") ForgetApplied();
                if (Shims::TakeLoaded()) { ForgetApplied(); g_dirty = true; }
                if (live(state) && !g_dataRead) { g_dataRead = true; Cheats::OnDataLoaded(); Shims::WatchLoads(); }
            } },
            { "save hook", g_bonusRows, [live](const std::string& state) { if (live(state) && !g_saveHooked) HookSaves(); } },
            { "skill xp", { "skyrim.skillXp" }, [live](const std::string& state) { if (live(state)) Shims::HookUseSkill(); } },
            { "apply", g_applyRows, [live](const std::string& state) {
                if (!live(state) || !g_wasLive || !g_dirty) return;
                g_dirty = false;
                Cheats::Get().godMode = g_wantGod;
                Cheats::OnGameLoaded(); // the mod's own apply of every toggle and value in State
                if (Cheats::NoClip() != g_wantNoClip) Cheats::SetNoClip(g_wantNoClip);
            } },
            { "tick", TICK_ROWS, [live](const std::string& state) { if (live(state)) Cheats::Tick(); } },
            { "crosshair", CROSSHAIR_ROWS, [live](const std::string& state) { if (live(state)) Shims::PollCrosshair(); } },
            { "bounties", { "skyrim.noCrimes" }, [live](const std::string& state) {
                if (live(state) && Cheats::Get().noCrimes && ++g_frames % 15 == 0) Cheats::DropBountiesNow(); // the mod: 4 times a second
            } },
            { "track", {}, [live](const std::string& state) { g_wasLive = live(state); } },
#ifdef HUB_PROBE
            { "probe", {}, [](const std::string& state) { ProbeLoad(state, [](const char* cmd) { Cheats::RunConsole(cmd); return true; }); } },
#endif
        };
    }

    se::Row Base(const std::string& id, const std::string& label, const std::string& desc, const std::string& tab, int kind)
    {
        se::Row r;
        r.id = "skyrim." + id; r.label = label; r.desc = desc; r.tab = tab; r.kind = kind;
        return r;
    }
    se::Row Row(const std::string& id, std::string_view key, const std::string& tab, int kind) { return Base(id, Txt(key), Info(key), tab, kind); }

    se::Row Flag(const std::string& id, std::string_view key, const std::string& tab, bool State::* f)
    {
        auto r = Row(id, key, tab, se::Toggle);
        g_applyRows.push_back(r.id);
        r.run = [f](double) { auto& s = Cheats::Get(); if (!(s.*f)) { s.*f = true; g_dirty = true; } };
        r.off = [f] { auto& s = Cheats::Get(); if (s.*f) { s.*f = false; g_dirty = true; } };
        return r;
    }

    // A value row of the mod's (Cycle): a pick list; Reset and Disconnect go back to the first entry.
    se::Row Pick(const std::string& id, std::string_view key, const std::string& tab, std::int32_t State::* f,
        std::vector<std::pair<std::string, int>> opts)
    {
        auto r = Row(id, key, tab, se::Number);
        g_applyRows.push_back(r.id);
        int lo = opts.front().second, hi = opts.front().second;
        for (auto& [label, v] : opts)
        {
            r.options.push_back(label + "=" + std::to_string(v));
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
        r.min = lo; r.max = hi; r.def = opts.front().second;
        const int def = opts.front().second;
        r.run = [f](double v) { Cheats::Get().*f = static_cast<std::int32_t>(v); g_dirty = true; };
        r.off = [f, def] { if (Cheats::Get().*f != def) { Cheats::Get().*f = def; g_dirty = true; } };
        r.read = [f]() -> std::optional<double> { return Cheats::Get().*f; };
        return r;
    }

    se::Row RegenPick(const std::string& id, std::string_view key, const std::string& tab, std::size_t idx)
    {
        std::vector<std::pair<std::string, int>> opts{ { "100%", 100 }, { "0%", 0 }, { "50%", 50 }, { "150%", 150 }, { "200%", 200 }, { "300%", 300 }, { "500%", 500 }, { "1000%", 1000 } };
        auto r = Row(id, key, tab, se::Number);
        g_applyRows.push_back(r.id);
        for (auto& [label, v] : opts) r.options.push_back(label + "=" + std::to_string(v));
        r.min = 0; r.max = 10000; r.def = 100;
        r.run = [idx](double v) { Cheats::Get().regenPct[idx] = static_cast<std::int32_t>(v); g_dirty = true; };
        r.off = [idx] { if (Cheats::Get().regenPct[idx] != 100) { Cheats::Get().regenPct[idx] = 100; g_dirty = true; } };
        r.read = [idx]() -> std::optional<double> { return Cheats::Get().regenPct[idx]; };
        return r;
    }

    se::Row AvPick(const std::string& id, std::string_view key, const std::string& tab, Cheats::TunedAv av,
        int minV, int maxV, std::vector<std::pair<std::string, int>> opts)
    {
        const auto idx = static_cast<std::size_t>(av);
        const int def = Cheats::DEFAULT_TUNED_AV[idx];
        auto r = Row(id, key, tab, se::Number);
        g_applyRows.push_back(r.id);
        g_bonusRows.push_back(r.id);
        for (auto& [label, v] : opts) r.options.push_back(label + "=" + std::to_string(v));
        r.min = minV; r.max = maxV; r.def = def;
        r.run = [idx](double v) { Cheats::Get().tunedAv[idx] = static_cast<std::int32_t>(v); g_dirty = true; };
        r.off = [idx, def] { if (Cheats::Get().tunedAv[idx] != def) { Cheats::Get().tunedAv[idx] = def; g_dirty = true; } };
        r.read = [idx]() -> std::optional<double> { return Cheats::Get().tunedAv[idx]; };
        return r;
    }

    se::Row AvToggle(const std::string& id, std::string_view key, const std::string& tab, Cheats::TunedAv av)
    {
        const auto idx = static_cast<std::size_t>(av);
        auto r = Row(id, key, tab, se::Toggle);
        g_applyRows.push_back(r.id);
        g_bonusRows.push_back(r.id);
        r.run = [idx](double) { if (Cheats::Get().tunedAv[idx] == 0) { Cheats::Get().tunedAv[idx] = 1; g_dirty = true; } };
        r.off = [idx] { if (Cheats::Get().tunedAv[idx] != 0) { Cheats::Get().tunedAv[idx] = 0; g_dirty = true; } };
        return r;
    }

    se::Row RulePick(const std::string& id, std::string_view key, const std::string& tab, Cheats::Rule rule,
        int minV, int maxV, std::vector<std::pair<std::string, int>> opts, bool savesGlobal = false)
    {
        const auto idx = static_cast<std::size_t>(rule);
        const int def = Cheats::DEFAULT_RULES[idx];
        auto r = Row(id, key, tab, se::Number);
        g_applyRows.push_back(r.id);
        if (savesGlobal) g_bonusRows.push_back(r.id);
        for (auto& [label, v] : opts) r.options.push_back(label + "=" + std::to_string(v));
        r.min = minV; r.max = maxV; r.def = def;
        r.run = [idx](double v) { Cheats::Get().rules[idx] = static_cast<std::int32_t>(v); g_dirty = true; };
        r.off = [idx, def] { if (Cheats::Get().rules[idx] != def) { Cheats::Get().rules[idx] = def; g_dirty = true; } };
        r.read = [idx]() -> std::optional<double> { return Cheats::Get().rules[idx]; };
        return r;
    }

    se::Row RuleToggle(const std::string& id, std::string_view key, const std::string& tab, Cheats::Rule rule, bool savesGlobal = false)
    {
        const auto idx = static_cast<std::size_t>(rule);
        auto r = Row(id, key, tab, se::Toggle);
        g_applyRows.push_back(r.id);
        if (savesGlobal) g_bonusRows.push_back(r.id);
        r.run = [idx](double) { if (Cheats::Get().rules[idx] == 0) { Cheats::Get().rules[idx] = 1; g_dirty = true; } };
        r.off = [idx] { if (Cheats::Get().rules[idx] != 0) { Cheats::Get().rules[idx] = 0; g_dirty = true; } };
        return r;
    }

    se::Row Act(const std::string& id, std::string_view key, const std::string& tab, std::function<std::string()> f)
    {
        auto r = Row(id, key, tab, se::Action);
        r.act = [f](double, const std::string&, const std::string&) { return f(); };
        return r;
    }

    // The mod's "+1 / +5 / +10 / +50" amounts as one button each.
    se::Row Amounts(const std::string& id, std::string_view key, const std::string& tab, std::vector<int> amounts, std::function<std::string(int)> f)
    {
        auto r = Row(id, key, tab, se::Action);
        for (int a : amounts) r.verbs.push_back(std::format("+{:L}", a));
        r.act = [f, amounts](double v, const std::string&, const std::string&) {
            const auto i = static_cast<std::size_t>(v);
            if (i >= amounts.size()) throw se::InputError("unknown amount");
            return f(amounts[i]);
        };
        return r;
    }

    se::Row List(const std::string& id, const std::string& label, const std::string& desc, const std::string& tab, std::vector<std::string> verbs,
        std::function<std::vector<se::Entry>(const std::string&)> entries, std::function<std::string(int, const std::string&)> act)
    {
        auto r = Base(id, label, desc, tab, se::List);
        r.verbs = std::move(verbs);
        r.entries = std::move(entries);
        if (act) r.act = [act](double v, const std::string&, const std::string& key) { return act(static_cast<int>(v), key); };
        return r;
    }

    RE::PlayerCharacter* Player()
    {
        auto p = RE::PlayerCharacter::GetSingleton();
        if (!p) throw se::InputError("load a save first");
        return p;
    }

    constexpr std::array QTY{ 1, 5, 10, 50, 100 };  // the mod's Quantity steps (Menu.cpp)
    constexpr std::array SPAWN_QTY{ 1, 3, 5, 10 };   // the mod's Spawn NPC steps (Menu.cpp)
    struct TemperTier { const char* key; float health; const char* bonus; };
    constexpr std::array<TemperTier, 9> TEMPER_TIERS{ {
        { "$CM_TemperNone", 1.0f, "" },
        { "$CM_TemperFine", 1.1f, "+10%" },
        { "$CM_TemperSuperior", 1.2f, "+20%" },
        { "$CM_TemperExquisite", 1.3f, "+30%" },
        { "$CM_TemperFlawless", 1.4f, "+40%" },
        { "$CM_TemperEpic", 1.5f, "+50%" },
        { "$CM_TemperLegendary", 1.6f, "+60%" },
        { "$CM_TemperLegendary2", 3.0f, "" },
        { "$CM_TemperLegendary5", 6.0f, "" },
    } };

    std::vector<std::string> GiveVerbs()
    {
        std::vector<std::string> v;
        for (int q : QTY) v.push_back("Give " + std::to_string(q));
        return v;
    }

    std::vector<se::Entry> ItemEntries(const std::vector<Cheats::Item>& items, bool withCategory)
    {
        const auto counts = Player()->GetInventoryCounts();
        std::unordered_map<RE::TESBoundObject*, std::string> category;
        if (withCategory)
            for (auto& c : Cheats::ItemCategories())
                for (auto& i : c.items) category.emplace(i.form, Txt(c.key));
        std::vector<se::Entry> out;
        for (auto& i : items)
        {
            std::string label = i.name;
            if (auto it = category.find(i.form); it != category.end()) label += "  (" + it->second + ")";
            if (auto it = counts.find(i.form); it != counts.end() && it->second > 0) label += "  x" + std::to_string(it->second);
            out.push_back({ Hex(i.form->GetFormID()), label });
        }
        return out;
    }

    std::string Give(int verb, const std::string& key)
    {
        if (verb < 0 || verb >= static_cast<int>(QTY.size())) throw se::InputError("unknown amount");
        auto form = Form<RE::TESBoundObject>(Need(key));
        Cheats::AddItem(form, QTY[static_cast<std::size_t>(verb)]);
        return F("$CM_StatusAdded", { std::to_string(QTY[static_cast<std::size_t>(verb)]), form->GetName() });
    }

    se::Row Items(const std::string& id, std::string_view key, std::function<std::vector<Cheats::Item>()> items, bool withCategory)
    {
        return List(id, Txt(key), "", Txt("$CM_TabItems"), GiveVerbs(),
            [items, withCategory](const std::string&) { return ItemEntries(items(), withCategory); }, Give);
    }

    std::vector<Cheats::Item> AllItems()
    {
        std::vector<Cheats::Item> all;
        for (auto& c : Cheats::ItemCategories()) all.insert(all.end(), c.items.begin(), c.items.end());
        std::ranges::sort(all, [](auto& a, auto& b) { return a.name < b.name; });
        return all;
    }

    std::string Strength(RE::EnchantmentItem* e)
    {
        auto effect = e->GetCostliestEffectItem();
        if (effect && effect->GetMagnitude() <= 0.0f) return std::to_string(effect->GetDuration()) + " secs";
        const float v = Cheats::Strength(e);
        return std::abs(v - std::round(v)) < 0.05f ? std::format("{:L}", std::llround(v)) : std::format("{:.1f}", v);
    }

    se::Row Spells(const std::string& school, const std::string& label, RE::ActorValue av)
    {
        return List("spells." + school, label, Info("$CM_School"), Txt("$CM_TabMagic"), { "Learn", Txt("$CM_LearnAllHere") },
            [av](const std::string&) {
                auto player = Player();
                std::vector<se::Entry> out;
                for (auto& s : Cheats::TomeSpells())
                    if (s.school == av) out.push_back({ Hex(s.spell->GetFormID()), s.name + (player->HasSpell(s.spell) ? "  (" + Txt("$CM_Known") + ")" : "") });
                return out;
            },
            [av](int verb, const std::string& key) {
                if (verb == 1) return F("$CM_StatusSpells", { std::to_string(Cheats::LearnSpells(av)) });
                auto spell = Form<RE::SpellItem>(Need(key));
                return F(Cheats::LearnSpell(spell) ? "$CM_StatusLearned" : "$CM_StatusAlreadyKnown", { spell->GetName() });
            });
    }

    std::string TeleportTo(RE::TESObjectREFR* ref, std::string_view none)
    {
        if (!ref) throw se::InputError(Txt(none));
        Cheats::TeleportTo(ref);
        return "Teleported.";
    }

    std::string CollKindLabel(Cheats::CollectibleKind k)
    {
        switch (k) {
        case Cheats::CollectibleKind::kBarenziah:     return Txt("$CM_CollBarenziah");
        case Cheats::CollectibleKind::kNirnroot:      return Txt("$CM_CollNirnroot");
        case Cheats::CollectibleKind::kJiubPage:      return Txt("$CM_CollJiub");
        case Cheats::CollectibleKind::kPendant:       return Txt("$CM_CollPendant");
        case Cheats::CollectibleKind::kBlackBook:     return Txt("$CM_CollBlackBook");
        case Cheats::CollectibleKind::kStandingStone: return Txt("$CM_CollStones");
        case Cheats::CollectibleKind::kWordWall:      return Txt("$CM_CollWordWalls");
        case Cheats::CollectibleKind::kFalmerTome:    return Txt("$CM_CollFalmerTome");
        case Cheats::CollectibleKind::kParagon:       return Txt("$CM_CollParagon");
        case Cheats::CollectibleKind::kKagrumez:      return Txt("$CM_CollKagrumez");
        case Cheats::CollectibleKind::kMask:          return Txt("$CM_CollMasks");
        case Cheats::CollectibleKind::kClaw:          return Txt("$CM_CollClaws");
        case Cheats::CollectibleKind::kSkillBook:     return Txt("$CM_CollSkillBooks");
        default:                                      return Txt("$CM_CollTreasures");
        }
    }

    std::vector<Cheats::SavedPosPin> ReadSavedPins()
    {
        std::vector<Cheats::SavedPosPin> out;
        const std::wstring path = se::ModuleDirW() + L"Skyrim.positions.txt";
        FILE* f = nullptr;
        if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return out;
        char buf[512];
        while (fgets(buf, sizeof buf, f))
        {
            std::string l = buf;
            while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
            std::vector<std::string> parts;
            for (std::size_t p = 0; p <= l.size();)
            {
                auto e = l.find('\t', p);
                if (e == std::string::npos) { parts.push_back(l.substr(p)); break; }
                parts.push_back(l.substr(p, e - p));
                p = e + 1;
            }
            if (parts.empty()) continue;
            auto s1 = parts[0].find(' ');
            auto s2 = s1 == std::string::npos ? std::string::npos : parts[0].find(' ', s1 + 1);
            if (s1 == std::string::npos || s2 == std::string::npos) continue;
            float x = 0, y = 0, z = 0;
            auto r1 = std::from_chars(parts[0].data(), parts[0].data() + s1, x);
            auto r2 = std::from_chars(parts[0].data() + s1 + 1, parts[0].data() + s2, y);
            auto r3 = std::from_chars(parts[0].data() + s2 + 1, parts[0].data() + parts[0].size(), z);
            if (r1.ec != std::errc() || r2.ec != std::errc() || r3.ec != std::errc()) continue;
            Cheats::SavedPosPin p;
            p.x = x; p.y = y; p.z = z;
            if (parts.size() > 1) p.name = parts[1];
            if (parts.size() > 2) p.areaKey = parts[2];
            if (parts.size() > 3) p.areaName = parts[3];
            if (p.name.empty()) p.name = p.areaName.empty() ? "Saved Position" : p.areaName;
            out.push_back(std::move(p));
        }
        fclose(f);
        return out;
    }

#ifdef HUB_PROBE
    // Save_Impl through its address, so the hub's detour runs as for the game's own saves
    int SaveViaGame(RE::BGSSaveLoadManager* mgr, const char* name)
    {
        return reinterpret_cast<Shims::SaveFn>(REL::ID(35727).address())(mgr, 2, 0, name);
    }
#endif

    std::string HandleExtra(const std::string& line)
    {
        se::json::Value m;
        if (!se::json::Parser::Parse(line, m) || m.type != se::json::Value::Obj) return "";
        const std::string t = m.str("Type");
#ifdef HUB_PROBE
        // in-game save check: a command, then what the player really has (State may say something else)
        if (t == "probe")
        {
            // "save x" / "load x" directly: the console's save does nothing when run from here
            auto cmd = m.str("Text");
            auto* mgr = RE::BGSSaveLoadManager::GetSingleton();
            auto* ui = RE::UI::GetSingleton();
            std::string note;
            if (cmd.starts_with("save ")) note = std::format(" save={}", g_saveHooked ? SaveViaGame(mgr, cmd.c_str() + 5) : -1);
            else if (cmd.starts_with("rawsave ")) note = std::format(" rawsave={}", g_saveOrig ? (int)g_saveOrig(mgr, 2, 0, cmd.c_str() + 8) : -1); // past the hook
            else if (cmd.starts_with("box ")) // answer a message box: the button's number
            {
                if (auto movie = ui->GetMovieView(RE::MessageBoxMenu::MENU_NAME))
                {
                    RE::GFxValue ev;
                    movie->CreateObject(&ev);
                    ev.SetMember("index", RE::GFxValue(std::atof(cmd.c_str() + 4)));
                    movie->Invoke("_root.MessageMenu.ClickCallback", nullptr, &ev, 1);
                    note = " box answered";
                }
                else note = " no box";
            }
            else if (cmd.starts_with("load ")) mgr->Load(cmd.c_str() + 5, false);
            else if (!cmd.empty()) Cheats::RunConsole(cmd);
            auto* p = RE::PlayerCharacter::GetSingleton();
            auto* av = p->AsActorValueOwner();
            auto* ts = RE::TESForm::LookupByID<RE::TESGlobal>(0x3A);
            std::string s = std::format("scale={} timeScale={}", p->GetScale(), ts ? ts->value : -1.0f);
            for (auto [n, a] : { std::pair{ "carry", RE::ActorValue::kCarryWeight }, { "speed", RE::ActorValue::kSpeedMult }, { "waterWalk", RE::ActorValue::kWaterWalking },
                     { "magicRes", RE::ActorValue::kResistMagic }, { "armor", RE::ActorValue::kDamageResist }, { "healRate", RE::ActorValue::kHealRateMult } })
                s += std::format(" {}={}", n, av->GetPermanentActorValue(a));
            s += note + " menus=";
            for (auto& [name, entry] : ui->menuMap) if (ui->IsMenuOpen(name)) s += std::string(name.c_str()) + ",";
            return se::json::Object().str("Type", "done").str("CheatId", "probe").str("Text", s).done();
        }
#endif
        if (t == "map")
        {
            if (Shims::StateNow() != "Running")
                return se::json::Object().str("Type", "map").str("Text", "{\"live\":false}").done();
            if (!g_dataRead) { g_dataRead = true; Cheats::OnDataLoaded(); Shims::WatchLoads(); }
            const auto worlds = Cheats::MapWorlds();
            const auto ps = Cheats::PlayerMapPos();
            const int req = static_cast<int>(std::llround(m.num("Value")));
            const int w = (req >= 0 && req < static_cast<int>(worlds.size())) ? req : (ps.world >= 0 ? ps.world : 0);
            const auto saved = ReadSavedPins();
            Cheats::MapLayerCounts counts{};
            const auto pins = Cheats::BuildMapPins(w, saved, &counts);

            std::string pinsJson = "[";
            for (std::size_t i = 0; i < pins.size(); ++i)
            {
                if (i) pinsJson += ',';
                const auto& p = pins[i];
                pinsJson += '[';
                pinsJson += std::to_string(p.id) + ',' + std::to_string(static_cast<int>(p.layer)) + ','
                    + std::to_string(p.color) + ',' + se::json::Number(p.u) + ',' + se::json::Number(p.v) + ',';
                se::json::Quote(pinsJson, p.name);
                pinsJson += ',';
                se::json::Quote(pinsJson, p.sub);
                pinsJson += ']';
            }
            pinsJson += ']';

            std::string countsJson = "[";
            for (std::size_t i = 0; i < counts.size(); ++i) { if (i) countsJson += ','; countsJson += std::to_string(counts[i]); }
            countsJson += ']';

            const std::string playerJson = se::json::Object()
                .num("world", ps.world).num("u", ps.u).num("v", ps.v).num("yaw", ps.yaw).done();
            const std::string inner = se::json::Object()
                .boolean("live", true).num("world", w).raw("player", playerJson)
                .raw("counts", countsJson).raw("pins", pinsJson).done();
            return se::json::Object().str("Type", "map").str("Text", inner).done();
        }
        if (t == "map-tp")
        {
            if (Shims::StateNow() != "Running")
                return se::json::Object().str("Type", "error").str("Text", "Load a save first.").done();
            if (!g_dataRead) { g_dataRead = true; Cheats::OnDataLoaded(); Shims::WatchLoads(); }
            const std::string key = m.str("Key");
            bool ok = false;
            if (key.starts_with("pin:"))
            {
                std::int64_t pinId = 0;
                const char* b = key.data() + 4;
                const char* e = key.data() + key.size();
                if (std::from_chars(b, e, pinId).ec == std::errc())
                    ok = Cheats::TeleportMapPin(pinId, ReadSavedPins());
            }
            else if (key.starts_with("uv:"))
            {
                const auto comma = key.find(',', 3);
                if (comma != std::string::npos)
                {
                    float u = 0, v = 0;
                    auto r1 = std::from_chars(key.data() + 3, key.data() + comma, u);
                    auto r2 = std::from_chars(key.data() + comma + 1, key.data() + key.size(), v);
                    if (r1.ec == std::errc() && r2.ec == std::errc())
                        ok = Cheats::TeleportToMapCoords(static_cast<int>(std::llround(m.num("Value"))), u, v);
                }
            }
            return ok
                ? se::json::Object().str("Type", "done").str("Text", "Teleported.").done()
                : se::json::Object().str("Type", "error").str("Text", "Could not teleport to that spot.").done();
        }
        return "";
    }

    std::vector<se::Row> Rows()
    {
        std::vector<se::Row> rows;
        g_applyRows.clear();
        auto add = [&](se::Row r) { rows.push_back(std::move(r)); };
        using AV = RE::ActorValue;

        // ---- Player ----
        const std::string player = Txt("$CM_TabPlayer");
        {
            auto r = Row("godMode", "$CM_GodMode", player, se::Toggle);
            g_applyRows.push_back(r.id);
            r.run = [](double) { if (!g_wantGod) { g_wantGod = true; g_dirty = true; } };
            r.off = [] { if (g_wantGod) { g_wantGod = false; g_dirty = true; } };
            r.read = []() -> std::optional<double> { return Cheats::GodMode() ? 1.0 : 0.0; }; // also the console's tgm
            add(r);
        }
        add(Flag("unlimitedHealth", "$CM_UnlimitedHealth", player, &State::unlimitedHealth));
        add(Flag("unlimitedMagicka", "$CM_UnlimitedMagicka", player, &State::unlimitedMagicka));
        add(Flag("unlimitedStamina", "$CM_UnlimitedStamina", player, &State::unlimitedStamina));
        add(RegenPick("healthRegen", "$CM_HealthRegen", player, 0));
        add(RegenPick("magickaRegen", "$CM_MagickaRegen", player, 1));
        add(RegenPick("staminaRegen", "$CM_StaminaRegen", player, 2));
        add(Flag("unlimitedCarry", "$CM_UnlimitedCarry", player, &State::unlimitedCarry));
        add(Pick("carryBonus", "$CM_CarryBonus", player, &State::carryBonus,
            { { Txt("$CM_Off"), 0 }, { "-150", -150 }, { "-100", -100 }, { "+100", 100 }, { "+250", 250 }, { "+500", 500 }, { "+1000", 1000 }, { "+5000", 5000 } }));
        add(Flag("waterBreathing", "$CM_WaterBreathing", player, &State::waterBreathing));
        add(Flag("waterWalking", "$CM_WaterWalking", player, &State::waterWalking));
        add(Flag("noFallDamage", "$CM_NoFallDamage", player, &State::noFallDamage));
        add(Act("restore", "$CM_Restore", player, [] { Cheats::RestoreAll(); return Txt("$CM_StatusRestored"); }));
        add(Act("cureDiseases", "$CM_CureDiseases", player, [] { return F("$CM_StatusCured", { std::to_string(Cheats::CureDiseases()) }); }));
        {
            // Not a Toggle: those run every frame, go off on disconnect and loads, and are remembered for other saves,
            // but Survival Mode belongs to the save (its start script runs once) and may have been on without the hub.
            auto r = Row("survivalMode", "$CM_SurvivalMode", player, se::Number);
            r.options = { Txt("$CM_Off") + "=0", Txt("$CM_On") + "=1" };
            r.min = 0; r.max = 1;
            r.run = [](double v) { if (!Cheats::SetSurvivalMode(v != 0)) throw se::InputError("Survival Mode is not loaded"); };
            r.read = []() -> std::optional<double> { return Cheats::SurvivalModeEnabled() ? 1.0 : 0.0; };
            add(r);
        }
        add(Act("satisfySurvival", "$CM_SatisfySurvival", player, [] {
            if (!Cheats::SatisfySurvivalNeeds()) throw se::InputError("Survival Mode is not active");
            return Txt("$CM_StatusSurvivalSatisfied");
        }));
        add(Flag("freezeSurvival", "$CM_FreezeSurvival", player, &State::freezeSurvivalNeeds));
        {
            auto r = Row("skillXp", "$CM_SkillXp", player, se::Number);
            g_applyRows.push_back(r.id);
            for (auto& [lbl, v] : std::vector<std::pair<std::string, int>>{
                     { "100%", 100 }, { Txt("$CM_Off"), 0 }, { "25%", 25 }, { "50%", 50 }, { "75%", 75 },
                     { "150%", 150 }, { "200%", 200 }, { "300%", 300 }, { "500%", 500 }, { "1000%", 1000 }, { "2000%", 2000 } })
                r.options.push_back(lbl + "=" + std::to_string(v));
            r.min = 0; r.max = 10000; r.def = 100;
            r.run = [](double v) {
                const int p = static_cast<int>(std::llround(v));
                Cheats::Get().skillXpPct = (p == 100) ? -1 : p;
                Cheats::Get().skillXpMult = (p == 100) ? 1 : std::max(1, p / 100);
                g_dirty = true;
            };
            r.off = [] { Cheats::Get().skillXpPct = -1; Cheats::Get().skillXpMult = 1; g_dirty = true; };
            r.read = []() -> std::optional<double> { return Cheats::EffectiveSkillXpPct(); };
            add(r);
        }
        const std::vector<int> perks{ 1, 5, 10, 50 }; // the mod's PERKS
        add(Amounts("addPerks", "$CM_AddPerks", player, perks, [](int n) {
            Cheats::AddPerkPoints(n);
            return F("$CM_StatusPerks", { std::to_string(Cheats::PerkPoints()) });
        }));
        add(Amounts("addVampirePerks", "$CM_AddVampirePerks", player, perks,
            [](int n) { return F("$CM_StatusVampirePerks", { std::to_string(Cheats::AddBeastPerkPoints(true, n)) }); }));
        add(Amounts("addWerewolfPerks", "$CM_AddWerewolfPerks", player, perks,
            [](int n) { return F("$CM_StatusWerewolfPerks", { std::to_string(Cheats::AddBeastPerkPoints(false, n)) }); }));
        add(Amounts("addSouls", "$CM_AddSouls", player, perks, [](int n) {
            Cheats::AddDragonSouls(n);
            const auto souls = Player()->AsActorValueOwner()->GetActorValue(AV::kDragonSouls);
            return F("$CM_StatusSouls", { std::to_string(static_cast<int>(souls)) });
        }));
        add(Act("levelUp", "$CM_LevelUp", player, [] { Cheats::LevelUp(); return Txt("$CM_StatusLevelUp"); }));
        {
            auto r = Row("setLevel", "$CM_SetLevel", player, se::Number);
            r.min = 1; r.max = 999;
            r.run = [](double v) { Player(); Cheats::SetLevel(static_cast<std::int32_t>(std::llround(v))); };
            r.read = []() -> std::optional<double> {
                auto p = RE::PlayerCharacter::GetSingleton();
                return p ? std::optional<double>(p->GetLevel()) : std::nullopt;
            };
            add(r);
        }
        add(List("perkSkill", Txt("$CM_Perks"), Info("$CM_Perks"), player, { Txt("$CM_UnlockAllPerks"), Txt("$CM_RefundPerks") },
            [](const std::string&) {
                Player();
                std::vector<se::Entry> out;
                for (auto av : Cheats::Skills())
                {
                    const auto tree = Cheats::SkillPerks(av);
                    int owned = 0;
                    for (auto& n : tree) if (n.owned) ++owned;
                    out.push_back({ std::to_string(static_cast<int>(av)),
                        Cheats::AVName(av) + "  (" + std::to_string(owned) + "/" + std::to_string(tree.size()) + ")" });
                }
                return out;
            },
            [](int verb, const std::string& key) {
                const auto av = static_cast<AV>(Num(Need(key)));
                if (std::ranges::find(Cheats::Skills(), av) == Cheats::Skills().end()) throw se::InputError("not a skill");
                if (verb == 1)
                {
                    const auto refunded = Cheats::RefundSkillPerks(av);
                    return F("$CM_StatusPerksRefunded", { std::to_string(refunded), std::to_string(Cheats::PerkPoints()) });
                }
                return F("$CM_StatusPerksUnlocked", { std::to_string(Cheats::UnlockSkillPerks(av)) });
            }));
        {
            auto r = List("perks", Txt("$CM_Perks") + " (" + Txt("$CM_HdrSkills") + ")", "", player, { "Toggle" },
                [](const std::string& skillKey) {
                    std::vector<se::Entry> out;
                    if (skillKey.empty()) return out;
                    const auto av = static_cast<AV>(Num(skillKey));
                    if (std::ranges::find(Cheats::Skills(), av) == Cheats::Skills().end()) return out;
                    for (auto& n : Cheats::SkillPerks(av))
                    {
                        std::string lbl = n.name;
                        if (n.maxRanks > 1) lbl += " (" + std::to_string(n.rank) + "/" + std::to_string(n.maxRanks) + ")";
                        if (n.owned) lbl += "  (" + Txt("$CM_On") + ")";
                        out.push_back({ Hex(n.perk->GetFormID()), std::move(lbl) });
                    }
                    return out;
                },
                [](int, const std::string& key) {
                    auto perk = Form<RE::BGSPerk>(Need(key));
                    const bool on = Cheats::TogglePerk(perk);
                    return F(on ? "$CM_StatusOn" : "$CM_StatusOff", { perk->GetName() });
                });
            r.listParent = "skyrim.perkSkill";
            add(r);
        }
        add(Act("maxSkills", "$CM_MaxSkills", player, [] { Cheats::MaxAllSkills(); return Txt("$CM_StatusMaxSkills"); }));
        add(List("skills", Txt("$CM_HdrSkills"), Info("$CM_Skill"), player, { "-5", "+5", "Legendary" },
            [](const std::string&) {
                auto avo = Player()->AsActorValueOwner();
                std::vector<se::Entry> out;
                for (auto av : Cheats::Skills())
                {
                    const auto leg = Cheats::SkillLegendaryCount(av);
                    std::string lbl = Cheats::AVName(av) + "  " + std::to_string(static_cast<int>(avo->GetBaseActorValue(av)));
                    if (leg > 0) lbl += "  (" + std::to_string(leg) + "x)";
                    out.push_back({ std::to_string(static_cast<int>(av)), std::move(lbl) });
                }
                return out;
            },
            [](int verb, const std::string& key) {
                const auto av = static_cast<AV>(Num(Need(key)));
                if (std::ranges::find(Cheats::Skills(), av) == Cheats::Skills().end()) throw se::InputError("not a skill");
                if (verb == 2)
                {
                    const auto refunded = Cheats::MakeSkillLegendary(av);
                    return F("$CM_StatusLegendary", { Cheats::AVName(av), std::to_string(Cheats::SkillLegendaryCount(av)), std::to_string(refunded) });
                }
                auto avo = Player()->AsActorValueOwner();
                Cheats::SetSkill(av, avo->GetBaseActorValue(av) + (verb == 0 ? -5.0f : 5.0f));
                return Cheats::AVName(av) + ": " + std::to_string(static_cast<int>(avo->GetBaseActorValue(av)));
            }));
        add(List("attributes", Txt("$CM_HdrAttributes"), "", player, { "-10", "+10" },
            [](const std::string&) {
                auto avo = Player()->AsActorValueOwner();
                std::vector<se::Entry> out;
                for (auto av : { AV::kHealth, AV::kMagicka, AV::kStamina })
                    out.push_back({ std::to_string(static_cast<int>(av)), Cheats::AVName(av) + "  " + std::to_string(static_cast<int>(avo->GetBaseActorValue(av))) });
                return out;
            },
            [](int verb, const std::string& key) {
                const auto av = static_cast<AV>(Num(Need(key)));
                if (av != AV::kHealth && av != AV::kMagicka && av != AV::kStamina) throw se::InputError("not an attribute");
                auto avo = Player()->AsActorValueOwner();
                avo->SetBaseActorValue(av, std::max(1.0f, avo->GetBaseActorValue(av) + (verb == 0 ? -10.0f : 10.0f)));
                return Cheats::AVName(av) + ": " + std::to_string(static_cast<int>(avo->GetBaseActorValue(av)));
            }));
        add(Act("raceMenu", "$CM_RaceMenu", player, [] { Cheats::OpenRaceMenu(); return F("$CM_StatusOn", { Txt("$CM_RaceMenu") }); }));
        add(Pick("playerScale", "$CM_PlayerScale", player, &State::playerScalePct,
            { { "100%", 100 }, { "50%", 50 }, { "75%", 75 }, { "90%", 90 }, { "115%", 115 }, { "130%", 130 }, { "150%", 150 } }));
        add(Pick("speed", "$CM_Speed", player, &State::speedPct, { { "100%", 100 }, { "125%", 125 }, { "150%", 150 }, { "200%", 200 }, { "300%", 300 } }));
        add(Pick("jump", "$CM_Jump", player, &State::jumpPct, { { "100%", 100 }, { "150%", 150 }, { "200%", 200 }, { "300%", 300 }, { "500%", 500 } }));
        {
            auto r = Row("noClip", "$CM_NoClip", player, se::Toggle);
            g_applyRows.push_back(r.id);
            r.run = [](double) { if (!g_wantNoClip) { g_wantNoClip = true; g_dirty = true; } };
            r.off = [] { if (g_wantNoClip) { g_wantNoClip = false; g_dirty = true; } };
            r.read = []() -> std::optional<double> { return Cheats::NoClip() ? 1.0 : 0.0; };
            add(r);
        }
        const std::vector<std::pair<std::string, int>> resOpts{ { "0%", 0 }, { "-50%", -50 }, { "+25%", 25 }, { "+50%", 50 }, { "+75%", 75 }, { "+100%", 100 } };
        add(AvPick("magicResist", "$CM_TuneMagicRes", player, Cheats::TunedAv::kMagicResist, -200, 200, resOpts));
        add(AvPick("fireResist", "$CM_TuneFireRes", player, Cheats::TunedAv::kFireResist, -200, 200, resOpts));
        add(AvPick("frostResist", "$CM_TuneFrostRes", player, Cheats::TunedAv::kFrostResist, -200, 200, resOpts));
        add(AvPick("shockResist", "$CM_TuneShockRes", player, Cheats::TunedAv::kShockResist, -200, 200, resOpts));
        add(AvPick("poisonResist", "$CM_TunePoisonRes", player, Cheats::TunedAv::kPoisonResist, -200, 200, resOpts));
        add(AvPick("diseaseResist", "$CM_TuneDiseaseRes", player, Cheats::TunedAv::kDiseaseResist, -200, 200, resOpts));
        add(AvPick("spellAbsorb", "$CM_TuneSpellAbsorb", player, Cheats::TunedAv::kSpellAbsorb, 0, 100, { { "0%", 0 }, { "+25%", 25 }, { "+50%", 50 }, { "+75%", 75 }, { "+100%", 100 } }));
        add(AvPick("armorBonus", "$CM_TuneArmorBonus", player, Cheats::TunedAv::kArmorBonus, -1000, 10000, { { "0", 0 }, { "+100", 100 }, { "+250", 250 }, { "+500", 500 }, { "+1000", 1000 } }));
        add(AvPick("weaponSpeed", "$CM_TuneWeaponSpeed", player, Cheats::TunedAv::kWeaponSpeedPct, 25, 500, { { "100%", 100 }, { "75%", 75 }, { "115%", 115 }, { "130%", 130 }, { "150%", 150 }, { "200%", 200 } }));
        add(AvPick("shoutCooldownScale", "$CM_TuneShoutCd", player, Cheats::TunedAv::kShoutCooldownPct, 0, 500, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "75%", 75 }, { "150%", 150 }, { "200%", 200 } }));
        add(AvPick("moveNoise", "$CM_TuneMoveNoise", player, Cheats::TunedAv::kMoveNoisePct, 0, 300, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "150%", 150 } }));
        add(RulePick("attrPerLevel", "$CM_RuleAttrPerLvl", player, Cheats::Rule::kAttrPerLevel, 0, 200, { { "+10", 10 }, { "+5", 5 }, { "+15", 15 }, { "+20", 20 }, { "+25", 25 }, { "+50", 50 } }));
        add(RulePick("carryPerStamina", "$CM_RuleCarryPerStam", player, Cheats::Rule::kCarryPerStamina, 0, 200, { { "+5", 5 }, { "0", 0 }, { "+10", 10 }, { "+15", 15 }, { "+25", 25 }, { "+50", 50 } }));
        add(RulePick("levelSpeed", "$CM_RuleLevelSpeed", player, Cheats::Rule::kLevelSpeedPct, 0, 1000, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "150%", 150 }, { "200%", 200 }, { "500%", 500 } }));
        add(RulePick("trainLimit", "$CM_RuleTrainLimit", player, Cheats::Rule::kTrainPerLevel, 0, 999, { { "5", 5 }, { "10", 10 }, { "20", 20 }, { "50", 50 }, { "999", 999 } }));
        add(RulePick("trainCost", "$CM_RuleTrainCost", player, Cheats::Rule::kTrainCostPct, 0, 1000, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "200%", 200 } }));
        add(RulePick("sprintSpeed", "$CM_RuleSprintSpeed", player, Cheats::Rule::kSprintSpeedPct, 50, 500, { { "100%", 100 }, { "125%", 125 }, { "150%", 150 }, { "200%", 200 } }));
        add(RulePick("sprintDrain", "$CM_RuleSprintDrain", player, Cheats::Rule::kSprintDrainPct, 0, 500, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "150%", 150 } }));
        add(RulePick("swimSpeed", "$CM_RuleSwimSpeed", player, Cheats::Rule::kSwimSpeedPct, 25, 1000, { { "100%", 100 }, { "150%", 150 }, { "200%", 200 }, { "300%", 300 } }));
        add(RulePick("fallDamageScale", "$CM_RuleFallDmg", player, Cheats::Rule::kFallDamagePct, 0, 1000, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "200%", 200 } }));
        add(RulePick("survHungerRate", "$CM_RuleSurvHunger", player, Cheats::Rule::kSurvHungerPct, 0, 500, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "150%", 150 } }, true));
        add(RulePick("survFatigueRate", "$CM_RuleSurvFatigue", player, Cheats::Rule::kSurvFatiguePct, 0, 500, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "150%", 150 } }, true));
        add(RulePick("survColdRate", "$CM_RuleSurvCold", player, Cheats::Rule::kSurvColdPct, 0, 500, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "150%", 150 } }, true));

        // ---- Combat ----
        const std::string combat = Txt("$CM_TabCombat");
        {
            auto r = Row("damageDealt", "$CM_DamageDealt", combat, se::Number);
            g_applyRows.push_back(r.id);
            for (auto& [lbl, v] : std::vector<std::pair<std::string, int>>{
                     { "100%", 100 }, { "25%", 25 }, { "50%", 50 }, { "75%", 75 }, { "125%", 125 }, { "150%", 150 },
                     { "200%", 200 }, { "300%", 300 }, { "500%", 500 }, { "1000%", 1000 }, { Txt("$CM_OneHit"), 1000000 } })
                r.options.push_back(lbl + "=" + std::to_string(v));
            r.min = 0; r.max = 1000000; r.def = 100;
            r.run = [](double v) {
                const int p = static_cast<int>(std::llround(v));
                Cheats::Get().damageDealt = 0;
                Cheats::Get().damageDealtPct = (p == 100) ? -1 : p;
                g_dirty = true;
            };
            r.off = [] { Cheats::Get().damageDealt = 0; Cheats::Get().damageDealtPct = -1; g_dirty = true; };
            r.read = []() -> std::optional<double> { return Cheats::EffectiveDamageDealtPct(); };
            add(r);
        }
        {
            auto r = Row("damageTaken", "$CM_DamageTaken", combat, se::Number);
            g_applyRows.push_back(r.id);
            for (auto& [lbl, v] : std::vector<std::pair<std::string, int>>{
                     { "100%", 100 }, { "0%", 0 }, { "10%", 10 }, { "25%", 25 }, { "50%", 50 }, { "75%", 75 },
                     { "125%", 125 }, { "150%", 150 }, { "200%", 200 }, { "300%", 300 }, { "500%", 500 } })
                r.options.push_back(lbl + "=" + std::to_string(v));
            r.min = 0; r.max = 10000; r.def = 100;
            r.run = [](double v) {
                const int p = static_cast<int>(std::llround(v));
                Cheats::Get().damageTaken = 0;
                Cheats::Get().damageTakenPct = (p == 100) ? -1 : p;
                g_dirty = true;
            };
            r.off = [] { Cheats::Get().damageTaken = 0; Cheats::Get().damageTakenPct = -1; g_dirty = true; };
            r.read = []() -> std::optional<double> { return Cheats::EffectiveDamageTakenPct(); };
            add(r);
        }
        add(Pick("unarmedDamage", "$CM_UnarmedDamage", combat, &State::unarmedBonus,
            { { Txt("$CM_Off"), 0 }, { "+10", 10 }, { "+25", 25 }, { "+50", 50 }, { "+100", 100 }, { "+250", 250 } }));
        add(Flag("noShoutCooldown", "$CM_NoShoutCooldown", combat, &State::noShoutCooldown));
        add(Flag("unlimitedArrows", "$CM_UnlimitedArrows", combat, &State::unlimitedArrows));
        add(Flag("unlimitedCharge", "$CM_UnlimitedCharge", combat, &State::unlimitedCharge));
        add(Flag("enemiesIgnore", "$CM_EnemiesIgnore", combat, &State::enemiesIgnore));
        add(Flag("freezeCombatAi", "$CM_FreezeCombatAi", combat, &State::freezeCombatAi));
        add(Pick("gameSpeed", "$CM_GameSpeed", combat, &State::gameSpeed,
            { { "100%", 0 }, { "125%", 4 }, { "150%", 5 }, { "200%", 6 }, { "75%", 1 }, { "50%", 2 }, { "25%", 3 } }));
        add(Act("stopCombat", "$CM_StopCombat", combat, [] { Cheats::StopCombat(); return Txt("$CM_StatusStopCombat"); }));
        add(Act("killHostiles", "$CM_KillHostiles", combat, [] { return F("$CM_StatusKilled", { std::to_string(Cheats::KillHostiles()) }); }));
        add(RulePick("armorCap", "$CM_RuleArmorCap", combat, Cheats::Rule::kArmorCap, 10, 99, { { "80%", 80 }, { "50%", 50 }, { "70%", 70 }, { "85%", 85 }, { "90%", 90 }, { "95%", 95 }, { "99%", 99 } }));
        add(RulePick("powerAttackCost", "$CM_RulePowerCost", combat, Cheats::Rule::kPowerAttackCostPct, 0, 500, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "150%", 150 } }));
        add(RulePick("combatMagRegen", "$CM_RuleCombatMagReg", combat, Cheats::Rule::kCombatMagRegenPct, 0, 500, { { "33%", 33 }, { "0%", 0 }, { "66%", 66 }, { "100%", 100 }, { "200%", 200 } }));
        add(RulePick("combatStamRegen", "$CM_RuleCombatStamReg", combat, Cheats::Rule::kCombatStamRegenPct, 0, 500, { { "35%", 35 }, { "0%", 0 }, { "70%", 70 }, { "100%", 100 }, { "200%", 200 } }));
        add(RulePick("bowDrawSpeed", "$CM_RuleBowSpeed", combat, Cheats::Rule::kBowDrawSpeedPct, 25, 500, { { "100%", 100 }, { "125%", 125 }, { "150%", 150 }, { "200%", 200 } }));
        add(RulePick("arrowGravity", "$CM_RuleArrowGrav", combat, Cheats::Rule::kArrowGravityPct, 0, 500, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "150%", 150 } }));
        add(RulePick("arrowRecovery", "$CM_RuleArrowLoot", combat, Cheats::Rule::kArrowRecoveryPct, 0, 100, { { "33%", 33 }, { "0%", 0 }, { "50%", 50 }, { "75%", 75 }, { "100%", 100 } }));
        add(RulePick("stealthDetect", "$CM_RuleStealthDet", combat, Cheats::Rule::kStealthDetectPct, 0, 500, { { "100%", 100 }, { "25%", 25 }, { "50%", 50 }, { "150%", 150 }, { "200%", 200 } }));
        add(RulePick("killcamChance", "$CM_RuleKillcam", combat, Cheats::Rule::kKillcamChancePct, 0, 100, { { "50%", 50 }, { Txt("$CM_Off"), 0 }, { "25%", 25 }, { "75%", 75 }, { "100%", 100 } }, true));

        // ---- Items ----
        const std::string items = Txt("$CM_TabItems");
        add(Amounts("addGold", "$CM_AddGold", items, { 100, 1000, 10000, 100000 }, [](int n) {
            Cheats::AddGold(n);
            return F("$CM_StatusGold", { std::format("{:L}", n) });
        }));
        add(Act("addLockpicks", "$CM_AddLockpicks", items, [] {
            Cheats::AddItem(RE::TESForm::LookupByID<RE::TESBoundObject>(0xA), 50);
            return Txt("$CM_StatusLockpicks");
        }));
        add(Flag("unbreakablePicks", "$CM_UnbreakablePicks", items, &State::unbreakablePicks));
        add(Act("smithingPack", "$CM_SmithingPack", items, [] {
            for (auto& i : Cheats::Curated("smithing")) Cheats::AddItem(i.form, 20);
            return Txt("$CM_StatusSmithing");
        }));
        add(Act("hearthfirePack", "$CM_HearthfirePack", items, [] {
            for (auto& i : Cheats::Curated("hearthfire")) Cheats::AddItem(i.form, 50);
            return Txt("$CM_StatusHearthfire");
        }));
        add(Act("soulGemPack", "$CM_SoulGemPack", items, [] {
            for (auto& i : Cheats::Curated("soulgems")) Cheats::AddItem(i.form, 5);
            return Txt("$CM_StatusSoulGems");
        }));
        add(Act("learnIngredients", "$CM_LearnIngredients", items, [] { return F("$CM_StatusIngredients", { std::to_string(Cheats::LearnAllIngredientEffects()) }); }));
        add(Act("refillMerchants", "$CM_RefillMerchants", items, [] { return F("$CM_StatusMerchants", { std::to_string(Cheats::RefillMerchantGold(25000)) }); }));
        {
            // game-data toggles: the host re-runs a toggle every frame, so run only changes the forms when the cheat is not on yet
            auto r = Row("freeCrafting", "$CM_FreeCrafting", items, se::Toggle);
            r.run = [](double) { if (!Cheats::FreeCrafting()) Cheats::SetFreeCrafting(true); };
            r.off = [] { if (Cheats::FreeCrafting()) Cheats::SetFreeCrafting(false); };
            add(r);
            // Cheats::WEIGHT_CLASSES order; the mod names Weapons and Apparel with the game's own words
            const std::array<std::pair<const char*, std::string>, Cheats::WEIGHT_CLASSES> classes{ {
                { "Weapons", "Weapons" }, { "Apparel", "Apparel" }, { "Arrows", Txt("$CM_CatAmmo") }, { "Potions", Txt("$CM_CatPotions") },
                { "Food", Txt("$CM_CatFood") }, { "Ingredients", Txt("$CM_CatIngredients") }, { "Books", Txt("$CM_CatBooks") },
                { "Scrolls", Txt("$CM_CatScrolls") }, { "SoulGems", Txt("$CM_CatSoulGems") }, { "Misc", Txt("$CM_CatMisc") } } };
            for (std::size_t i = 0; i < classes.size(); ++i)
            {
                const std::uint32_t bit = 1u << i;
                auto w = Base(std::string("weightless") + classes[i].first, Txt("$CM_Weightless") + ": " + classes[i].second, Info("$CM_Weightless"), items, se::Toggle);
                w.run = [bit](double) { if (!(Cheats::WeightlessMask() & bit)) Cheats::SetWeightlessMask(Cheats::WeightlessMask() | bit); };
                w.off = [bit] { if (Cheats::WeightlessMask() & bit) Cheats::SetWeightlessMask(Cheats::WeightlessMask() & ~bit); };
                add(w);
            }
        }
        add(Act("restockMerchants", "$CM_RestockMerchants", items, [] { return F("$CM_StatusRestocked", { std::to_string(Cheats::RestockMerchants()) }); }));
        add(Act("readSkillBooks", "$CM_ReadSkillBooks", items, [] { return F("$CM_StatusSkillBooks", { std::to_string(Cheats::ReadAllSkillBooks()) }); }));
        add(Act("rechargeWeapons", "$CM_RechargeWeapons", items, [] {
            const auto n = Cheats::RechargeWeapons();
            return n > 0 ? F("$CM_StatusRecharged", { std::to_string(n) }) : Txt("$CM_StatusNoRecharge");
        }));
        add(List("duplicateItem", Txt("$CM_DuplicateItem"), Info("$CM_DuplicateItem"), items, { "Duplicate" },
            [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto& c : Cheats::DuplicableItems())
                {
                    std::string lbl = c.name;
                    if (c.worn) lbl += "  (" + Txt("$CM_Equipped") + ")";
                    out.push_back({ Hex(c.form->GetFormID()), std::move(lbl) });
                }
                return out;
            },
            [](int, const std::string& key) {
                auto form = Form<RE::TESBoundObject>(Need(key));
                const std::string name = form->GetName();
                if (!Cheats::DuplicateCarriedItem(form)) throw se::InputError("could not duplicate " + name);
                return F("$CM_StatusDuplicated", { name });
            }));
        add(List("enchantItem", Txt("$CM_EnchantItem"), Info("$CM_EnchantItem"), items, { Txt("$CM_ClearEnch") },
            [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto& c : Cheats::EnchantableItems())
                {
                    std::string lbl = c.name;
                    if (auto* e = Cheats::CurrentEnchantment(c.form); e && e->GetName() && *e->GetName()) lbl += "  [" + std::string(e->GetName()) + "]";
                    if (c.worn) lbl += "  (" + Txt("$CM_Equipped") + ")";
                    out.push_back({ Hex(c.form->GetFormID()), std::move(lbl) });
                }
                return out;
            },
            [](int, const std::string& key) {
                auto form = Form<RE::TESBoundObject>(Need(key));
                const std::string name = form->GetName();
                if (!Cheats::ClearEnchantment(form)) throw se::InputError(F("$CM_StatusCantEnchant", { name }));
                return F("$CM_StatusEnchCleared", { name });
            }));
        {
            // key "<item>|<enchantment index>|<tier>": every strength of every enchantment that fits the picked item
            auto r = List("enchantments", Txt("$CM_HdrWeaponEnch") + " / " + Txt("$CM_HdrApparelEnch"), "", items, { "Enchant" },
                [](const std::string& item) {
                    std::vector<se::Entry> out;
                    if (item.empty()) return out;
                    auto form = Form<RE::TESBoundObject>(item);
                    const auto& all = Cheats::Enchantments();
                    for (std::size_t i = 0; i < all.size(); ++i)
                    {
                        if (all[i].weapon != form->IsWeapon() || !all[i].Offered()) continue;
                        for (std::size_t t = 0; t < all[i].tiers.size(); ++t)
                            out.push_back({ item + "|" + std::to_string(i) + "|" + std::to_string(t), all[i].name + "  " + Strength(all[i].tiers[t]) });
                    }
                    return out;
                },
                [](int, const std::string& key) {
                    auto p = Split(Need(key));
                    if (p.size() != 3) throw se::InputError("pick an enchantment first");
                    auto form = Form<RE::TESBoundObject>(p[0]);
                    const auto& all = Cheats::Enchantments();
                    const auto i = Num(p[1]), t = Num(p[2]);
                    if (i >= all.size() || t >= all[i].tiers.size()) throw se::InputError("that enchantment is gone");
                    const std::string name = form->GetName();
                    if (!Cheats::Enchant(form, all[i].tiers[t])) throw se::InputError(F("$CM_StatusCantEnchant", { name }));
                    return F("$CM_StatusEnchanted", { name, all[i].name });
                });
            r.listParent = "skyrim.enchantItem";
            add(r);
        }
        add(List("disenchant", Txt("$CM_Disenchant"), Info("$CM_Disenchant"), items, { Txt("$CM_Disenchant") },
            [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto& c : Cheats::EnchantedItems())
                {
                    std::string lbl = c.name;
                    auto* learn = Cheats::LearnableEnchantment(c.form);
                    if (learn && learn->GetName() && *learn->GetName()) lbl += "  [" + std::string(learn->GetName()) + "]";
                    else lbl += "  (" + Txt("$CM_Known") + ")";
                    if (c.worn) lbl += "  (" + Txt("$CM_Equipped") + ")";
                    out.push_back({ Hex(c.form->GetFormID()), std::move(lbl) });
                }
                return out;
            },
            [](int, const std::string& key) {
                auto form = Form<RE::TESBoundObject>(Need(key));
                auto* learn = Cheats::LearnableEnchantment(form);
                const std::string eName = learn && learn->GetName() && *learn->GetName() ? learn->GetName() : form->GetName();
                return F(Cheats::LearnEnchantment(form) ? "$CM_StatusLearned" : "$CM_StatusAlreadyKnown", { eName });
            }));
        add(List("temperItem", Txt("$CM_TemperItem"), Info("$CM_TemperItem"), items, {},
            [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto& c : Cheats::TemperableItems())
                {
                    const int stat = static_cast<int>(std::llround(Cheats::ItemStat(c.form)));
                    std::string lbl = c.name + "  (" + std::to_string(stat) + ")";
                    if (c.worn) lbl += "  (" + Txt("$CM_Equipped") + ")";
                    out.push_back({ Hex(c.form->GetFormID()), std::move(lbl) });
                }
                return out;
            }, nullptr));
        {
            auto r = List("temperTiers", Txt("$CM_HdrTemperTiers"), "", items, { "Temper" },
                [](const std::string& item) {
                    std::vector<se::Entry> out;
                    if (item.empty()) return out;
                    auto form = Form<RE::TESBoundObject>(item);
                    const float cur = Cheats::TemperFactor(form);
                    for (std::size_t i = 0; i < TEMPER_TIERS.size(); ++i)
                    {
                        std::string lbl = Txt(TEMPER_TIERS[i].key);
                        if (*TEMPER_TIERS[i].bonus) lbl += " (" + std::string(TEMPER_TIERS[i].bonus) + ")";
                        if (std::abs(cur - TEMPER_TIERS[i].health) < 0.03f) lbl += "  (" + Txt("$CM_On") + ")";
                        out.push_back({ item + "|" + std::to_string(i), std::move(lbl) });
                    }
                    return out;
                },
                [](int, const std::string& key) {
                    auto p = Split(Need(key));
                    if (p.size() != 2) throw se::InputError("pick a quality tier first");
                    auto form = Form<RE::TESBoundObject>(p[0]);
                    const auto i = Num(p[1]);
                    if (i >= TEMPER_TIERS.size()) throw se::InputError("unknown quality tier");
                    const std::string name = form->GetName();
                    if (!Cheats::Temper(form, TEMPER_TIERS[i].health)) throw se::InputError("could not temper " + name);
                    return F("$CM_StatusTempered", { name, Txt(TEMPER_TIERS[i].key) });
                });
            r.listParent = "skyrim.temperItem";
            add(r);
        }
        add(Items("artifacts", "$CM_CatArtifacts", [] { return Cheats::Curated("artifacts"); }, false));
        add(Items("masks", "$CM_CatMasks", [] { return Cheats::Curated("masks"); }, false));
        add(Items("uniques", "$CM_CatUniques", [] { return Cheats::Curated("uniques"); }, false));
        add(Items("items", "$CM_Browse", AllItems, true));
        add(AvToggle("sellAnyType", "$CM_TuneSellAny", items, Cheats::TunedAv::kSellAnyType));
        add(AvToggle("sellStolen", "$CM_TuneSellStolen", items, Cheats::TunedAv::kSellStolen));
        add(RulePick("barterSpread", "$CM_RuleBarter", items, Cheats::Rule::kBarterPct, 25, 500, { { "100%", 100 }, { "50%", 50 }, { "75%", 75 }, { "150%", 150 }, { "200%", 200 } }));
        add(RulePick("vendorRestockDays", "$CM_RuleVendorDays", items, Cheats::Rule::kVendorRestockDays, 1, 90, { { "2", 2 }, { "1", 1 }, { "5", 5 }, { "7", 7 }, { "14", 14 }, { "30", 30 } }));
        add(AvPick("smithBonus", "$CM_TuneSmithBonus", items, Cheats::TunedAv::kSmithingBonus, -90, 1000, { { "0%", 0 }, { "+50%", 50 }, { "+100%", 100 }, { "+200%", 200 }, { "+500%", 500 } }));
        add(AvPick("alchemyBonus", "$CM_TuneAlchBonus", items, Cheats::TunedAv::kAlchemyBonus, -90, 1000, { { "0%", 0 }, { "+50%", 50 }, { "+100%", 100 }, { "+200%", 200 }, { "+500%", 500 } }));
        add(RulePick("enchantScale", "$CM_RuleEnchantScale", items, Cheats::Rule::kEnchantScalePct, 25, 1000, { { "100%", 100 }, { "150%", 150 }, { "200%", 200 }, { "300%", 300 }, { "500%", 500 } }));
        add(RulePick("pickpocketMax", "$CM_RulePickMax", items, Cheats::Rule::kPickpocketMax, 10, 100, { { "90%", 90 }, { "75%", 75 }, { "95%", 95 }, { "100%", 100 } }));
        add(RulePick("lockpickSweetSpot", "$CM_RuleLockSweet", items, Cheats::Rule::kLockpickSweetPct, 25, 500, { { "100%", 100 }, { "150%", 150 }, { "200%", 200 }, { "300%", 300 } }));

        // ---- Magic & Shouts ----
        const std::string magic = Txt("$CM_TabMagic");
        add(Act("learnAllSpells", "$CM_LearnAllSpells", magic, [] { return F("$CM_StatusSpells", { std::to_string(Cheats::LearnSpells(AV::kNone)) }); }));
        // the game's school names come from its data (Cheats::AVName), which is not loaded when the rows are built
        add(Spells("alteration", "Alteration", AV::kAlteration));
        add(Spells("conjuration", "Conjuration", AV::kConjuration));
        add(Spells("destruction", "Destruction", AV::kDestruction));
        add(Spells("illusion", "Illusion", AV::kIllusion));
        add(Spells("restoration", "Restoration", AV::kRestoration));
        add(List("forgetSpells", Txt("$CM_ForgetSpells"), Info("$CM_ForgetSpells"), magic, { "Forget" },
            [](const std::string&) {
                Player();
                std::vector<se::Entry> out;
                for (auto* s : Cheats::LearnedSpells())
                    out.push_back({ Hex(s->GetFormID()), s->GetName() ? s->GetName() : "" });
                return out;
            },
            [](int, const std::string& key) {
                auto spell = Form<RE::SpellItem>(Need(key));
                const std::string name = spell->GetName() ? spell->GetName() : "";
                if (!Cheats::ForgetSpell(spell)) throw se::InputError("could not forget " + name);
                return F("$CM_StatusForgot", { name });
            }));
        add(List("shouts", Txt("$CM_Shouts"), Info("$CM_Shouts"), magic, { "Learn", Txt("$CM_LearnShouts") },
            [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto s : Cheats::Shouts()) out.push_back({ Hex(s->GetFormID()), std::string(s->GetName()) + (Cheats::KnowsShout(s) ? "  (" + Txt("$CM_Known") + ")" : "") });
                return out;
            },
            [](int verb, const std::string& key) {
                if (verb == 1) { Cheats::LearnShouts(); return Txt("$CM_StatusShouts"); }
                auto shout = Form<RE::TESShout>(Need(key));
                Cheats::LearnShout(shout);
                return F("$CM_StatusLearned", { shout->GetName() });
            }));
        add(List("stones", Txt("$CM_Stones"), Info("$CM_Stones"), magic, { "Choose" },
            [](const std::string&) {
                auto player = Player();
                std::vector<se::Entry> out;
                for (auto s : Cheats::StandingStones())
                    out.push_back({ Hex(s->GetFormID()), std::string(s->GetName()) + (player->HasSpell(s) ? "  (" + Txt("$CM_On") + ")" : "") });
                return out;
            },
            [](int, const std::string& key) {
                auto stone = Form<RE::SpellItem>(Need(key));
                const auto stones = Cheats::StandingStones();
                if (std::ranges::find(stones, stone) == stones.end()) throw se::InputError("not a standing stone");
                Cheats::SetStandingStone(stone);
                return F("$CM_StatusOn", { stone->GetName() });
            }));
        add(Act("noStone", "$CM_NoStone", magic, [] { Cheats::SetStandingStone(nullptr); return F("$CM_StatusOff", { Txt("$CM_HdrStones") }); }));
        add(Act("rechargePowers", "$CM_RechargePowers", magic, [] {
            const auto n = Cheats::RechargePowers();
            return n > 0 ? F("$CM_StatusPowersRecharged", { std::to_string(n) }) : Txt("$CM_StatusNoPowersUsed");
        }));
        add(List("blackBook", Txt("$CM_BlackBook"), Info("$CM_BlackBook"), magic, { "Learn / forget", Txt("$CM_AddAllBlackBook") },
            [](const std::string&) {
                auto player = Player();
                std::vector<se::Entry> out;
                for (auto s : Cheats::BlackBookRewards())
                    out.push_back({ Hex(s->GetFormID()), std::string(s->GetName()) + (player->HasSpell(s) ? "  (" + Txt("$CM_Known") + ")" : "") });
                return out;
            },
            [](int verb, const std::string& key) {
                if (verb == 1) return F("$CM_StatusBlackBook", { std::to_string(Cheats::AddAllBlackBookRewards()) });
                auto spell = Form<RE::SpellItem>(Need(key));
                const auto rewards = Cheats::BlackBookRewards();
                if (std::ranges::find(rewards, spell) == rewards.end()) throw se::InputError("not a Black Book reward");
                return F(Cheats::ToggleBlackBookReward(spell) ? "$CM_StatusLearned" : "$CM_StatusForgot", { spell->GetName() });
            }));
        {
            // the spell's name ("Summon Karstaag") is game data, not loaded when the rows are built
            auto r = Base("refillKarstaag", "Summon Karstaag: 3 uses", Info("$CM_Karstaag"), magic, se::Action);
            r.verbs = { "Refill" }; // else the hub cuts the button text from the name's first word ("Summon")
            r.act = [](double, const std::string&, const std::string&) {
                Player();
                if (!Cheats::KarstaagSummon()) throw se::InputError("needs the Dragonborn DLC");
                return Txt(Cheats::RefillKarstaag() ? "$CM_StatusKarstaag" : "$CM_StatusBeastFailed");
            };
            add(r);
        }
        add(Act("becomeVampire", "$CM_BecomeVampire", magic, [] {
            if (!Cheats::BecomeVampire()) throw se::InputError(Txt("$CM_StatusBeastFailed"));
            return Txt("$CM_StatusBecomeVampire");
        }));
        add(Act("cureVampirism", "$CM_CureVampirism", magic, [] { Cheats::CureVampirism(); return Txt("$CM_StatusCureVampire"); }));
        add(Act("becomeWerewolf", "$CM_BecomeWerewolf", magic, [] {
            if (!Cheats::BecomeWerewolf()) throw se::InputError(Txt("$CM_StatusAlreadyWerewolf"));
            return Txt("$CM_StatusBecomeWerewolf");
        }));
        add(Act("cureLycanthropy", "$CM_CureLycanthropy", magic, [] { Cheats::CureLycanthropy(); return Txt("$CM_StatusCureWerewolf"); }));
        add(RulePick("dualCastPower", "$CM_RuleDualPower", magic, Cheats::Rule::kDualCastPowerPct, 100, 1000, { { "x2.2", 220 }, { "x1.5", 150 }, { "x3.0", 300 }, { "x4.0", 400 }, { "x5.0", 500 } }));
        add(RulePick("dualCastCost", "$CM_RuleDualCost", magic, Cheats::Rule::kDualCastCostPct, 0, 1000, { { "x2.8", 280 }, { "x1.0", 100 }, { "x1.5", 150 }, { "x2.0", 200 }, { "x4.0", 400 } }));
        add(RulePick("maxSummons", "$CM_RuleMaxSummons", magic, Cheats::Rule::kMaxSummons, 1, 25, { { "1", 1 }, { "2", 2 }, { "3", 3 }, { "5", 5 }, { "10", 10 } }));
        add(RulePick("telekinesisReach", "$CM_RuleTelekinesis", magic, Cheats::Rule::kTelekinesisDist, 200, 20000, { { "2100", 2100 }, { "4000", 4000 }, { "6000", 6000 }, { "10000", 10000 } }));

        // ---- World ----
        const std::string world = Txt("$CM_TabWorld");
        add(List("teleport", Txt("$CM_Teleport"), Info("$CM_Teleport"), world, { "Teleport" },
            [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto& m : Cheats::MapMarkers()) out.push_back({ Hex(m.ref->GetFormID()), m.name + (m.known ? "" : "  (" + Txt("$CM_Undiscovered") + ")") });
                return out;
            },
            [](int, const std::string& key) { return TeleportTo(Form<RE::TESObjectREFR>(Need(key)), "$CM_StatusNoTarget"); }));
        add(Act("tpMarker", "$CM_TpMarker", world, [] { return TeleportTo(Cheats::MapMarker(), "$CM_StatusNoMarker"); }));
        add(Act("tpQuest", "$CM_TpQuest", world, [] { return TeleportTo(Cheats::QuestTarget(nullptr), "$CM_StatusNoTarget"); }));
        se::AddSavedPositions(rows, "skyrim.savepos", "skyrim.saved", world, L"Skyrim.positions.txt",
            []() -> se::Spot {
                std::string area, lbl;
                float x = 0, y = 0, z = 0, yaw = 0;
                if (!Cheats::CapturePlayerLocation(area, lbl, x, y, z, yaw)) throw se::InputError("load a save first");
                return { area, lbl, x, y, z, "" };
            },
            [](const se::Spot& s) -> std::string {
                if (!Cheats::TeleportToLocation(s.area, static_cast<float>(s.x), static_cast<float>(s.y), static_cast<float>(s.z)))
                    throw se::InputError("could not teleport to saved position");
                return "";
            });
        add(List("collectibles", Txt("$CM_Collectibles"), Info("$CM_Collectibles"), world, { "Teleport" },
            [](const std::string&) {
                Player();
                std::vector<se::Entry> out;
                for (auto& c : Cheats::Collectibles(-1))
                {
                    std::string lbl = "[" + CollKindLabel(c.kind) + "]  ";
                    lbl += c.location.empty() || c.location == c.name ? c.name : (c.location + " - " + c.name);
                    if (c.found) lbl += "  (" + Txt("$CM_Found") + ")";
                    out.push_back({ std::to_string(c.index), std::move(lbl) });
                }
                return out;
            },
            [](int, const std::string& key) {
                const auto idx = Num(Need(key));
                if (!Cheats::TeleportToCollectible(idx)) throw se::InputError("could not teleport to collectible");
                return "Teleported.";
            }));
        add(List("findNpc", Txt("$CM_FindNpc"), Info("$CM_FindNpc"), world,
            { "Teleport", Txt("$CM_NpcMoveToMe"), Txt("$CM_NpcResurrect"), Txt("$CM_NpcOpenInv"), Txt("$CM_NpcMarriable"), Txt("$CM_NpcEssential") },
            [](const std::string&) {
                Player();
                std::vector<se::Entry> out;
                for (auto& u : Cheats::UniqueNpcs())
                {
                    std::string lbl = u.name;
                    if (u.dead) lbl += "  [" + Txt("$CM_Dead") + "]";
                    else if (!u.location.empty()) lbl += "  (" + u.location + ")";
                    if (u.actor && u.actor->IsEssential()) lbl += "  [" + Txt("$CM_NpcEssential") + "]";
                    out.push_back({ Hex(u.actor->GetFormID()), std::move(lbl) });
                }
                return out;
            },
            [](int verb, const std::string& key) -> std::string {
                auto actor = Form<RE::Actor>(Need(key));
                const std::string name = actor->GetName() && *actor->GetName() ? actor->GetName() : "NPC";
                switch (verb) {
                case 0:
                    if (!Cheats::TeleportToNpc(actor)) throw se::InputError("could not teleport to " + name);
                    return "Teleported.";
                case 1:
                    if (!Cheats::MoveNpcToPlayer(actor)) throw se::InputError("could not move " + name);
                    return F("$CM_StatusNpcMoved", { name });
                case 2:
                    if (!Cheats::ResurrectNpc(actor)) throw se::InputError("could not resurrect " + name);
                    return F("$CM_StatusNpcResurrected", { name });
                case 3:
                    Cheats::OpenNpcInventory(actor);
                    return name;
                case 4:
                    if (!Cheats::MakeMarriable(actor)) throw se::InputError("could not make " + name + " marriable");
                    return F("$CM_StatusNpcMarriable", { name });
                default: {
                    const bool on = !actor->IsEssential();
                    if (!Cheats::SetEssential(actor, on)) throw se::InputError("could not change essential on " + name);
                    return F(on ? "$CM_StatusEssentialOn" : "$CM_StatusEssentialOff", { name });
                }
                }
            }));
        add(Act("followers", "$CM_Followers", world, [] { // mod 1.10.0
            const auto n = Cheats::SummonFollowers();
            return n > 0 ? F("$CM_StatusFollowers", { std::to_string(n) }) : Txt("$CM_StatusNoFollowers");
        }));
        add(Act("followTarget", "$CM_FollowTarget", world, [] { // mod 1.12.0, the NPC under the crosshair
            auto actor = Cheats::CrosshairActor();
            const std::string name = actor ? actor->GetName() : "";
            switch (Cheats::ToggleFollower(actor)) {
            case Cheats::FollowResult::kRecruited:        return F("$CM_StatusRecruited", { name });
            case Cheats::FollowResult::kDismissed:        return F("$CM_StatusDismissed", { name });
            case Cheats::FollowResult::kHaveFollower:     return Txt("$CM_StatusHaveFollower");
            case Cheats::FollowResult::kAlreadyFollowing: return F("$CM_StatusAlreadyFollows", { name });
            case Cheats::FollowResult::kNoTarget:         return Txt("$CM_StatusNoNpc");
            default:                                      return Txt("$CM_StatusFollowFailed");
            }
        }));
        add(Act("essentialTarget", "$CM_EssentialTarget", world, [] {
            auto actor = Cheats::CrosshairActor();
            if (!actor) throw se::InputError(Txt("$CM_StatusNoNpc"));
            const bool on = !actor->IsEssential();
            if (!Cheats::SetEssential(actor, on)) throw se::InputError(Txt("$CM_StatusNoNpc"));
            return F(on ? "$CM_StatusEssentialOn" : "$CM_StatusEssentialOff", { actor->GetName() ? actor->GetName() : "NPC" });
        }));
        {
            auto r = Row("spawnAllies", "$CM_SpawnAllies", world, se::Toggle);
            r.run = [](double) { g_spawnAllies = true; };
            r.off = [] { g_spawnAllies = false; };
            add(r);
        }
        {
            auto r = Row("spawnEssential", "$CM_SpawnEssential", world, se::Toggle);
            r.run = [](double) { g_spawnEssential = true; };
            r.off = [] { g_spawnEssential = false; };
            add(r);
        }
        {
            std::vector<std::string> verbs;
            for (int q : SPAWN_QTY) verbs.push_back("Spawn " + std::to_string(q));
            add(List("spawnNpc", Txt("$CM_SpawnNpc"), Info("$CM_SpawnNpc"), world, std::move(verbs),
                [](const std::string&) {
                    Player();
                    std::vector<se::Entry> out;
                    for (auto& n : Cheats::Npcs()) out.push_back({ Hex(n.form->GetFormID()), n.name });
                    return out;
                },
                [](int verb, const std::string& key) {
                    if (verb < 0 || verb >= static_cast<int>(SPAWN_QTY.size())) throw se::InputError("unknown amount");
                    auto npc = Form<RE::TESBoundObject>(Need(key));
                    const auto n = Cheats::SpawnNpc(npc, SPAWN_QTY[static_cast<std::size_t>(verb)], g_spawnAllies, g_spawnEssential);
                    return F("$CM_StatusSpawned", { std::to_string(n), npc->GetName() });
                }));
        }
        add(Act("removeSpawned", "$CM_RemoveSpawned", world, [] { return F("$CM_StatusDespawned", { std::to_string(Cheats::RemoveSpawned()) }); }));
        add(Act("revealMap", "$CM_RevealMap", world, [] { return F("$CM_StatusRevealed", { std::to_string(Cheats::RevealMap()) }); }));
        add(Act("freeCamera", "$CM_FreeCamera", world, [] { Cheats::ToggleFreeCamera(true); return F("$CM_StatusOn", { Txt("$CM_FreeCamera") }); }));
        {
            auto r = Row("hideHud", "$CM_HideHud", world, se::Toggle);
            r.run = [](double) { Cheats::SetHudHidden(true); };
            r.off = [] { Cheats::SetHudHidden(false); };
            r.read = []() -> std::optional<double> { return Cheats::HudHidden() ? 1.0 : 0.0; };
            add(r);
        }
        {
            auto r = Row("hour", "$CM_Hour", world, se::Number);
            r.min = 0; r.max = 23;
            r.run = [](double v) { Cheats::SetHour(std::floor(v)); };
            r.read = []() -> std::optional<double> { return std::floor(Cheats::Hour()); };
            add(r);
        }
        add(Pick("timeScale", "$CM_TimeScale", world, &State::timeScale,
            { { "20", 20 }, { "0", 0 }, { "1", 1 }, { "5", 5 }, { "10", 10 }, { "60", 60 }, { "120", 120 } }));
        {
            std::vector<std::pair<std::string, int>> opts;
            int i = 0;
            for (auto k : { "$CM_WeatherNormal", "$CM_WeatherClear", "$CM_WeatherCloudy", "$CM_WeatherFog", "$CM_WeatherRain", "$CM_WeatherStorm",
                     "$CM_WeatherSnow", "$CM_WeatherBlizzard", "$CM_WeatherSovngarde", "$CM_WeatherBlackreach", "$CM_WeatherEclipse",
                     "$CM_WeatherSoulCairn", "$CM_WeatherAsh", "$CM_WeatherApocrypha" })
                opts.push_back({ Txt(k), i++ });
            auto r = Row("weather", "$CM_Weather", world, se::Number);
            for (auto& [label, v] : opts) r.options.push_back(label + "=" + std::to_string(v));
            r.min = 0; r.max = 13; r.def = 0;
            // indoors the game keeps its weather (SetWeather says no); a Number row has no error line, so it just stays
            r.run = [](double v) { if (Cheats::SetWeather(static_cast<int>(v))) g_weatherSet = v != 0; };
            r.off = [] { if (g_weatherSet && Cheats::SetWeather(0)) g_weatherSet = false; };
            r.read = []() -> std::optional<double> { return Cheats::Weather(); };
            add(r);
        }
        add(Act("clearBounty", "$CM_ClearBounty", world, [] { return F("$CM_StatusBounty", { std::format("{:L}", Cheats::ClearBounties()) }); }));
        add(Act("clearStolen", "$CM_ClearStolen", world, [] { return F("$CM_StatusStolen", { std::format("{:L}", Cheats::ClearStolenItems()) }); })); // mod 1.11.0
        add(Flag("noCrimes", "$CM_NoCrimes", world, &State::noCrimes));
        add(Flag("autoUnlock", "$CM_AutoUnlock", world, &State::autoUnlock));
        add(Flag("unlockKeyLocks", "$CM_UnlockKeyLocks", world, &State::unlockKeyLocks));
        add(Flag("openClawDoors", "$CM_OpenClawDoors", world, &State::openClawDoors));
        {
            auto r = Flag("unlockMessages", "$CM_UnlockMessages", world, &State::unlockMessages);
            r.read = []() -> std::optional<double> { return Cheats::Get().unlockMessages ? 1.0 : 0.0; }; // on by default, as in the mod
            add(r);
        }
        add(Act("unlockTarget", "$CM_UnlockTarget", world, [] { return Txt(Cheats::UnlockCrosshair() ? "$CM_StatusUnlocked" : "$CM_StatusNoLock"); }));
        add(Pick("fov", "$CM_Fov", world, &State::fov,
            { { Txt("$CM_Default"), 0 }, { "75", 75 }, { "80", 80 }, { "85", 85 }, { "90", 90 }, { "95", 95 }, { "100", 100 }, { "110", 110 }, { "120", 120 } }));
        add(RuleToggle("pauseRandomDragons", "$CM_RulePauseDragons", world, Cheats::Rule::kRandomDragonsPaused, true));
        add(RulePick("dragonIntervalDays", "$CM_RuleDragonDays", world, Cheats::Rule::kDragonIntervalDays, 0, 90, { { "3", 3 }, { "0", 0 }, { "1", 1 }, { "7", 7 }, { "14", 14 }, { "30", 30 } }, true));
        add(RulePick("cellRespawnDays", "$CM_RuleCellRespawn", world, Cheats::Rule::kRespawnCellDays, 1, 999, { { "10", 10 }, { "1", 1 }, { "3", 3 }, { "30", 30 }, { "90", 90 }, { "365", 365 } }));
        add(RulePick("clearedRespawnDays", "$CM_RuleClearedRespawn", world, Cheats::Rule::kRespawnClearedDays, 1, 999, { { "30", 30 }, { "3", 3 }, { "10", 10 }, { "90", 90 }, { "365", 365 }, { "999", 999 } }));
        add(RulePick("crimeWitnessDist", "$CM_RuleCrimeRadius", world, Cheats::Rule::kCrimeRadiusPct, 0, 500, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "200%", 200 } }));
        add(RulePick("crimeBountyScale", "$CM_RuleCrimeBounty", world, Cheats::Rule::kCrimeBountyPct, 0, 1000, { { "100%", 100 }, { "0%", 0 }, { "25%", 25 }, { "50%", 50 }, { "200%", 200 }, { "500%", 500 } }));
        add(RulePick("followerSpacing", "$CM_RuleFollowerSpace", world, Cheats::Rule::kFollowerSpacingPct, 25, 500, { { "100%", 100 }, { "50%", 50 }, { "150%", 150 }, { "200%", 200 }, { "300%", 300 } }));

        // ---- Quests ----
        const std::string quests = Txt("$CM_TabQuests");
        {
            auto r = Act("tgCityJobs", "$CM_TgCityJobs", quests, [] {
                Player();
                const auto n = Cheats::UnlockCityInfluenceJobs();
                return n < 0 ? Txt("$CM_StatusTgNotMember") : n == 0 ? Txt("$CM_StatusTgNone") : F("$CM_StatusTgCityJobs", { std::to_string(n) });
            });
            r.verbs = { "Unlock" }; // the name starts with "Thieves Guild:", not a verb
            add(r);
        }
        add(List("quests", Txt("$CM_HdrRunning"), Txt("$CM_QuestWarning"), quests, { Txt("$CM_CompleteObjectives") },
            [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto q : Cheats::RunningQuests()) out.push_back({ Hex(q->GetFormID()), Cheats::QuestName(q) + "  (" + std::to_string(q->GetCurrentStageID()) + ")" });
                return out;
            },
            [](int, const std::string& key) {
                auto q = Form<RE::TESQuest>(Need(key));
                return F("$CM_StatusObjectivesDone", { std::to_string(Cheats::CompleteQuestObjectives(q)) });
            }));
        {
            // key "<quest>|<stage>"
            auto r = List("questStages", Txt("$CM_HdrStages"), "", quests, { "Set stage" },
                [](const std::string& quest) {
                    std::vector<se::Entry> out;
                    if (quest.empty()) return out;
                    auto q = Form<RE::TESQuest>(quest);
                    for (auto [index, done] : Cheats::QuestStages(q))
                        out.push_back({ quest + "|" + std::to_string(index), F("$CM_Stage", { std::to_string(index) }) + (done ? "  (" + Txt("$CM_Done") + ")" : "") });
                    return out;
                },
                [](int, const std::string& key) {
                    auto p = Split(Need(key));
                    if (p.size() != 2) throw se::InputError("pick a stage first");
                    auto q = Form<RE::TESQuest>(p[0]);
                    const auto stage = static_cast<std::uint16_t>(Num(p[1]));
                    Cheats::SetQuestStage(q, stage);
                    return F("$CM_StatusStage", { std::to_string(stage), Cheats::QuestName(q) });
                });
            r.listParent = "skyrim.quests";
            add(r);
        }
        add(List("browseQuests", Txt("$CM_BrowseQuests"), Info("$CM_BrowseQuests"), quests, { Txt("$CM_CompleteObjectives") },
            [](const std::string&) {
                Player();
                std::vector<se::Entry> out;
                for (auto& qe : Cheats::AllQuests())
                {
                    std::string lbl = qe.name;
                    if (!qe.editorId.empty() && qe.editorId != qe.name) lbl += "  [" + qe.editorId + "]";
                    lbl += "  (" + std::to_string(qe.stage) + ")";
                    out.push_back({ Hex(qe.quest->GetFormID()), std::move(lbl) });
                }
                return out;
            },
            [](int, const std::string& key) {
                auto q = Form<RE::TESQuest>(Need(key));
                return F("$CM_StatusObjectivesDone", { std::to_string(Cheats::CompleteQuestObjectives(q)) });
            }));
        {
            auto r = List("browseQuestStages", Txt("$CM_BrowseQuests") + " (" + Txt("$CM_HdrStages") + ")", "", quests, { "Set stage" },
                [](const std::string& quest) {
                    std::vector<se::Entry> out;
                    if (quest.empty()) return out;
                    auto q = Form<RE::TESQuest>(quest);
                    for (auto [index, done] : Cheats::QuestStages(q))
                        out.push_back({ quest + "|" + std::to_string(index), F("$CM_Stage", { std::to_string(index) }) + (done ? "  (" + Txt("$CM_Done") + ")" : "") });
                    return out;
                },
                [](int, const std::string& key) {
                    auto p = Split(Need(key));
                    if (p.size() != 2) throw se::InputError("pick a stage first");
                    auto q = Form<RE::TESQuest>(p[0]);
                    const auto stage = static_cast<std::uint16_t>(Num(p[1]));
                    Cheats::SetQuestStage(q, stage);
                    return F("$CM_StatusStage", { std::to_string(stage), Cheats::QuestName(q) });
                });
            r.listParent = "skyrim.browseQuests";
            add(r);
        }
        return rows;
    }

    using se::Narrow;

    // Runs on the bootstrap's thread after the version and module checks passed: the first REL/Address Library use.
    void* ResolveFrame()
    {
        // Enderal SE runs the identical SkyrimSE.exe; this module must never run there (a file-exists read, nothing written)
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        if (SkyrimIsEnderalFolder(std::filesystem::path(exe).parent_path().c_str())) { se::Log("refused: this is Enderal (Data\\Enderal - Forgotten Stories.esm next to the exe); use the app's Enderal entry"); return nullptr; }
        return Shims::ResolveMainLoop();
    }
}

// Enderal's master file in <gameDir>\Data: the reverse of the app's folder check (also called by the test DLL).
bool SkyrimIsEnderalFolder(const wchar_t* gameDir)
{
    return std::filesystem::exists(std::filesystem::path(gameDir) / L"Data" / L"Enderal - Forgotten Stories.esm");
}

// Used by trainer_start's first frame and by the test DLL's row table; touches no game data.
se::Game SkyrimMake()
{
    Shims::InitLog();
    Lang::LoadAs("ENGLISH"); // the app is English only
    se::Game g;
    g.name = "Skyrim Special Edition";
    g.version = [] { return Narrow(se::ExeVersion()); };
    g.state = Shims::StateNow;
    g.rows = Rows(); // first: it lists the apply rows the steps name
    g.frame = Steps();
    g.extra = HandleExtra;
    return g;
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    // 1.7.104 only; never beside SKSE or the mod's own DLL (its cheats would run twice)
    return se::Start(pipeName, SkyrimMake, ResolveFrame, { { L"1.7.104.0" }, { L"skse64_*.dll", L"SkyrimCheatMenu.dll" } });
}
