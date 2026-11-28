using System;
using System.Linq;
using System.Text.RegularExpressions;

namespace Trainer.Core
{
    // Item search for the app's spawn field; names come from the module's hello (index = item ID).
    public static class ItemPick
    {
        public static string Label(string name, int id) => $"{name} ({id})";

        // "Name (id)" from the list, a bare ID, or a full name in any case; null if none fits.
        public static int? Resolve(string text, string?[] names)
        {
            text = text.Trim();
            var m = Regex.Match(text, @"\((\d+)\)$");
            if (m.Success || int.TryParse(text, out _))
            {
                if (!int.TryParse(m.Success ? m.Groups[1].Value : text, out var id)) return null; // too many digits
                return id > 0 && id < names.Length && !string.IsNullOrEmpty(names[id]) ? id : (int?)null;
            }
            for (int i = 1; i < names.Length; i++)
                if (string.Equals(names[i], text, StringComparison.OrdinalIgnoreCase) && text.Length > 0) return i;
            return null;
        }

        // Names containing the query (any case), those starting with it first, at most max.
        public static string[] Matches(string query, string?[] names, int max)
        {
            query = query.Trim();
            if (query.Length == 0) return new string[0];
            return names.Select((n, id) => (n, id))
                .Where(x => x.id > 0 && !string.IsNullOrEmpty(x.n) && x.n!.IndexOf(query, StringComparison.OrdinalIgnoreCase) >= 0)
                .OrderBy(x => x.n!.StartsWith(query, StringComparison.OrdinalIgnoreCase) ? 0 : 1).ThenBy(x => x.n, StringComparer.OrdinalIgnoreCase)
                .Take(max).Select(x => Label(x.n!, x.id)).ToArray();
        }
    }
}
