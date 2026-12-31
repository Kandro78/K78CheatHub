using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using BannerlordCheatMenu;
using TaleWorlds.CampaignSystem;
using HarmonyLib;
using Trainer.Core;
using Kind = Trainer.Core.CheatKind;
using ModKind = BannerlordCheatMenu.CheatKind;

namespace TrainerModule
{
    // Stands in for the mod's Gauntlet menu (CheatMenuVM is left out of this build): every row of CheatCatalog.Build()
    // becomes a row of the Trainer App. Tabs become groups; a header goes on the first line of its rows' tooltips.
    internal static class Recorder
    {
        public const string Hint = "load a save first"; // the Host's NotRunningHint

        public static List<ICheat> Rows(IEnumerable<CheatTab> tabs)
        {
            var rows = new List<ICheat>();
            var ids = new HashSet<string>();
            foreach (var tab in tabs)
            {
                if (tab.IsBrowser) { Add(rows, ids, tab.Name, Entry.ItemRow()); continue; }
                string header = null;
                ICheatPicker searched = null;
                foreach (var e in tab.Entries)
                {
                    if (e.Kind == ModKind.Header) { header = e.Name; continue; }
                    // The app's filter box replaces the search box, so its picker row right below would only repeat it
                    if (e.Kind == ModKind.Picker && e.Picker == searched) { searched = null; continue; }
                    searched = e.Kind == ModKind.Search ? e.Picker : null;
                    var r = Row(e);
                    r.Tip = string.Join("\n", new[] { header, e.Description }.Where(s => !string.IsNullOrWhiteSpace(s)).ToArray());
                    r.Info.Tip = r.Tip;
                    Add(rows, ids, tab.Name, r);
                    if (e.Kind == ModKind.Buttons && e.Info != null) Add(rows, ids, tab.Name, InfoRow(e));
                }
            }
            return rows;
        }

        static void Add(List<ICheat> rows, HashSet<string> ids, string tab, Row r)
        {
            r.Info.Group = tab;
            string id = tab + "/" + r.Info.Name, unique = id;
            for (int n = 2; !ids.Add(unique); n++) unique = id + "#" + n;
            r.Info.Id = unique;
            rows.Add(r);
        }

        static Row Row(CheatEntry e)
        {
            switch (e.Kind)
            {
                case ModKind.Toggle:
                    return new Row(Kind.Toggle, e.Name)
                    {
                        Run = (v, a, k) => { if (!e.GetToggle()) e.SetToggle(true); return null; },
                        Stop = () => { if (e.GetToggle()) e.SetToggle(false); },
                    };
                case ModKind.Slider: return Slider(e);
                case ModKind.Buttons: return Buttons(e);
                case ModKind.Number: return Number(e);
                default: return Picker(e);
            }
        }

        // A pick list of every step, labelled as the mod's slider shows it; the value at start (the setting's default,
        // as the module never loads the mod's settings file) is what Reset and disconnect go back to.
        static Row Slider(CheatEntry e)
        {
            float off = e.GetValue(), step = e.Step > 0f ? e.Step : 1f;
            int count = (int)Math.Round((e.Max - e.Min) / step) + 1;
            var r = new Row(Kind.Number, e.Name) { Stop = () => e.SetValue(off), ReadValue = () => e.GetValue() };
            r.Info.Min = e.Min;
            r.Info.Max = e.Max;
            r.Info.Default = off;
            r.Info.Value = off;
            r.Info.Options = Enumerable.Range(0, count).Select(i => e.Min + i * step)
                .Select(v => (e.FormatValue?.Invoke(v) ?? v.ToString("0.#", CultureInfo.InvariantCulture)).Replace("=", " ") + "=" + v.ToString(CultureInfo.InvariantCulture))
                .ToArray();
            r.Run = (v, a, k) =>
            {
                float snapped = e.Min + (float)Math.Round((v - e.Min) / step) * step;
                e.SetValue(Math.Max(e.Min, Math.Min(e.Max, snapped)));
                return null;
            };
            return r;
        }

