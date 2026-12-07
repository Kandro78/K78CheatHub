using System;
using System.IO;
using System.Linq;

namespace Trainer.Core
{
    // Route "bepinex" (the IL2CPP games): the player's own BepInEx 6 loads the hub's module as a plugin at game start, on
    // BepInEx's runtime and interop assemblies; the app ships only the module and Trainer.Core and copies them in.
    public static class BepInExPlugin
    {
        public const string Folder = "K78CheatHub";
        const string OldFolder = "Kandro78CheatHub"; // name up to 1.0.4: removed on install, or BepInEx would load both copies
        public const string BepInExBuild = "BepInEx 6.0.0-be.790 (Unity IL2CPP x64)"; // what the modules are built against

        public static string PluginDir(string gameDir) => Path.Combine(gameDir, "BepInEx", "plugins", Folder);

        // Null when the game folder holds the current plugin (the game loaded it at start, connect to its pipe); otherwise
        // what the player has to do, after copying it in where that is possible.
        public static string? Install(string sourceDir, string gameDir)
        {
            if (!File.Exists(Path.Combine(gameDir, "BepInEx", "core", "BepInEx.Unity.IL2CPP.dll")) || !File.Exists(Path.Combine(gameDir, "winhttp.dll")))
                return $"This game needs {BepInExBuild}. Install it into the game folder, start the game once so it sets itself up, then connect.";

            var target = PluginDir(gameDir);
            var old = Path.Combine(gameDir, "BepInEx", "plugins", OldFolder);
            var files = Directory.GetFiles(sourceDir, "*.dll");
            if (files.Length == 0) throw new FileNotFoundException("no plugin files in " + sourceDir);
            if (!Directory.Exists(old) && files.All(f => Same(f, Path.Combine(target, Path.GetFileName(f))))) return null;

            try
            {
                if (Directory.Exists(old)) Directory.Delete(old, true);
                Directory.CreateDirectory(target);
                foreach (var f in files) File.Copy(f, Path.Combine(target, Path.GetFileName(f)), true);
            }
            catch (IOException) // the running game holds an older copy
            {
                return "The hub's plugin in this game is out of date. Close the game, then start it with Play here: Play updates the plugin first.";
            }
            catch (UnauthorizedAccessException e)
            {
                return "Couldn't copy the hub's plugin into " + target + ": " + e.Message;
            }
            return @"Added the hub's plugin to BepInEx\plugins\" + Folder + ". Restart the game, then connect.";
        }

        // Deletes only the hub's own plugin folder; BepInEx and the player's other plugins stay. Returns what happened.
        public static string Uninstall(string gameDir)
        {
            var target = PluginDir(gameDir);
            var old = Path.Combine(gameDir, "BepInEx", "plugins", OldFolder);
            if (!Directory.Exists(target) && !Directory.Exists(old)) return "The hub's plugin isn't in this game.";
            try
            {
                if (Directory.Exists(target)) Directory.Delete(target, true);
                if (Directory.Exists(old)) Directory.Delete(old, true);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) // the running game holds the DLLs
            {
                throw new InvalidOperationException("Couldn't remove " + target + ". Close the game first. (" + e.Message + ")", e);
            }
            return @"Removed BepInEx\plugins\" + Folder + " from the game. BepInEx and your other mods stay; Connect puts the plugin back.";
        }

        // Steam's steamapps folders from libraryfolders.vdf.
        public static string[] SteamLibraries(string steamDir)
        {
            var libraries = Path.Combine(steamDir, "steamapps", "libraryfolders.vdf");
            if (!File.Exists(libraries)) return Array.Empty<string>();
            return System.Text.RegularExpressions.Regex.Matches(File.ReadAllText(libraries), "\"path\"\\s+\"([^\"]+)\"")
                .Cast<System.Text.RegularExpressions.Match>()
                .Select(m => Path.Combine(m.Groups[1].Value.Replace(@"\\", @"\"), "steamapps"))
                .Where(Directory.Exists)
                .Distinct(StringComparer.OrdinalIgnoreCase)
                .ToArray();
        }

        // The game's folder from pre-parsed steamapps folders and the app's manifest (installdir), or null when not installed.
        public static string? SteamGameDir(string[] steamAppsDirs, int appId)
        {
            if (appId <= 0) return null;
            foreach (var apps in steamAppsDirs)
            {
                var manifest = Path.Combine(apps, "appmanifest_" + appId + ".acf");
                if (!File.Exists(manifest)) continue;
                var dir = System.Text.RegularExpressions.Regex.Match(File.ReadAllText(manifest), "\"installdir\"\\s+\"([^\"]+)\"");
                if (dir.Success && Directory.Exists(Path.Combine(apps, "common", dir.Groups[1].Value))) return Path.Combine(apps, "common", dir.Groups[1].Value);
            }
            return null;
        }

        // The game's folder from Steam's library list and the app's manifest (installdir), or null when Steam doesn't list it.
        public static string? SteamGameDir(string steamDir, int appId) => SteamGameDir(SteamLibraries(steamDir), appId);

        static bool Same(string a, string b) =>
            File.Exists(b) && new FileInfo(a).Length == new FileInfo(b).Length && File.ReadAllBytes(a).SequenceEqual(File.ReadAllBytes(b));
    }
}
