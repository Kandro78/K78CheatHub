using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using HarmonyLib;
using Trainer.Core;
using Kind = Trainer.Core.CheatKind;

namespace TrainerModule
{
    // Stands in for the mod's IMGUI row helpers (Menu.cs, compiled with TRAINER): the mod's Draw* tab methods call
    // these once at module start, with English texts, getters, setters and click actions, and every row becomes a row
    // of the Trainer App. Group = the tab title. Live texts become info rows the app re-reads, named like the row
    // above them (id suffix #2).
    internal class Recorder
    {
        public readonly List<ICheat> Rows = new List<ICheat>();
        public string Group = "";
        readonly HashSet<string> ids = new HashSet<string>();
        readonly Func<string, string> loc;
        readonly Func<string> take; // the mod's message line, cleared by each read
        Func<bool> require; // the mod's GUI.enabled for the rows that follow
        string section = "", label = "";

        public Recorder(Func<string, string> loc, Func<string> take = null) { this.loc = loc; this.take = take; }

        public void Section(string title) => section = loc(title);
        public void Enable(Func<bool> when) => require = when;
        public void Label(string text) => label = loc(text); // the heading of the grid that follows

        // A dim line under a row: the row's tooltip
        public void Note(string text)
        {
            var info = Rows.LastOrDefault(r => r.Info.Kind != Kind.Info)?.Info;
            if (info != null) info.Tip = string.IsNullOrEmpty(info.Tip) ? loc(text) : info.Tip + " " + loc(text);
        }

        // A line shown only while when() holds
        public void NoteIf(Func<bool> when, string text)
        {
            if (Rows.Count > 0) Add(Info(Rows[Rows.Count - 1].Info.Name, () => when() ? loc(text) : ""));
        }

        public void Toggle(Func<bool> get, Action<bool> set, string label, string hint) =>
            Add(new Row(Kind.Toggle, loc(label))
            {
                Run = (v, a, k) => { if (!get()) set(true); return null; },
                Stop = () => { if (get()) set(false); },
            }).Info.Tip = loc(hint);

        // The mod's step buttons as a pick list labelled as the mod shows them ("x1.5", "Frozen"); the value at start is
        // the Reset and disconnect value.
        public void Steps(string label, Func<float> get, Action<float> set, float[] steps, string zeroName = null)
        {
            float off = get();
            var r = new Row(Kind.Number, loc(label)) { ReadValue = () => get() };
            r.Info.Options = steps.Select(s => (s == 0f && zeroName != null ? loc(zeroName) : "x" + s.ToString("0.##")).Replace("=", " ")
                + "=" + s.ToString(CultureInfo.InvariantCulture)).ToArray();
            r.Info.Min = steps.Min();
            r.Info.Max = steps.Max();
            r.Info.Default = off;
            r.Info.Value = off;
            r.Run = (v, a, k) =>
            {
                float target = steps.OrderBy(s => Math.Abs(s - v)).First(); // the mod only ever sets one of its steps
                if (get() != target) set(target);
                return null;
            };
            r.Stop = () => { if (get() != off) set(off); };
            Add(r);
        }

        public void ActionButton(string label, Action action)
        {
            string name = loc(label);
            var req = require;
            var r = new Row(Kind.Action, name) { Run = (v, a, k) => Do(name, req, action) };
            r.Info.Verbs = new[] { name };
            Add(r);
        }

        // One of several settings (the highlighted cell): a pick list of the cells, index 0 at start.
        public void Choice(string[] names, Func<int> get, Action<int> set)
        {
            int off = get();
            var r = new Row(Kind.Number, label) { ReadValue = () => get() };
            r.Info.Options = names.Select((n, i) => loc(n).Replace("=", " ") + "=" + i).ToArray();
            r.Info.Max = names.Length - 1;
            r.Info.Default = off;
            r.Info.Value = off;
            r.Run = (v, a, k) =>
            {
                int target = Math.Max(0, Math.Min(names.Length - 1, (int)Math.Round(v)));
                if (get() != target) set(target);
                return null;
            };
            r.Stop = () => { if (get() != off) set(off); };
            Add(r);
        }

