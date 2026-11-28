// Enderal.Module.dll: the Enderal Cheat Menu's F8 tabs (Player, Items, Enchanting) as app rows over its own cheat code
// (Main.cpp's settings bridge Cheat::Get/Set, Items.cpp), on SeHost, without the mod's SKSE plugin.
// Enderal SE runs the same SkyrimSE.exe 1.7.104 as Skyrim SE (byte-identical file, same Address Library bin), so the
// frame function and the save entry are the Skyrim module's: the main-loop body (id 36564) and Save_Impl (id 35727).
// SKSE is in the process (Enderal ships it): SKSE, EngineFixes and the other installed plugins patch call sites inside
// both functions, none their first bytes (probe in the task report). Before hooking, the module compares the first 16
// bytes of each with the exe's own; any other hook there and it refuses (frame) or drops the save step with a message.
// Rows change the mod's settings only; the mod's ApplyGameSettings/tdetect/game speed and its Tick run on the second
// consecutive frame in the world, so a loading screen switches nothing in the game off and on.
#include "host.h"
#include "../SkseShared/shims_common.h"
#include "../SkseShared/keys.h"
#include "Cheat.h"
#include "Items.h"
#include "Lang.h"

// Main.cpp under TRAINER
namespace EnderalTrainer
{
    void DataLoaded();
    void Forget();
    void Loaded();
    void Apply();
    void Frame();
    void Bonuses(bool on);
}

namespace Lang
{
    std::string TrainerTextDir() { return Shims::ModuleDir(); }
}

namespace
{
    using namespace Keys;

    bool g_wasLive = false;  // the previous frame was in the world
    bool g_dataRead = false; // the mod's kDataLoaded work ran (first frame in a world)

    std::string Txt(std::string_view key) { return Lang::T(key); }
    std::string F(std::string_view key, std::initializer_list<std::string> args) { return Lang::F(key, args); }

