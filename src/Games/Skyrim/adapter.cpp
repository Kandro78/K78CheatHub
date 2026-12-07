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
    bool g_wantGod = false;     // God Mode as the app wants it (the game's flag is not saved and resets on load)
    bool g_wantNoClip = false;  // No-Clip as the app wants it (resets on load and disconnect)
    bool g_spawnAllies = false; // Spawn as Allies toggle for Spawn NPC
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
        if (s.appliedCarry || s.appliedSpeed || s.appliedBreath || s.appliedUnarmed
            || s.appliedRegen[0] || s.appliedRegen[1] || s.appliedRegen[2]) g_dirty = true;
        s.appliedCarry = s.appliedSpeed = s.appliedBreath = s.appliedUnarmed = 0.0f;
        s.appliedRegen = {};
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
        try { Cheats::ApplyCarry(); Cheats::ApplySpeed(); Cheats::ApplyBreath(); Cheats::ApplyRegen(); Cheats::ApplyUnarmed(); }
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
    const std::vector<std::string> TICK_ROWS{ "skyrim.unlimitedHealth", "skyrim.unlimitedMagicka", "skyrim.unlimitedStamina",
        "skyrim.noShoutCooldown", "skyrim.unlimitedArrows", "skyrim.unlimitedCharge" };
    const std::vector<std::string> CROSSHAIR_ROWS{ "skyrim.autoUnlock", "skyrim.unlockKeyLocks", "skyrim.openClawDoors", "skyrim.unlockMessages" };
    const std::vector<std::string> BONUS_ROWS{ "skyrim.unlimitedCarry", "skyrim.speed", "skyrim.waterBreathing",
        "skyrim.healthRegen", "skyrim.magickaRegen", "skyrim.staminaRegen", "skyrim.unarmedDamage" };

    std::vector<se::Step> Steps()
    {
        auto live = [](const std::string& state) { return state == "Running"; };
        return {
            { "world", { "*" }, [live](const std::string& state) {
                if (state == "TitleScreen") ForgetApplied();
                if (Shims::TakeLoaded()) { ForgetApplied(); g_dirty = true; }
                if (live(state) && !g_dataRead) { g_dataRead = true; Cheats::OnDataLoaded(); Shims::WatchLoads(); }
            } },
            { "save hook", BONUS_ROWS, [live](const std::string& state) { if (live(state) && !g_saveHooked) HookSaves(); } },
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
        for (auto& [label, v] : opts) r.options.push_back(label + "=" + std::to_string(v));
        r.min = opts.front().second; r.max = opts.back().second; r.def = opts.front().second;
        const int def = opts.front().second;
        r.run = [f](double v) { Cheats::Get().*f = static_cast<std::int32_t>(v); g_dirty = true; };
        r.off = [f, def] { if (Cheats::Get().*f != def) { Cheats::Get().*f = def; g_dirty = true; } };
        r.read = [f]() -> std::optional<double> { return Cheats::Get().*f; };
        return r;
    }

    se::Row RegenPick(const std::string& id, std::string_view key, const std::string& tab, std::size_t idx)
    {
        std::vector<std::pair<std::string, int>> opts{ { "100%", 100 }, { "200%", 200 }, { "300%", 300 }, { "500%", 500 }, { "1000%", 1000 } };
        auto r = Row(id, key, tab, se::Number);
        g_applyRows.push_back(r.id);
        for (auto& [label, v] : opts) r.options.push_back(label + "=" + std::to_string(v));
        r.min = 100; r.max = 1000; r.def = 100;
        r.run = [idx](double v) { Cheats::Get().regenPct[idx] = static_cast<std::int32_t>(v); g_dirty = true; };
        r.off = [idx] { if (Cheats::Get().regenPct[idx] != 100) { Cheats::Get().regenPct[idx] = 100; g_dirty = true; } };
        r.read = [idx]() -> std::optional<double> { return Cheats::Get().regenPct[idx]; };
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

    std::string HandleExtra(const std::string& line)
    {
        se::json::Value m;
        if (!se::json::Parser::Parse(line, m) || m.type != se::json::Value::Obj) return "";
        const std::string t = m.str("Type");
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
            std::array<int, 6> counts{};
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
        add(Flag("waterBreathing", "$CM_WaterBreathing", player, &State::waterBreathing));
        add(Flag("noFallDamage", "$CM_NoFallDamage", player, &State::noFallDamage));
        add(Act("restore", "$CM_Restore", player, [] { Cheats::RestoreAll(); return Txt("$CM_StatusRestored"); }));
        add(Act("cureDiseases", "$CM_CureDiseases", player, [] { return F("$CM_StatusCured", { std::to_string(Cheats::CureDiseases()) }); }));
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
        add(List("skills", Txt("$CM_HdrSkills"), "", player, { "-5", "+5" },
            [](const std::string&) {
                auto avo = Player()->AsActorValueOwner();
                std::vector<se::Entry> out;
                for (auto av : Cheats::Skills())
                    out.push_back({ std::to_string(static_cast<int>(av)), Cheats::AVName(av) + "  " + std::to_string(static_cast<int>(avo->GetBaseActorValue(av))) });
                return out;
            },
            [](int verb, const std::string& key) {
                const auto av = static_cast<AV>(Num(Need(key)));
                if (std::ranges::find(Cheats::Skills(), av) == Cheats::Skills().end()) throw se::InputError("not a skill");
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

        // ---- Combat ----
        const std::string combat = Txt("$CM_TabCombat");
        add(Pick("damageDealt", "$CM_DamageDealt", combat, &State::damageDealt, { { "x1", 0 }, { "x2", 1 }, { "x5", 2 }, { "x10", 3 }, { Txt("$CM_OneHit"), 4 } }));
        add(Pick("damageTaken", "$CM_DamageTaken", combat, &State::damageTaken, { { "100%", 0 }, { "50%", 1 }, { "25%", 2 }, { "10%", 3 }, { "0%", 4 } }));
        add(Pick("unarmedDamage", "$CM_UnarmedDamage", combat, &State::unarmedBonus,
            { { Txt("$CM_Off"), 0 }, { "+10", 10 }, { "+25", 25 }, { "+50", 50 }, { "+100", 100 }, { "+250", 250 } }));
        add(Flag("noShoutCooldown", "$CM_NoShoutCooldown", combat, &State::noShoutCooldown));
        add(Flag("unlimitedArrows", "$CM_UnlimitedArrows", combat, &State::unlimitedArrows));
        add(Flag("unlimitedCharge", "$CM_UnlimitedCharge", combat, &State::unlimitedCharge));
        add(Flag("enemiesIgnore", "$CM_EnemiesIgnore", combat, &State::enemiesIgnore));
        add(Pick("gameSpeed", "$CM_GameSpeed", combat, &State::gameSpeed, { { "100%", 0 }, { "75%", 1 }, { "50%", 2 }, { "25%", 3 } }));
        add(Act("stopCombat", "$CM_StopCombat", combat, [] { Cheats::StopCombat(); return Txt("$CM_StatusStopCombat"); }));
        add(Act("killHostiles", "$CM_KillHostiles", combat, [] { return F("$CM_StatusKilled", { std::to_string(Cheats::KillHostiles()) }); }));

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
        add(Act("smithingPack", "$CM_SmithingPack", items, [] {
            for (auto& i : Cheats::Curated("smithing")) Cheats::AddItem(i.form, 20);
            return Txt("$CM_StatusSmithing");
        }));
        add(Act("soulGemPack", "$CM_SoulGemPack", items, [] {
            for (auto& i : Cheats::Curated("soulgems")) Cheats::AddItem(i.form, 5);
            return Txt("$CM_StatusSoulGems");
        }));
        add(Act("learnIngredients", "$CM_LearnIngredients", items, [] { return F("$CM_StatusIngredients", { std::to_string(Cheats::LearnAllIngredientEffects()) }); }));
        add(Act("refillMerchants", "$CM_RefillMerchants", items, [] { return F("$CM_StatusMerchants", { std::to_string(Cheats::RefillMerchantGold(25000)) }); }));
        add(Act("readSkillBooks", "$CM_ReadSkillBooks", items, [] { return F("$CM_StatusSkillBooks", { std::to_string(Cheats::ReadAllSkillBooks()) }); }));
        add(Act("rechargeWeapons", "$CM_RechargeWeapons", items, [] {
            const auto n = Cheats::RechargeWeapons();
            return n > 0 ? F("$CM_StatusRecharged", { std::to_string(n) }) : Txt("$CM_StatusNoRecharge");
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
                        if (all[i].weapon != form->IsWeapon()) continue;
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

        // ---- Magic & Shouts ----
        const std::string magic = Txt("$CM_TabMagic");
        add(Act("learnAllSpells", "$CM_LearnAllSpells", magic, [] { return F("$CM_StatusSpells", { std::to_string(Cheats::LearnSpells(AV::kNone)) }); }));
        // the game's school names come from its data (Cheats::AVName), which is not loaded when the rows are built
        add(Spells("alteration", "Alteration", AV::kAlteration));
        add(Spells("conjuration", "Conjuration", AV::kConjuration));
        add(Spells("destruction", "Destruction", AV::kDestruction));
        add(Spells("illusion", "Illusion", AV::kIllusion));
        add(Spells("restoration", "Restoration", AV::kRestoration));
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
            { "Teleport", Txt("$CM_NpcMoveToMe"), Txt("$CM_NpcResurrect"), Txt("$CM_NpcOpenInv"), Txt("$CM_NpcMarriable") },
            [](const std::string&) {
                Player();
                std::vector<se::Entry> out;
                for (auto& u : Cheats::UniqueNpcs())
                {
                    std::string lbl = u.name;
                    if (u.dead) lbl += "  [" + Txt("$CM_Dead") + "]";
                    else if (!u.location.empty()) lbl += "  (" + u.location + ")";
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
                default:
                    if (!Cheats::MakeMarriable(actor)) throw se::InputError("could not make " + name + " marriable");
                    return F("$CM_StatusNpcMarriable", { name });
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
        {
            auto r = Row("spawnAllies", "$CM_SpawnAllies", world, se::Toggle);
            r.run = [](double) { g_spawnAllies = true; };
            r.off = [] { g_spawnAllies = false; };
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
                    const auto n = Cheats::SpawnNpc(npc, SPAWN_QTY[static_cast<std::size_t>(verb)], g_spawnAllies);
                    return F("$CM_StatusSpawned", { std::to_string(n), npc->GetName() });
                }));
        }
        add(Act("removeSpawned", "$CM_RemoveSpawned", world, [] { return F("$CM_StatusDespawned", { std::to_string(Cheats::RemoveSpawned()) }); }));
        add(Act("revealMap", "$CM_RevealMap", world, [] { return F("$CM_StatusRevealed", { std::to_string(Cheats::RevealMap()) }); }));
        add(Act("freeCamera", "$CM_FreeCamera", world, [] { Cheats::ToggleFreeCamera(true); return F("$CM_StatusOn", { Txt("$CM_FreeCamera") }); }));
        {
            auto r = Row("hour", "$CM_Hour", world, se::Number);
            r.min = 0; r.max = 23;
            r.run = [](double v) { Cheats::SetHour(std::floor(v)); };
            r.read = []() -> std::optional<double> { return std::floor(Cheats::Hour()); };
            add(r);
        }
        {
            std::vector<std::pair<std::string, int>> opts;
            int i = 0;
            for (auto k : { "$CM_WeatherNormal", "$CM_WeatherClear", "$CM_WeatherCloudy", "$CM_WeatherFog", "$CM_WeatherRain", "$CM_WeatherStorm",
                     "$CM_WeatherSnow", "$CM_WeatherBlizzard" })
                opts.push_back({ Txt(k), i++ });
            auto r = Row("weather", "$CM_Weather", world, se::Number);
            for (auto& [label, v] : opts) r.options.push_back(label + "=" + std::to_string(v));
            r.min = 0; r.max = 7; r.def = 0;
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

        // ---- Quests ----
        const std::string quests = Txt("$CM_TabQuests");
        add(List("quests", Txt("$CM_HdrRunning"), Txt("$CM_QuestWarning"), quests, {},
            [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto q : Cheats::RunningQuests()) out.push_back({ Hex(q->GetFormID()), Cheats::QuestName(q) + "  (" + std::to_string(q->GetCurrentStageID()) + ")" });
                return out;
            }, nullptr));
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
