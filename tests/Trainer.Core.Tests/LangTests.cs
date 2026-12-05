using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Text.Json;
using System.Text.RegularExpressions;
using Xunit;

// The hub's language files (src\TrainerApp\Lang\<code>.json) against the texts the app's source uses: every text has an
// entry in every file, no file has a stale one, and the {0} placeholders match. Reads the files, not the app.
public class LangTests
{
    static string AppDir()
    {
        for (var d = new DirectoryInfo(AppContext.BaseDirectory); d != null; d = d.Parent)
            if (File.Exists(Path.Combine(d.FullName, "TrainerApp.sln"))) return Path.Combine(d.FullName, "src", "TrainerApp");
        throw new DirectoryNotFoundException("TrainerApp.sln not found above " + AppContext.BaseDirectory);
    }

    static HashSet<string> SourceKeys()
    {
        var keys = new HashSet<string>();
        const string lit = "\"((?:[^\"\\\\]|\\\\.)*)\"";
        foreach (var f in Directory.GetFiles(AppDir(), "*.cs"))
            foreach (Match m in Regex.Matches(File.ReadAllText(f), @"L\.[TF]\((?:conn == null \? )?" + lit + "(?: : " + lit + ")?"))
                foreach (var g in m.Groups.Cast<Group>().Skip(1).Where(g => g.Success))
                    keys.Add(JsonSerializer.Deserialize<string>("\"" + g.Value + "\"")!);
        foreach (Match m in Regex.Matches(File.ReadAllText(Path.Combine(AppDir(), "MainWindow.xaml")),
                     @"\b(?:Text|Content|ToolTip|Tag|AutomationProperties\.Name)=""([^""{][^""]*)"""))
        {
            var k = WebUtility.HtmlDecode(m.Groups[1].Value).Replace(" ", "");
            if (k.Trim().Length > 0 && k != "K78" && k != "Cheat Hub") keys.Add(k);
        }
        return keys;
    }

    static string[] Holes(string s) => Regex.Matches(s, @"\{\d\}").Select(m => m.Value).OrderBy(x => x).ToArray();

    [Fact]
    public void EveryLanguageFile_CoversTheSourceTexts()
    {
        var keys = SourceKeys();
        Assert.True(keys.Count > 60, "only " + keys.Count + " texts found in the source: the scan is broken");
        var listed = Regex.Matches(File.ReadAllText(Path.Combine(AppDir(), "L.cs")), @"\(""([A-Za-z-]+)"", """).Select(m => m.Groups[1].Value).Where(c => c != "en").OrderBy(c => c).ToArray();
        var files = Directory.GetFiles(Path.Combine(AppDir(), "Lang"), "*.json");
        Assert.Equal(listed, files.Select(f => Path.GetFileNameWithoutExtension(f)!).OrderBy(c => c).ToArray());
        var problems = new List<string>();
        foreach (var f in files)
        {
            var name = Path.GetFileName(f);
            var map = JsonSerializer.Deserialize<Dictionary<string, string>>(File.ReadAllText(f))!;
            problems.AddRange(keys.Where(k => !map.ContainsKey(k)).Select(k => name + " misses: " + k));
            problems.AddRange(map.Keys.Where(k => !keys.Contains(k)).Select(k => name + " has a text the source no longer uses: " + k));
            problems.AddRange(map.Where(kv => kv.Value.Trim().Length == 0 || !Holes(kv.Key).SequenceEqual(Holes(kv.Value))).Select(kv => name + " empty or other placeholders: " + kv.Key));
        }
        Assert.True(problems.Count == 0, string.Join("\n", problems));
    }

    // Cheat texts: Lang\Cheats\en\<game>.json lists a game's English texts (written by tools\dump-cheat-texts.ps1 from the
    // offline tests); every listed language has a file per English list with exactly those keys, none empty.
    [Fact]
    public void CheatFiles_TranslateEveryEnglishList()
    {
        var root = Path.Combine(AppDir(), "Lang", "Cheats");
        var en = Directory.GetFiles(Path.Combine(root, "en"), "*.json").ToDictionary(f => Path.GetFileNameWithoutExtension(f)!,
            f => JsonSerializer.Deserialize<string[]>(File.ReadAllText(f))!.ToHashSet());
        Assert.True(en.Count > 0, "no English cheat lists in Lang\\Cheats\\en");
        var names = TrainerApp.Games.All.Select(g => g.Name).ToHashSet();
        var codes = Regex.Matches(File.ReadAllText(Path.Combine(AppDir(), "L.cs")), @"\(""([A-Za-z-]+)"", """).Select(m => m.Groups[1].Value).Where(c => c != "en").ToArray();
        var problems = en.Keys.Where(g => !names.Contains(g)).Select(g => "en\\" + g + ".json: no game of that name in Games.cs").ToList();
        problems.AddRange(Directory.GetDirectories(root).Select(Path.GetFileName).Where(d => d != "en" && !codes.Contains(d)).Select(d => d + ": not a hub language"));
        foreach (var code in codes)
            foreach (var (game, keys) in en)
            {
                var file = Path.Combine(root, code, game + ".json");
                var name = code + "\\" + game + ".json";
                if (!File.Exists(file)) { problems.Add(name + " missing"); continue; }
                var map = JsonSerializer.Deserialize<Dictionary<string, string>>(File.ReadAllText(file))!;
                problems.AddRange(keys.Where(k => !map.ContainsKey(k)).Select(k => name + " misses: " + k));
                problems.AddRange(map.Keys.Where(k => !keys.Contains(k)).Select(k => name + " has a text the game no longer sends: " + k));
                problems.AddRange(map.Where(kv => kv.Value.Trim().Length == 0 || !Holes(kv.Key).SequenceEqual(Holes(kv.Value))).Select(kv => name + " empty or other placeholders: " + kv.Key));
            }
        foreach (var file in Directory.GetFiles(root, "*.json", SearchOption.AllDirectories).Where(f => !en.ContainsKey(Path.GetFileNameWithoutExtension(f)!)))
            problems.Add(Path.GetRelativePath(root, file) + ": no English list for that game");
        Assert.True(problems.Count == 0, string.Join("\n", problems.Take(200)) + (problems.Count > 200 ? $"\n... {problems.Count} in all" : ""));
    }
}
