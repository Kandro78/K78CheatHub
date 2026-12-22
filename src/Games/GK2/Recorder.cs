using System;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using GK2CheatMenu;
using HarmonyLib;
using Trainer.Core;
using UnityEngine;
using Kind = Trainer.Core.CheatKind;

namespace TrainerModule
{
    // Stands in for the mod's uGUI row helpers (Menu.cs, compiled with TRAINER): the mod's Build*Page methods call these
    // with their usual arguments, and every row becomes a row of the Trainer App. Group = the page's tab title.
    // Live values (the mod's value cells) become info rows the app re-reads, named like their row (id suffix #2).
    internal class Recorder
    {
        public readonly List<ICheat> Rows = new List<ICheat>();
        public string Group = "";
        readonly HashSet<string> ids = new HashSet<string>();
        readonly Func<string, string> loc;

        // Steppers whose highlight marks a setting but whose values come from the loaded game; stepping one at start
        // would change the game (weather forces a weather state).
        static readonly HashSet<string> GameSteppers = new HashSet<string> { "weather" };

        public Recorder(Func<string, string> loc) { this.loc = loc; }

        public void ToggleRow(RectTransform col, int row, string labelId, Func<bool> get, Action<bool> set) =>
            Add(new Row(Kind.Toggle, loc(labelId))
            {
                Run = (v, a, k) => { if (!get()) set(true); return null; },
                Stop = () => { if (get()) set(false); },
            });

        // A stepper with a highlight is a setting (its value at start = normal): a pick list of its values, found by
        // stepping through them at start. Others step through game state (time, character, teleport target): "<" and ">".
        public void SwitchRow(RectTransform col, int row, string labelId, Func<string> value, Action<int> step, Func<bool> highlight = null)
        {
            string name = loc(labelId);
            int start = 0;
            var labels = highlight != null && !GameSteppers.Contains(labelId) ? Cycle(value, step, out start) : null;
            if (labels == null)
            {
                Add(Arrows(name, new[] { "<", ">" }, value, i => step(i == 0 ? -1 : 1)));
                Add(InfoRow(name, value));
                return;
            }
            int cur = start;
            int At() { int i = labels.IndexOf(value()); return i < 0 ? cur : i; } // a Balance profile or preset moves it too
            var r = new Row(Kind.Number, name) { ReadValue = () => At() };
            r.Info.Min = 0;
            r.Info.Max = labels.Count - 1;
            r.Info.Default = r.Info.Value = start;
            r.Info.Options = new string[labels.Count];
            for (int i = 0; i < labels.Count; i++) r.Info.Options[i] = Clean(labels[i]).Replace("=", " ") + "=" + i;
            r.Run = (v, a, k) =>
            {
                int target = Math.Max(0, Math.Min(labels.Count - 1, (int)Math.Round(v)));
                step(target - At()); // wrapping or not, both ways work
                cur = target;
                return null;
            };
            r.Stop = () => r.Run(start, null, null);
            Add(r);
        }

        // All values of a stepper and the place of the one it started on. Some steppers wrap, some stop at both ends (Balance).
        // shortcut: assumes each step shows a different label (true for the mod's speed, stack and price steppers);
        // a repeated label would end the list early.
        static List<string> Cycle(Func<string> value, Action<int> step, out int start)
        {
            start = 0;
            int at = 0; // steps away from the start
            try
            {
                var labels = new List<string> { value() };
                while (at < 64)
                {
                    step(1);
                    at++;
                    string v = value();
                    if (v == labels[labels.Count - 1]) { at--; break; } // the upper end: nothing moved
                    if (v == labels[0]) return labels;
                    labels.Add(v);
                }
                if (at < 64)
                {
                    step(-at);
                    at = 0;
                    while (at > -64)
                    {
                        step(-1);
                        at--;
                        string v = value();
                        if (v == labels[0]) { at++; break; } // the lower end
                        labels.Insert(0, v);
                    }
                    if (at > -64)
                    {
                        step(-at);
                        start = -at;
                        return labels.Count > 1 ? labels : null;
                    }
                }
            }
            catch (Exception e) { Entry.Log("stepper not listed: " + e.Message); }
            try { if (at != 0) step(-at); } catch (Exception) { } // back to where it started
            return null;
        }

        public void PlusMinusRow(RectTransform col, int row, string labelText, Func<string> value, Action<int> add)
        {
            string name = Clean(labelText);
            Add(Arrows(name, new[] { "-", "+" }, value, i => add(i == 0 ? -1 : 1)));
            Add(InfoRow(name, value));
        }

        public void ActionRow(RectTransform col, int row, string labelText, Func<string> value, string buttonId, Func<string> action,
            bool confirm = false, Func<bool> enabled = null)
        {
            string verb = loc(buttonId), name = string.IsNullOrWhiteSpace(labelText) ? verb : Clean(labelText);
            var r = new Row(Kind.Action, name) { Run = (v, a, k) => Said(name, () => Enabled(enabled) ? action() : throw new InvalidOperationException("not available now")) };
            r.Info.Verbs = new[] { verb };
            if (confirm) r.Info.Tip = loc("sure"); // the app has no second click: the mod's confirm text as a hint
            Add(r);
            if (value != null) Add(InfoRow(name, value));
        }

