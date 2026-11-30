// Skyrim.Module.dll: the Skyrim Cheat Menu's tabs as app rows over its own cheat code (Cheats.cpp), on SeHost.
// Frame function: the game's main-loop body (address library id 36564, called once per loop iteration from WinMain's
// PeekMessage loop; probe in the task report), so the pipe is served from the main menu on, on the main thread.
// SeHost's thunk runs the host (and these steps) before the original body, so the cheats run just before the game's
// own frame (PlayerCharacter::Update included); the mod ticks right after PlayerCharacter::Update (Main.cpp UpdateThunk).
// Rows only change the mod's State (and ask for an apply); the apply runs the mod's own OnGameLoaded() on a frame in
// the world, one frame after the world came back, so a door's loading screen switches nothing off and on in the game.
#include "host.h"
#include "shims.h"
#include "Cheats.h"
#include "Lang.h"
#include "bonus.h"
#include "../SkseShared/keys.h"

bool SkyrimIsEnderalFolder(const wchar_t* gameDir);

namespace
{
    using Cheats::State;

    bool g_dirty = false;    // State changed: apply it on the next frame in the world
    bool g_wasLive = false;  // the previous frame was in the world
    bool g_dataRead = false; // the mod's OnDataLoaded ran (first frame in a world)
    bool g_wantGod = false;  // God Mode as the app wants it (the game's flag is not saved and resets on load)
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
        if (s.appliedCarry || s.appliedSpeed || s.appliedBreath) g_dirty = true;
        s.appliedCarry = s.appliedSpeed = s.appliedBreath = 0.0f;
    }

    // ---- saves without the permanent bonuses ----
    // BGSSaveLoadManager::Save_Impl (AE id 35727, CommonLib's RELOCATION_ID(34818, 35727)): every save path found
    // calls it (the queued saves from the main loop body 36564 via 35772, and 22940, 35533; probe in the report).
    // The mod kept its bonuses in a co-save; without one, a save must not hold them or each load would stack another.
    using SaveFn = bool (*)(void*, std::int32_t, std::uint32_t, const char*);
    SaveFn g_saveOrig = nullptr;
    DWORD g_mainTid = 0;
    bool g_saveHooked = false;

    void ApplyBonuses()
    {
        try { Cheats::ApplyCarry(); Cheats::ApplySpeed(); Cheats::ApplyBreath(); }
        catch (const std::exception& e) { se::Log(std::string("save: bonus apply failed: ") + e.what()); }
    }

    bool SaveHook(void* mgr, std::int32_t device, std::uint32_t stats, const char* name)
    {
        // shortcut: a save from another thread keeps the bonuses (not seen in the probe), logged; then a sidecar
        if (GetCurrentThreadId() != g_mainTid) { se::Log("save on another thread: permanent bonuses stay in it"); return g_saveOrig(mgr, device, stats, name); }
        return Bonus::WithoutBonuses(Cheats::Get(), ApplyBonuses, [&] { return g_saveOrig(mgr, device, stats, name); });
    }

    // 1.7.104's first 16 bytes of each (as the Enderal module; checked against SkyrimSE.exe read as data, RVAs 0x6227F0, 0x658870)
    constexpr unsigned char SAVE_IMPL_START[16]{ 0x44, 0x89, 0x44, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57 };
    constexpr unsigned char MAIN_LOOP_START[16]{ 0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x30 };

    void HookSaves()
    {
        auto fn = reinterpret_cast<unsigned char*>(REL::ID(35727).address());
        // 1.7.104's Save_Impl starts with mov [rsp+18h], r8d (probe)
        if (std::memcmp(fn, SAVE_IMPL_START, sizeof SAVE_IMPL_START) != 0) throw std::runtime_error("id 35727 does not start like Save_Impl");
        g_mainTid = GetCurrentThreadId();
        if (!se::Detour(fn, reinterpret_cast<void*>(&SaveHook), reinterpret_cast<void**>(&g_saveOrig))) throw std::runtime_error("save hook failed");
        g_saveHooked = true;
        se::Log("save hook at Save_Impl");
    }

    // ---- per-frame steps (SeHost drops a failing one and breaks its rows; the others keep running) ----
    std::vector<std::string> g_applyRows; // rows that only change State and wait for the apply
    const std::vector<std::string> TICK_ROWS{ "skyrim.unlimitedHealth", "skyrim.unlimitedMagicka", "skyrim.unlimitedStamina",
        "skyrim.noShoutCooldown", "skyrim.unlimitedArrows" };
    const std::vector<std::string> CROSSHAIR_ROWS{ "skyrim.autoUnlock", "skyrim.unlockKeyLocks", "skyrim.openClawDoors", "skyrim.unlockMessages" };
    const std::vector<std::string> BONUS_ROWS{ "skyrim.unlimitedCarry", "skyrim.speed", "skyrim.waterBreathing" };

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
            } },
            { "tick", TICK_ROWS, [live](const std::string& state) { if (live(state)) Cheats::Tick(); } },
            { "crosshair", CROSSHAIR_ROWS, [live](const std::string& state) { if (live(state)) Shims::PollCrosshair(); } },
            { "bounties", { "skyrim.noCrimes" }, [live](const std::string& state) {
                if (live(state) && Cheats::Get().noCrimes && ++g_frames % 15 == 0) Cheats::DropBountiesNow(); // the mod: 4 times a second
            } },
            { "track", {}, [live](const std::string& state) { g_wasLive = live(state); } },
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
        add(Pick("speed", "$CM_Speed", player, &State::speedPct, { { "100%", 100 }, { "125%", 125 }, { "150%", 150 }, { "200%", 200 }, { "300%", 300 } }));
        add(Pick("jump", "$CM_Jump", player, &State::jumpPct, { { "100%", 100 }, { "150%", 150 }, { "200%", 200 }, { "300%", 300 }, { "500%", 500 } }));

        // ---- Combat ----
        const std::string combat = Txt("$CM_TabCombat");
        add(Pick("damageDealt", "$CM_DamageDealt", combat, &State::damageDealt, { { "x1", 0 }, { "x2", 1 }, { "x5", 2 }, { "x10", 3 }, { Txt("$CM_OneHit"), 4 } }));
        add(Pick("damageTaken", "$CM_DamageTaken", combat, &State::damageTaken, { { "100%", 0 }, { "50%", 1 }, { "25%", 2 }, { "10%", 3 }, { "0%", 4 } }));
        add(Flag("noShoutCooldown", "$CM_NoShoutCooldown", combat, &State::noShoutCooldown));
        add(Flag("unlimitedArrows", "$CM_UnlimitedArrows", combat, &State::unlimitedArrows));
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
        add(List("enchantItem", Txt("$CM_EnchantItem"), Info("$CM_EnchantItem"), items, {},
            [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto& c : Cheats::EnchantableItems())
                    out.push_back({ Hex(c.form->GetFormID()), c.name + (c.worn ? "  (" + Txt("$CM_Equipped") + ")" : "") });
                return out;
            }, nullptr));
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
        add(Act("revealMap", "$CM_RevealMap", world, [] { return F("$CM_StatusRevealed", { std::to_string(Cheats::RevealMap()) }); }));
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

    std::string Narrow(const std::wstring& w)
    {
        std::string s;
        for (wchar_t c : w) s += c < 128 ? static_cast<char>(c) : '?';
        return s;
    }

    // Runs on the bootstrap's thread after the version and module checks passed: the first REL/Address Library use.
    void* ResolveFrame()
    {
        // Enderal SE runs the identical SkyrimSE.exe; this module must never run there (a file-exists read, nothing written)
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        if (SkyrimIsEnderalFolder(std::filesystem::path(exe).parent_path().c_str())) { se::Log("refused: this is Enderal (Data\\Enderal - Forgotten Stories.esm next to the exe); use the app's Enderal entry"); return nullptr; }
        constexpr auto LIB = L"Data/SKSE/Plugins/versionlib-1-7-104-0.bin"; // where CommonLib's IDDatabase reads it (game folder)
        if (!std::filesystem::exists(LIB)) { se::Log("refused: the Address Library (Data\\SKSE\\Plugins\\versionlib-1-7-104-0.bin) is not in the game folder"); return nullptr; }
        auto fn = reinterpret_cast<const unsigned char*>(REL::ID(36564).address());
        // 1.7.104's main-loop body (probe); anything else is another mod's hook or not the function the probe found
        if (std::memcmp(fn, MAIN_LOOP_START, sizeof MAIN_LOOP_START) != 0) { se::Log(std::format("refused: id 36564 at {} does not start like the main-loop body (hooked by another mod or not 1.7.104's)", (const void*)fn)); return nullptr; }
        return const_cast<unsigned char*>(fn);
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
    return g;
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    // 1.7.104 only; never beside SKSE or the mod's own DLL (its cheats would run twice)
    return se::Start(pipeName, SkyrimMake, ResolveFrame, { { L"1.7.104.0" }, { L"skse64_*.dll", L"SkyrimCheatMenu.dll" } });
}
