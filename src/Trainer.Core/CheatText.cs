using System;
using System.Collections.Generic;
using System.Linq;

namespace Trainer.Core
{
    // The English texts of a cheat row as the hub shows them: the name split from its "(note)", an action's button verb
    // taken from its name, option and input-field labels. The hub translates each piece on its own
    // (Lang\Cheats\<code>\<game>.json), so a translation file's keys are exactly what Keys returns.
    public static class CheatText
    {
        // "Teleport (to the marker)" -> ("Teleport", "To the marker").
        public static (string name, string? note) SplitNote(string name)
        {
            var i = name.IndexOf(" (", StringComparison.Ordinal);
            if (i < 0 || !name.EndsWith(")", StringComparison.Ordinal) || name.Length - i <= 3) return (name, null); // "Foo ()": no note
            var note = name.Substring(i + 2, name.Length - i - 3);
            return (name.Substring(0, i), char.ToUpperInvariant(note[0]) + note.Substring(1));
        }

        // Button text for an action: "Heal fully" -> ("Heal fully", "Heal"); "Rain on/off" -> ("Rain", null), the hub's own "Toggle".
        // shortcut: derived from the cheat names, which all start with a verb or end in "on/off"; add a verb to CheatInfo if a name doesn't.
        public static (string name, string? verb) ActionText(string name) =>
            name.EndsWith(" on/off", StringComparison.Ordinal) ? (name.Substring(0, name.Length - 7), null) : (name, name.Split(' ')[0]);

        // The label shown in the row (the name without note; an action's without " on/off"), its note and its verb.
        public static (string label, string? note, string? verb) Row(CheatInfo c)
        {
            var (name, note) = SplitNote(c.Name);
            if (c.Kind == CheatKind.Toggle || c.Kind == CheatKind.Number || c.Kind == CheatKind.Info || c.Kind == CheatKind.List || c.Verbs != null)
                return (name, note, null);
            var (label, verb) = ActionText(name);
            return (label, note, verb);
        }

        public static string OptionLabel(string option) => option.Split('=')[0];

        public static IEnumerable<string> Keys(CheatInfo c)
        {
            var (label, note, verb) = Row(c);
            var keys = new List<string> { c.Group, label };
            if (note != null) keys.Add(note);
            if (verb != null) keys.Add(verb);
            if (c.Tip != null) keys.Add(c.Tip);
            if (c.Verbs != null) keys.AddRange(c.Verbs);
            if (c.Options != null) keys.AddRange(c.Options.Select(OptionLabel));
            else if (c.ArgsHint != null) keys.AddRange(ArgFields.Parse(c.ArgsHint).Select(f => f.label));
            return keys.Where(k => k.Trim().Length > 0);
        }
    }
}
