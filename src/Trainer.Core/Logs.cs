using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text.RegularExpressions;

namespace Trainer.Core
{
    public static class Logs
    {
        static readonly Regex Why = new Regex("refused|not started|not hooked|start failed|out of date|missing (symbol|export)|frame function not found|hook failed|make failed", RegexOptions.IgnoreCase);
        static readonly Regex Patch = new Regex("version|build|stamp|out of date|hooked|does not start|missing (symbol|export)|frame function not found|hook failed", RegexOptions.IgnoreCase);

        // Why a module refused this connect: the last "refused: ..." (or failed-start) line a log got at or after `since`.
        // Lines start "yyyy-MM-dd HH:mm:ss "; others are skipped. Null: no such line (or no log).
        public static string? Refusal(string logPath, DateTime since)
        {
            string[] lines;
            try
            {
                if (!File.Exists(logPath)) return null;
                using var f = new FileStream(logPath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete); // the game holds it open
                using var r = new StreamReader(f);
                lines = r.ReadToEnd().Split('\n');
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { return null; }
            foreach (var raw in lines.Reverse())
            {
                var line = raw.TrimEnd('\r');
                if (line.Length < 20 || !DateTime.TryParseExact(line.Substring(0, 19), "yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture, DateTimeStyles.None, out var t)) continue;
                if (t < since.AddSeconds(-2)) return null; // older lines belong to an earlier game run
                var text = line.Substring(20);
                if (Why.IsMatch(text)) return Regex.Replace(text, "^refused: ", "");
            }
            return null;
        }

        // A refusal that a game update explains (wrong exe version, changed code at a hook site): the hub needs an update.
        public static bool LooksLikeGameUpdate(string reason) => Patch.IsMatch(reason);

        // Zips what a bug report needs into outDir and returns the zip's path: info.txt, the bootstrap logs, the game's
        // module logs from the app folder and, for a BepInEx game, the plugin's log and BepInEx's own.
        public static string Bundle(string appDir, GameEntry game, string? gameDir, string outDir, string info, DateTime now)
        {
            var files = new List<(string path, string name)>();
            foreach (var arch in new[] { "x64", "x86" })
                files.Add((Path.Combine(appDir, arch, "bootstrap.log"), arch + "-bootstrap.log"));
            var mod = Path.Combine(appDir, "games", game.Name);
            if (Directory.Exists(mod))
                foreach (var f in Directory.GetFiles(mod, "*.log", SearchOption.AllDirectories))
                    files.Add((f, "game-" + f.Substring(mod.Length + 1).Replace(Path.DirectorySeparatorChar, '-')));
            if (gameDir != null && game.ModuleType == "bepinex")
            {
                files.Add((Path.Combine(BepInExPlugin.PluginDir(gameDir), "module.log"), "plugin-module.log"));
                files.Add((Path.Combine(gameDir, "BepInEx", "LogOutput.log"), "BepInEx-LogOutput.log"));
            }
            Directory.CreateDirectory(outDir);
            var zip = Path.Combine(outDir, $"K78CheatHub-logs-{string.Concat(game.Name.Where(char.IsLetterOrDigit))}-{now:yyyyMMdd-HHmmss}.zip");
            using (var z = ZipFile.Open(zip, ZipArchiveMode.Create))
            {
                using (var w = new StreamWriter(z.CreateEntry("info.txt").Open())) w.Write(info);
                foreach (var (path, name) in files)
                {
                    if (!File.Exists(path)) continue;
                    try
                    {
                        using var src = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                        using var dst = z.CreateEntry(name).Open();
                        src.CopyTo(dst);
                    }
                    catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { } // a locked log is left out
                }
            }
            return zip;
        }
    }
}
