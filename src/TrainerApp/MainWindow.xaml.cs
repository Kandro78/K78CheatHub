using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;
using System.Windows.Threading;
using Trainer.Core;

namespace TrainerApp;

public partial class MainWindow : Window
{
    static readonly string SettingsPath = Path.Combine(AppContext.BaseDirectory, "settings.json");

    readonly Settings settings = Settings.Load(SettingsPath);
    readonly DispatcherTimer watcher = new() { Interval = TimeSpan.FromSeconds(2) };
    readonly Dictionary<string, Row> rows = new();
    readonly Dictionary<string, CheatInfo> infos = new();
    readonly Dictionary<string, TextBlock> badges = new();
    string[]? itemNames; // from the hello; index = item ID // group name -> "on" count in the sidebar
    HashSet<string> resent = new(); // toggles re-sent on the last hello and not yet shown on by the game
    readonly DispatcherTimer toastTimer = new() { Interval = TimeSpan.FromSeconds(4) };

    GameEntry game = Games.All[0]; // the one picked in the list
    GameEntry connGame = Games.All[0]; // the one connected (or connecting): rows, hotkeys and remembered toggles belong to it
    GameEntry shownGame = Games.All[0]; // whose rows are currently shown (connGame while connected, else game's offline preview)
    Dictionary<string, string> installedDirs = new();
    Connector? conn;
    RemoteServer? remote;
    string connVersion = ""; // the connected game's version from its hello
    string statusTone = "Dim";
    bool toastError;
    int connectedPid, attemptedPid;
    bool connecting, updating, offlineView, launchingOffline;
    bool summoned;
    IntPtr prevForeground;
    StackPanel? pinnedRowsPanel;
    FrameworkElement? pinnedSection;
    ListBoxItem? pinnedNavItem;
    MapPanel? mapPanel;
    bool mapViewActive;
    bool gameRunningLive;
    Task closing = Task.CompletedTask; // the last connection's switch-off (G1R asks the mod and waits)
    HashSet<string> wasRunning = new(); // listed games running at the last tick

    sealed class Row
    {
        public int Order;
        public CheckBox? Toggle;
        public TextBox? Number;
        public ComboBox? Pick;
        public Button? PinBtn;
        public FrameworkElement? InputHost;
        public StackPanel HomePanel = null!;
        public FrameworkElement HomeSection = null!;
        public Border Root = null!;
        public FrameworkElement Section = null!; // the group's header and card; hidden when the search leaves it no row
        public Grid Body = null!; // the row's controls; disabled while the cheat is broken
        public double NameWord; // rows with a one-line input: room the name's longest word needs (FitRows)
        public bool Narrow; // FitRows put the controls under the name
        public TextBlock BrokenNote = null!; // why the cheat is broken, shown under the row
        // List rows: all entries from the module, what the filter shows, the filter box.
        public ComboBox? List;
        public TextBox? Filter;
        public (string key, string label)[] Entries = Array.Empty<(string, string)>();
        public (string key, string label)[] Shown = Array.Empty<(string, string)>();
        // Info rows: one text line per entry.
        public StackPanel? Lines;
    }

    const double MaxInput = 240; // wider controls go on a second line: they share one column, the widest sets it for every row
    const int FilterFrom = 15; // lists longer than this get a filter box
    const int SummonHotkeyId = 0x4B37;

    GameSettings Gs => settings.For((conn != null || connecting ? connGame : shownGame).Name);
    GameSettings Picked => settings.For(game.Name);

    public MainWindow()
    {
        L.Use(settings.Language);
        Themes.Apply(ResolveTheme());
        InitializeComponent();
        L.Apply(this);
        InitThemePicker();
        mapPanel = new MapPanel(
            w => { if (conn != null && shownGame == connGame && gameRunningLive) conn.Send(new Message { Type = "map", Value = w }); },
            (w, key) => { if (conn != null && shownGame == connGame && gameRunningLive) conn.Send(new Message { Type = "map-tp", Value = w, Key = key }); });
        MapHost.Child = mapPanel;
        StyleViewTabs();
        installedDirs = GameReadiness.FindInstalled(Games.SteamPath, Games.All);
        SteamIcon.Installed = installedDirs.Keys.ToHashSet(StringComparer.Ordinal);
        SoundCheck.IsChecked = settings.SoundCues;
        LangList.ItemsSource = L.Languages.Select(l => l.Name).ToArray();
        LangList.SelectedIndex = Array.FindIndex(L.Languages, l => l.Code == L.Code);
        LangList.SelectionChanged += Lang_Changed;
        if (Games.All.Length <= 1) GameListPanel.Visibility = Visibility.Collapsed; // the title already names the game
        else { MinWidth += GameListPanel.Width; Width += GameListPanel.Width; }
        RestorePlacement();
        var ordered = Games.All
            .OrderByDescending(g => installedDirs.ContainsKey(g.Name))
            .ThenBy(g => g.SortTitle, StringComparer.OrdinalIgnoreCase)
            .ToArray();
        game = shownGame = ordered[0];
        GameList.ItemsSource = ordered;
        GameList.SelectedIndex = 0;
        PreviewKeyDown += Window_PreviewKeyDown;
        watcher.Tick += (_, _) => Watch(tick: true);
        watcher.Start();
        Closing += (_, _) =>
        {
            var b = RestoreBounds;
            if (!b.IsEmpty) { settings.Window = new[] { b.Left, b.Top, b.Width, b.Height }; Save(); }
        };
        Closed += (_, _) =>
        {
            var hwnd = new System.Windows.Interop.WindowInteropHelper(this).Handle;
            if (hwnd != IntPtr.Zero) UnregisterHotKey(hwnd, SummonHotkeyId);
            remote?.Dispose();
            conn?.Dispose();
            closing.Wait(TimeSpan.FromSeconds(10)); // let a running switch-off finish
        };
        SourceInitialized += (_, _) => InitNativeWindow();
        // The sidebar needs room; on narrow windows the list keeps the whole width.
        SizeChanged += (_, _) => GroupNav.Visibility = ActualWidth - (GameListPanel.Visibility == Visibility.Visible ? GameListPanel.Width : 0) < 700
            ? Visibility.Collapsed : Visibility.Visible;
        CheatPanel.SizeChanged += (_, e) => { if (e.WidthChanged) FitRows(); };
        toastTimer.Tick += (_, _) => Note("");
        Loaded += async (_, _) =>
        {
            var v = typeof(MainWindow).Assembly.GetName().Version;
            if (await UpdateCheck.NewerAsync(v == null ? "" : $"{v.Major}.{v.Minor}.{v.Build}") is not { } u) return;
            UpdateButton.Content = L.F("Update {0} available", u.Tag.TrimStart('v', 'V'));
            UpdateButton.ToolTip = L.T("A newer Cheat Hub is out. Opens its GitHub release page in your browser.");
            UpdateButton.Tag = u.Url;
        };
    }

    // The window's texts are set when it is built, so a new language shows after a restart (said in that language).
    void Lang_Changed(object sender, SelectionChangedEventArgs e)
    {
        if (LangList.SelectedIndex < 0) return;
        settings.Language = L.Languages[LangList.SelectedIndex].Code;
        Save();
        L.Use(settings.Language);
        Note(L.T("Restart the hub to switch the language."), error: false);
    }

    void Update_Click(object sender, RoutedEventArgs e)
    {
        try { Process.Start(new ProcessStartInfo((string)UpdateButton.Tag) { UseShellExecute = true }); }
        catch (Exception ex) { MessageBox.Show(this, L.T("Couldn't open the browser:") + " " + ex.Message, "K78 Cheat Hub"); }
    }

    [System.Runtime.InteropServices.DllImport("dwmapi.dll")]
    static extern int DwmSetWindowAttribute(IntPtr hwnd, int attribute, ref int value, int size);
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern bool RegisterHotKey(IntPtr hWnd, int id, uint fsModifiers, uint vk);
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern bool UnregisterHotKey(IntPtr hWnd, int id);
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern IntPtr GetForegroundWindow();
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern bool SetForegroundWindow(IntPtr hWnd);
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern bool IsWindow(IntPtr hWnd);

    // DWMWA_USE_IMMERSIVE_DARK_MODE (20, Windows 10 20H1 and later) and global Alt+K summon hotkey.
    void InitNativeWindow()
    {
        var hwnd = new System.Windows.Interop.WindowInteropHelper(this).Handle;
        int on = 1;
        DwmSetWindowAttribute(hwnd, 20, ref on, sizeof(int));
        System.Windows.Interop.HwndSource.FromHwnd(hwnd)?.AddHook(WndProc);
        RegisterHotKey(hwnd, SummonHotkeyId, 0x4001 /* MOD_ALT | MOD_NOREPEAT */, 'K');
    }

    IntPtr WndProc(IntPtr hwnd, int msg, IntPtr wParam, IntPtr lParam, ref bool handled)
    {
        if (msg == 0x0312 && wParam.ToInt32() == SummonHotkeyId)
        {
            ToggleSummon(hwnd);
            handled = true;
        }
        return IntPtr.Zero;
    }

    void ToggleSummon(IntPtr myHwnd)
    {
        var fg = GetForegroundWindow();
        if (fg != myHwnd || WindowState == WindowState.Minimized)
        {
            prevForeground = fg;
            if (WindowState == WindowState.Minimized) WindowState = WindowState.Normal;
            Topmost = true;
            summoned = true;
            Activate();
            if (ToolBar.Visibility == Visibility.Visible) CheatSearch.Focus();
        }
        else DismissSummon();
    }

    void DismissSummon()
    {
        Topmost = false;
        summoned = false;
        if (prevForeground != IntPtr.Zero && IsWindow(prevForeground)) SetForegroundWindow(prevForeground);
    }

    void Window_PreviewKeyDown(object sender, System.Windows.Input.KeyEventArgs e)
    {
        if (e.Key == System.Windows.Input.Key.Escape && summoned && CheatSearch.Text.Length == 0 && GameSearch.Text.Length == 0)
        {
            DismissSummon();
            e.Handled = true;
        }
    }

    // Last size and position, if it still lies on a screen (a monitor may be gone).
    void RestorePlacement()
    {
        if (settings.Window is not { Length: 4 } w) return;
        var screen = new Rect(SystemParameters.VirtualScreenLeft, SystemParameters.VirtualScreenTop, SystemParameters.VirtualScreenWidth, SystemParameters.VirtualScreenHeight);
        if (!screen.IntersectsWith(new Rect(w[0], w[1], w[2], w[3]))) return;
        WindowStartupLocation = WindowStartupLocation.Manual;
        (Left, Top, Width, Height) = (w[0], w[1], Math.Max(w[2], MinWidth), Math.Max(w[3], MinHeight));
    }

    public void ShowError(string text) => Note(text);

