using System;
using System.IO;
using TrainerModule;

namespace TaintedGrailCheatMenu
{
    internal static class Plugin
    {
        internal static readonly Il2CppLog Logger = new Il2CppLog();
        internal static readonly ConfigEntry<bool> PauseWhileOpen = new ConfigEntry<bool>(false);
        internal static readonly ConfigEntry<string> FavoritesConfig = new ConfigEntry<string>("");
        internal static readonly ConfigEntry<string> RecentConfig = new ConfigEntry<string>("");
        internal static readonly ConfigEntry<string> WaypointsConfig = new ConfigEntry<string>("");
        internal static readonly ConfigEntry<string> GearEditsConfig = new ConfigEntry<string>("");

        // In BepInEx\config, not the plugin folder: the hub's "Remove plugin" deletes that folder.
        static string PositionsPath => Path.Combine(BepInEx.Paths.ConfigPath, "K78CheatHub.TaintedGrail.positions.txt");
        static string OldPositionsPath => Path.Combine(Path.GetDirectoryName(typeof(Plugin).Assembly.Location) ?? ".", "TaintedGrail.positions.txt");

        internal static void LoadSavedWaypoints()
        {
            try
            {
                var path = File.Exists(PositionsPath) ? PositionsPath : OldPositionsPath;
                if (File.Exists(path))
                    WaypointsConfig.Value = File.ReadAllText(path).Trim();
            }
            catch (Exception) { }
        }

        internal static void PersistWaypoints()
        {
            try { File.WriteAllText(PositionsPath, WaypointsConfig.Value ?? ""); }
            catch (Exception) { }
        }

        static string GearEditsPath => Path.Combine(BepInEx.Paths.ConfigPath, "K78CheatHub.TaintedGrail.gearedits.txt");

        internal static void LoadSavedGearEdits()
        {
            try { if (File.Exists(GearEditsPath)) GearEditsConfig.Value = File.ReadAllText(GearEditsPath).Trim(); }
            catch (Exception e) { Logger.LogWarning("Gear edits not loaded: " + e.Message); }
            GearEdits.Load();
        }

        internal static void PersistGearEdits()
        {
            try { File.WriteAllText(GearEditsPath, GearEditsConfig.Value ?? ""); }
            catch (Exception e) { Logger.LogWarning("Gear edits not saved: " + e.Message); }
        }

        internal static void SaveToggleStates() { }
    }

    internal static class CheatMenuUI
    {
        internal static bool IsOpen => false;
        internal static void Close() { }
    }

    internal static class Loc
    {
        internal static string ActiveCode => "en";
        internal static string T(string key, string text) => text;
        internal static string Vanilla(string id, string text) => text;
        internal static string Armor => "Armor";
        internal static string BaseDamage => "Damage";
        internal static string Weight => "Weight";
        internal static string Value => "Value";
        internal static string Quality => "Quality";
    }
}
