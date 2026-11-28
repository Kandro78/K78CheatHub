namespace Trainer.Core
{
    // One supported game. ModuleDll is relative to the app's games\<Name>\ folder.
    public class GameEntry
    {
        public string Name { get; }
        public string ProcessName { get; }
        public int SteamAppId { get; }
        public string ModuleDll { get; }
        public string ModuleType { get; }
        public string[] SaveDirs { get; }
        // Auto-connect waits this long after the game starts: the module builds its rows (labels in the game's
        // language, ids from them) at start, so it must not come in while the game is still loading.
        public System.TimeSpan InjectAfter { get; }
        // The module's start method (inject.txt line 3): Start for the CLR/Mono/native routes, StartNative for coreclr.
        public string Method { get; }
        // Set when two games share a process name (Skyrim SE and Enderal SE run the same SkyrimSE.exe): the running exe's
        // full path must pass it. Null: the process name alone decides.
        public System.Func<string, bool>? ExeFilter { get; }
        // Full store name shown in the app; Name stays the key for the games\, backups\ and settings entries.
        public string Title { get; }
        // List order: the title without a leading "The ".
        public string SortTitle => Title.StartsWith("The ", System.StringComparison.OrdinalIgnoreCase) ? Title.Substring(4) : Title;

        public GameEntry(string name, string processName, int steamAppId, string moduleDll, string moduleType, string[] saveDirs, int injectAfterSeconds = 5, string method = "Start", System.Func<string, bool>? exeFilter = null, string? title = null)
        {
            Name = name; Title = title ?? name; ProcessName = processName; SteamAppId = steamAppId;
            ModuleDll = moduleDll; ModuleType = moduleType; SaveDirs = saveDirs;
            InjectAfter = System.TimeSpan.FromSeconds(injectAfterSeconds);
            Method = method;
            ExeFilter = exeFilter;
        }

        // Steam id 0 = attach-only (no Steam launch): the app only connects to a running game.
        public string? LaunchUri => SteamAppId == 0 ? null : $"steam://rungameid/{SteamAppId}";
        public string? LaunchNote => SteamAppId == 0 ? $"Start {Title} through Ubisoft Connect; the app connects when it runs" : null;

        // exePath null = the process's path could not be read: only an entry without a filter matches then.
        public bool MatchesExe(string? exePath) => ExeFilter == null || (exePath != null && ExeFilter(exePath));
    }
}
