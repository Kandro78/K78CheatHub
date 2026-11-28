using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text.RegularExpressions;
using CheatMenu;
using HarmonyLib;
using Trainer.Core;
using Kind = Trainer.Core.CheatKind;

namespace TrainerModule
{
    // The mod's F8 menu (CheatMenuUi.ShowTab) as app rows, tab by tab in its order, with the mod's texts (Loc.T) and
    // slider steps. Ids are sts2.<Cheats field or method>. Reset all is left out: the app's Reset and Disconnect switch
    // every row off. Built at module start on the bootstrap thread: Loc.T and the row closures only, no Godot call.
    public static class Rows
    {
        public static IReadOnlyList<ICheat> All()
        {
            var rows = new List<ICheat>();
            string group = "";

            Row Add(string id, Kind kind, string key)
            {
                var r = new Row(kind, "sts2." + id, Loc.T(key), group, Loc.T(key + "_desc"));
                rows.Add(r);
                return r;
            }

            void Toggle(string id, string key, Func<bool> get, Action<bool> set)
            {
                var r = Add(id, Kind.Toggle, key);
                r.Run = (v, a, k) =>
                {
                    if (!get()) set(true);
                    if (get()) Cheats.MarkUsed(); // only Travel anywhere can refuse (no map): it retries next frame
                    return null;
                };
                r.Stop = () => { if (get()) set(false); };
            }

            // The mod's slider: a pick list of its steps, Reset and disconnect back to the vanilla value. Like the
            // mod's slider, only a step other than vanilla marks the session as cheated.
            void Number(string id, string key, float[] steps, Func<float> get, Action<float> set, float vanilla = 1f, Func<float, string>? format = null)
            {
                format ??= s => "x" + s.ToString("0.##", CultureInfo.InvariantCulture);
                var r = Add(id, Kind.Number, key);
                r.Info.Options = steps.Select(s => format(s) + "=" + s.ToString(CultureInfo.InvariantCulture)).ToArray();
                r.Info.Min = steps.Min();
                r.Info.Max = steps.Max();
                r.Info.Default = vanilla;
                r.Info.Value = vanilla;
                r.ReadValue = () => get();
                r.Run = (v, a, k) =>
                {
                    float step = steps.OrderBy(s => Math.Abs(s - v)).First();
                    set(step);
                    if (step != vanilla) Cheats.MarkUsed();
                    return null;
                };
                r.Stop = () => set(vanilla);
            }

            // The mod's buttons: one verb each; false from the mod's action is its toast text as the error.
            // The Cheats actions call MarkUsed themselves when they do something.
            void Buttons(string id, string key, params (string verb, Func<bool> act, string failKey)[] buttons)
            {
                var r = Add(id, Kind.Action, key);
                r.Info.Verbs = buttons.Select(b => b.verb).ToArray();
                r.Run = (v, a, k) =>
                {
                    var b = buttons[Verb(v, buttons.Length)];
                    if (!b.act()) throw new InvalidOperationException(Loc.T(b.failKey));
                    return r.Info.Name + ": " + b.verb;
                };
            }

            // The mod's pickers: the list is read again on each request, the key is the index into that read.
            void Picker<T>(string id, string key, string verb, Func<List<T>> all, Func<T, string> label, Func<T, bool> act, string failKey, Func<T, string>? done = null)
            {
                var r = Add(id, Kind.List, key);
                r.Info.Verbs = new[] { verb };
                var shown = new List<T>();
                r.Source = parent =>
                {
                    shown = all();
                    return shown.Select((x, i) => i + "\t" + label(x)).ToArray();
                };
                r.Run = (v, a, k) =>
                {
                    T x = Pick(shown, k);
                    if (!act(x)) throw new InvalidOperationException(Loc.T(failKey));
                    return done?.Invoke(x) ?? r.Info.Name + ": " + label(x);
                };
            }

            string Title(Func<MegaCrit.Sts2.Core.Localization.LocString?> title, Func<MegaCrit.Sts2.Core.Localization.LocString?> desc)
            {
                string t = Clean(Cheats.SafeText(title())), d = Clean(Cheats.SafeText(desc()));
                return d.Length == 0 ? t : t + "  ·  " + d;
            }

            string Added(string name) => string.Format(Loc.T("added"), name);
            string choose = Loc.T("btn_choose"), go = Loc.T("btn_go");

            group = Loc.T("tab_player"); // the mod's status line on top, as under its menu
            var status = Add("status", Kind.Info, "status");
            status.Info.Name = "Status";
            status.Source = parent =>
            {
                var me = Cheats.Me;
                return new[]
                {
                    me == null ? Loc.T("status_no_run")
                        : string.Format(Loc.T("status"), me.Gold, me.Creature.CurrentHp, me.Creature.MaxHp, me.MaxEnergy, me.MaxPotionCount),
                };
            };

            Toggle("unlimitedHp", "unlimited_hp", () => Cheats.UnlimitedHp, v => Cheats.UnlimitedHp = v);
            Toggle("unlimitedBlock", "unlimited_block", () => Cheats.UnlimitedBlock, v => Cheats.UnlimitedBlock = v);
            Toggle("unlimitedEnergy", "unlimited_energy", () => Cheats.UnlimitedEnergy, v => Cheats.UnlimitedEnergy = v);
            Toggle("unlimitedStars", "unlimited_stars", () => Cheats.UnlimitedStars, v => Cheats.UnlimitedStars = v);
            Number("damageTakenMultiplier", "damage_taken", new[] { 0f, 0.1f, 0.25f, 0.5f, 0.75f, 1f, 1.5f, 2f }, () => Cheats.DamageTakenMultiplier, v => Cheats.DamageTakenMultiplier = v);
            // "+" first on the +/- rows: an app hotkey on an action row runs verb 0.
            Buttons("addMaxHp", "max_hp", ("+10", () => Cheats.AddMaxHp(10), "need_run"), ("-10", () => Cheats.AddMaxHp(-10), "need_run"));
            Buttons("addMaxEnergy", "max_energy", ("+1", () => Cheats.AddMaxEnergy(1), "need_run"), ("-1", () => Cheats.AddMaxEnergy(-1), "need_run"));
            Buttons("fullHeal", "full_heal", (Loc.T("btn_heal"), Cheats.FullHeal, "need_run"));

            group = Loc.T("tab_combat");
            Number("extraDraw", "extra_draw", new[] { 0f, 1f, 2f, 3f, 5f }, () => Cheats.ExtraDraw, v => Cheats.ExtraDraw = v, 0f, v => "+" + v.ToString("0", CultureInfo.InvariantCulture));
            Buttons("addStrength", "strength", ("+1", () => Cheats.AddStrength(1), "need_combat"), ("+5", () => Cheats.AddStrength(5), "need_combat"), ("-1", () => Cheats.AddStrength(-1), "need_combat"));
            Buttons("addDexterity", "dexterity", ("+1", () => Cheats.AddDexterity(1), "need_combat"), ("+5", () => Cheats.AddDexterity(5), "need_combat"), ("-1", () => Cheats.AddDexterity(-1), "need_combat"));
            Buttons("cleanse", "cleanse", (Loc.T("btn_cleanse"), Cheats.Cleanse, "need_debuff"));
            Buttons("addOrbSlots", "orb_slots", ("+1", () => Cheats.AddOrbSlots(1), "need_orb_range"), ("-1", () => Cheats.AddOrbSlots(-1), "need_orb_range"));
            Toggle("unlimitedOstyHp", "osty_hp", () => Cheats.UnlimitedOstyHp, v => Cheats.UnlimitedOstyHp = v);

            group = Loc.T("tab_deck");
            Buttons("addCardToDeck", "add_card", (Loc.T("btn_class"), () => Cheats.AddCardToDeck(false), "need_run"), (Loc.T("btn_all"), () => Cheats.AddCardToDeck(true), "need_run"));
            Buttons("removeCardFromDeck", "remove_card", (choose, Cheats.RemoveCardFromDeck, "need_removable"));
            Buttons("upgradeCardInDeck", "upgrade_card", (choose, Cheats.UpgradeCardInDeck, "need_upgradable"));
            Buttons("upgradeWholeDeck", "upgrade_all", (Loc.T("btn_upgrade"), Cheats.UpgradeWholeDeck, "need_upgradable"));
            Picker("enchantCard", "enchant_card", choose, Cheats.AllEnchantments, e => Title(() => e.Title, () => e.DynamicDescription), Cheats.EnchantCard, "need_enchantable");

            group = Loc.T("tab_inventory");
            Buttons("addGold", "gold", ("+100", () => Cheats.AddGold(100), "need_run"), ("+1000", () => Cheats.AddGold(1000), "need_run"));
            Number("goldMultiplier", "gold_multiplier", new[] { 0.5f, 1f, 1.5f, 2f, 3f, 5f, 10f }, () => Cheats.GoldMultiplier, v => Cheats.GoldMultiplier = v);
            Toggle("freeShopping", "free_shopping", () => Cheats.FreeShopping, v => Cheats.FreeShopping = v);
            Buttons("addPotionSlots", "potion_slots", ("+1", () => Cheats.AddPotionSlots(1), "need_run"), ("-1", () => Cheats.AddPotionSlots(-1), "need_slot"));
            Buttons("fillPotions", "fill_potions", (Loc.T("btn_fill"), Cheats.FillPotions, "need_open_slot"));
            Picker("addPotion", "add_potion", choose, Cheats.AllPotions, p => Title(() => p.Title, () => p.DynamicDescription), Cheats.AddPotion, "need_open_slot", p => Added(Clean(Cheats.SafeText(p.Title))));
            Picker("addRelic", "add_relic", choose, Cheats.AllRelics, x => Title(() => x.Title, () => x.DynamicDescription),
                Cheats.AddRelic, "have_relic", x => Added(Clean(Cheats.SafeText(x.Title))));

            group = Loc.T("tab_rewards");
            Toggle("alwaysPotionReward", "potion_reward", () => Cheats.AlwaysPotionReward, v => Cheats.AlwaysPotionReward = v);
            Toggle("upgradedCardRewards", "upgraded_cards", () => Cheats.UpgradedCardRewards, v => Cheats.UpgradedCardRewards = v);
            Toggle("rareCardRewards", "rare_cards", () => Cheats.RareCardRewards, v => Cheats.RareCardRewards = v);
            Number("cardRewardChoices", "card_choices", new[] { 3f, 4f, 5f }, () => Cheats.CardRewardChoices, v => Cheats.CardRewardChoices = v, 3f, v => v.ToString("0", CultureInfo.InvariantCulture));
            Toggle("unknownIsTreasure", "unknown_treasure", () => Cheats.UnknownIsTreasure, v => Cheats.UnknownIsTreasure = v);
            Toggle("unlimitedCardRemoval", "card_removal", () => Cheats.UnlimitedCardRemoval, v => Cheats.UnlimitedCardRemoval = v);
            Toggle("allRestSiteOptions", "rest_site", () => Cheats.AllRestSiteOptions, v => Cheats.AllRestSiteOptions = v);

            group = Loc.T("tab_enemies");
            Toggle("freezeEnemies", "freeze_enemies", () => Cheats.FreezeEnemies, v => Cheats.FreezeEnemies = v);
            Toggle("oneHitKills", "one_hit_kills", () => Cheats.OneHitKills, v => Cheats.OneHitKills = v);
            Number("damageDealtMultiplier", "damage_dealt", new[] { 0.5f, 1f, 1.5f, 2f, 3f, 5f, 10f }, () => Cheats.DamageDealtMultiplier, v => Cheats.DamageDealtMultiplier = v);
            Buttons("killAllEnemies", "kill_all", (Loc.T("btn_kill"), Cheats.KillAllEnemies, "need_combat"));

            group = Loc.T("tab_game");
            Number("gameSpeed", "game_speed", new[] { 0.5f, 0.75f, 1f, 1.5f, 2f, 3f, 4f }, () => Cheats.GameSpeed, v => Cheats.GameSpeed = v);
            Number("scoreMultiplier", "score_multiplier", new[] { 1f, 2f, 5f, 10f, 100f }, () => Cheats.ScoreMultiplier, v => Cheats.ScoreMultiplier = v);
            Toggle("travelAnywhere", "travel", () => Cheats.TravelAnywhere, v => Cheats.SetTravelAnywhere(v));
            Buttons("nextAct", "next_act", (go, Cheats.NextAct, "need_next_act"));
            Buttons("goToBoss", "go_boss", (go, Cheats.GoToBoss, "need_map"));
            // The mod's two-step picker: an Ancient (with a random blessing), then one of its blessings.
            Picker("openAncient", "ancient", Loc.T("blessing_random"), Cheats.AllAncients, a => Clean(Cheats.SafeText(a.Title)),
                a => Cheats.Me != null && !Cheats.InCombat && Cheats.OpenAncient(a, null), "need_map");
            var blessing = Add("openAncientBlessing", Kind.List, "ancient");
            blessing.Info.Name = Loc.T("pick_blessing");
            blessing.Info.ListParent = "sts2.openAncient";
            blessing.Info.Verbs = new[] { choose };
            blessing.Source = parent =>
            {
                if (parent == null) return new string[0];
                var ancient = Pick(Cheats.AllAncients(), parent);
                return Cheats.AncientBlessings(ancient).Select(b => parent + "|" + b.key + "\t" + Clean(b.title) + (b.desc.Length > 0 ? "  ·  " + Clean(b.desc) : "")).ToArray();
            };
            blessing.Run = (v, a, k) =>
            {
                int bar = (k ?? "").IndexOf('|');
                if (bar < 0) throw new ArgumentException("pick a blessing first");
                var ancient = Pick(Cheats.AllAncients(), k!.Substring(0, bar));
                if (Cheats.Me == null || Cheats.InCombat || !Cheats.OpenAncient(ancient, k.Substring(bar + 1)))
                    throw new InvalidOperationException(Loc.T("need_map"));
                return blessing.Info.Name + ": " + Clean(Cheats.SafeText(ancient.Title));
            };
            // The mod asks for a second press within 4 s (its Confirmed): so does the app, hotkeys included.
            DateTime confirmUntil = DateTime.MinValue;
            Buttons("unlockEverything", "unlock_all", (Loc.T("btn_unlock"), () =>
            {
                if (DateTime.UtcNow > confirmUntil)
                {
                    confirmUntil = DateTime.UtcNow.AddSeconds(4);
                    throw new InvalidOperationException(Loc.T("confirm"));
                }
                confirmUntil = DateTime.MinValue;
                return Cheats.UnlockEverything();
            }, "need_run"));

            return rows;
        }

