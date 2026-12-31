using System.Diagnostics;
using System.IO;
using System.IO.Pipes;
using System.Runtime.CompilerServices;
using System.Text;
using Trainer.Core;

[assembly: InternalsVisibleTo("Trainer.Core.Tests")]

namespace TrainerApp;

// One connection to one game process. Events fire on a background thread once Start() is called.
internal sealed class Connector : IDisposable
{
    public event Action<Message>? Received;
    public event Action? Disconnected;
    public bool Closed { get; private set; } // the game side ended the connection

    void Lost() { Closed = true; Disconnected?.Invoke(); }

    NamedPipeClientStream? pipe;
    StreamWriter? writer;
    Action<Message>? direct;
    Action? begin;
    IDisposable? session;
    readonly object writeLock = new();

    public static string AppDir => AppContext.BaseDirectory;

    // The save backup started by ConnectAsync; it runs beside the injection (only reads the saves), so a large save
    // folder (KCD2 ~1 GB) no longer delays the connect. The window reports a failure as a note.
    public Task BackupTask { get; private set; } = Task.CompletedTask;

    public async Task ConnectAsync(GameEntry g, int pid, string backupsRoot)
    {
        var began = DateTime.Now; // the module logs a refusal during the injection, before the pipe wait
        var since = StartTime(pid);
        BackupTask = Task.Run(() => Backup.Run(g, backupsRoot, since: since));

        if (g.ModuleType == "g1rslot" && G1RSlotSession.ModEnabled())
        {
            var s = await G1RSlotSession.ConnectAsync(pid: pid);
            AttachSession(s, s.Send, s.Start);
            return;
        }

        if (g.Name == BG3FileSession.BG3Game)
        {
            var s = await BG3FileSession.ConnectAsync(BG3FileSession.BridgeDir, pid: pid);
            AttachSession(s, s.Send, s.Start);
            return;
        }

        if (g.ModuleType == "orfile" && ExePath(pid) is { } orExe)
        {
            var folder = ORFileSession.Folder(g.Name);
            if (ORFileSession.ModEnabled(Path.GetDirectoryName(orExe)!, HasModule(pid, "ue4ss.dll"), folder))
            {
                await ConnectOrFileAsync(ORFileSession.ModDir(Path.GetDirectoryName(orExe)!, folder), pid, g.Name);
                return;
            }
            if (g.ModuleDll == "") throw new InvalidOperationException(ORFileSession.LotFNoMod); // LotF: the mod is the only route
        }

        if (g.ModuleType == "bepinex")
        {
            var exe = ExePath(pid) ?? throw new InvalidOperationException(L.T("Start the game first."));
            var gameDir = Path.GetDirectoryName(exe)!;
            if (BepInExPlugin.Install(Path.Combine(AppDir, "games", g.Name), gameDir) is string todo) throw new InvalidOperationException(todo);
            // BepInEx loaded the plugin at game start, before ConnectAsync ran: read refusals from the process start time.
            await ConnectPipe(g, pid, Path.Combine(BepInExPlugin.PluginDir(gameDir), "module.log"), since ?? began,
                L.F("The hub's plugin didn't answer. See {0} and BepInEx\\LogOutput.log in the game folder.", Path.Combine(BepInExPlugin.PluginDir(gameDir), "module.log")));
            return;
        }

        var type = g.ModuleType is "g1rslot" or "orfile" ? "native" : g.ModuleType; // G1R / Oblivion Remastered without their mod: the injected module
        var (moduleDir, bootstrap) = await StartModuleAsync(g, pid, type);

        // LuaBridge (native) and JavaBridge (jni) write bridge.log, SeHost modules <module>.log; the managed modules module.log
        var log = g.ModuleDll == "LuaBridge.dll" || type.StartsWith("jni|") ? "bridge.log"
            : type == "native" ? Path.ChangeExtension(g.ModuleDll, ".log") : "module.log";
        await ConnectPipe(g, pid, Path.Combine(moduleDir, log), began,
            L.F("The game module didn't answer. See {0} and {1}.", Path.GetFileName(Path.GetDirectoryName(bootstrap)) + "\\bootstrap.log", Path.GetRelativePath(AppDir, Path.Combine(moduleDir, log))));
    }

    // Play needs the login checks of these games before the title screen, even with Auto-connect off.
    // Leave the pipe unopened: only Connect may apply remembered cheats or send hotkeys.
    internal static bool StartsOffline(GameEntry g) => g.Name is "Dark Souls III" or "Sekiro" or "Dark Souls Remastered";

    internal static async Task<bool> PrepareOfflineAsync(GameEntry g, DateTime launched)
    {
        var elapsed = Stopwatch.StartNew();
        while (elapsed.Elapsed < TimeSpan.FromSeconds(90))
        {
            var games = Process.GetProcessesByName(g.ProcessName);
            try
            {
                if (games.Length > 1) return false;
                if (games.Length == 1)
                {
                    var p = games[0];
                    if (p.StartTime < launched) return false;
                    if (p.MainWindowHandle != IntPtr.Zero) return await RequestOfflineAsync(g, p);
                }
            }
            finally { foreach (var p in games) p.Dispose(); }
            await Task.Delay(150);
        }
        return false;
    }

