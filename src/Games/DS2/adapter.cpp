// DS2.Module.dll: Dark Souls II: Scholar of the First Sin 1.0.3.0 (Steam, DarkSoulsII.exe, x64) rows on SeHost, injected after the
// game started; no mod installed. It compiles the DS2 Cheat Menu's own dllmain.cpp (with cheats.inl, menu.inl and the item
// table) with TRAINER: its cheats, detours, byte patches and item lists, without its dinput8 loader, INI files and F8 menu.
// Frame: FeManager::Update, the function the mod ticks its cheats and menu from (main thread; it also runs without focus,
// as the mod's hidden-desktop self-test shows).
#include "host.h"
#include "dllmain.cpp" // winsock2.h before windows.h: the mod includes them in that order
#include <psapi.h>
#include <string>
#ifdef SE_TEST
#include "../steam_ach_block.h"
#endif
#include <vector>
#pragma comment(lib, "version.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "user32.lib")

namespace
{
    volatile LONG g_online = 0; // latched: once the game was online, every cheat stays off until it restarts

    std::string Utf8(const wchar_t* w)
    {
        if (!w || !*w) return "";
        int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
        std::string s(n > 0 ? n - 1 : 0, '\0');
        if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
        return s;
    }

    std::string Num(long long v) // 1234567 -> "1,234,567"
    {
        std::string s = std::to_string(v < 0 ? -v : v);
        for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, ",");
        return v < 0 ? "-" + s : s;
    }

    const wchar_t* Fmg(int cat, uint32_t id) { return g_origFeGetFmg ? g_origFeGetFmg(cat, (int)id) : nullptr; }
    std::string ItemName(uint32_t id) { const wchar_t* n = Fmg(8, id); return n && *n ? Utf8(n) : "#" + std::to_string(id); }

    void NeedGame() { if (!IsSafeOfflineInGame()) throw se::InputError("load a save first"); }

    // A toggle on the mod's own switches: on() runs every frame while on (the mod's per-tick writes), off() once.
    se::Row Toggle(const char* id, const char* label, const char* tab, const char* desc, std::function<void()> on, std::function<void()> off)
    {
        se::Row r;
        r.id = std::string("ds2.") + id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Toggle;
        r.run = [on](double) { on(); };
        r.off = off;
        return r;
    }

    se::Row Act(const char* id, const char* label, const char* tab, std::vector<std::string> verbs,
                std::function<std::string(int verb)> fn, const char* desc = "")
    {
        se::Row r;
        r.id = std::string("ds2.") + id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Action; r.verbs = std::move(verbs);
        r.act = [fn](double verb, const std::string&, const std::string&) { NeedGame(); return fn((int)verb); };
        return r;
    }

    se::Row Pick(const char* id, const char* label, const char* tab, const char* desc, std::vector<std::string> options, double def,
                 std::function<void(int)> set)
    {
        se::Row r;
        r.id = std::string("ds2.") + id; r.label = label; r.tab = tab; r.desc = desc; r.kind = se::Number;
        r.options = std::move(options); r.def = def;
        r.min = 1e9; r.max = -1e9;
        for (auto& o : r.options) { double v = atof(o.c_str() + o.rfind('=') + 1); r.min = min(r.min, v); r.max = max(r.max, v); }
        r.run = [set](double v) { set((int)v); };
        r.off = [set, def] { set((int)def); };
        return r;
    }

    int ItemCat(uint32_t iid) // the browser category, as the mod's item card
    {
        for (int c = 0; c < kItemCatCount; ++c)
            if (std::binary_search(kItemCats[c].ids, kItemCats[c].ids + kItemCats[c].count, iid)) return c;
        for (int i = 0; i < g_modItemCount; ++i) if (g_modItemIds[i] == iid) return g_modItemCat[i];
        return -1;
    }

    std::string WeaponLabel(const OwnedWeapon& w) { return ItemName(w.id) + " +" + std::to_string(w.level) + "/+" + std::to_string(w.max); }

    bool FindOwned(uint16_t handle, OwnedWeapon& out)
    {
        static OwnedWeapon owned[kMaxOwnedWeapons];
        int n = GatherOwnedWeapons(owned, kMaxOwnedWeapons);
        for (int i = 0; i < n; ++i) if (owned[i].handle == handle) { out = owned[i]; return true; }
        return false;
    }

    int g_upgrade = 0; // upgrade level for given weapons, shields and armor (the mod's 0 / +5 / +10)

    std::string GivePack(const uint32_t* ids, const uint16_t* q, int n)
    {
        if (!DoGiveItems(ids, q, n, 0, true)) throw se::InputError("the game gave nothing (you may already hold the most it allows)");
        return "Given.";
    }

    std::vector<se::Row> MakeRows()
    {
        std::vector<se::Row> rows;
        // ---- Player ----
        rows.push_back(Toggle("god", "God Mode", "Player", "Nothing can hurt you.",
            [] { g_godMode = true; }, [] { g_godMode = false; }));
        rows.push_back(Toggle("stamina", "Infinite Stamina", "Player", "Stamina stays full.",
            [] {
                g_infStamina = true;
                float spMax = 0.0f;
                if (uintptr_t ctrl = PlayerCtrl(); ctrl && Read(ctrl + 0x1B4, spMax) && spMax > 0.0f) *(float*)(ctrl + 0x1AC) = spMax;
            }, [] { g_infStamina = false; }));
        rows.push_back(Toggle("goods", "Infinite Consumables", "Player", "Estus and other items you use are not used up.",
            [] { if (!g_infGoods) SetInfGoods(true); }, [] { SetInfGoods(false); }));
        rows.push_back(Toggle("spells", "Infinite Spell Uses", "Player", "Casting does not use up spell uses.",
            [] { if (!g_infSpells) SetInfSpells(true); }, [] { SetInfSpells(false); }));
        rows.push_back(Toggle("durability", "Infinite Durability", "Player", "Equipment does not wear down; switching it on repairs everything once.",
            [] { if (!g_infDurability) { g_infDurability = true; DoRepairAllEquipment(); } }, [] { g_infDurability = false; }));
        rows.push_back(Act("heal", "Full heal", "Player", { "Heal" }, [](int) {
            if (!DoFullHeal()) throw se::InputError("load a save first");
            return std::string("Healed.");
        }, "Health and stamina to full."));
        rows.push_back(Act("humanity", "Restore human form", "Player", { "Restore" }, [](int) {
            DoRestoreHumanity();
            return std::string("Human form restored.");
        }, "Hollowing back to 0 and maximum health back to full."));
        rows.push_back(Act("repair", "Repair all equipment", "Player", { "Repair" }, [](int) {
            return "Repaired " + std::to_string(DoRepairAllEquipment()) + " items.";
        }));
        rows.push_back(Act("souls", "Add souls", "Player", { "+1,000", "+10,000", "+100,000", "+1,000,000" }, [](int verb) {
            static const uint32_t kAdd[4] = { 1000, 10000, 100000, 1000000 };
            if (!DoAddSouls(kAdd[verb < 0 ? 0 : verb > 3 ? 3 : verb])) throw se::InputError("the game's souls routine is not reachable");
            int souls = 0; Read(PlayerParam() + 0xEC, souls);
            return "Souls: " + Num(souls);
        }, "Soul Memory stays as it is, so matchmaking ranges do not change."));
        rows.push_back(Act("clearsin", "Clear sin", "Player", { "Clear" }, [](int) {
            DoClearSin();
            return std::string("Sin cleared.");
        }));
        se::Row info;
        info.id = "ds2.character"; info.label = "Character"; info.tab = "Player"; info.kind = se::Info;
        info.entries = [](const std::string&) {
            uintptr_t pp = PlayerParam();
            int32_t sl = 0, souls = 0; uint8_t hollow = 0;
            if (pp) { Read(pp + 0xD0, sl); Read(pp + 0xEC, souls); Read(pp + 0x1AC, hollow); }
            return std::vector<se::Entry>{ { "", "Soul level " + std::to_string(sl) + ", souls " + Num(souls) + ", hollowing " + std::to_string(hollow) } };
        };
        rows.push_back(info);

        // ---- Attributes: set directly (1-99); the soul level moves with them, as the mod's +/- rows ----
        static const char* const kAttr[9][2] = { { "vigor", "Vigor" }, { "endurance", "Endurance" }, { "vitality", "Vitality" },
            { "attunement", "Attunement" }, { "strength", "Strength" }, { "dexterity", "Dexterity" }, { "adaptability", "Adaptability" },
            { "intelligence", "Intelligence" }, { "faith", "Faith" } }; // the mod's kAttrOffsets order
        for (int i = 0; i < 9; ++i)
        {
            se::Row r;
            r.id = std::string("ds2.") + kAttr[i][0]; r.label = kAttr[i][1]; r.tab = "Attributes"; r.kind = se::Number; r.min = 1; r.max = 99;
            r.desc = "Sets the attribute; your soul level moves by the same amount. Saved with the game.";
            r.run = [i](double v) {
                NeedGame();
                int16_t cur = 0;
                if (!Read(PlayerParam() + kAttrOffsets[i], cur)) throw se::InputError("load a save first");
                DoAdjustAttribute(i, (int)v - cur);
            };
            r.read = [i]() -> std::optional<double> {
                uintptr_t pp = PlayerParam(); int16_t v = 0;
                if (!pp || !Read(pp + kAttrOffsets[i], v)) return std::nullopt;
                return v;
            };
            rows.push_back(r);
        }
        rows.push_back(Act("maxattr", "Max all attributes", "Attributes", { "Max all" }, [](int) {
            DoMaxAllAttributes();
            return std::string("Every attribute is 99.");
        }, "Every attribute to 99. Undo below puts them back."));
        rows.push_back(Act("undoattr", "Undo attribute changes", "Attributes", { "Undo" }, [](int) {
            if (!DoUndoAttributes()) throw se::InputError("nothing to undo");
            return std::string("Attributes and soul level restored.");
        }, "Back to the attributes before the first change since this save was loaded."));

        // ---- Character ----
        rows.push_back(Pick("covenant", "Covenant", "Character", "Joins the covenant (it counts as discovered).",
            { "None=0", "Heirs of the Sun=1", "Blue Sentinels=2", "Brotherhood of Blood=3", "Way of Blue=4", "Rat King=5",
              "Bell Keeper=6", "Dragon Remnants=7", "Company of Champions=8", "Pilgrims of Dark=9" }, 0,
            [](int v) { if (!DoSetCovenant(v)) throw se::InputError("load a save first"); }));
        rows.back().off = nullptr; // a covenant stays as set
        rows.back().def.reset();
        rows.back().read = []() -> std::optional<double> { int c = ReadCovenant(); if (c < 0 || c > 9) return std::nullopt; return c; };
        {
            se::Row r;
            r.id = "ds2.covrank"; r.label = "Covenant rank"; r.tab = "Character"; r.kind = se::Number; r.min = 0; r.max = 3;
            r.desc = "Rank in the current covenant.";
            r.run = [](double v) { if (!DoSetCovenantRank((int)v)) throw se::InputError("join a covenant first"); };
            r.read = []() -> std::optional<double> { int k = ReadCovenantRank(ReadCovenant()); if (k < 0) return std::nullopt; return k; };
            rows.push_back(r);
            se::Row j;
            j.id = "ds2.journey"; j.label = "Journey"; j.tab = "Character"; j.kind = se::Number; j.min = 1; j.max = 8;
            j.desc = "The New Game+ cycle of this save.";
            j.run = [](double v) { if (!DoSetNgCycle((int)v)) throw se::InputError("load a save first"); };
            j.read = []() -> std::optional<double> { int n = ReadNgCycle(); if (n < 1) return std::nullopt; return n; };
            rows.push_back(j);
        }
        rows.push_back(Toggle("equipload", "No Equip Load Limit", "Character", "Any weight counts as a light load.",
            [] { if (!g_infEquipLoad) SetInfEquipLoad(true); else WriteInfEquipLoad(); }, [] { SetInfEquipLoad(false); }));

        // ---- Movement ----
        rows.push_back(Toggle("noclip", "Noclip", "Movement", "You pass through walls and do not fall.",
            [] { if (!g_noclip) SetNoclip(true); else { WriteNoclip(true); WriteNoGravity(true); } }, [] { SetNoclip(false); }));
        rows.push_back(Toggle("nogravity", "No Gravity", "Movement", "Gravity is off for you.",
            [] { SetNoGravity(true); }, [] { SetNoGravity(false); }));
        rows.push_back(Pick("speed", "Player speed", "Movement", "Your animation speed.",
            { "0.5x=0", "1x=1", "1.5x=2", "2x=3", "3x=4" }, 1, [](int v) { SetSpeedIdx(v); }));
        rows.push_back(Pick("gamespeed", "Game speed", "Movement", "Speed of the whole game world.",
            { "0.25x=0", "0.5x=1", "1x=2", "1.5x=3", "2x=4" }, 2, [](int v) { SetGameSpeedIdx(v); }));
        rows.push_back(Act("savepos", "Save position", "Movement", { "Slot 1", "Slot 2", "Slot 3" }, [](int slot) {
            if (!DoSavePosition(slot)) throw se::InputError("load a save first");
            return "Position saved in slot " + std::to_string(slot + 1) + ".";
        }, "Kept until you change area or the game exits."));
        rows.push_back(Act("loadpos", "Load position", "Movement", { "Slot 1", "Slot 2", "Slot 3" }, [](int slot) {
            if (slot < 0 || slot > 2 || !g_posSlots[slot].valid) throw se::InputError("slot " + std::to_string(slot + 1) + " is empty");
            if (!DoLoadPosition(slot)) throw se::InputError("load a save first");
            return "Moved to slot " + std::to_string(slot + 1) + ".";
        }));

        // ---- Combat & World ----
        rows.push_back(Toggle("onehit", "One-Hit Kill", "Combat & World", "Your hits kill.",
            [] { g_oneHitKill = true; }, [] { g_oneHitKill = false; }));
        rows.push_back(Pick("damage", "Damage multiplier", "Combat & World", "Damage you deal.",
            { "1x=0", "2x=1", "5x=2", "10x=3" }, 0, [](int v) { g_damageMultIdx = v < 0 || v > 3 ? 0 : v; }));
        rows.push_back(Toggle("freeze", "Freeze AI", "Combat & World", "Enemies stop acting.",
            [] { SetFreezeAI(true); }, [] { SetFreezeAI(false); }));
        rows.push_back(Toggle("poison", "Poison Immunity", "Combat & World", "Poison and toxic do not build up on you.",
            [] { if (!g_poisonImmune) SetPoisonImmune(true); }, [] { SetPoisonImmune(false); }));
        rows.push_back(Toggle("respawn", "Enemies Always Respawn", "Combat & World", "Enemies keep respawning, however often you killed them.",
            [] {
                if (g_alwaysRespawn) return;
                SetAlwaysRespawn(true);
                if (!g_alwaysRespawn) throw std::runtime_error("respawn limit code not found");
            }, [] { SetAlwaysRespawn(false); }));
        rows.push_back(Toggle("invisible", "Invisible to Enemies", "Combat & World", "Enemies do not target you.",
            [] { if (!g_invisible) SetInvisible(true); else ClearAggroOnPlayer(); }, [] { SetInvisible(false); }));
        rows.push_back(Act("killnearby", "Kill nearby enemies", "Combat & World", { "Kill" }, [](int) {
            int n = DoKillNearbyEnemies();
            return "Killed " + std::to_string(n) + (n == 1 ? " enemy." : " enemies.");
        }, "Enemies within 50 m die (they count as killed)."));

        // ---- Bonfire Travel ----
        rows.push_back(Act("warplast", "Warp to last bonfire", "Bonfire Travel", { "Warp" }, [](int) {
            if (!g_fnWarpLastBonfire) throw se::InputError("the game's warp routine is not reachable");
            g_fnWarpLastBonfire();
            return std::string("Warping.");
        }));
        rows.push_back(Act("unlockbonfires", "Light all bonfires", "Bonfire Travel", { "Light all" }, [](int) {
            int n = DoUnlockAllBonfires();
            return "Lit " + std::to_string(n) + (n == 1 ? " bonfire." : " bonfires.");
        }, "Every bonfire becomes a warp target. Undo below puts them back."));
        rows.push_back(Act("undobonfires", "Undo lighting", "Bonfire Travel", { "Undo" }, [](int) {
            int n = DoUndoUnlockBonfires();
            if (n <= 0) throw se::InputError("nothing to undo");
            return "Unlit " + std::to_string(n) + (n == 1 ? " bonfire." : " bonfires.");
        }));
        {
            se::Row b;
            b.id = "ds2.bonfires"; b.label = "Bonfires"; b.tab = "Bonfire Travel"; b.kind = se::List; b.verbs = { "Warp" };
            b.desc = "Every bonfire with the game's names; warps to lit ones.";
            b.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                uintptr_t bm = BonfireManager(), arr = bm ? Ptr(bm + 0x20) : 0;
                uint32_t cnt = 0;
                if (!arr || !Read(bm + 0x28, cnt) || cnt > 256) return out;
                for (uint32_t i = 0; i < cnt; ++i)
                {
                    uint16_t bid = 0, lvl = 0;
                    if (!Read(arr + i * 0x18, bid) || !Read(arr + i * 0x18 + 2, lvl) || bid == 0 || bid == 0xFFFF) continue;
                    const wchar_t* nm = Fmg(0x12, bid);
                    if (!nm || !*nm) continue;
                    out.push_back({ std::to_string(bid), Utf8(nm) + (lvl ? "" : "  (unlit)") });
                }
                return out;
            };
            b.act = [](double, const std::string&, const std::string& key) {
                NeedGame();
                uint16_t want = (uint16_t)se::Index(key, 0x10000, "pick a bonfire");
                uintptr_t bm = BonfireManager(), arr = bm ? Ptr(bm + 0x20) : 0;
                uint32_t cnt = 0;
                if (!arr || !Read(bm + 0x28, cnt) || cnt > 256) throw se::InputError("load a save first");
                for (uint32_t i = 0; i < cnt; ++i)
                {
                    uint16_t bid = 0, lvl = 0;
                    if (!Read(arr + i * 0x18, bid) || bid != want) continue;
                    Read(arr + i * 0x18 + 2, lvl);
                    if (!lvl) throw se::InputError("that bonfire is not lit yet");
                    if (!g_fnWarpBonfire) throw se::InputError("the game's warp routine is not reachable");
                    g_fnWarpBonfire(bid);
                    const wchar_t* nm = Fmg(0x12, bid);
                    return "Warping to " + (nm ? Utf8(nm) : std::to_string(bid)) + ".";
                }
                throw se::InputError("that bonfire is not in this save");
            };
            rows.push_back(b);
        }

        // ---- Items ----
        rows.push_back(Act("packs", "Item packs", "Items", { "Healing", "Upgrade", "Utility", "Ammo" }, [](int verb) {
            // the mod's quick packs (menu.inl ActPack*)
            static const uint32_t heal[5] = { 60010000, 60020000, 60151000, 60040000, 60410000 };
            static const uint16_t healQ[5] = { 10, 10, 5, 10, 5 };
            static const uint32_t upg[6] = { 60970000, 60975000, 60980000, 60990000, 61000000, 61030000 };
            static const uint16_t upgQ[6] = { 10, 10, 10, 3, 10, 10 };
            static const uint32_t util[5] = { 60525000, 60526000, 60537000, 60536000, 60527000 };
            static const uint16_t utilQ[5] = { 3, 3, 3, 5, 3 };
            static const uint32_t ammo[5] = { 60770000, 60790000, 60820000, 60920000, 60940000 };
            static const uint16_t ammoQ[5] = { 99, 99, 99, 99, 99 };
            switch (verb)
            {
            case 0: return GivePack(heal, healQ, 5);
            case 1: return GivePack(upg, upgQ, 6);
            case 2: return GivePack(util, utilQ, 5);
            default: return GivePack(ammo, ammoQ, 5);
            }
        }, "Healing: Lifegems and Estus Shards. Upgrade: titanite. Utility: throwables. Ammo: 99 of each arrow and bolt."));
        rows.push_back(Pick("upgrade", "Upgrade", "Items", "Upgrade level for weapons, shields and armor you give below.",
            { "+0=0", "+5=5", "+10=10" }, 0, [](int v) { g_upgrade = v == 5 || v == 10 ? v : 0; }));
        rows.back().off = nullptr;
        {
            se::Row it;
            it.id = "ds2.items"; it.label = "Items"; it.tab = "Items"; it.kind = se::List;
            it.desc = "Every item with the game's names and how many you hold, also items other mods add. Amounts apply to stackable items.";
            it.verbs = { "Give 1", "Give 5", "Give 10", "Give 50", "Give 99" };
            it.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                static uint32_t ids[kMaxListedItems];
                g_searchQuery[0] = 0;
                int n = GatherMatchingItems(100, ids, kMaxListedItems);
                out.reserve(n);
                for (int i = 0; i < n; ++i)
                {
                    int cat = ItemCat(ids[i]), held = CountCarriedItem(ids[i]);
                    out.push_back({ std::to_string(ids[i]), ItemName(ids[i]) + (cat >= 0 ? "  (" + Utf8(ItemCatLabel(cat)) + ")" : "")
                        + (held > 0 ? "  - held " + std::to_string(held) : "") });
                }
                return out;
            };
            it.act = [](double verb, const std::string&, const std::string& key) {
                NeedGame();
                uint32_t id = (uint32_t)se::Index(key, 0x100000000ull, "pick an item");
                static const uint16_t kQty[5] = { 1, 5, 10, 50, 99 };
                uint16_t qty = kQty[verb < 0 ? 0 : verb > 4 ? 4 : (int)verb];
                bool single = false;
                int type = -1;
                uint16_t maxHeld = 0;
                if (!QueryItemParamFlags(id, &single, &type, &maxHeld)) throw se::InputError("the game cannot give that item");
                if ((type == 6 || type == 8) && maxHeld && qty > maxHeld) qty = maxHeld; // as DoGiveItems, for the answer
                if (!DoGiveSingleItem(id, qty, (uint8_t)g_upgrade, true, false)) throw se::InputError("the game gave nothing (you may already hold the most it allows)");
                return "Given: " + ItemName(id) + (single || qty == 1 ? "" : " x" + std::to_string(qty));
            };
            rows.push_back(it);
        }
        {
            se::Row ga; // the mod's Give All Missing row, one entry per browser category
            ga.id = "ds2.giveall"; ga.label = "Give all missing"; ga.tab = "Items"; ga.kind = se::List;
            ga.desc = "One of every item you don't carry yet, by category. Weapons, shields and armor get the Upgrade level above. Saved with the game and can't be undone. Giving all spells can unlock the achievements for learning them.";
            ga.verbs = { "Give all" };
            ga.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                static uint32_t ids[kMaxListedItems];
                g_searchQuery[0] = 0;
                for (int i = -1; i < kItemCatCount; ++i)
                {
                    const int cat = i < 0 ? 100 : i; // 100 = All Items
                    out.push_back({ std::to_string(cat), Utf8(ItemCatLabel(cat)) + "  (" + std::to_string(GatherMissingItems(cat, ids, kMaxListedItems)) + ")" });
                }
                return out;
            };
            ga.act = [](double, const std::string&, const std::string& key) {
                NeedGame();
                const int cat = (int)se::Index(key, 101, "pick a category");
                static uint32_t ids[kMaxListedItems];
                g_searchQuery[0] = 0;
                const int n = GatherMissingItems(cat, ids, kMaxListedItems);
                if (n == 0) return std::string("You already carry all of them.");
                const int given = DoGiveAll(ids, n, 1, (uint8_t)g_upgrade);
                if (given == 0) throw se::InputError("the game gave nothing (you may already hold the most it allows)");
                return "Given: " + std::to_string(given) + " of " + std::to_string(n) + ".";
            };
            rows.push_back(ga);
        }

        // ---- Reinforce Weapons ----
        {
            se::Row wp;
            wp.id = "ds2.weapons"; wp.label = "Reinforce weapon"; wp.tab = "Reinforce Weapons"; wp.kind = se::List;
            wp.desc = "Every weapon and shield you own that can be reinforced, with its level. Free, no materials. Saved with the game.";
            wp.verbs = { "+1", "To max" };
            wp.entries = [](const std::string&) {
                std::vector<se::Entry> out;
                static OwnedWeapon owned[kMaxOwnedWeapons];
                int n = GatherOwnedWeapons(owned, kMaxOwnedWeapons);
                for (int i = 0; i < n; ++i) out.push_back({ std::to_string(owned[i].handle), WeaponLabel(owned[i]) });
                return out;
            };
            wp.act = [](double verb, const std::string&, const std::string& key) {
                NeedGame();
                OwnedWeapon w;
                if (!FindOwned((uint16_t)se::Index(key, 0x10000, "pick a weapon"), w)) throw se::InputError("that weapon is no longer carried");
                if (w.level >= w.max) return WeaponLabel(w) + " is at its maximum already.";
                int want = verb >= 1 ? w.max : w.level + 1;
                if (!DoSetWeaponLevel(w, want)) throw se::InputError("the game's reinforce routine is not reachable");
                w.level = (uint8_t)want;
                return "Now " + WeaponLabel(w);
            };
            rows.push_back(wp);
        }
        rows.push_back(Act("reinforceall", "Reinforce all to max", "Reinforce Weapons", { "Reinforce all" }, [](int) {
            static OwnedWeapon owned[kMaxOwnedWeapons];
            int n = GatherOwnedWeapons(owned, kMaxOwnedWeapons), done = 0;
            for (int i = 0; i < n; ++i)
                if (owned[i].level < owned[i].max && DoSetWeaponLevel(owned[i], owned[i].max)) ++done;
            return "Reinforced " + std::to_string(done) + (done == 1 ? " weapon." : " weapons.");
        }, "Every weapon and shield you own to its maximum level."));
        return rows;
    }

    std::string GameState()
    {
        if (!g_online && ConnectionType() > 0) InterlockedExchange(&g_online, 1);
        if (g_online) return "Online: cheats are off until the game is restarted";
        if (IsLoadingScreen()) return "Loading";
        return IsSafeOfflineInGame() ? "Running" : "Main menu or loading";
    }

    // The mod's per-tick work besides the toggles (menu.inl Hook_FeManagerUpdate): online cut-off, save change, re-applied speed.
    void Tick(const std::string& state)
    {
        static bool cut = false;
        if (g_online && !cut) { cut = true; ResetAllActiveCheats(false); Log("online: cheats off until the game exits"); se::Log("online: cheats off until the game exits"); }
        uintptr_t pp = PlayerParam();
        if (pp != g_lastPlayerParam)
        {
            g_lastPlayerParam = pp; // another save or the title: undo data and saved spots belong to the old one
            g_bonfireUndoCount = 0;
            g_attrUndo.valid = false;
            ClearPositionSlots();
        }
        if (state == "Running" && g_speedIdx != 1) WritePlayerSpeed(kSpeedVals[g_speedIdx]); // reset by area loads
        if (IsLoadingScreen()) ClearPositionSlots(); // saved spots belong to the map they were taken on
    }

    void* ResolveFrame() { return g_feUpdateFn; }

    // The DS2 Cheat Menu in the process (as the game's dinput8.dll or through a loader): it hooks the same functions.
    std::string ModLoaded()
    {
        static const char mark[] = "DS2CheatMenu.log";
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&ModLoaded, &self);
        wchar_t win[MAX_PATH]; GetWindowsDirectoryW(win, MAX_PATH);
        HMODULE mods[1024]; DWORD need = 0;
        if (!K32EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need)) return "";
        DWORD count = need / sizeof(HMODULE) < _countof(mods) ? need / sizeof(HMODULE) : _countof(mods);
        for (DWORD i = 0; i < count; ++i)
        {
            wchar_t path[MAX_PATH]; GetModuleFileNameW(mods[i], path, MAX_PATH);
            if (mods[i] == self || mods[i] == GetModuleHandleW(nullptr) || !_wcsnicmp(path, win, wcslen(win))) continue;
            auto base = (uint8_t*)mods[i];
            auto nt = (IMAGE_NT_HEADERS*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
            auto sec = IMAGE_FIRST_SECTION(nt);
            for (int s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++sec)
            {
                if (!(sec->Characteristics & IMAGE_SCN_MEM_READ) || (sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
                const uint8_t* p = base + sec->VirtualAddress; size_t n = sec->Misc.VirtualSize;
                MEMORY_BASIC_INFORMATION mbi; // a section an overlay or DRM made unreadable would fault the scan
                if (!VirtualQuery(p, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))
                    || p + n > (uint8_t*)mbi.BaseAddress + mbi.RegionSize) continue;
                for (size_t k = 0; k + sizeof mark - 1 <= n; ++k)
                    if (p[k] == 'D' && !memcmp(p + k, mark, sizeof mark - 1)) return se::Narrow(path);
            }
        }
        return "";
    }

    const se::Refuse REFUSE = { { L"1.0.3.0" }, {} };
}