    // Errors stay until the next action; what an action did fades out after a few seconds.
    void Note(string text, bool error = true)
    {
        toastTimer.Stop();
        toastError = error;
        MessageLine.Text = text;
        var tone = error ? "Bad" : "Good";
        Toast.Background = (Brush)FindResource(tone + "Bg");
        Toast.BorderBrush = (Brush)FindResource(tone + "Line");
        MessageLine.Foreground = (Brush)FindResource(tone + "Fg");
        MessageIcon.Stroke = (Brush)FindResource(tone);
        MessageIcon.Visibility = error ? Visibility.Collapsed : Visibility.Visible;
        Toast.Visibility = text.Length == 0 ? Visibility.Collapsed : Visibility.Visible;
        if (!error && text.Length > 0) toastTimer.Start();
        PushRemoteSnapshot();
    }

    // Backups go to <repo>\backups when run from the source tree, else next to the exe.
    static string BackupsRoot()
    {
        for (var d = new DirectoryInfo(AppContext.BaseDirectory); d != null; d = d.Parent)
            if (File.Exists(Path.Combine(d.FullName, "TrainerApp.sln"))) return Path.Combine(d.FullName, "backups");
        return Path.Combine(AppContext.BaseDirectory, "backups");
    }

    // Filters the game list by name (case-insensitive); the shown game stays until another one is picked.
    void GameSearch_TextChanged(object sender, TextChangedEventArgs e)
    {
        var q = GameSearch.Text.Trim();
        System.Windows.Data.CollectionViewSource.GetDefaultView(GameList.ItemsSource).Filter = q.Length == 0 ? null
            : o => ((GameEntry)o).Title.Contains(q, StringComparison.OrdinalIgnoreCase);
    }

    // Enter opens the first match, Esc clears the search.
    void GameSearch_PreviewKeyDown(object sender, System.Windows.Input.KeyEventArgs e)
    {
        if (e.Key == System.Windows.Input.Key.Escape) { GameSearch.Clear(); e.Handled = true; }
        else if (e.Key == System.Windows.Input.Key.Enter && GameList.Items.Count > 0) { GameList.SelectedIndex = 0; e.Handled = true; }
    }

