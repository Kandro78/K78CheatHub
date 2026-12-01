using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using HarmonyLib;
using Trainer.Core;
using TrainerModule;

namespace UnderrailCheats
{
    // Stands in for the mod's in-game window (CheatWindow.cs is left out of this build): MenuContent "draws" its
    // tabs into it once, and every control becomes a row of the Trainer App. Tabs become groups.
    internal class CheatWindow
    {
        public static CheatWindow Current => null; // no in-game window: "close the menu" calls do nothing
        public static void Toggle() { }
        public void Close() { }
        public void Refresh() { }

        public readonly List<Row> Rows = new List<Row>();
        readonly HashSet<string> ids = new HashSet<string>();
        string tab = "", header = "";
        Row last, info;

        public string GroupPrefix = ""; // the sandbox tab set: "Characters" would sit beside the cheats' "Character"
        public void Tab(string title) { tab = GroupPrefix + title; header = ""; last = info = null; }
        public void EndTab() => info = null;
        public void NextColumn() => info = null;
        public void Separator() => info = null;
        public void WideLabels(int pixels) { }
        public void Header(string text) { header = text; info = null; }

        // Notes and values under one header become the lines of one info row.
        public void Note(string text) => Line(() => text);
        public void Value(Func<string> text) => Line(text);

        void Line(Func<string> text)
        {
            if (info == null) info = Add(new Row(CheatKind.Info, Or(header, tab)));
            info.Lines.Add(text);
            last = info;
        }

        public void Tip(string text)
        {
            if (last == null || string.IsNullOrWhiteSpace(text)) return;
            last.Info.Tip = last.Info.Tip == null ? text : last.Info.Tip + "\n" + text;
        }

        public void Tip(Func<string> text) => Tip(Eval(text));

        public void Toggle(string text, Func<bool> get, Action<bool> set)
        {
            var r = Add(new Row(CheatKind.Toggle, text));
            r.Run = (v, a, k) => { if (!get()) set(true); return null; };
            r.Stop = () => set(false);
        }

        public void Button(string text, string buttonText, Action click) =>
            Buttons(text, new KeyValuePair<string, Action>(buttonText, click));

        public void Buttons(string text, params KeyValuePair<string, Action>[] buttons)
        {
            var r = Add(new Row(CheatKind.Action, Or(text, header)));
            r.Info.Verbs = buttons.Select(b => b.Key).ToArray();
            r.Run = (v, a, k) => Said(buttons[Verb(v, buttons.Length)].Value, buttons[(int)v].Key);
        }

        // A label that changes (e.g. "Stygian coins: 1,200"): its live text as an info line, the fixed part as the name.
        public void Buttons(Func<string> text, params KeyValuePair<string, Action>[] buttons)
        {
            string s = Eval(text);
            int colon = s.IndexOf(':');
            Line(text);
            info = null;
            Buttons(colon > 0 ? s.Substring(0, colon) : s, buttons);
        }

        // Typed numbers: one field per unit ("h", "min"), sent as "a0=1;a1=30".
        public void Numbers(string text, int[] defaults, string[] units, string buttonText, Action<int[]> click)
        {
            var r = Add(new Row(CheatKind.Action, text));
            r.Info.Verbs = new[] { buttonText };
            r.Info.ArgsHint = string.Join(";", units.Select((u, i) => (string.IsNullOrWhiteSpace(u) ? text : u) + "=a" + i));
            r.Run = (v, a, k) =>
            {
                var args = Args(a);
                var values = defaults.Select((d, i) => args.TryGetValue("a" + i, out var s)
                    ? int.TryParse(s, NumberStyles.Integer, CultureInfo.InvariantCulture, out int n) ? n : throw new ArgumentException("not a whole number: " + s)
                    : d).ToArray();
                return Said(() => click(values), buttonText + " " + string.Join(" ", values.Select((n, i) => n + " " + units[i]).ToArray()).Trim());
            };
        }

        public void TextInput(string text, Func<string> initial, int maxLength, string buttonText, Action<string> click)
        {
            var r = Add(new Row(CheatKind.Action, text));
            r.Info.Verbs = new[] { buttonText };
            r.Info.ArgsHint = text + "=s";
            r.Run = (v, a, k) =>
            {
                Args(a).TryGetValue("s", out var s);
                if (string.IsNullOrWhiteSpace(s)) throw new ArgumentException("type something first");
                if (s.Length > maxLength) s = s.Substring(0, maxLength);
                return Said(() => click(s), buttonText + ": " + s);
            };
        }