    // 100000 -> "100,000" (the mod's Num in ItemMenu.cpp)
    std::string Commas(std::int64_t v)
    {
        auto s = std::to_string(v < 0 ? -v : v);
        for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<std::size_t>(i), ",");
        return v < 0 ? "-" + s : s;
    }

    // ---- saves without the permanent bonuses ----
    // BGSSaveLoadManager::Save_Impl (AE id 35727): the mod kept its bonuses in a co-save; without one, a save must not
    // hold them or each load would stack another. SKSE calls Save_Impl itself (its own save requests) and patches a call
    // inside it (+0x2B3); both run inside this detour, which only rewrites the first 5 bytes.
    using SaveFn = bool (*)(void*, std::int32_t, std::uint32_t, const char*);
    SaveFn g_saveOrig = nullptr;
    DWORD g_mainTid = 0;
    bool g_saveHooked = false;

    bool SaveHook(void* mgr, std::int32_t device, std::uint32_t stats, const char* name)
    {
        // shortcut: a save from another thread keeps the bonuses (none found in the probe), logged; then a sidecar
        if (GetCurrentThreadId() != g_mainTid) { se::Log("save on another thread: permanent bonuses stay in it"); return g_saveOrig(mgr, device, stats, name); }
        EnderalTrainer::Bonuses(false);
        struct Back { ~Back() { EnderalTrainer::Bonuses(true); } } back; // also if the save throws
        return g_saveOrig(mgr, device, stats, name);
    }

    // 1.7.104's first 16 bytes (read from SkyrimSE.exe in the probe); a hook already there would show here.
    constexpr unsigned char MAIN_LOOP_START[16]{ 0x48, 0x8B, 0xC4, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x30 };
    constexpr unsigned char SAVE_IMPL_START[16]{ 0x44, 0x89, 0x44, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57 };

    void HookSaves()
    {
        auto fn = reinterpret_cast<unsigned char*>(REL::ID(35727).address());
        if (std::memcmp(fn, SAVE_IMPL_START, sizeof SAVE_IMPL_START) != 0)
            throw std::runtime_error("Save_Impl (id 35727) is already hooked by another mod or is not 1.7.104's: unlimited carry, speed and water breathing are off");
        g_mainTid = GetCurrentThreadId();
        if (!se::Detour(fn, reinterpret_cast<void*>(&SaveHook), reinterpret_cast<void**>(&g_saveOrig))) throw std::runtime_error("save hook failed");
        g_saveHooked = true;
        se::Log("save hook at Save_Impl");
    }

    // ---- per-frame steps (SeHost drops a failing one and breaks its rows; the others keep running) ----
    std::vector<std::string> g_settingRows; // rows that only change the mod's settings and wait for the apply
    const std::vector<std::string> TICK_ROWS{ "enderal.unlimitedHealth", "enderal.unlimitedMagicka", "enderal.unlimitedStamina",
        "enderal.noArcaneFever", "enderal.noCooldowns", "enderal.unlimitedCarry", "enderal.speed", "enderal.waterBreathing" };
    const std::vector<std::string> BONUS_ROWS{ "enderal.unlimitedCarry", "enderal.speed", "enderal.waterBreathing" };

    std::vector<se::Step> Steps()
    {
        auto live = [](const std::string& state) { return state == "Running"; };
        return {
            { "world", { "*" }, [live](const std::string& state) {
                if (state == "TitleScreen") EnderalTrainer::Forget();
                if (Shims::TakeLoaded()) { EnderalTrainer::Forget(); EnderalTrainer::Loaded(); }
                if (live(state) && !g_dataRead) { g_dataRead = true; EnderalTrainer::DataLoaded(); Shims::WatchLoads(); }
            } },
            { "save hook", BONUS_ROWS, [live](const std::string& state) { if (live(state) && !g_saveHooked) HookSaves(); } },
            { "apply", g_settingRows, [live](const std::string& state) { if (live(state) && g_wasLive) EnderalTrainer::Apply(); } },
            { "tick", TICK_ROWS, [live](const std::string& state) { if (live(state) && g_wasLive) EnderalTrainer::Frame(); } },
            { "track", {}, [live](const std::string& state) { g_wasLive = live(state); } },
        };
    }

    se::Row Base(const std::string& id, const std::string& label, const std::string& desc, const std::string& tab, int kind)
    {
        se::Row r;
        r.id = "enderal." + id; r.label = label; r.desc = desc; r.tab = tab; r.kind = kind;
        return r;
    }

    // A switch of the settings bridge (the mod's SetToggle).
    se::Row Switch(const std::string& id, const std::string& setting, std::string_view label, std::string_view info, const std::string& tab)
    {
        auto r = Base(id, Txt(label), Txt(info), tab, se::Toggle);
        g_settingRows.push_back(r.id);
        r.run = [setting](double) { if (Cheat::Get(setting) == 0.0f) Cheat::Set(setting, 1.0f); };
        r.off = [setting] { if (Cheat::Get(setting) != 0.0f) Cheat::Set(setting, 0.0f); };
        return r;
    }

    // A slider of the settings bridge (the mod's SetSlider, in percent); Reset and Disconnect go back to 100%.
    se::Row Slider(const std::string& id, const std::string& setting, std::string_view label, std::string_view info, const std::string& tab,
        double min, double max)
    {
        auto r = Base(id, Txt(label), Txt(info), tab, se::Number);
        g_settingRows.push_back(r.id);
        r.min = min; r.max = max; r.def = 100;
        r.run = [setting](double v) { Cheat::Set(setting, static_cast<float>(v)); };
        r.off = [setting] { if (Cheat::Get(setting) != 100.0f) Cheat::Set(setting, 100.0f); };
        r.read = [setting]() -> std::optional<double> { return Cheat::Get(setting); };
        return r;
    }

    // A button of the settings bridge (the mod's SetButton).
    se::Row Button(const std::string& id, const std::string& setting, std::string_view label, std::string_view info, const std::string& tab,
        std::function<std::string()> done = nullptr)
    {
        auto r = Base(id, Txt(label), Txt(info), tab, se::Action);
        const auto name = r.label;
        r.act = [setting, name, done](double, const std::string&, const std::string&) {
            const auto extra = done ? done() : "";
            Cheat::Set(setting, 1.0f);
            return F("$CM_I_StatusDone", { name }) + extra;
        };
        return r;
    }

    se::Row Act(const std::string& id, std::string_view key, const std::string& tab, std::function<std::string()> f)
    {
        auto r = Base(id, Txt(key), "", tab, se::Action);
        r.act = [f](double, const std::string&, const std::string&) { return f(); };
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

    constexpr std::array QTY{ 1, 5, 10, 50, 100 };  // the mod's Quantity steps (ItemMenu.cpp)
    constexpr std::array GOLD{ 100, 1000, 10000, 100000 };

    std::vector<se::Entry> AllItems()
    {
        const auto counts = Player()->GetInventoryCounts();
        std::vector<std::pair<std::string, se::Entry>> all;
        for (auto& c : Items::Categories())
            for (auto& i : c.items)
            {
                std::string label = i.name + "  (" + Txt(c.key) + ")";
                if (auto it = counts.find(i.form); it != counts.end() && it->second > 0) label += "  x" + std::to_string(it->second);
                all.push_back({ i.name, { Hex(i.form->GetFormID()), label } });
            }
        std::ranges::stable_sort(all, [](auto& a, auto& b) { return a.first < b.first; });
        std::vector<se::Entry> out;
        for (auto& [_, e] : all) out.push_back(e);
        return out;
    }

    std::string Give(int verb, const std::string& key)
    {
        if (verb < 0 || verb >= static_cast<int>(QTY.size())) throw se::InputError("unknown amount");
        auto form = Form<RE::TESBoundObject>(Need(key));
        const int n = QTY[static_cast<std::size_t>(verb)];
        Items::AddItem(form, n);
        return F("$CM_I_StatusAdded", { std::to_string(n), form->GetName() });
    }

    // the mod's StrengthText, with the English "secs" for the game's own word
    std::string Strength(RE::EnchantmentItem* e)
    {
        auto effect = e->GetCostliestEffectItem();
        if (effect && effect->GetMagnitude() <= 0.0f) return std::to_string(effect->GetDuration()) + " secs";
        const float v = Items::Strength(e);
        return std::abs(v - std::round(v)) < 0.05f ? Commas(std::llround(v)) : std::format("{:.1f}", v);
    }

    std::vector<se::Row> Rows()
    {
        std::vector<se::Row> rows;
        g_settingRows.clear();
        auto add = [&](se::Row r) { rows.push_back(std::move(r)); };

        // ---- Player (the mod's PlayerPage) ----
        const std::string player = Txt("$CM_PagePlayer");
        add(Switch("unlimitedHealth", "InfiniteHealth", "$CM_UnlimitedHealth", "$CM_InfoHealth", player));
        add(Switch("unlimitedMagicka", "InfiniteMagicka", "$CM_UnlimitedMagicka", "$CM_InfoMagicka", player));
        add(Switch("unlimitedStamina", "InfiniteStamina", "$CM_UnlimitedStamina", "$CM_InfoStamina", player));
        add(Switch("unlimitedCarry", "InfiniteCarryWeight", "$CM_UnlimitedCarry", "$CM_InfoCarry", player));
        add(Switch("waterBreathing", "WaterBreathing", "$CM_WaterBreathing", "$CM_InfoWaterBreathing", player));
        add(Switch("noFallDamage", "NoFallDamage", "$CM_NoFallDamage", "$CM_InfoFall", player));
        add(Slider("speed", "SpeedPercent", "$CM_Speed", "$CM_InfoSpeed", player, 50, 300));
        add(Slider("jump", "JumpPercent", "$CM_Jump", "$CM_InfoJump", player, 50, 500));
        add(Switch("noArcaneFever", "NoArcaneFever", "$CM_NoFever", "$CM_InfoNoFever", player));
        {
            // a live value of the loaded game, not a setting: no Reset value, nothing to undo on disconnect
            auto r = Base("arcaneFever", Txt("$CM_FeverNow"), Txt("$CM_InfoFeverNow"), player, se::Number);
            r.min = 0; r.max = 99;
            r.run = [](double v) { Cheat::Set("ArcaneFever", static_cast<float>(v)); };
            r.read = []() -> std::optional<double> { return std::round(Cheat::Get("ArcaneFever")); };
            add(r);
        }
        add(Switch("noCooldowns", "NoTalentCooldowns", "$CM_NoCooldowns", "$CM_InfoCooldowns", player));
        add(Slider("damageDealt", "DamageDealtPercent", "$CM_DamageDealt", "$CM_InfoDamageDealt", player, 10, 2000));
        add(Slider("damageTaken", "DamageTakenPercent", "$CM_DamageTaken", "$CM_InfoDamageTaken", player, 0, 300));
        add(Switch("enemiesIgnore", "EnemiesIgnore", "$CM_EnemiesIgnore", "$CM_InfoEnemiesIgnore", player));
        add(Slider("gameSpeed", "GameSpeedPercent", "$CM_GameSpeed", "$CM_InfoGameSpeed", player, 25, 100));
        add(Button("stopCombat", "StopCombat", "$CM_StopCombat", "$CM_InfoStopCombat", player));
        add(Button("killEnemies", "KillEnemies", "$CM_KillEnemies", "$CM_InfoKillEnemies", player));
        add(Button("restoreAll", "RestoreAll", "$CM_RestoreAll", "$CM_InfoRestoreAll", player));
        add(Button("clearBounty", "ClearBounty", "$CM_ClearBounty", "$CM_InfoClearBounty", player,
            [] { return " (" + Commas(std::llround(Cheat::Get("Bounty"))) + ")"; }));

        // ---- Items (the mod's ItemsPage) ----
        const std::string items = Txt("$CM_I_TabItems");
        {
            auto r = Act("addGold", "$CM_I_AddGold", items, nullptr);
            for (int g : GOLD) r.verbs.push_back("+" + Commas(g));
            r.act = [](double v, const std::string&, const std::string&) {
                const auto i = static_cast<std::size_t>(v);
                if (i >= GOLD.size()) throw se::InputError("unknown amount");
                Items::AddGold(GOLD[i]);
                const auto gold = Items::Gold();
                return F("$CM_I_StatusGold", { Commas(GOLD[i]), gold ? gold->GetName() : "" });
            };
            add(r);
        }
        add(Act("addLockpicks", "$CM_I_AddLockpicks", items, [] {
            Items::AddItem(Form<RE::TESBoundObject>("A"), 50);
            return Txt("$CM_I_StatusLockpicks");
        }));
        {
            auto r = Act("smithingPack", "$CM_I_SmithingPack", items, [] { Items::AddSmithingPack(20); return Txt("$CM_I_StatusSmithing"); });
            r.desc = Txt("$CM_InfoSmithingPack");
            add(r);
        }
        {
            auto r = Act("soulGemPack", "$CM_I_SoulGemPack", items, [] { Items::AddSoulGemPack(5); return Txt("$CM_I_StatusSoulGems"); });
            r.desc = Txt("$CM_InfoSoulGemPack");
            add(r);
        }
        {
            auto r = Act("learnIngredients", "$CM_I_LearnIngredients", items,
                [] { return F("$CM_I_StatusIngredients", { std::to_string(Items::LearnAllIngredientEffects()) }); });
            r.desc = Txt("$CM_InfoLearnIngredients");
            add(r);
        }
        {
            std::vector<std::string> give;
            for (int q : QTY) give.push_back("Give " + std::to_string(q));
            add(List("items", Txt("$CM_I_HdrAllItems"), "", items, give, [](const std::string&) { return AllItems(); }, Give));
        }

        // ---- Enchanting (the mod's EnchantPage; the tab is the game's skill name, which needs data loaded) ----
        const std::string enchanting = "Enchanting";
        add(List("enchantItem", Txt("$CM_I_TabItems"), Txt("$CM_I_NothingToEnchant"), enchanting, {},
            [](const std::string&) {
                std::vector<se::Entry> out;
                for (auto& c : Items::EnchantableItems())
                    out.push_back({ Hex(c.form->GetFormID()), c.name + (c.worn ? "  (" + Txt("$CM_I_Equipped") + ")" : "") });
                return out;
            }, nullptr));
        {
            // key "<item>|<enchantment index>|<tier>": every strength of every enchantment that fits the picked item
            auto r = List("enchantments", Txt("$CM_I_HdrWeaponEnch") + " / " + Txt("$CM_I_HdrApparelEnch"), "", enchanting, { "Enchant" },
                [](const std::string& item) {
                    std::vector<se::Entry> out;
                    if (item.empty()) return out;
                    auto form = Form<RE::TESBoundObject>(item);
                    const auto& all = Items::Enchantments();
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
                    const auto& all = Items::Enchantments();
                    const auto i = Num(p[1]), t = Num(p[2]);
                    if (i >= all.size() || t >= all[i].tiers.size()) throw se::InputError("that enchantment is gone");
                    const std::string name = form->GetName();
                    if (!Items::Enchant(form, all[i].tiers[t])) throw se::InputError(F("$CM_I_StatusCantEnchant", { name }));
                    return F("$CM_I_StatusEnchanted", { name, all[i].name });
                });
            r.listParent = "enderal.enchantItem";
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
    // Paths are relative to the working directory, the game folder, as CommonLib's IDDatabase reads them.
    void* ResolveFrame()
    {
        // Enderal and Skyrim SE run the same SkyrimSE.exe; Enderal's own master tells them apart
        if (!std::filesystem::exists(L"Data/Enderal - Forgotten Stories.esm")) { se::Log("refused: not Enderal (no Data\\Enderal - Forgotten Stories.esm in the game folder)"); return nullptr; }
        if (!std::filesystem::exists(L"Data/SKSE/Plugins/versionlib-1-7-104-0.bin")) { se::Log("refused: the Address Library (Data\\SKSE\\Plugins\\versionlib-1-7-104-0.bin) is not in the game folder"); return nullptr; }
        auto fn = reinterpret_cast<unsigned char*>(REL::ID(36564).address());
        if (std::memcmp(fn, MAIN_LOOP_START, sizeof MAIN_LOOP_START) != 0)
        {
            se::Log(std::format("refused: the main-loop body (id 36564 at {}) is already hooked by another mod or is not 1.7.104's", (const void*)fn));
            return nullptr;
        }
        return fn;
    }
}

// Used by trainer_start's first frame and by the test DLL's row table; touches no game data.
se::Game EnderalMake()
{
    Shims::InitLog();
    Lang::LoadAs("ENGLISH"); // the app is English only
    se::Game g;
    g.name = "Enderal Special Edition";
    g.version = [] { return Narrow(se::ExeVersion()); };
    g.state = Shims::StateNow;
    g.rows = Rows(); // first: it lists the setting rows the steps name
    g.frame = Steps();
    return g;
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    // 1.7.104 only; never beside the mod's own DLL (its cheats would run twice). Enderal ships SKSE, so SKSE is allowed.
    return se::Start(pipeName, EnderalMake, ResolveFrame, { { L"1.7.104.0" }, { L"EnderalCheatMenu.dll" } });
}