        // A button per cell
        public void Grid(string[] names, Action<int> click)
        {
            string name = label;
            var req = require;
            var r = new Row(Kind.Action, name);
            r.Info.Verbs = names.Select(loc).ToArray();
            r.Run = (v, a, k) => { int i = Verb(v, names.Length); return Do(name, req, () => click(i)); };
            Add(r);
        }

        // Cells 1 to count(), whose count is only known in a run: a number field
        public void NumberGrid(Func<int> count, Action<int> click)
        {
            string name = label;
            var req = require;
            var r = new Row(Kind.Action, name);
            r.Info.ArgsHint = name + "=n";
            r.Run = (v, a, k) =>
            {
                if (req != null && !req()) throw new InvalidOperationException("not available now");
                int n = Int(a, "n"), max = count();
                if (n < 1 || n > max) throw new ArgumentException("1 to " + max);
                return Do(name, null, () => click(n - 1));
            };
            Add(r);
        }

        // A text with a plus and a minus button, each greyed out on its own: named after the section
        public void CountRow(Func<string> text, string plus, Func<bool> canPlus, Action onPlus, string minus, Func<bool> canMinus, Action onMinus)
        {
            string name = section;
            var r = new Row(Kind.Action, name);
            r.Info.Verbs = new[] { loc(plus), loc(minus) };
            r.Run = (v, a, k) => Verb(v, 2) == 0 ? Do(name, canPlus, onPlus) : Do(name, canMinus, onMinus);
            Add(r);
            Add(Info(name, text));
        }

        // The mod's text field and Set button
        public void SetRow(string label, Action<int> set)
        {
            string name = loc(label);
            var req = require;
            var r = new Row(Kind.Action, name);
            r.Info.Verbs = new[] { loc("Set") };
            r.Info.ArgsHint = name + "=v";
            r.Run = (v, a, k) => { int n = Int(a, "v"); return Do(name, req, () => set(n)); };
            Add(r);
        }

        // Set, +100, +1000
        public void CurrencyRow(string label, Action<int> set, Action<int> add)
        {
            string name = loc(label);
            var req = require;
            var r = new Row(Kind.Action, name);
            r.Info.Verbs = new[] { loc("Set"), "+100", "+1000" };
            r.Info.ArgsHint = name + "=v";
            r.Run = (v, a, k) =>
            {
                int i = Verb(v, 3);
                if (i == 0) { int n = Int(a, "v"); return Do(name, req, () => set(n)); }
                return Do(name, req, () => add(i == 1 ? 100 : 1000));
            };
            Add(r);
        }

        public static Row Info(string name, Func<string> value) => new Row(Kind.Info, name)
        {
            Source = () =>
            {
                try
                {
                    string s = value()?.Trim() ?? "";
                    return s.Length == 0 ? new string[0] : new[] { s };
                }
                catch (Exception) { return new string[0]; } // values that need a loaded save
            },
        };

        public Row Add(Row r)
        {
            r.Info.Group = Group;
            string id = Group + "/" + r.Info.Name, unique = id;
            for (int n = 2; !ids.Add(unique); n++) unique = id + "#" + n;
            r.Info.Id = unique;
            Rows.Add(r);
            return r;
        }

        string Do(string name, Func<bool> req, Action action) => Said(name, req, action, take);

        // Like the mod's menu: a greyed-out button answers 'not available now'; a failing one is reported and stays usable
        // (the host would mark the row broken). The mod's message line is the app's message; none: "<row>: done".
        internal static string Said(string name, Func<bool> req, Action action, Func<string> take)
        {
            if (req != null && !req()) throw new InvalidOperationException("not available now");
            take?.Invoke();
            try { action(); }
            catch (Exception e) when (!(e is ArgumentException || e is FormatException || e is InvalidOperationException))
            {
                Entry.Log("action failed: " + e);
                throw new InvalidOperationException("failed: " + e.Message, e);
            }
            string said = take?.Invoke();
            return string.IsNullOrEmpty(said) ? name + ": done" : said;
        }

