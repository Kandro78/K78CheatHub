using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using Trainer.Core;

// Test-only, linked into the game test projects. With K78_CHEAT_TEXTS=1 (tools\dump-cheat-texts.ps1) a test that has a
// game's real rows writes their English texts (CheatText.Keys) to src\TrainerApp\Lang\Cheats\en\<game>.json: the list
// every Lang\Cheats\<code>\<game>.json must translate. Several calls for one game in one run (TWW3's modes) are merged;
// the first call of a run replaces what an earlier run wrote. <game> is the hub's GameEntry.Name.
static class CheatTexts
{
    static readonly Dictionary<string, SortedSet<string>> seen = new Dictionary<string, SortedSet<string>>();
    static readonly Dictionary<string, List<CheatInfo>> previews = new Dictionary<string, List<CheatInfo>>();

    public static void Dump(string game, IEnumerable<CheatInfo> rows)
    {
        if (Environment.GetEnvironmentVariable("K78_CHEAT_TEXTS") != "1") return;
        var rowList = rows.ToList();
        lock (seen)
        {
            if (!seen.TryGetValue(game, out var keys)) seen[game] = keys = new SortedSet<string>(StringComparer.Ordinal);
            // "N:<key>": the Hades tests' stand-in for the game's GetDisplayName, which sends the game's own (translated) name
            foreach (var k in rowList.SelectMany(CheatText.Keys).Where(k => !k.StartsWith("N:", StringComparison.Ordinal))) keys.Add(k);
            var langDir = LangDir();
            var dir = Path.Combine(langDir, "Cheats", "en");
            Directory.CreateDirectory(dir);
            var sb = new StringBuilder("[\n");
            sb.Append(string.Join(",\n", keys.Select(k => "  " + Quote(k))));
            sb.Append("\n]\n");
            File.WriteAllText(Path.Combine(dir, game + ".json"), sb.ToString(), new UTF8Encoding(false));

            if (!previews.TryGetValue(game, out var prev)) previews[game] = prev = new List<CheatInfo>();
            var have = new HashSet<string>(prev.Select(p => p.Id), StringComparer.Ordinal);
            foreach (var r in rowList)
            {
                if (r.Name.StartsWith("N:", StringComparison.Ordinal) || r.Group.StartsWith("N:", StringComparison.Ordinal) || !have.Add(r.Id)) continue;
                prev.Add(new CheatInfo
                {
                    Id = r.Id, Name = r.Name, Group = r.Group, Kind = r.Kind,
                    Min = r.Min, Max = r.Max, Default = r.Default,
                    Options = r.Options, ArgsHint = r.ArgsHint, Verbs = r.Verbs, ListParent = r.ListParent, Tip = r.Tip,
                });
            }
            var prevDir = Path.Combine(langDir, "Preview");
            Directory.CreateDirectory(prevDir);
            File.WriteAllText(Path.Combine(prevDir, game + ".json"), Protocol.Encode(new Message { Type = "hello", Game = game, Cheats = prev.ToArray() }), new UTF8Encoding(false));
        }
    }

    static string LangDir()
    {
        for (var d = new DirectoryInfo(AppContext.BaseDirectory); d != null; d = d.Parent)
            if (File.Exists(Path.Combine(d.FullName, "TrainerApp.sln"))) return Path.Combine(d.FullName, "src", "TrainerApp", "Lang");
        throw new DirectoryNotFoundException("TrainerApp.sln not found above " + AppContext.BaseDirectory);
    }

    static string Quote(string s)
    {
        var sb = new StringBuilder("\"");
        foreach (var ch in s)
            switch (ch)
            {
                case '"': sb.Append("\\\""); break;
                case '\\': sb.Append("\\\\"); break;
                case '\n': sb.Append("\\n"); break;
                case '\r': sb.Append("\\r"); break;
                case '\t': sb.Append("\\t"); break;
                default: if (ch < 0x20) sb.Append("\\u").Append(((int)ch).ToString("x4")); else sb.Append(ch); break;
            }
        return sb.Append('"').ToString();
    }
}
