using System;
using System.Linq;

namespace Trainer.Core
{
    // Entries of a list row as the module sends them: "key\tlabel", or a label alone that is its own key.
    public static class ListEntries
    {
        public static (string key, string label)[] Parse(string[] items) =>
            items.Select(s =>
            {
                var tab = s.IndexOf('\t');
                return tab < 0 ? (s, s) : (s.Substring(0, tab), s.Substring(tab + 1));
            }).ToArray();

        // Labels containing the query (any case), those starting with it first; an empty query keeps all in order.
        public static (string key, string label)[] Filter((string key, string label)[] entries, string query)
        {
            query = query.Trim();
            if (query.Length == 0) return entries;
            return entries.Where(e => e.label.IndexOf(query, StringComparison.OrdinalIgnoreCase) >= 0)
                .OrderBy(e => e.label.StartsWith(query, StringComparison.OrdinalIgnoreCase) ? 0 : 1)
                .ToArray();
        }
    }
}