        internal static int Verb(double v, int count)
        {
            int i = (int)v;
            if (i < 0 || i >= count) throw new ArgumentException("unknown button");
            return i;
        }

        // Input fields arrive as "key=value;key=value"
        internal static int Int(string args, string key)
        {
            foreach (var f in (args ?? "").Split(';'))
            {
                int eq = f.IndexOf('=');
                if (eq > 0 && f.Substring(0, eq).Trim() == key)
                    return int.TryParse(f.Substring(eq + 1).Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture, out int n)
                        ? n : throw new ArgumentException("not a whole number: " + f.Substring(eq + 1).Trim());
            }
            throw new ArgumentException("type a number first");
        }
    }

    internal class Row : ICheat, IListSource
    {
        public CheatInfo Info { get; }
        public Func<double, string, string, string> Run;
        public Action Stop;
        public Func<double?> ReadValue;
        public Func<string[]> Source;

        public Row(Kind kind, string name) { Info = new CheatInfo { Kind = kind, Name = (name ?? "").Trim() }; }

        public void Patch(Harmony h) { }
        public string Apply(double value, string args, string key = null) => Run?.Invoke(value, args, key);
        public void Off() => Stop?.Invoke();
        public double? Read() => ReadValue?.Invoke();
        public string[] Entries(string parentKey) => Source?.Invoke() ?? new string[0];
    }
}

namespace MagicraftCheatMenu
{
    // The trainer's half of the mod's Menu (Menu.cs compiles only its tab methods under TRAINER): the row helpers
    // record rows; layout helpers (Space, BeginRow, EndRow) have nothing to draw.
    internal partial class Menu
    {
        readonly TrainerModule.Recorder rec;
        public Menu(TrainerModule.Recorder rec) { this.rec = rec; }

        // The mod's tabs in its order; Items is the trainer's own list (the mod's item browser is IMGUI only).
        // The mod's status line (stage, coins, keys, currencies) is an info row at the top of Player.
        public void BuildPages(Func<string, string> loc, Action items)
        {
            Page(loc("Player"), () => { rec.Add(TrainerModule.Recorder.Info(loc("Status"), StatusText)); DrawPlayer(); });
            Page(loc("Combat"), DrawCombat);
            Page(loc("World"), DrawWorld);
            Page(loc("Items"), items);
            Page(loc("Resources"), DrawResources);
        }

        void Page(string title, Action build)
        {
            rec.Group = title;
            rec.Enable(null);
            build();
        }

        private void Section(string title) => rec.Section(title);
        private void Enable(Func<bool> when) => rec.Enable(when);
        private void Space(float pixels) { }
        private void BeginRow() { }
        private void EndRow() { }
        private void Label(string text) => rec.Label(text);
        private void Note(string text) => rec.Note(text);
        private void NoteIf(Func<bool> when, string text) => rec.NoteIf(when, text);
        private void Toggle(Func<bool> get, Action<bool> set, string label, string hint) => rec.Toggle(get, set, label, hint);
        private void Steps(string label, Func<float> get, Action<float> set, float[] steps, string zeroName = null) => rec.Steps(label, get, set, steps, zeroName);
        private void ActionButton(string label, Action action) => rec.ActionButton(label, action);
        private void Choice(string[] names, int columns, Func<int> get, Action<int> set) => rec.Choice(names, get, set);
        private void Grid(string[] names, int columns, Action<int> click) => rec.Grid(names, click);
        private void NumberGrid(Func<int> count, int columns, Action<int> click) => rec.NumberGrid(count, click);
        private void CountRow(Func<string> text, string plus, Func<bool> canPlus, Action onPlus, string minus, Func<bool> canMinus, Action onMinus) =>
            rec.CountRow(text, plus, canPlus, onPlus, minus, canMinus, onMinus);
        private void SetRow(string label, ref string field, Action<int> set) => rec.SetRow(label, set); // the app's input field replaces the mod's
        private void CurrencyRow(Cheats.Currency c, string label, int index) =>
            rec.CurrencyRow(label, v => Cheats.SetCurrency(c, v), n => Cheats.AddCurrency(c, n));
    }
}