        static readonly Regex Tags = new Regex(@"\[[^\]]*\]", RegexOptions.Compiled);

        // As the mod's picker: BBCode tags and line breaks out
        static string Clean(string text) => Tags.Replace(text, "").Replace("\n", " ").Trim();

        static int Verb(double v, int count)
        {
            int i = (int)v;
            if (i < 0 || i >= count) throw new ArgumentException("unknown button");
            return i;
        }

        static T Pick<T>(List<T> list, string? key)
        {
            if (key == null) throw new ArgumentException("pick an entry first");
            if (!int.TryParse(key, NumberStyles.Integer, CultureInfo.InvariantCulture, out int i) || i < 0 || i >= list.Count)
                throw new InvalidOperationException("the list changed, pick the entry again");
            return list[i];
        }
    }

    internal sealed class Row : ICheat, IListSource
    {
        public CheatInfo Info { get; }
        public Func<double, string?, string?, string?>? Run;
        public Action? Stop;
        public Func<double?>? ReadValue;
        public Func<string?, string[]>? Source;

        public Row(Kind kind, string id, string name, string group, string tip)
        {
            Info = new CheatInfo { Id = id, Kind = kind, Name = name, Group = group, Tip = tip.EndsWith("_desc") ? null : tip };
        }

        public void Patch(Harmony h) { } // the mod's [HarmonyPatch] classes are patched once, class by class, in Entry.Build
        public string? Apply(double value, string? args, string? key = null) => Run?.Invoke(value, args, key);
        public void Off() => Stop?.Invoke();
        public double? Read() => ReadValue?.Invoke();
        public string[] Entries(string? parentKey) => Source?.Invoke(parentKey) ?? new string[0];
    }
}