    static async Task<bool> RequestOfflineAsync(GameEntry g, Process p)
    {
        using var ready = new EventWaitHandle(false, EventResetMode.ManualReset,
            $@"Local\K78.{g.ModuleDll.Split('.')[0]}.Play.{p.Id}", out bool created);
        if (!created) return false;
        var began = DateTime.Now;
        var (dir, _) = await StartModuleAsync(g, p.Id, g.ModuleType);
        var log = Path.Combine(dir, Path.ChangeExtension(g.ModuleDll, ".log"));
        var elapsed = Stopwatch.StartNew();
        while (!p.HasExited && elapsed.Elapsed < TimeSpan.FromSeconds(60))
        {
            if (ready.WaitOne(0)) return true;
            if (Logs.Refusal(log, began) is { } why) throw new InvalidOperationException(why);
            await Task.Delay(500);
        }
        return false;
    }

    static async Task<(string moduleDir, string bootstrap)> StartModuleAsync(GameEntry g, int pid, string type)
    {
        var (injector, bootstrap) = Inject.Paths(AppDir, Inject.ArchOf(pid));
        var moduleDir = Inject.ModuleDir(AppDir, g.Name, ExePath(pid));
        Inject.WriteConfig(bootstrap, Path.Combine(moduleDir, g.ModuleDll), type, g.Method, Protocol.PipeName(pid));

        var psi = new ProcessStartInfo(injector, $"{pid} \"{bootstrap}\"")
            { RedirectStandardOutput = true, UseShellExecute = false, CreateNoWindow = true };
        using (var inj = Process.Start(psi)!)
        {
            var output = await inj.StandardOutput.ReadToEndAsync();
            await inj.WaitForExitAsync();
            if (inj.ExitCode != 0 && inj.ExitCode != 2) throw new InvalidOperationException($"Injector: {output.Trim()} (exit {inj.ExitCode})");
        }

        return (moduleDir, bootstrap);
    }

    internal void AttachSession(PolledSession s, Action<Message> send, Action start)
    {
        s.Received += m => Received?.Invoke(m);
        s.Disconnected += Lost;
        direct = send;
        session = s;
        begin = () => Task.Run(start);
    }

    // Starts delivering messages only after the caller has stored this Connector as active.
    public void Start() => Interlocked.Exchange(ref begin, null)?.Invoke();

    static string? ExePath(int pid)
    {
        try { using var p = Process.GetProcessById(pid); return p.MainModule?.FileName; }
        catch (Exception e) when (e is ArgumentException or InvalidOperationException or System.ComponentModel.Win32Exception) { return null; }
    }

    static DateTime? StartTime(int pid)
    {
        try { using var p = Process.GetProcessById(pid); return p.StartTime; }
        catch (Exception e) when (e is ArgumentException or InvalidOperationException or System.ComponentModel.Win32Exception) { return null; }
    }

    static bool HasModule(int pid, string moduleName)
    {
        try { using var p = Process.GetProcessById(pid); return p.Modules.Cast<ProcessModule>().Any(m => m.ModuleName.Equals(moduleName, StringComparison.OrdinalIgnoreCase)); }
        catch (Exception e) when (e is ArgumentException or InvalidOperationException or System.ComponentModel.Win32Exception) { return false; }
    }

    public const string Releases = "github.com/Kandro78/K78CheatHub/releases";

    internal async Task ConnectOrFileAsync(string modDir, int pid = 0, string game = "Oblivion Remastered")
    {
        var s = await ORFileSession.ConnectAsync(modDir, pid: pid, game: game);
        AttachSession(s, s.Send, s.Start);
    }

    // Polls in short slices so a module that logged a refusal at start fails right away instead of waiting 15 s.
    internal async Task ConnectPipe(GameEntry g, int pid, string logPath, DateTime refusalSince, string noAnswer)
    {
        pipe = new NamedPipeClientStream(".", Protocol.PipeName(pid), PipeDirection.InOut, PipeOptions.Asynchronous);
        for (int i = 0; ; i++)
        {
            try { await pipe.ConnectAsync(500); break; }
            catch (TimeoutException)
            {
                if (Logs.Refusal(logPath, refusalSince) is { } why)
                    throw new InvalidOperationException(L.F("{0} didn't start the cheats: {1}.", g.Title, why.TrimEnd('.'))
                        + (Logs.LooksLikeGameUpdate(why) ? " " + L.F("If the game was updated, the hub needs an update too: {0}", Releases) : ""));
                if (i >= 29) throw new InvalidOperationException(noAnswer);
            }
        }
        writer = new StreamWriter(pipe, new UTF8Encoding(false)) { AutoFlush = true };
        begin = () => Task.Run(ReadLoop);
    }

    async Task ReadLoop()
    {
        try
        {
            var reader = new StreamReader(pipe!, new UTF8Encoding(false));
            string? line;
            while ((line = await reader.ReadLineAsync()) != null)
            {
                Message m;
                try { m = Protocol.Decode(line); } catch (FormatException) { continue; }
                Received?.Invoke(m);
            }
        }
        catch (IOException) { }
        catch (ObjectDisposedException) { }
        Lost();
    }

    public void Send(Message m)
    {
        if (direct != null) { direct(m); return; }
        lock (writeLock)
        {
            try { writer?.WriteLine(Protocol.Encode(m)); }
            catch (IOException) { }
            catch (ObjectDisposedException) { }
        }
    }

    public void Dispose()
    {
        begin = null;
        lock (writeLock) { writer = null; }
        pipe?.Dispose();
        session?.Dispose();
    }
}