se::Game DS2Make()
{
    se::Game g;
    g.name = "Dark Souls II";
    g.version = [] { return std::string("1.0.3.0"); };
    g.state = GameState;
    g.rows = MakeRows();
    g.frame = { { "tick", { "*" }, Tick } };
    return g;
}

extern "C" __declspec(dllexport) int __cdecl trainer_start(const char* pipeName)
{
    static bool ready = false;
    if (!ready)
    {
        wchar_t exe[MAX_PATH]; GetModuleFileNameW(nullptr, exe, MAX_PATH);
        const wchar_t* name = wcsrchr(exe, L'\\') ? wcsrchr(exe, L'\\') + 1 : exe;
        if (_wcsicmp(name, L"DarkSoulsII.exe")) { se::Log("refused: not DarkSoulsII.exe"); return 2; }
        if (!se::VersionAllowed(se::ExeVersion(), REFUSE)) { se::Log("refused: DarkSoulsII.exe " + se::Narrow(se::ExeVersion()) + " is not 1.0.3.0"); return 2; }
        if (auto m = ModLoaded(); !m.empty())
        { se::Log("refused: the DS2 Cheat Menu is loaded (" + m + "): use its F8 menu, or remove it to use the hub"); return 2; }
        if (!g_log) g_log = _fsopen((se::ModuleDir() + "\\DS2.Module.cheats.log").c_str(), "w", _SH_DENYNO); // the mod's own log lines
        g_base = (uint8_t*)GetModuleHandleW(nullptr);
        g_forceOffline = 0; // decided below, once the game's connection can be read
        InitPostUnpackHooks(); // the mod's patterns, detours (through MinHook) and byte patches; all cheats start off
        if (!g_gameManager || !g_netBase || !g_feUpdateFn)
        { se::Log("refused: GameManager, network or FeManager::Update pattern not found (another build or another hook); the mod's detours stay idle"); return 2; }
        // As the mod's Force Offline (on by default): block the game's server lookups and take the title's offline path,
        // unless the game is online already (then the cheats stay off, see GameState).
        if (ConnectionType() > 0) InterlockedExchange(&g_online, 1);
        else { g_forceOffline = 1; HookNetOffline(); PatchTitleOffline(); }
#ifdef SE_TEST
        se::Log(achblock::Install());
#endif
        ready = true;
    }
    return se::Start(pipeName, DS2Make, ResolveFrame, REFUSE);
}