        public Btn RedButton(RectTransform col, float x, float y, float w, string text, Action onClick)
        {
            string name = Clean(text);
            var r = new Row(Kind.Action, name) { Run = (v, a, k) => Said(name, () => { onClick(); return null; }) };
            r.Info.Verbs = new[] { name };
            Add(r);
            return null;
        }

        public void ValueRow(RectTransform col, int row, string labelText, Func<string> value) => Add(InfoRow(Clean(labelText), value));

        Row Arrows(string name, string[] verbs, Func<string> value, Action<int> press)
        {
            var r = new Row(Kind.Action, name);
            r.Info.Verbs = verbs;
            r.Run = (v, a, k) =>
            {
                int i = Verb(v, verbs.Length);
                return Said(name, () => { press(i); return name + ": " + Clean(value()); });
            };
            return r;
        }

        static Row InfoRow(string name, Func<string> value) => new Row(Kind.Info, name)
        {
            Source = _ =>
            {
                try
                {
                    string s = Clean(value());
                    return s.Length == 0 ? new string[0] : new[] { s };
                }
                catch (Exception) { return new string[0]; } // values that need a loaded save
            },
        };

        static bool Enabled(Func<bool> enabled) => enabled == null || enabled();

        public void Add(Row r)
        {
            r.Info.Group = Group;
            string id = Group + "/" + r.Info.Name, unique = id;
            for (int n = 2; !ids.Add(unique); n++) unique = id + "#" + n;
            r.Info.Id = unique;
            Rows.Add(r);
        }

        internal static int Verb(double v, int count) => ModuleCommon.Verb(v, count);

        // Like the mod's menu, a failing button is reported and stays usable (the host would mark the row broken).
        // The mod's status text is the app's message; no text: "<row>: done".
        internal static string Said(string name, Func<string> action)
        {
            string said;
            try { said = action(); }
            catch (Exception e) when (!(e is ArgumentException || e is FormatException || e is InvalidOperationException))
            {
                Entry.Log("action failed: " + e);
                throw new InvalidOperationException("failed: " + e.Message, e);
            }
            return string.IsNullOrEmpty(said) ? name + ": done" : Clean(said);
        }

        // TMP markup in the mod's texts: game font icons by name ("[wskull]"), other tags dropped.
        static readonly Regex Sprite = new Regex("<sprite name=\"?([^\">]+)\"?>"), Tag = new Regex("<[^>]+>");
        internal static string Clean(string s) => Tag.Replace(Sprite.Replace(s ?? "", "[$1]"), "").Trim();
    }
}

namespace GK2CheatMenu
{
    // The trainer's half of the mod's Menu (Menu.cs compiles only its page builders under TRAINER): the row helpers
    // record rows; Column, Close and the layout values have nothing to draw.
    internal partial class Menu
    {
        readonly TrainerModule.Recorder rec;
        public Menu(TrainerModule.Recorder rec) { this.rec = rec; }

        // The mod's pages in its tab order; Items is the trainer's own list (the mod's grid is uGUI only).
        public void BuildPages(Func<string, string> loc, Action items)
        {
            Page(loc("tab_player"), () => BuildPlayerPage(null));
            Page(loc("tab_items"), items);
            Page(loc("tab_world"), () => BuildWorldPage(null));
            Page(loc("tab_graveyard"), () => BuildGraveyardPage(null));
            Page(loc("tab_village"), () => BuildVillagePage(null));
            Page(loc("tab_balance"), () => BuildBalancePage(null));
        }

        void Page(string title, Action build) { rec.Group = title; build(); }

        private const float ColW = 0;
        private static float RowY(int row) => 0;
        private static int Mult() => 1; // Shift x10 in the mod; one step per click here
        private void Close() { } // the mod closes its window after Travel
        private RectTransform Column(RectTransform page, float x, string titleId) => null;

        private void ToggleRow(RectTransform col, int row, string labelId, Func<bool> get, Action<bool> set) => rec.ToggleRow(col, row, labelId, get, set);
        private void SwitchRow(RectTransform col, int row, string labelId, Func<string> value, Action<int> step, Func<bool> highlight = null, Action reset = null) => rec.SwitchRow(col, row, labelId, value, step, highlight);   // reset: the app has its own
        private void PlusMinusRow(RectTransform col, int row, string labelText, Func<string> value, Action<int> add) => rec.PlusMinusRow(col, row, labelText, value, add);
        private Btn RedButton(RectTransform col, float x, float y, float w, string text, Action onClick) => rec.RedButton(col, x, y, w, text, onClick);
        private void ActionRow(RectTransform col, int row, string labelText, Func<string> value, string buttonId, Func<string> action,
            bool confirm = false, Func<bool> enabled = null) => rec.ActionRow(col, row, labelText, value, buttonId, action, confirm, enabled);
        private void ValueRow(RectTransform col, int row, string labelText, Func<string> value) => rec.ValueRow(col, row, labelText, value);
    }
}