        // A pick list of every step, labelled as the mod's slider shows it; "off" is the value Reset and disconnect go back to.
        public void Slider(string text, int min, int max, int step, Func<int> get, Action<int> set, Func<int, string> format, int? off = null)
        {
            var r = Add(new Row(CheatKind.Number, text));
            r.Info.Min = min;
            r.Info.Max = max;
            r.Info.Default = off;
            r.Info.Options = Enumerable.Range(0, (max - min) / step + 1).Select(i => min + i * step)
                .Select(n => Eval(() => format(n)).Replace("=", " ") + "=" + n).ToArray();
            r.Info.Value = off ?? min;
            r.Run = (v, a, k) => { set(Math.Max(min, Math.Min(max, (int)Math.Round(v)))); return null; };
            r.Stop = () => { if (off.HasValue) set(off.Value); };
            r.ReadValue = () => get();
        }

        // A drop-down that changes a setting: a list row with a Set button.
        public ComboRow Combo(string text, IEnumerable<object> items, Func<object, string> label, Action<object> changed)
        {
            List(text, () => items.Select(o => new KeyValuePair<object, string>(o, label(o))).ToList(),
                new KeyValuePair<string, Action<object>>("Set", changed));
            return new ComboRow();
        }

        // A list read from the game when the app asks for it; each verb acts on the picked entry.
        public void List(string label, Func<List<KeyValuePair<object, string>>> source, params KeyValuePair<string, Action<object>>[] verbs)
        {
            var r = Add(new Row(CheatKind.List, label));
            r.Info.Verbs = verbs.Select(b => b.Key).ToArray();
            List<KeyValuePair<object, string>> shown = null;
            r.Source = () =>
            {
                shown = source() ?? new List<KeyValuePair<object, string>>();
                return shown.Select((kv, i) => i + "\t" + (kv.Value ?? "")).ToArray();
            };
            r.Run = (v, a, k) =>
            {
                if (k == null) throw new ArgumentException("pick an entry first");
                if (shown == null || !int.TryParse(k, out int i) || i < 0 || i >= shown.Count)
                    throw new InvalidOperationException("the list changed, pick the entry again");
                var verb = verbs[Verb(v, verbs.Length)];
                return Said(() => verb.Value(shown[i].Key), verb.Key + ": " + shown[i].Value);
            };
        }

        Row Add(Row r)
        {
            r.Info.Group = tab;
            string id = "ur-" + Slug(tab) + "-" + Slug(r.Info.Name), unique = id;
            for (int n = 2; !ids.Add(unique); n++) unique = id + "-" + n;
            r.Info.Id = unique;
            Rows.Add(r);
            last = r;
            if (r.Info.Kind != CheatKind.Info) info = null;
            return r;
        }

        static string Slug(string s) => new string((s ?? "").ToLowerInvariant().Select(c => char.IsLetterOrDigit(c) ? c : '-').ToArray()).Trim('-');
        static string Or(string a, string b) => string.IsNullOrWhiteSpace(a) ? b : a;

        static int Verb(double v, int count)
        {
            int i = (int)v;
            if (i < 0 || i >= count) throw new ArgumentException("unknown button");
            return i;
        }

        static string Eval(Func<string> f)
        {
            try { return f() ?? ""; }
            catch (Exception) { return ""; } // values that need a loaded save
        }

        // "key=value;key=value" from the app's input fields.
        static Dictionary<string, string> Args(string args) =>
            (args ?? "").Split(new[] { ';' }, StringSplitOptions.RemoveEmptyEntries)
                .Select(p => p.Split(new[] { '=' }, 2)).Where(p => p.Length == 2)
                .GroupBy(p => p[0].Trim()).ToDictionary(g => g.Key, g => g.Last()[1].Trim());

        // Runs an action; the mod's own log lines from it (e.g. "Restocked 3 merchants") are the app's message.
        static string Said(Action a, string otherwise)
        {
            var said = new List<string>();
            Log.Listener = said.Add;
            try { a(); }
            finally { Log.Listener = null; }
            return said.Count > 0 ? string.Join("; ", said.ToArray()) : otherwise;
        }
    }

    // What Combo returns: MenuContent sets the shown entry with .b(value); the app keeps its own selection.
    internal class ComboRow
    {
        public void b(object value) { }
    }

    internal class Row : ICheat, IListSource
    {
        public CheatInfo Info { get; }
        public Func<double, string, string, string> Run;
        public Action Stop;
        public Func<double> ReadValue;
        public Func<string[]> Source;
        public readonly List<Func<string>> Lines = new List<Func<string>>();

        public Row(CheatKind kind, string name) { Info = new CheatInfo { Kind = kind, Name = (name ?? "").Trim() }; }

        public void Patch(Harmony h) { }
        public string Apply(double value, string args, string key = null) => Run?.Invoke(value, args, key);
        public void Off() => Stop?.Invoke();
        public double? Read() => ReadValue == null ? (double?)null : ReadValue();

        public string[] Entries(string parentKey)
        {
            if (Source != null) return Source();
            return Lines.Select(l => { try { return l() ?? ""; } catch (Exception) { return ""; } })
                .Where(s => s.Trim().Length > 0).ToArray();
        }
    }
}