        // A typed number the button row below it uses
        static Row Number(CheatEntry e)
        {
            var r = new Row(Kind.Number, e.Name);
            r.Info.Min = 1;
            r.Info.Max = e.Max;
            r.Info.Default = r.Info.Value = CustomAmount.Parse(e.GetText());
            r.Run = (v, a, k) => { e.SetText(((long)v).ToString(CultureInfo.InvariantCulture)); return null; };
            return r;
        }

        static Row Buttons(CheatEntry e)
        {
            var buttons = e.Buttons ?? new List<CheatButton>();
            var r = new Row(Kind.Action, e.Name);
            r.Info.Verbs = buttons.Select(b => b.Label).ToArray();
            r.Run = (v, a, k) =>
            {
                var b = buttons[Verb(v, buttons.Count)];
                Available(e);
                return Said(b.Action) ?? e.Name + ": " + b.Label;
            };
            return r;
        }

        // The mod's info line next to the buttons ("12,345", "Tier 3"): an info row the app re-reads every 2 s.
        static Row InfoRow(CheatEntry e) => new Row(Kind.Info, e.Name)
        {
            Source = _ =>
            {
                try
                {
                    if (e.IsAvailable != null && !e.IsAvailable()) return new string[0];
                    string info = e.Info();
                    return string.IsNullOrWhiteSpace(info) ? new string[0] : new[] { info };
                }
                catch (Exception) { return new string[0]; } // values that need a loaded save
            },
        };

        // A "< choice >" row or a search box: a list of the picker's choices (search cleared, the app filters);
        // Pick makes the entry the picker's choice for the button rows below it.
        static Row Picker(CheatEntry e)
        {
            var r = new Row(Kind.List, e.Name);
            r.Info.Verbs = new[] { "Pick" };
            IList shown = null;
            r.Source = _ =>
            {
                if (e.IsAvailable != null && !e.IsAvailable()) return new string[0];
                e.Picker.Search = "";
                shown = Choices(e.Picker);
                return shown.Cast<object>().Select((c, i) => i + "\t" + Label(e.Picker, c)).ToArray();
            };
            r.Run = (v, a, k) =>
            {
                Available(e);
                if (k == null) throw new ArgumentException("pick an entry first");
                if (shown == null || !int.TryParse(k, out int i) || i < 0 || i >= shown.Count)
                    throw new InvalidOperationException("the list changed, pick the entry again");
                Traverse.Create(e.Picker).Field(ChosenField(e.Picker)).SetValue(shown[i]);
                return e.Name + ": " + Label(e.Picker, shown[i]);
            };
            return r;
        }

        // BoostPicker is a class of its own in the mod: no Choices() and no label, and null means All.
        static IList Choices(ICheatPicker p) => p is BoostPicker
            ? new Hero[] { null }.Concat(CheatActions.ClanMembers()).ToList()
            : Traverse.Create(p).Method("Choices").GetValue<IList>();

        static object Label(ICheatPicker p, object choice) => p is BoostPicker
            ? ((Hero)choice)?.Name.ToString() ?? Loc.T("{=bcm_btn_perks_all}All")
            : Traverse.Create(p).Field("_label").GetValue<Delegate>().DynamicInvoke(choice);

        internal static string ChosenField(ICheatPicker p) => p is BoostPicker ? "_target" : "_selected";

        static void Available(CheatEntry e)
        {
            if (e.IsAvailable != null && !e.IsAvailable()) throw new InvalidOperationException(Hint);
        }

        internal static int Verb(double v, int count) => ModuleCommon.Verb(v, count);

        // Like the mod's menu, a failing button is reported and stays usable (the host would mark the row broken).
        internal static string Said(Func<string> action)
        {
            try { return action(); }
            catch (Exception e) when (!(e is ArgumentException || e is FormatException || e is InvalidOperationException))
            {
                CheatLog.Write("action failed: " + e);
                throw new InvalidOperationException("failed: " + e.Message, e);
            }
        }
    }
}
