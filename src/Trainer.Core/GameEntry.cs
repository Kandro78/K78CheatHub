namespace Trainer.Core
{
    // One supported game. ModuleDll is relative to the app's games\<Name>\ folder.
    public class GameEntry
    {
        public string Name { get; }
        public string ProcessName { get; }
        // Two exes of one game (BG3: Vulkan and DX11) are "a|b" in ProcessName.
        public string[] ProcessNames => ProcessName.Split('|');
        public int SteamAppId { get; }
        public string ModuleDll { get; }
        public string ModuleType { get; }
        readonly System.Func<string[]> saveDirs;
        public string[] SaveDirs
        {
            get
            {
                try { return saveDirs(); }
                catch (System.Exception e) when (e is System.IO.IOException || e is System.UnauthorizedAccessException) { return new string[0]; }
            }
        }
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

        public GameEntry(string name, string processName, int steamAppId, string moduleDll, string moduleType, string[] saveDirs, int injectAfterSeconds = 5, string method = "Start", System.Func<string, bool>? exeFilter = null, string? title = null, string? launchNote = null, string? launchExe = null)
            : this(name, processName, steamAppId, moduleDll, moduleType, () => saveDirs, injectAfterSeconds, method, exeFilter, title, launchNote, launchExe) { }

        public GameEntry(string name, string processName, int steamAppId, string moduleDll, string moduleType, System.Func<string[]> saveDirs, int injectAfterSeconds = 5, string method = "Start", System.Func<string, bool>? exeFilter = null, string? title = null, string? launchNote = null, string? launchExe = null)
        {
            this.launchNote = launchNote; LaunchExe = launchExe;
            Name = name; Title = title ?? name; ProcessName = processName; SteamAppId = steamAppId;
            ModuleDll = moduleDll; ModuleType = moduleType; this.saveDirs = saveDirs;
            InjectAfter = System.TimeSpan.FromSeconds(injectAfterSeconds);
            Method = method;
            ExeFilter = exeFilter;
        }

        // Steam id 0 = attach-only (no Steam launch): the app only connects to a running game.
        // launchNote: a Steam game whose Play starts the wrong exe for the hub (LotF: Easy Anti-Cheat); Play shows the note instead.
        readonly string? launchNote;
        public string? LaunchUri => SteamAppId == 0 || launchNote != null ? null : $"steam://rungameid/{SteamAppId}";
        public string? LaunchNote => launchNote ?? (SteamAppId == 0 ? $"Start {Title} through Ubisoft Connect; the app connects when it runs" : null);

        // An exe under the game folder that Play starts itself, because Steam would start an anti-cheat launcher (Elden Ring).
        public string? LaunchExe { get; }

        // exePath null = the process's path could not be read: only an entry without a filter matches then.
        public bool MatchesExe(string? exePath) => ExeFilter == null || (exePath != null && ExeFilter(exePath));
    }
}