    void GameList_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (GameList.SelectedItem is not GameEntry g) return;
        game = g;
        GameTitle.Text = g.Title;
        VersionText.Text = g == connGame && conn != null ? connVersion : ""; // only the connected game's hello knows its version
        RemoveButton.Visibility = g.ModuleType == "bepinex" ? Visibility.Visible : Visibility.Collapsed;
        AutoConnect.IsChecked = Picked.AutoConnect;
        if (conn != null && g != connGame) Note(L.F("Still connected to {0}; its cheats stay on until you disconnect or close it.", connGame.Title), error: false);
        if (conn == null && !connecting) ShowOffline(g);
        Watch(tick: false);
    }

    static bool IsRunning(GameEntry g)
    {
        using var p = Find(g);
        return p != null;
    }

    Process? Running() => Find(game);

    // The game's first process whose exe passes the entry's filter (Skyrim SE vs Enderal SE: same process name).
    static Process? Find(GameEntry g)
    {
        Process? found = null;
        foreach (var p in g.ProcessNames.SelectMany(Process.GetProcessesByName))
            if (found == null && (g.ExeFilter == null || g.MatchesExe(ExePath(p)))) found = p; else p.Dispose();
        return found;
    }

    // shortcut: MainModule needs PROCESS_VM_READ, so a game run as administrator gives null (a filtered entry then never matches).
    static string? ExePath(Process p)
    {
        try { return p.MainModule?.FileName; }
        catch (System.ComponentModel.Win32Exception) { return null; }
        catch (InvalidOperationException) { return null; } // exited meanwhile
    }

    static string AdminText => L.T("Running as administrator, so the hub can't reach it. Close the hub and start it with right-click > Run as administrator.");

    // The hub may not read the process (ExePath): the game runs as administrator and the hub does not.
    static bool Denied(Process p)
    {
        try { return !p.HasExited && ExePath(p) == null; }
        catch (Exception e) when (e is InvalidOperationException or System.ComponentModel.Win32Exception) { return false; }
    }

    // A game told apart by its exe path (Skyrim/Enderal) is never found when that path can't be read.
    static bool DeniedByName(GameEntry g)
    {
        if (g.ExeFilter == null) return false;
        var ps = g.ProcessNames.SelectMany(Process.GetProcessesByName).ToArray();
        try { return ps.Any(Denied); } finally { foreach (var p in ps) p.Dispose(); }
    }

    // Auto-connect waits for the game's own minimum age (main menu reached); a click on Connect only for the window.
    static bool Ready(Process p, TimeSpan minAge)
    {
        try { return Guard.ReadyToInject(p.MainWindowHandle != IntPtr.Zero, DateTime.Now - p.StartTime, minAge); }
        catch (InvalidOperationException) { return false; } // exited meanwhile
        catch (System.ComponentModel.Win32Exception) { return false; } // runs as administrator: no access to StartTime
    }

    // tick: from the 2 s timer; false when the user picks a game, which must never disconnect or move the selection.
    void Watch(bool tick)
    {
        if (conn != null)
        {
            if (Alive(connectedPid))
            {
                Fast(false);
                if (tick)
                {
                    RequestLists(info: true);
                    if (mapViewActive && gameRunningLive && shownGame == connGame && MapPanel.Supports(shownGame.Name)) RequestMap();
                }
                return;
            }
            Disconnect(); // the connected game exited (G1R's slot route has no pipe to notice it)
        }
        if (connecting || launchingOffline) { Fast(false); return; }
        using var p = Running();
        if (p == null)
        {
            Fast(false);
            // A listed game that just started (or was running when the app opened): show that one.
            if (tick && NewlyRunning() is { } other) { GameSearch.Clear(); GameList.SelectedItem = other; return; }
            if (DeniedByName(game)) SetStatus(AdminText, "Wait"); else SetStatus(L.T("Not running."), idle: true);
            return;
        }
        if (Denied(p)) { Fast(false); SetStatus(AdminText, "Wait"); return; }
        SetStatus(L.F("Running (pid {0}), not connected.", p.Id), "Wait");
        bool waiting = Picked.AutoConnect && attemptedPid != p.Id;
        if (waiting && Ready(p, game.InjectAfter)) _ = Connect(p.Id);
        else Fast(waiting); // the game is starting and auto-connect waits for it: look every 0.5 s, not every 2 s
    }

    // The 2 s watcher also refreshes info rows once connected, so it only speeds up while waiting to connect.
    void Fast(bool on)
    {
        var want = TimeSpan.FromMilliseconds(on ? 500 : 2000);
        if (watcher.Interval != want) watcher.Interval = want;
    }

    // One process snapshot per tick; the exe filter (Skyrim vs Enderal) only runs for names that match.
    GameEntry? NewlyRunning()
    {
        var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        foreach (var pr in Process.GetProcesses()) using (pr) names.Add(pr.ProcessName);
        var now = Games.All.Where(g => g.ProcessNames.Any(names.Contains) && IsRunning(g)).Select(g => g.Name).ToHashSet();
        var started = Games.All.FirstOrDefault(g => g != game && now.Contains(g.Name) && !wasRunning.Contains(g.Name));
        wasRunning = now;
        return started;
    }

    static bool Alive(int pid)
    {
        try { using var p = Process.GetProcessById(pid); return !p.HasExited; }
        catch (ArgumentException) { return false; }
        catch (InvalidOperationException) { return false; }
    }

    async Task Connect(int pid)
    {
        connecting = true;
        connGame = game;
        attemptedPid = pid;
        Note("");
        SetStatus(L.T("Connecting..."));
        var c = new Connector();
        // Messages of an earlier or failed connection must not touch the window.
        c.Received += m => Dispatcher.BeginInvoke(() => { if (conn != c) return; if (m.Type == "hello") SendRemembered(c, m.Cheats ?? Array.Empty<CheatInfo>()); OnMessage(m); });
        c.Disconnected += () => Dispatcher.BeginInvoke(() => { if (conn == c) Disconnect(); });
        try
        {
            await closing;
            await c.ConnectAsync(connGame, pid, BackupsRoot());
            conn = c;
            connectedPid = pid;
            SetStatus(L.F("Connected (pid {0}).", pid), "Good");
            c.Start();
            _ = ReportBackup(c);
            if (c.Closed) Disconnect(); // closed before conn was set, so its Disconnected was ignored
        }
        catch (Exception ex)
        {
            c.Dispose();
            Note(ex.Message);
            SetStatus(L.T("Not connected."));
        }
        finally { connecting = false; ConnectButton.IsEnabled = true; }
    }

    // The backup runs beside the connect; only its failure is worth a note (locked files are skipped inside it).
    async Task ReportBackup(Connector c)
    {
        try { await c.BackupTask; }
        catch (Exception ex) { if (conn == c) Note(L.T("Save backup failed:") + " " + ex.Message); }
    }

    void Disconnect()
    {
        if (conn is { } c) closing = Task.Run(c.Dispose); // off the UI thread: G1R waits for the mod's answers
        conn = null;
        connectedPid = 0;
        gameRunningLive = false;
        mapPanel?.SetOffline();
        // the version came from that game's hello: it must not stay under another game's name (seen 2026-11-28)
        Title = "K78 Cheat Hub";
        VersionText.Text = connVersion = "";
        CheatPanel.Children.Clear();
        GroupNav.Items.Clear();
        rows.Clear();
        badges.Clear();
        ToolBar.Visibility = Visibility.Collapsed;
        ShowOffline(game);
        using var p = Running();
        if (p == null) SetStatus(L.T("Not running."), idle: true); else SetStatus(L.T("Disconnected."));
    }

    // tone: the dot's colour (Dim grey, Wait amber, Good green); idle: the game is not running, so Play is the main button.
    void SetStatus(string s, string tone = "Dim", bool idle = false)
    {
        Status.Text = s;
        statusTone = tone;
        StatusDot.Fill = (Brush)FindResource(tone);
        StatusPing.Visibility = tone == "Good" ? Visibility.Visible : Visibility.Collapsed;
        ConnectButton.Content = L.T(conn == null ? "Connect" : "Disconnect");
        PlayButton.Style = (Style)FindResource(idle ? "Primary" : typeof(Button));
        ConnectButton.IsEnabled = !connecting && (!launchingOffline || conn != null);
        PushRemoteSnapshot();
    }

    async void Play_Click(object sender, RoutedEventArgs e)
        => await PlayAsync(launch => Process.Start(launch)?.Dispose());

    internal async Task PlayAsync(Action<ProcessStartInfo> start)
    {
        var target = game; // backup is asynchronous and the selection may change
        if (target.LaunchUri == null) { Note(target.LaunchNote!); return; }
        ProcessStartInfo? direct = null;
        if (target.LaunchExe != null)
        {
            if (IsRunning(target)) return; // Steam would only bring it to the front; this would start it twice
            var exe = Path.Combine(SteamGameDir() ?? "", target.LaunchExe);
            if (!File.Exists(exe)) { Note(L.T("Couldn't find the game folder through Steam.")); return; }
            if (Process.GetProcessesByName("steam").Length == 0) { Note(L.T("Start Steam first, then press Play.")); return; }
            direct = new ProcessStartInfo(exe) { UseShellExecute = false, WorkingDirectory = Path.GetDirectoryName(exe)! };
            direct.Environment["SteamAppId"] = target.SteamAppId.ToString(CultureInfo.InvariantCulture); // else the game asks Steam to start it again, with the anti-cheat
        }
        // A running game holds the plugin's DLLs and save files: back up saves and update any BepInEx plugin BEFORE launch.
        using var running = Running();
        if (running == null)
        {
            if (game.ModuleType == "bepinex" && SteamGameDir() is { } dir && Directory.Exists(BepInExPlugin.PluginDir(dir)))
            {
                string? todo;
                try { todo = BepInExPlugin.Install(Path.Combine(Connector.AppDir, "games", game.Name), dir); }
                catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { todo = ex.Message; }
                if (todo != null) { Note(L.T("The plugin wasn't updated, so the game wasn't started:") + " " + todo); return; }
            }
            PlayButton.IsEnabled = false;
            try
            {
                var root = BackupsRoot();
                await Task.Run(() => Backup.Run(target, root));
                if (conn == null && !connecting && game == target) ShowOffline(game);
            }
            catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { Note(L.T("Save backup failed:") + " " + ex.Message); }
            finally { PlayButton.IsEnabled = true; }
        }
        var launch = direct ?? new ProcessStartInfo(target.LaunchUri) { UseShellExecute = true };
        if (!Connector.StartsOffline(target) || running != null || IsRunning(target))
        {
            start(launch);
            return;
        }

        // Reserve this startup for Play before the watcher can initiate a normal connection.
        launchingOffline = true;
        PlayButton.IsEnabled = false;
        if (conn == null) SetStatus(L.T("Starting the game offline..."), "Wait");
        bool confirmed = false;
        try
        {
            var launched = DateTime.Now;
            start(launch);
            confirmed = await Connector.PrepareOfflineAsync(target, launched);
            if (!confirmed)
                Note(L.T("Offline mode was not confirmed. Check the title screen before playing."));
        }
        catch (Exception ex)
        {
            Note(L.T("Offline mode was not confirmed. Check the title screen before playing.") + " " + ex.Message);
        }
        finally
        {
            // Do not let auto-connect clear an offline failure warning or apply remembered toggles.
            if (!confirmed)
            {
                using var failed = Find(target);
                if (failed != null) attemptedPid = failed.Id;
            }
            launchingOffline = false;
            PlayButton.IsEnabled = true;
            ConnectButton.IsEnabled = !connecting;
            Watch(tick: false);
        }
    }

    void Connect_Click(object sender, RoutedEventArgs e)
    {
        // Closing the pipe switches every cheat off; attemptedPid keeps auto-connect from reconnecting to this game run.
        if (conn != null) { Disconnect(); return; }
        using var p = Running();
        if (p == null) { Note(DeniedByName(game) ? AdminText : L.T("Start the game first.")); return; }
        if (conn != null || connecting || launchingOffline) return;
        if (Denied(p)) { Note(AdminText); return; }
        if (!Ready(p, TimeSpan.FromSeconds(5))) { Note(L.T("The game is still starting; try again once its window is up.")); return; }
        _ = Connect(p.Id);
    }

    // The header's Ko-fi button: opens the page in the default browser.
    void Support_Click(object sender, RoutedEventArgs e)
    {
        try { Process.Start(new ProcessStartInfo("https://ko-fi.com/kandro78") { UseShellExecute = true }); }
        catch (Exception ex) { MessageBox.Show(this, L.T("Couldn't open the browser:") + " " + ex.Message, "K78 Cheat Hub"); }
    }

    // The game must be closed: it holds the plugin's DLLs while running. Auto-connect is switched off, or the next game
    // start would put the plugin straight back.
    void Remove_Click(object sender, RoutedEventArgs e)
    {
        using (var p = Running()) if (p != null) { Note(L.T("Close the game first, then remove the plugin.")); return; }
        var dir = SteamGameDir();
        if (dir == null) { Note(L.T("Couldn't find the game folder through Steam.")); return; }
        string done;
        try { done = BepInExPlugin.Uninstall(dir); }
        catch (InvalidOperationException ex) { Note(ex.Message); return; }
        if (Picked.AutoConnect) { Picked.AutoConnect = false; AutoConnect.IsChecked = false; Save(); done += " " + L.T("Auto-connect is now off for this game."); }
        Note(done, error: false);
    }

    string? SteamGameDir() => installedDirs.TryGetValue(game.Name, out var d) ? d : (Games.SteamPath is { } steam ? BepInExPlugin.SteamGameDir(steam, game.SteamAppId) : null);

    void Sound_Click(object sender, RoutedEventArgs e)
    {
        settings.SoundCues = SoundCheck.IsChecked == true;
        Save();
        if (settings.SoundCues) SoundCue.Play(on: true);
    }

    void AutoConnect_Click(object sender, RoutedEventArgs e)
    {
        Picked.AutoConnect = AutoConnect.IsChecked == true;
        Save();
    }

    void Save()
    {
        try { if (settings.SaveShared(SettingsPath)) RefreshTheme(); }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { Note(L.T("Settings not saved:") + " " + ex.Message); }
    }

    void OnMessage(Message m)
    {
        switch (m.Type)
        {
            case "hello":
                shownGame = connGame;
                gameRunningLive = false;
                L.UseGame(connGame.Name);
                Title = $"K78 Cheat Hub - {m.Game} {m.Version}";
                VersionText.Text = connVersion = m.Version ?? "";
                itemNames = m.Items;
                Build(m.Cheats ?? Array.Empty<CheatInfo>(), offline: false);
                break;
            case "state":
                Update(m.Cheats ?? Array.Empty<CheatInfo>());
                RememberToggles(m.Cheats ?? Array.Empty<CheatInfo>());
                break;
            case "paused":
                gameRunningLive = m.Text == "Running";
                SetStatus(L.F("Connected (pid {0}).", connectedPid) + " " + m.Text switch
                {
                    "Running" => L.T("Cheats active."),
                    "TitleScreen" or "Main menu or loading" or "No game loaded" or "Loading" or "Starting" => L.T("Paused: load a save."),
                    "Multiplayer" => L.T("Paused: multiplayer, cheats are off."),
                    _ => m.Text,
                }, m.Text == "Running" ? "Good" : "Wait");
                if (gameRunningLive)
                {
                    RequestLists();
                    if (mapViewActive && shownGame == connGame && MapPanel.Supports(shownGame.Name)) RequestMap();
                }
                else mapPanel?.SetOffline();
                break;
            case "error":
                Note((m.CheatId != null ? NameOf(m.CheatId) + ": " : "") + m.Text);
                break;
            case "done":
                Note(m.Text ?? "Done.", error: false);
                RequestLists(); // an action can change any list (a learned feat, a moved item)
                if (mapViewActive && gameRunningLive && shownGame == connGame && MapPanel.Supports(shownGame.Name)) RequestMap();
                break;
            case "list":
                if (m.CheatId != null && rows.TryGetValue(m.CheatId, out var r)) ShowList(m.CheatId, r, m.Items ?? Array.Empty<string>());
                break;
            case "map":
                if (shownGame == connGame) mapPanel?.ApplyLiveMessage(m.Text);
                break;
        }
    }

    // Top-level list and info rows; children follow once their parent's entries arrive. The 2 s refresh (info) also
    // asks again for empty lists: IL2CPP hosts never leave Running, so a list fetched in the main menu would stay empty.
    void RequestLists(bool info = false)
    {
        foreach (var c in infos.Values)
            if (c.ListParent == null && (c.Kind == CheatKind.Info
                || (c.Kind == CheatKind.List && (!info || rows.TryGetValue(c.Id, out var r) && r.Entries.Length == 0))))
                RequestList(c.Id);
    }

    void RequestList(string id)
    {
        var parent = infos[id].ListParent;
        if (parent != null && (!rows.TryGetValue(parent, out var pr) || SelectedKey(pr) == null)) return;
        conn?.Send(new Message { Type = "list", CheatId = id, Key = parent == null ? null : SelectedKey(rows[parent]) });
    }

    void LoadChildren(string id)
    {
        foreach (var c in infos.Values)
            if (c.ListParent == id) RequestList(c.Id);
    }

    void ShowList(string id, Row r, string[] items)
    {
        if (r.Lines != null)
        {
            r.Lines.Children.Clear();
            foreach (var line in items)
                r.Lines.Children.Add(new TextBlock { Text = line, Foreground = (Brush)FindResource("Soft"), TextWrapping = TextWrapping.Wrap });
            return;
        }
        r.Entries = ListEntries.Parse(items);
        if (r.Filter != null) r.Filter.Visibility = r.Entries.Length > FilterFrom ? Visibility.Visible : Visibility.Collapsed;
        ShowEntries(r);
        LoadChildren(id);
        PushRemoteSnapshot();
    }

    // Fills the combo with what the filter lets through, keeping the selected entry where it still exists.
    void ShowEntries(Row r)
    {
        if (r.List == null) return;
        var keep = SelectedKey(r);
        r.Shown = ListEntries.Filter(r.Entries, r.Filter?.Visibility == Visibility.Visible ? r.Filter.Text : "");
        updating = true;
        r.List.ItemsSource = r.Shown.Select(e => e.label).ToArray();
        var i = Array.FindIndex(r.Shown, e => e.key == keep);
        r.List.SelectedIndex = i >= 0 ? i : r.Shown.Length > 0 ? 0 : -1;
        updating = false;
    }

    static string? SelectedKey(Row r) =>
        r.List != null && r.List.SelectedIndex >= 0 && r.List.SelectedIndex < r.Shown.Length ? r.Shown[r.List.SelectedIndex].key : null;

    string NameOf(string id) => infos.TryGetValue(id, out var c) ? Shown(c) : id;

    // The row's name as shown: the label in the hub's language, without its note.
    static string Shown(CheatInfo c) => L.C(CheatText.Row(c).label);

    static string HotkeyHelp => L.T("Click and press a key (Backspace clears, Esc cancels). Works while the game window is in front.");

    void ShowOffline(GameEntry g)
    {
        shownGame = g;
        L.UseGame(g.Name);
        itemNames = null;
        Build(L.Preview(g.Name), offline: true, readinessFor: g);
    }

    FrameworkElement BuildReadinessCard(GameEntry g)
    {
        var section = new StackPanel { Margin = new Thickness(0, 0, 0, 26) };
        section.Children.Add(SectionHeader(L.T("Before you connect"), withHotkeyHead: false));
        var linesPanel = new StackPanel { Margin = new Thickness(14, 10, 14, 10) };
        foreach (var (tone, text) in GameReadiness.Inspect(g, installedDirs.GetValueOrDefault(g.Name), BackupsRoot()))
        {
            var dp = new DockPanel { Margin = new Thickness(0, 4, 0, 4) };
            var dot = new System.Windows.Shapes.Ellipse { Width = 7, Height = 7, Fill = (Brush)FindResource(tone), VerticalAlignment = VerticalAlignment.Top, Margin = new Thickness(0, 6, 10, 0) };
            DockPanel.SetDock(dot, Dock.Left);
            dp.Children.Add(dot);
            dp.Children.Add(new TextBlock { Text = text, Foreground = (Brush)FindResource(tone == "Dim" ? "Soft" : "Fg"), TextWrapping = TextWrapping.Wrap });
            linesPanel.Children.Add(dp);
        }
        section.Children.Add(MagicCard.Wrap(linesPanel, ((SolidColorBrush)FindResource("Accent")).Color,
            (Brush)FindResource("Card"), (Brush)FindResource("CardLine")));
        return section;
    }

    Grid SectionHeader(string label, bool withHotkeyHead)
    {
        var head = NewRowGrid(new Thickness(14, 0, 18, 10));
        var title = new DockPanel();
        var tick = new System.Windows.Shapes.Rectangle { Width = 3, Height = 12, RadiusX = 1.5, RadiusY = 1.5, Fill = (Brush)FindResource("Marker"), Margin = new Thickness(0, 0, 9, 0) };
        DockPanel.SetDock(tick, Dock.Left);
        var name = new TextBlock { Text = Tracked(label), Style = (Style)FindResource("GroupHead"), Foreground = (Brush)FindResource("Soft"), FontSize = 12, VerticalAlignment = VerticalAlignment.Center };
        DockPanel.SetDock(name, Dock.Left);
        title.Children.Add(tick);
        title.Children.Add(name);
        title.Children.Add(new System.Windows.Shapes.Rectangle { Height = 1, Fill = (Brush)FindResource("GlassLine"), VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(14, 1, 0, 0) });
        Place(head, title, 0, 2);
        if (withHotkeyHead)
            Place(head, new TextBlock { Text = Tracked(L.T("Hotkey")), Style = (Style)FindResource("GroupHead"), FontWeight = FontWeights.Normal,
                HorizontalAlignment = HorizontalAlignment.Center, ToolTip = HotkeyHelp }, 2);
        return head;
    }

    void Build(CheatInfo[] cheats, bool offline = false, GameEntry? readinessFor = null)
    {
        offlineView = offline;
        CheatPanel.Children.Clear();
        GroupNav.Items.Clear();
        rows.Clear();
        infos.Clear();
        badges.Clear();
        if (readinessFor != null) CheatPanel.Children.Add(BuildReadinessCard(readinessFor));

        pinnedRowsPanel = new StackPanel();
        pinnedSection = new StackPanel { Margin = new Thickness(0, 0, 0, 30) };
        ((StackPanel)pinnedSection).Children.Add(SectionHeader(L.T("Pinned"), withHotkeyHead: true));
        ((StackPanel)pinnedSection).Children.Add(MagicCard.Wrap(pinnedRowsPanel, ((SolidColorBrush)FindResource("Accent")).Color,
            (Brush)FindResource("Card"), (Brush)FindResource("CardLine")));
        CheatPanel.Children.Add(pinnedSection);
        pinnedNavItem = NavItem("__pinned__", L.T("Pinned"), pinnedSection);
        GroupNav.Items.Add(pinnedNavItem);

        foreach (var c in cheats) infos[c.Id] = c;
        var hotkeyHead = true;
        int order = 0;
        foreach (var group in cheats.GroupBy(c => c.Group))
        {
            var section = new StackPanel { Margin = new Thickness(0, 0, 0, 30) };
            bool showHk = hotkeyHead && group.Any(c => c.Kind == CheatKind.Toggle || c.Kind == CheatKind.Action);
            if (showHk) hotkeyHead = false;
            section.Children.Add(SectionHeader(L.C(group.Key), showHk));
            // Each group is a glass card with a red light that follows the mouse (MagicCard).
            var rowsPanel = new StackPanel();
            foreach (var c in group)
            {
                var band = BuildRow(c, order++, offline);
                var r = rows[c.Id];
                r.HomePanel = rowsPanel;
                r.HomeSection = section;
                if (Gs.Pinned.Contains(c.Id))
                {
                    pinnedRowsPanel.Children.Add(band);
                    r.Section = pinnedSection;
                }
                else
                {
                    rowsPanel.Children.Add(band);
                    r.Section = section;
                }
            }
            section.Children.Add(MagicCard.Wrap(rowsPanel, ((SolidColorBrush)FindResource("Accent")).Color,
                (Brush)FindResource("Card"), (Brush)FindResource("CardLine")));
            CheatPanel.Children.Add(section);
            GroupNav.Items.Add(NavItem(group.Key, L.C(group.Key), section));
        }
        foreach (var r in rows.Values.Where(r => r.InputHost != null && r.Body.RowDefinitions.Count == 0))
        {
            r.InputHost!.Measure(new Size(double.PositiveInfinity, double.PositiveInfinity)); // here, not in BuildRow: the font comes from the window
            if (r.InputHost.DesiredSize.Width > MaxInput) SecondLine(r.Body);
            else r.NameWord = LongestWord(r.Body);
        }
        Dispatcher.BeginInvoke(FitRows, System.Windows.Threading.DispatcherPriority.Loaded); // once the rows have a width
        Update(cheats, playCue: false);
        ToolBar.Visibility = rows.Count > 0 ? Visibility.Visible : Visibility.Collapsed;
        PresetList.IsEnabled = !offline;
        ShowPresets(null);
        ApplySearch();
        RefreshMapSupport();
        PushRemoteSnapshot();
    }

    void CheatsTab_Click(object sender, RoutedEventArgs e) => SetMapMode(false);
    void MapTab_Click(object sender, RoutedEventArgs e) => SetMapMode(true);

    void RequestMap()
    {
        if (mapPanel != null && conn != null && shownGame == connGame && gameRunningLive)
            conn.Send(new Message { Type = "map", Value = mapPanel.RequestedWorld });
    }

    void StyleViewTabs()
    {
        CheatsTabBtn.Style = (Style)FindResource(mapViewActive ? typeof(Button) : "Action");
        MapTabBtn.Style = (Style)FindResource(mapViewActive ? "Action" : typeof(Button));
        CheatsView.Visibility = mapViewActive ? Visibility.Collapsed : Visibility.Visible;
        MapHost.Visibility = mapViewActive ? Visibility.Visible : Visibility.Collapsed;
    }

    void SetMapMode(bool map)
    {
        if (map && !MapPanel.Supports(shownGame.Name)) map = false;
        mapViewActive = map;
        StyleViewTabs();
        if (map)
        {
            mapPanel?.LoadGame(shownGame.Name);
            if (conn != null && shownGame == connGame && gameRunningLive) RequestMap();
            else mapPanel?.SetOffline();
        }
    }

    void RefreshMapSupport()
    {
        bool supported = MapPanel.Supports(shownGame.Name);
        ViewBar.Visibility = supported ? Visibility.Visible : Visibility.Collapsed;
        if (!supported)
        {
            if (mapViewActive) SetMapMode(false);
            return;
        }
        mapPanel?.LoadGame(shownGame.Name);
        if (conn == null || shownGame != connGame || !gameRunningLive) mapPanel?.SetOffline();
        else if (mapViewActive) RequestMap();
    }

    // Shows only the rows whose name or group holds the search text; a group with no row left is hidden with its header.
    void ApplySearch()
    {
        var q = CheatSearch.Text.Trim();
        foreach (var (id, r) in rows)
            r.Root.Visibility = q.Length == 0 || new[] { infos[id].Name, infos[id].Group, Shown(infos[id]), L.C(infos[id].Group) }
                .Any(t => t.Contains(q, StringComparison.OrdinalIgnoreCase)) ? Visibility.Visible : Visibility.Collapsed; // English names still match
        foreach (FrameworkElement section in CheatPanel.Children)
        {
            if (rows.Values.All(r => r.HomeSection != section && r != null && section != pinnedSection)) continue; // keep Readiness card visible
            section.Visibility = rows.Values.Any(r => r.Section == section && r.Root.Visibility == Visibility.Visible) ? Visibility.Visible : Visibility.Collapsed;
        }
        if (pinnedNavItem != null && pinnedSection != null)
            pinnedNavItem.Visibility = pinnedRowsPanel != null && pinnedRowsPanel.Children.Count > 0 ? Visibility.Visible : Visibility.Collapsed;
    }

    void TogglePin(string id)
    {
        if (!rows.TryGetValue(id, out var r) || pinnedRowsPanel == null || pinnedSection == null) return;
        bool pin = !Gs.Pinned.Contains(id);
        Gs.Pinned.Remove(id);
        if (pin) Gs.Pinned.Add(id);
        Save();
        StylePinButton(r.PinBtn, pin);
        if (r.Root.Parent is Panel oldParent) oldParent.Children.Remove(r.Root);
        var targetPanel = pin ? pinnedRowsPanel : r.HomePanel;
        int idx = 0;
        while (idx < targetPanel.Children.Count
               && rows.Values.FirstOrDefault(x => x.Root == targetPanel.Children[idx]) is { } other
               && other.Order < r.Order) idx++;
        targetPanel.Children.Insert(idx, r.Root);
        r.Section = pin ? pinnedSection : r.HomeSection;
        CountOn();
        ApplySearch();
        PushRemoteSnapshot();
    }

    void StylePinButton(Button? btn, bool pinned)
    {
        if (btn == null) return;
        btn.Content = pinned ? "\u2605" : "\u2606";
        btn.Foreground = (Brush)FindResource(pinned ? "Marker" : "Dim");
        btn.Opacity = pinned ? 1.0 : 0.65;
    }

    void CheatSearch_TextChanged(object sender, TextChangedEventArgs e) { ApplySearch(); ListScroll.ScrollToVerticalOffset(0); }

    void CheatSearch_PreviewKeyDown(object sender, System.Windows.Input.KeyEventArgs e)
    {
        if (e.Key == System.Windows.Input.Key.Escape) { CheatSearch.Clear(); e.Handled = true; }
    }

    // Presets: named sets of switches per game (GameSettings.Presets).
    // shortcut: switches only; numbers and pick lists are left out (a saved "Max health" would overwrite another character's), add them per row kind if asked for.
    void ShowPresets(string? select)
    {
        PresetList.ItemsSource = Gs.Presets.Keys.OrderBy(k => k, StringComparer.OrdinalIgnoreCase).ToArray();
        PresetList.SelectedItem = select ?? PresetList.Items.OfType<string>().FirstOrDefault();
    }

    void PresetSave_Click(object sender, RoutedEventArgs e)
    {
        var name = Ask(L.T("Save preset"), L.T("Name for the switches that are on now:"), PresetList.SelectedItem as string ?? L.T("My preset"))?.Trim();
        if (string.IsNullOrEmpty(name)) return;
        var on = rows.Where(r => r.Value.Toggle?.IsChecked == true).Select(r => r.Key).ToList();
        Gs.Presets[name] = on;
        Save();
        ShowPresets(name);
        Note(L.F("Preset \"{0}\" saved: {1} on.", name, on.Count), error: false);
    }

    void PresetApply_Click(object sender, RoutedEventArgs e)
    {
        if (PresetList.SelectedItem is not string name || !Gs.Presets.TryGetValue(name, out var ids)) { Note(L.T("Save a preset first.")); return; }
        int on = 0;
        foreach (var (id, r) in rows)
        {
            if (r.Toggle == null || !r.Body.IsEnabled) continue; // broken rows stay as they are
            var want = ids.Contains(id);
            if (want) on++;
            if (r.Toggle.IsChecked != want) r.Toggle.IsChecked = want; // its Checked/Unchecked handler sends it
        }
        Note(L.F("Preset \"{0}\" applied: {1} on.", name, on), error: false);
    }

    void PresetDelete_Click(object sender, RoutedEventArgs e)
    {
        if (PresetList.SelectedItem is not string name) return;
        Gs.Presets.Remove(name);
        Save();
        ShowPresets(null);
        Note(L.F("Preset \"{0}\" deleted.", name), error: false);
    }

    // A one-line question (WPF has no input box). Null when cancelled.
    string? Ask(string title, string question, string initial)
    {
        var box = new TextBox { Text = initial, MinWidth = 260, Margin = new Thickness(0, 8, 0, 14) };
        var ok = new Button { Content = L.T("Save"), IsDefault = true, Style = (Style)FindResource("Action") };
        var cancel = new Button { Content = L.T("Cancel"), IsCancel = true, Margin = new Thickness(8, 0, 0, 0) };
        var buttons = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right };
        buttons.Children.Add(ok);
        buttons.Children.Add(cancel);
        var panel = new StackPanel { Margin = new Thickness(20) };
        panel.Children.Add(new TextBlock { Text = question });
        panel.Children.Add(box);
        panel.Children.Add(buttons);
        var w = new Window { Title = title, Owner = this, Content = panel, SizeToContent = SizeToContent.WidthAndHeight, ResizeMode = ResizeMode.NoResize,
            WindowStartupLocation = WindowStartupLocation.CenterOwner, Background = Background, Foreground = Foreground, FontFamily = FontFamily, FontSize = FontSize, ShowInTaskbar = false };
        ok.Click += (_, _) => w.DialogResult = true;
        w.Loaded += (_, _) => { box.Focus(); box.SelectAll(); };
        return w.ShowDialog() == true ? box.Text : null;
    }

    void Backups_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            var root = BackupsRoot();
            var latest = Backup.Latest(game, root);
            if (latest == null && Backup.Run(game, root) is { } created)
            {
                latest = Backup.Latest(game, root) ?? (created, DateTime.Now, 0);
                if (conn == null && !connecting) ShowOffline(game);
            }
            if (latest is not { } b) { Note(L.T("No saves found for this game yet.")); return; }
            Process.Start("explorer.exe", $"/select,\"{b.Path}\"");
            var stamp = b.Created.ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture);
            Note(b.Skipped > 0
                ? L.F("Latest save backup: {0} ({1} open files skipped).", stamp, b.Skipped)
                : L.F("Latest save backup: {0}.", stamp), error: false);
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { Note(L.T("Save backup failed:") + " " + ex.Message); }
    }

    void Remote_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            if (remote == null)
            {
                remote = new RemoteServer(cmd => Dispatcher.BeginInvoke(() => OnRemoteCommand(cmd)));
                RemoteButton.Content = L.T("Phone remote (on)");
                PushRemoteSnapshot();
            }
        }
        catch (Exception ex) { Note(L.T("Couldn't start phone remote:") + " " + ex.Message); return; }

        var qrImg = RenderQrImage(QrCode.Encode(remote.Url));
        var urlBox = new TextBox { Text = remote.Url, IsReadOnly = true, MinWidth = 300, Margin = new Thickness(0, 10, 0, 14), TextAlignment = TextAlignment.Center };
        var copy = new Button { Content = L.T("Copy link"), Style = (Style)FindResource("Action") };
        var stop = new Button { Content = L.T("Stop remote"), Margin = new Thickness(8, 0, 0, 0) };
        var close = new Button { Content = L.T("Close"), IsDefault = true, IsCancel = true, Margin = new Thickness(8, 0, 0, 0) };
        var buttons = new StackPanel { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right };
        buttons.Children.Add(copy);
        buttons.Children.Add(stop);
        buttons.Children.Add(close);
        var panel = new StackPanel { Margin = new Thickness(22), MaxWidth = 360 };
        panel.Children.Add(new TextBlock { Text = L.T("Scan this QR code with your phone or tablet on the same Wi-Fi:"), TextWrapping = TextWrapping.Wrap });
        panel.Children.Add(new Border { Background = Brushes.White, CornerRadius = new CornerRadius(12), Padding = new Thickness(12), Margin = new Thickness(0, 14, 0, 4), HorizontalAlignment = HorizontalAlignment.Center, Child = qrImg });
        panel.Children.Add(urlBox);
        panel.Children.Add(buttons);
        var w = new Window { Title = L.T("Phone remote"), Owner = this, Content = panel, SizeToContent = SizeToContent.WidthAndHeight, ResizeMode = ResizeMode.NoResize,
            WindowStartupLocation = WindowStartupLocation.CenterOwner, Background = Background, Foreground = Foreground, FontFamily = FontFamily, FontSize = FontSize, ShowInTaskbar = false };
        copy.Click += (_, _) => { Clipboard.SetText(remote!.Url); Note(L.T("Link copied."), error: false); };
        stop.Click += (_, _) => { remote?.Dispose(); remote = null; RemoteButton.Content = L.T("Phone remote"); w.Close(); Note(L.T("Phone remote stopped."), error: false); };
        close.Click += (_, _) => w.Close();
        w.ShowDialog();
    }

    static Image RenderQrImage(bool[,] matrix)
    {
        int n = matrix.GetLength(0);
        const int quiet = 4;
        int total = n + quiet * 2;
        var geom = new StreamGeometry();
        using (var ctx = geom.Open())
        {
            for (int y = 0; y < n; y++)
                for (int x = 0; x < n; x++)
                {
                    if (!matrix[x, y]) continue;
                    double px = x + quiet, py = y + quiet;
                    ctx.BeginFigure(new Point(px, py), isFilled: true, isClosed: true);
                    ctx.LineTo(new Point(px + 1, py), isStroked: false, isSmoothJoin: false);
                    ctx.LineTo(new Point(px + 1, py + 1), isStroked: false, isSmoothJoin: false);
                    ctx.LineTo(new Point(px, py + 1), isStroked: false, isSmoothJoin: false);
                }
        }
        geom.Freeze();
        var group = new DrawingGroup();
        group.Children.Add(new GeometryDrawing(Brushes.White, null, new RectangleGeometry(new Rect(0, 0, total, total))));
        group.Children.Add(new GeometryDrawing(Brushes.Black, null, geom));
        group.Freeze();
        var img = new Image { Source = new DrawingImage(group), Width = 210, Height = 210, Stretch = Stretch.Uniform };
        RenderOptions.SetEdgeMode(img, EdgeMode.Aliased);
        return img;
    }

    void OnRemoteCommand(RemoteServer.RemoteCommand cmd)
    {
        if (cmd.Op == "pin") { TogglePin(cmd.Id); return; }
        if (conn == null || !rows.TryGetValue(cmd.Id, out var r) || !infos.TryGetValue(cmd.Id, out var c) || !r.Body.IsEnabled) return;
        switch (cmd.Op)
        {
            case "toggle" when r.Toggle != null:
                r.Toggle.IsChecked = cmd.Value != 0;
                break;
            case "number":
                if (r.Pick != null && c.Options is { } opts)
                {
                    int idx = Array.FindIndex(opts, o => NumberOption(o) == cmd.Value);
                    if (idx >= 0) r.Pick.SelectedIndex = idx;
                }
                else if (r.Number != null)
                {
                    r.Number.Text = Fmt(cmd.Value);
                    SetNumber(c, r.Number);
                }
                break;
            case "action":
                conn.Send(new Message { Type = "action", CheatId = c.Id, Value = cmd.Value, Text = cmd.Text, Key = cmd.Key });
                break;
        }
    }

    void PushRemoteSnapshot()
    {
        if (remote == null) return;
        using var ms = new MemoryStream();
        using (var w = new System.Text.Json.Utf8JsonWriter(ms))
        {
            w.WriteStartObject();
            w.WriteString("game", shownGame.Title);
            w.WriteString("status", Status.Text);
            w.WriteString("tone", statusTone);
            w.WriteBoolean("connected", conn != null && !offlineView);
            w.WriteString("toast", Toast.Visibility == Visibility.Visible ? MessageLine.Text : "");
            w.WriteBoolean("toastBad", toastError);
            w.WriteString("setLabel", L.T("Set"));
            w.WriteString("pinnedTitle", L.T("Pinned"));
            w.WritePropertyName("rows");
            w.WriteStartArray();
            foreach (var c in infos.Values)
            {
                if (!rows.TryGetValue(c.Id, out var r) || c.Kind == CheatKind.Info) continue;
                var (lbl, note, rowVerb) = CheatText.Row(c);
                w.WriteStartObject();
                w.WriteString("id", c.Id);
                w.WriteString("en", c.Name);
                w.WriteString("label", L.C(lbl));
                if (note != null) w.WriteString("note", L.C(note));
                w.WriteString("group", L.C(c.Group));
                w.WriteNumber("kind", (int)c.Kind);
                w.WriteNumber("val", r.Toggle != null ? (r.Toggle.IsChecked == true ? 1 : 0) : c.Value);
                w.WriteBoolean("pinned", Gs.Pinned.Contains(c.Id));
                w.WriteBoolean("broken", !r.Body.IsEnabled && !offlineView);
                if (c.Kind == CheatKind.Number && c.Options is { Length: > 0 } nOpts)
                {
                    w.WritePropertyName("opts");
                    w.WriteStartArray();
                    foreach (var o in nOpts) { w.WriteStartObject(); w.WriteString("l", L.C(CheatText.OptionLabel(o))); w.WriteString("v", OptionValue(o)); w.WriteEndObject(); }
                    w.WriteEndArray();
                }
                if (c.Kind is CheatKind.Action or CheatKind.List && c.ArgsHint == null)
                {
                    var verbs = c.Verbs?.Select(L.C).ToArray() ?? new[] { rowVerb != null ? L.C(rowVerb) : L.T("Toggle") };
                    w.WritePropertyName("verbs");
                    w.WriteStartArray();
                    foreach (var v in verbs) w.WriteStringValue(v);
                    w.WriteEndArray();
                }
                if (c.Kind == CheatKind.List && r.Entries.Length > 0)
                {
                    w.WritePropertyName("entries");
                    w.WriteStartArray();
                    foreach (var (ek, el) in r.Entries.Take(200)) { w.WriteStartObject(); w.WriteString("k", ek); w.WriteString("l", el); w.WriteEndObject(); }
                    w.WriteEndArray();
                }
                w.WriteEndObject();
            }
            w.WriteEndArray();
            w.WriteEndObject();
        }
        remote.UpdateSnapshot(System.Text.Encoding.UTF8.GetString(ms.ToArray()));
    }

    // Bug reports: zips this game's logs and shows the file in Explorer.
    void Logs_Click(object sender, RoutedEventArgs e)
    {
        try
        {
            string? dir = null;
            using (var p = Running()) if (p != null && ExePath(p) is { } exe) dir = Path.GetDirectoryName(exe);
            if (dir == null && game.ModuleType == "bepinex") dir = SteamGameDir();
            var info = $"K78 Cheat Hub {typeof(MainWindow).Assembly.GetName().Version}\nGame: {game.Title}\nGame version (from its module): {(game == connGame ? connVersion : "")}\n"
                + $"Status: {Status.Text}\nLast message: {MessageLine.Text}\nWindows: {Environment.OSVersion}\n";
            var zip = Logs.Bundle(Connector.AppDir, game, dir, Path.Combine(Connector.AppDir, "logs"), info, DateTime.Now);
            Process.Start("explorer.exe", $"/select,\"{zip}\"");
            Note(L.T("Logs zipped. Attach the file to your bug report; it holds folder paths from this PC."), error: false);
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException) { Note(L.T("Couldn't collect the logs:") + " " + ex.Message); }
    }

    // Small caps label with wide letter spacing (WPF has none, so hair spaces): "Player" -> "P L A Y E R".
    static string Tracked(string s) => string.Join("\u200A", s.ToUpperInvariant().ToCharArray());

    // Sidebar entry: group name and how many of its cheats are on (hidden at 0).
    ListBoxItem NavItem(string key, string label, FrameworkElement section)
    {
        var count = new TextBlock { FontSize = 11, FontWeight = FontWeights.SemiBold, Foreground = (Brush)FindResource("Badge"),
            HorizontalAlignment = HorizontalAlignment.Center, VerticalAlignment = VerticalAlignment.Center };
        var badge = new Border { Background = (Brush)FindResource("Selected"), CornerRadius = new CornerRadius(9), MinWidth = 18, Height = 18, Padding = new Thickness(5, 0, 5, 0), Child = count };
        badge.SetBinding(VisibilityProperty, new System.Windows.Data.Binding("Text") { Source = count, Converter = new HideWhenZero() });
        badges[key] = count;
        var dock = new DockPanel();
        DockPanel.SetDock(badge, Dock.Right);
        dock.Children.Add(badge);
        dock.Children.Add(new TextBlock { Text = label, VerticalAlignment = VerticalAlignment.Center, TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 6, 0, 6) });
        return new ListBoxItem { Content = dock, Tag = section, ToolTip = label };
    }

    sealed class HideWhenZero : System.Windows.Data.IValueConverter
    {
        public object Convert(object v, Type t, object p, CultureInfo c) => v is string s && s.Length > 0 && s != "0" ? Visibility.Visible : Visibility.Collapsed;
        public object ConvertBack(object v, Type t, object p, CultureInfo c) => throw new NotSupportedException();
    }

    void GroupNav_SelectionChanged(object sender, SelectionChangedEventArgs e)
    {
        if (GroupNav.SelectedItem is ListBoxItem { Tag: FrameworkElement section })
            GlideTo(ListScroll.VerticalOffset + section.TranslatePoint(new Point(), ListScroll).Y);
        GroupNav.SelectedItem = null; // a jump, not a mode: the next click on the same group works again
    }

    // Smooth scrolling (WPF has none): wheel and sidebar jumps set a target, each frame moves a fifth of the way there.
    double glideTarget = double.NaN;

    void ListScroll_PreviewMouseWheel(object sender, System.Windows.Input.MouseWheelEventArgs e)
    {
        // An open drop-down holds the mouse; its list takes the wheel (App.ComboWheel), the page stays put.
        if (System.Windows.Input.Mouse.Captured is ComboBox { IsDropDownOpen: true }) return;
        GlideTo((double.IsNaN(glideTarget) ? ListScroll.VerticalOffset : glideTarget) - e.Delta);
        e.Handled = true;
    }

    void GlideTo(double offset)
    {
        if (double.IsNaN(glideTarget)) CompositionTarget.Rendering += GlideStep;
        glideTarget = Math.Clamp(offset, 0, ListScroll.ScrollableHeight);
    }

    void GlideStep(object? sender, EventArgs e)
    {
        var off = ListScroll.VerticalOffset;
        var next = off + (glideTarget - off) * 0.2;
        if (Math.Abs(glideTarget - next) < 0.5)
        {
            next = glideTarget;
            glideTarget = double.NaN;
            CompositionTarget.Rendering -= GlideStep;
        }
        ListScroll.ScrollToVerticalOffset(next);
    }

    // Name | input (one shared width, so all inputs line up at the right) | hotkey.
    static Grid NewRowGrid(Thickness margin)
    {
        var grid = new Grid { Margin = margin };
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto, SharedSizeGroup = "Input" });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(84) });
        return grid;
    }

    Button PinButton(string id)
    {
        var btn = new Button
        {
            Style = (Style)FindResource("Ghost"), Width = 24, Height = 24, FontSize = 14,
            VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(0, 0, 6, 0),
            ToolTip = L.T("Pin or unpin this cheat at the top"),
        };
        StylePinButton(btn, Gs.Pinned.Contains(id));
        btn.Click += (_, e) => { TogglePin(id); e.Handled = true; };
        return btn;
    }

    // "Max health (saved to character)" -> name "Max health", note "Saved to character".
    FrameworkElement Label(string name, string? note, string? tip = null, Button? pin = null)
    {
        var panel = new StackPanel { VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(0, 0, 12, 0), ToolTip = tip, Background = Brushes.Transparent };
        panel.Children.Add(new TextBlock { Text = name, FontWeight = FontWeights.Medium, TextWrapping = TextWrapping.Wrap });
        if (note != null) panel.Children.Add(new TextBlock { Text = note, FontSize = 11, Foreground = (Brush)FindResource("Dim"), Margin = new Thickness(0, 1, 0, 0), TextWrapping = TextWrapping.Wrap });
        if (pin == null) return panel;
        var dock = new DockPanel();
        DockPanel.SetDock(pin, Dock.Left);
        dock.Children.Add(pin);
        dock.Children.Add(panel);
        return dock;
    }

    void Place(Grid grid, UIElement e, int column, int span = 1)
    {
        Grid.SetColumn(e, column);
        Grid.SetColumnSpan(e, span);
        grid.Children.Add(e);
    }

    TextBlock Dim(string text) =>
        new() { Text = text, FontSize = 11, Foreground = (Brush)FindResource("Dim"), VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(10, 0, 6, 0) };

    // Wraps only on a second line (SecondLine): the shared input column gives it all the width it wants.
    static WrapPanel Controls() => new() { Orientation = Orientation.Horizontal, HorizontalAlignment = HorizontalAlignment.Right, VerticalAlignment = VerticalAlignment.Center };

    static readonly Geometry ResetIcon = Geometry.Parse("M2,7 A5,5 0 1 0 3.5,3.5 M3.5,0.5 L3.5,3.5 L6.5,3.5");

    // A pick list from "Label=value" options.
    static ComboBox Picker(string[] options)
    {
        var combo = new ComboBox { MinWidth = 150, VerticalAlignment = VerticalAlignment.Center };
        foreach (var o in options) combo.Items.Add(L.C(CheatText.OptionLabel(o)));
        return combo;
    }

    static string OptionValue(string option) => option[(option.IndexOf('=') + 1)..];

    // A Number row's option; NaN when it holds no number: it never matches a value and is never sent.
    static double NumberOption(string option) =>
        double.TryParse(OptionValue(option), NumberStyles.Float, CultureInfo.InvariantCulture, out var v) ? v : double.NaN;

    FrameworkElement BuildRow(CheatInfo c, int order, bool offline)
    {
        var row = new Row { Order = order };
        var grid = NewRowGrid(new Thickness(0));
        var (name, note, rowVerb) = CheatText.Row(c);
        name = L.C(name);
        note = note == null ? null : L.C(note);
        var tip = c.Tip == null ? null : L.C(c.Tip);
        var pin = PinButton(c.Id);
        row.PinBtn = pin;
        switch (c.Kind)
        {
            case CheatKind.Toggle:
                var cb = new CheckBox { Style = (Style)FindResource("RowSwitch"), Content = Label(name, note, tip), MinHeight = 32, IsEnabled = !offline };
                // Checked/Unchecked, not Click: UI Automation's Toggle changes IsChecked without a Click.
                RoutedEventHandler changed = (_, _) =>
                {
                    if (updating) return; // the module's own state report, nothing to send back
                    SetToggle(c.Id, cb.IsChecked == true);
                    row.Root.Tag = cb.IsChecked == true ? "on" : null;
                    CountOn();
                    PushRemoteSnapshot();
                };
                cb.Checked += changed;
                cb.Unchecked += changed;
                row.Toggle = cb;
                var toggleDock = new DockPanel();
                DockPanel.SetDock(pin, Dock.Left);
                toggleDock.Children.Add(pin);
                toggleDock.Children.Add(cb);
                Place(grid, toggleDock, 0, 2);
                break;

            case CheatKind.Number:
                Place(grid, Label(name, note, tip, pin), 0);
                if (c.Options is { Length: > 0 } values)
                {
                    var pick = Picker(values);
                    pick.HorizontalAlignment = HorizontalAlignment.Right;
                    pick.SelectionChanged += (_, _) =>
                    {
                        if (updating || pick.SelectedIndex < 0 || double.IsNaN(NumberOption(values[pick.SelectedIndex]))) return;
                        conn?.Send(new Message { Type = "set", CheatId = c.Id, Value = NumberOption(values[pick.SelectedIndex]) });
                    };
                    row.Pick = pick;
                    row.InputHost = pick;
                    Place(grid, pick, 1);
                    break;
                }
                var panel = Controls();
                var digits = new[] { Fmt(c.Min), Fmt(c.Max), Fmt(c.Value) }.Max(s => s.Length) + 2; // room to type a little past the range
                var box = new TextBox { Width = Math.Max(80, 30 + 9 * digits), Text = Fmt(c.Value), TextAlignment = TextAlignment.Center, /* Right-aligned content scrolls its last digit under the pill edge */ ToolTip = L.F("{0} to {1}", Fmt(c.Min), Fmt(c.Max)) };
                var set = new Button { Style = (Style)FindResource("Action"), Content = L.T("Set"), Margin = new Thickness(8, 0, 0, 0) };
                set.Click += (_, _) => SetNumber(c, box);
                box.KeyDown += (_, e) => { if (e.Key == System.Windows.Input.Key.Enter) SetNumber(c, box); };
                panel.Children.Add(Dim($"{Fmt(c.Min)} – {Fmt(c.Max)}"));
                panel.Children.Add(box);
                panel.Children.Add(set);
                if (c.Default is double d)
                {
                    var reset = new Button
                    {
                        Style = (Style)FindResource("Ghost"), Margin = new Thickness(4, 0, 0, 0), ToolTip = L.F("Back to {0}", Fmt(d)),
                        Content = new System.Windows.Shapes.Path { Data = ResetIcon, Stroke = (Brush)FindResource("Soft"), StrokeThickness = 1.6, StrokeStartLineCap = PenLineCap.Round, StrokeEndLineCap = PenLineCap.Round },
                    };
                    System.Windows.Automation.AutomationProperties.SetName(reset, L.F("Reset to {0}", Fmt(d)));
                    reset.Click += (_, _) => { box.Text = Fmt(d); SetNumber(c, box); };
                    panel.Children.Add(reset);
                }
                row.Number = box;
                row.InputHost = panel;
                Place(grid, panel, 1);
                break;

            case CheatKind.Info:
                Place(grid, Label(name, note, tip, pin), 0);
                row.Lines = new StackPanel { HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Center };
                Place(grid, row.Lines, 1, 2);
                break;

            default:
                var verb = c.Verbs != null || c.Kind == CheatKind.List ? "" : rowVerb != null ? L.C(rowVerb) : L.T("Toggle");
                Place(grid, Label(name, note, tip, pin), 0);
                var inputs = Controls();
                Func<string?> args = () => null;
                if (c.Kind == CheatKind.List)
                {
                    var filter = new TextBox { Width = 110, Tag = L.T("Filter"), ToolTip = L.T("Type part of a name"), Visibility = Visibility.Collapsed, Margin = new Thickness(0, 0, 8, 0) };
                    var list = new ComboBox { Width = 240, VerticalAlignment = VerticalAlignment.Center };
                    filter.TextChanged += (_, _) => { ShowEntries(row); LoadChildren(c.Id); };
                    list.SelectionChanged += (_, _) => { if (!updating) LoadChildren(c.Id); };
                    row.List = list;
                    row.Filter = filter;
                    inputs.Children.Add(filter);
                    inputs.Children.Add(list);
                }
                if (c.Options is { Length: > 0 } opts)
                {
                    var pick = Picker(opts);
                    pick.SelectedIndex = 0;
                    args = () => OptionValue(opts[Math.Max(0, pick.SelectedIndex)]);
                    inputs.Children.Add(pick);
                }
                else if (c.ArgsHint != null)
                {
                    var fields = ArgFields.Parse(c.ArgsHint);
                    var boxes = new List<TextBox>();
                    foreach (var (english, key) in fields)
                    {
                        var items = key == "itemId" && itemNames != null;
                        // The label sits in the box as a placeholder, so the row stays narrow.
                        var fieldLabel = L.C(english);
                        var tb = items ? ItemSearch(() => RunAction(c, args)) : new TextBox { Width = key == "name" ? 120 : Math.Max(84, 44 + fieldLabel.Sum(ch => ch < 0x2E80 ? 8 : 14)) /* Chinese, Japanese and Korean letters are wider */, Tag = fieldLabel, ToolTip = fieldLabel };
                        if (inputs.Children.Count > 0) tb.Margin = new Thickness(8, 0, 0, 0);
                        if (!items) tb.KeyDown += (_, e) => { if (e.Key == System.Windows.Input.Key.Enter) RunAction(c, args); };
                        boxes.Add(tb);
                        inputs.Children.Add(tb);
                    }
                    args = () => ArgFields.Build(fields.Select(f => f.key).ToArray(), fields.Select((f, i) => ArgText(f.key, boxes[i].Text)).ToArray());
                }
                var verbs = c.Verbs?.Select(L.C).ToArray() ?? (verb.Length > 0 ? new[] { verb } : Array.Empty<string>());
                for (int v = 0; v < verbs.Length; v++)
                {
                    int index = v;
                    var btn = new Button { Style = (Style)FindResource(v == 0 ? "Action" : typeof(Button)), MinWidth = 76, Content = verbs[v], ToolTip = name, Margin = new Thickness(inputs.Children.Count > 0 ? 8 : 0, 0, 0, 0) };
                    btn.Click += (_, _) => RunAction(c, args, index, row);
                    inputs.Children.Add(btn);
                }
                row.InputHost = inputs;
                Place(grid, inputs, 1);
                break;
        }
        if (offline && row.InputHost != null) { row.InputHost.IsEnabled = false; row.InputHost.Opacity = 0.45; }

        if (c.Kind == CheatKind.Toggle || c.Kind == CheatKind.Action)
        {
            var hk = new TextBox
            {
                Style = (Style)FindResource("KeyBox"), Width = 66, IsReadOnly = true, IsReadOnlyCaretVisible = false,
                Cursor = System.Windows.Input.Cursors.Hand, HorizontalAlignment = HorizontalAlignment.Center,
                Text = Gs.Hotkeys.TryGetValue(c.Id, out var k) ? k : "", ToolTip = HotkeyHelp,
            };
            hk.PreviewMouseLeftButtonDown += (_, e) => { if (!hk.IsKeyboardFocusWithin) { hk.Focus(); e.Handled = true; } };
            hk.GotKeyboardFocus += (_, _) => hk.Tag = "...";
            hk.LostKeyboardFocus += (_, _) => hk.Tag = "";
            hk.PreviewKeyDown += (_, e) =>
            {
                var pressed = e.Key == System.Windows.Input.Key.System ? e.SystemKey : e.Key;
                if (pressed is System.Windows.Input.Key.Tab) return;
                if (pressed is System.Windows.Input.Key.LeftShift or System.Windows.Input.Key.RightShift
                    or System.Windows.Input.Key.LeftCtrl or System.Windows.Input.Key.RightCtrl
                    or System.Windows.Input.Key.LeftAlt or System.Windows.Input.Key.RightAlt
                    or System.Windows.Input.Key.LWin or System.Windows.Input.Key.RWin) { e.Handled = true; return; }
                if (pressed == System.Windows.Input.Key.Escape) { System.Windows.Input.Keyboard.ClearFocus(); e.Handled = true; return; }
                if (pressed == System.Windows.Input.Key.Back)
                {
                    hk.Text = "";
                    SetHotkey(c.Id, "");
                    System.Windows.Input.Keyboard.ClearFocus();
                    Note(L.T("Hotkey cleared."), error: false);
                    e.Handled = true;
                    return;
                }
                int vk = System.Windows.Input.KeyInterop.VirtualKeyFromKey(pressed);
                if (Win32Key.FromVk(vk) is { } keyName)
                {
                    hk.Text = keyName;
                    SetHotkey(c.Id, keyName);
                    System.Windows.Input.Keyboard.ClearFocus();
                }
                else Note(L.T("Use F1-F24, A-Z, 0-9, NumPad0-9, Insert, Delete, Home, End, PageUp or PageDown."));
                e.Handled = true;
            };
            Place(grid, hk, 2);
        }
        // Wide controls (lists, info lines, several buttons) go on a second line under the name, outside the shared
        // input column: in it, one wide row would push every row's name out of view. Build moves other wide rows (MaxInput).
        if (c.Kind == CheatKind.List || c.Kind == CheatKind.Info || c.Verbs is { Length: > 2 }) SecondLine(grid);
        var brokenNote = new TextBlock { FontSize = 11, Foreground = (Brush)FindResource("Bad"), TextWrapping = TextWrapping.Wrap, Margin = new Thickness(0, 2, 0, 2), Visibility = Visibility.Collapsed };
        var body = new StackPanel();
        body.Children.Add(grid);
        body.Children.Add(brokenNote);
        var band = new Border { Style = (Style)FindResource("Row"), Child = body, Margin = new Thickness(0, 0, 0, 2) };
        row.Root = band;
        row.Body = grid;
        row.BrokenNote = brokenNote;
        rows[c.Id] = row;
        return band;
    }

    static void SecondLine(Grid grid)
    {
        grid.ColumnDefinitions[1].SharedSizeGroup = null;
        grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        foreach (FrameworkElement e in grid.Children)
        {
            int col = Grid.GetColumn(e);
            Grid.SetRow(e, col == 0 ? 0 : 1);
            if (col == 0) Grid.SetColumnSpan(e, 3);
            if (col == 1) { Grid.SetColumn(e, 0); Grid.SetColumnSpan(e, 2); e.HorizontalAlignment = HorizontalAlignment.Left; }
            if (col == 1 && e is WrapPanel wrap) foreach (FrameworkElement x in wrap.Children) x.Margin = new Thickness(x.Margin.Left, 6, x.Margin.Right, 0); // so each line has the gap
            else if (col == 1) e.Margin = new Thickness(0, 6, 0, 0);
            if (col == 2) e.Margin = new Thickness(0, 6, 0, 0);
        }
    }

    // Undoes SecondLine for a row that got its second line from FitRows.
    static void FirstLine(Grid grid)
    {
        grid.ColumnDefinitions[1].SharedSizeGroup = "Input";
        grid.RowDefinitions.Clear();
        foreach (FrameworkElement e in grid.Children)
        {
            int row = Grid.GetRow(e), col = Grid.GetColumn(e);
            Grid.SetRow(e, 0);
            if (row == 0) Grid.SetColumnSpan(e, 1); // the name
            else if (col == 0)
            {
                Grid.SetColumn(e, 1); Grid.SetColumnSpan(e, 1); e.HorizontalAlignment = HorizontalAlignment.Right;
                if (e is WrapPanel wrap) foreach (FrameworkElement x in wrap.Children) x.Margin = new Thickness(x.Margin.Left, 0, x.Margin.Right, 0);
                else e.Margin = new Thickness(0);
            }
            else e.Margin = new Thickness(0); // the hotkey
        }
    }

    // Width the name's longest word needs, with the pin and the gap: a narrower name column breaks it mid-word.
    static double LongestWord(Grid grid)
    {
        var name = grid.Children.OfType<FrameworkElement>().Where(e => Grid.GetColumn(e) == 0).Select(FirstText).FirstOrDefault(t => t != null);
        if (name == null) return 0;
        var face = new Typeface(name.FontFamily, name.FontStyle, name.FontWeight, name.FontStretch);
        double dip = VisualTreeHelper.GetDpi(name).PixelsPerDip;
        return name.Text.Split(' ', '-', '/').Max(w => new FormattedText(w, CultureInfo.CurrentUICulture, FlowDirection.LeftToRight, face, name.FontSize, Brushes.Black, dip).Width)
            + 30 + 12 + 2; // pin button with its margin, the label's right margin, rounding
    }

    static TextBlock? FirstText(object o) => o as TextBlock
        ?? (o is DependencyObject d ? LogicalTreeHelper.GetChildren(d).Cast<object>().Select(FirstText).FirstOrDefault(t => t != null) : null);

    // A row whose name's longest word does not fit beside the shared input column and the hotkey column puts its
    // controls under the name (WPF would break the word mid-way), and goes back to one line once the window is wider.
    void FitRows()
    {
        var fit = rows.Values.Where(r => r.NameWord > 0).ToList();
        double width = rows.Values.Select(r => r.Body.ActualWidth).DefaultIfEmpty(0).Max();
        if (fit.Count == 0 || width <= 0) return;
        // shortcut: the shared column is taken as the widest input of all these rows, moved ones included, so a row
        // may move a little early; compute the column from the rows that stay if that ever shows.
        double shared = fit.Max(r => r.InputHost!.DesiredSize.Width);
        foreach (var r in fit)
        {
            bool narrow = r.NameWord + shared + 84 > width;
            if (narrow == r.Narrow) continue;
            r.Narrow = narrow;
            if (narrow) SecondLine(r.Body); else FirstLine(r.Body);
        }
    }

    void RunAction(CheatInfo c, Func<string?> args, int verb = 0, Row? row = null)
    {
        string? text;
        try { text = args(); }
        catch (ArgumentException ex) { Note($"{Shown(c)}: {ex.Message}"); return; }
        string? key = null;
        if (c.Kind == CheatKind.List && (key = SelectedKey(row!)) == null) { Note(Shown(c) + ": " + L.T("pick an entry first.")); return; }
        Note("");
        conn?.Send(new Message { Type = "action", CheatId = c.Id, Text = text, Value = verb, Key = key });
    }

    // The item field takes a picked "Name (id)", an ID or a full name; the module gets the ID.
    string ArgText(string key, string text)
    {
        if (key != "itemId" || itemNames == null || text.Trim().Length == 0) return text;
        return ItemPick.Resolve(text, itemNames)?.ToString(CultureInfo.InvariantCulture)
            ?? throw new ArgumentException(L.F("no item called \"{0}\"; pick one from the list", text.Trim()));
    }

    // Search box: typing lists matching item names below it; arrows and Enter or a click pick one,
    // Enter with nothing to pick runs the action.
    TextBox ItemSearch(Action run)
    {
        var tb = new TextBox { Width = 170, Tag = L.T("Item name or ID"), ToolTip = L.T("Type part of a name, then pick from the list") };
        var list = new ListBox { MaxHeight = 280, Background = Brushes.Transparent, BorderThickness = new Thickness(0) };
        ScrollViewer.SetHorizontalScrollBarVisibility(list, ScrollBarVisibility.Disabled);
        var popup = new System.Windows.Controls.Primitives.Popup
        {
            PlacementTarget = tb, Placement = System.Windows.Controls.Primitives.PlacementMode.Bottom, VerticalOffset = 4,
            StaysOpen = false, AllowsTransparency = true,
            Child = new Border { Background = new SolidColorBrush(Color.FromRgb(0x16, 0x18, 0x1E)), BorderBrush = (Brush)FindResource("Line"),
                BorderThickness = new Thickness(1), CornerRadius = new CornerRadius(9), Padding = new Thickness(4), MinWidth = 280, Child = list },
        };
        bool picking = false;
        void Pick()
        {
            if (list.SelectedItem is not string s) return;
            picking = true;
            tb.Text = s;
            tb.CaretIndex = s.Length;
            picking = false;
            popup.IsOpen = false;
        }
        tb.TextChanged += (_, _) =>
        {
            if (picking) return;
            var found = ItemPick.Matches(tb.Text, itemNames!, 60);
            list.ItemsSource = found;
            list.SelectedIndex = found.Length > 0 ? 0 : -1;
            popup.IsOpen = found.Length > 0 && tb.IsKeyboardFocused;
        };
        tb.PreviewKeyDown += (_, e) =>
        {
            var open = popup.IsOpen && list.Items.Count > 0;
            switch (e.Key)
            {
                case System.Windows.Input.Key.Down when open:
                    list.SelectedIndex = Math.Min(list.Items.Count - 1, list.SelectedIndex + 1);
                    list.ScrollIntoView(list.SelectedItem);
                    e.Handled = true;
                    break;
                case System.Windows.Input.Key.Up when open:
                    list.SelectedIndex = Math.Max(0, list.SelectedIndex - 1);
                    list.ScrollIntoView(list.SelectedItem);
                    e.Handled = true;
                    break;
                case System.Windows.Input.Key.Escape when open:
                    popup.IsOpen = false;
                    e.Handled = true;
                    break;
                case System.Windows.Input.Key.Enter:
                    if (open) Pick(); else run();
                    e.Handled = true;
                    break;
            }
        };
        list.PreviewMouseLeftButtonUp += (_, _) => Pick();
        return tb;
    }

    void Update(CheatInfo[] cheats, bool playCue = true)
    {
        updating = true;
        bool? cue = null;
        foreach (var c in cheats)
        {
            infos[c.Id] = c;
            if (!rows.TryGetValue(c.Id, out var r)) continue;
            if (r.Toggle != null)
            {
                bool want = c.Value != 0;
                if (playCue && conn != null && !offlineView && r.Toggle.IsChecked != want && !resent.Contains(c.Id))
                    cue = want;
                r.Toggle.IsChecked = want;
                r.Root.Tag = want ? "on" : null;
            }
            if (r.Number != null && !r.Number.IsKeyboardFocusWithin) r.Number.Text = Fmt(c.Value);
            if (r.Pick != null && (c.Options ?? infos[c.Id].Options) is { } opts)
                r.Pick.SelectedIndex = Array.FindIndex(opts, o => NumberOption(o) == c.Value);
            if (!offlineView)
            {
                // The reason sits in the row: WPF shows no tooltip on a disabled control.
                r.Body.IsEnabled = !c.Broken;
                r.Body.Opacity = c.Broken ? 0.45 : 1;
                r.BrokenNote.Text = c.Broken ? L.T("Broken:") + " " + (c.Error ?? L.T("the game update changed this cheat's code")) : "";
                r.BrokenNote.Visibility = c.Broken ? Visibility.Visible : Visibility.Collapsed;
            }
        }
        CountOn();
        updating = false;
        if (cue is bool b && settings.SoundCues) SoundCue.Play(b);
        PushRemoteSnapshot();
    }

    void CountOn()
    {
        foreach (var (group, count) in badges)
        {
            count.Text = (group == "__pinned__"
                ? rows.Count(r => Gs.Pinned.Contains(r.Key) && r.Value.Toggle?.IsChecked == true)
                : rows.Count(r => r.Value.Toggle?.IsChecked == true && infos[r.Key].Group == group)).ToString(CultureInfo.InvariantCulture);
        }
    }

    // Sent on every hello, not once per connection: a Lua game can replace its state (Hades on every save load), and
    // the module's fresh host starts with everything off. Toggles stay remembered until a state shows them on again.
    void SendRemembered(Connector c, CheatInfo[] hello)
    {
        c.Send(new Message { Type = "hotkeys", Hotkeys = new Dictionary<string, string>(Gs.Hotkeys) });
        resent = new HashSet<string>(Gs.ToResend(hello));
        foreach (var id in resent) c.Send(new Message { Type = "set", CheatId = id, Value = 1 });
    }

    // Toggles switched in the game (hotkeys) are remembered for auto-connect too.
    void RememberToggles(CheatInfo[] cheats)
    {
        bool changed = false;
        foreach (var c in cheats.Where(c => c.Kind == CheatKind.Toggle && !c.Broken))
        {
            if (c.Value != 0) resent.Remove(c.Id);
            if (c.Value == 0 && !resent.Contains(c.Id)) changed |= Gs.ActiveToggles.Remove(c.Id);
            else if (!Gs.ActiveToggles.Contains(c.Id))
            {
                Gs.ActiveToggles.Add(c.Id);
                changed = true;
            }
        }
        if (changed) Save();
    }

    void SetToggle(string id, bool on)
    {
        if (updating) return;
        resent.Remove(id);
        Gs.ActiveToggles.Remove(id);
        if (on) Gs.ActiveToggles.Add(id);
        Save();
        if (settings.SoundCues && conn != null) SoundCue.Play(on);
        conn?.Send(new Message { Type = "set", CheatId = id, Value = on ? 1 : 0 });
    }

    void SetNumber(CheatInfo c, TextBox box)
    {
        if (!double.TryParse(box.Text.Trim().Replace(',', '.'), NumberStyles.Float, CultureInfo.InvariantCulture, out var v))
        {
            Note(Shown(c) + ": " + L.T("not a number."));
            return;
        }
        Note("");
        if (c.Max > c.Min) v = Math.Clamp(v, c.Min, c.Max); // a Lua row may leave its bounds out (both 0)
        box.Text = Fmt(v);
        conn?.Send(new Message { Type = "set", CheatId = c.Id, Value = v });
    }

    void SetHotkey(string id, string key)
    {
        var old = Gs.Hotkeys.TryGetValue(id, out var cur) ? cur : "";
        if (old == key) return;
        if (key.Length == 0) Gs.Hotkeys.Remove(id); else Gs.Hotkeys[id] = key;
        Save();
        if (conn != null && connGame == shownGame)
            conn.Send(new Message { Type = "hotkeys", Hotkeys = new Dictionary<string, string>(Gs.Hotkeys) });
        if (key.Length > 0)
        {
            var dup = Gs.Hotkeys.FirstOrDefault(kv => kv.Key != id && string.Equals(kv.Value, key, StringComparison.OrdinalIgnoreCase));
            if (dup.Key != null) Note(L.F("{0} is also bound to {1}.", key, NameOf(dup.Key)));
            else Note(L.F("{0} bound to {1}.", key, NameOf(id)), error: false);
        }
    }

    static string Fmt(double v) => v.ToString("0.##", CultureInfo.InvariantCulture);
}
