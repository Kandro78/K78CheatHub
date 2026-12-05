using System.Diagnostics;
using System.IO;
using System.IO.Pipes;
using System.Text;
using Trainer.Core;

namespace TrainerApp;

// One connection to one game process. Events fire on a background thread.
sealed class Connector : IDisposable
{
    public event Action<Message>? Received;
    public event Action? Disconnected;
    public bool Closed { get; private set; } // the game side ended the connection

    void Lost() { Closed = true; Disconnected?.Invoke(); }

    NamedPipeClientStream? pipe;
    StreamWriter? writer;
    // Games without a module (G1RSlotSession): the session takes the messages itself.
    Action<Message>? direct;
    IDisposable? session;
    readonly object writeLock = new();
    DateTime began;

    public static string AppDir => AppContext.BaseDirectory;

    // The save backup started by ConnectAsync; it runs beside the injection (only reads the saves), so a large save
    // folder (KCD2 ~1 GB) no longer delays the connect. The window reports a failure as a note.
    public Task BackupTask { get; private set; } = Task.CompletedTask;

    public async Task ConnectAsync(GameEntry g, int pid, string backupsRoot)
    {
        began = DateTime.Now; // the module logs a refusal during the injection, before the pipe wait
        var since = StartTime(pid);
        BackupTask = Task.Run(() => Backup.Run(g, backupsRoot, since: since));

        if (g.ModuleType == "g1rslot" && G1RSlotSession.ModEnabled())
        {
            var s = await G1RSlotSession.ConnectAsync();
            s.Received += m => Received?.Invoke(m);
            s.Disconnected += Lost;
            direct = s.Send; session = s;
            await Task.Run(s.Start);
            return;
        }

        if (g.ModuleType == "orfile")
        {
            string exeDir;
            using (var p = Process.GetProcessById(pid)) exeDir = Path.GetDirectoryName(p.MainModule!.FileName)!;
            var s = await ORFileSession.ConnectAsync(ORFileSession.ModDir(exeDir));
            s.Received += m => Received?.Invoke(m);
            s.Disconnected += Lost;
            direct = s.Send; session = s;
            await Task.Run(s.Start);
            return;
        }

        if (g.ModuleType == "bepinex")
        {
            string gameDir;
            using (var p = Process.GetProcessById(pid)) gameDir = Path.GetDirectoryName(p.MainModule!.FileName)!;
            if (BepInExPlugin.Install(Path.Combine(AppDir, "games", g.Name), gameDir) is string todo) throw new InvalidOperationException(todo);
            await ConnectPipe(g, pid, Path.Combine(BepInExPlugin.PluginDir(gameDir), "module.log"), L.F("The hub's plugin didn't answer. See {0} and BepInEx\\LogOutput.log in the game folder.", Path.Combine(BepInExPlugin.PluginDir(gameDir), "module.log")));
            return;
        }

        var type = g.ModuleType == "g1rslot" ? "native" : g.ModuleType; // Gothic 1 Remake without its mod: the injected module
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

        // LuaBridge (native) and JavaBridge (jni) write bridge.log, SeHost modules <module>.log; the managed modules module.log
        var log = g.ModuleDll == "LuaBridge.dll" || type.StartsWith("jni|") ? "bridge.log"
            : type == "native" ? Path.ChangeExtension(g.ModuleDll, ".log") : "module.log";
        await ConnectPipe(g, pid, Path.Combine(moduleDir, log), L.F("The game module didn't answer. See {0} and {1}.", Path.GetFileName(Path.GetDirectoryName(bootstrap)) + "\\bootstrap.log", Path.GetRelativePath(AppDir, Path.Combine(moduleDir, log))));
    }

    // Null if unreadable (a game run as administrator): then the current module is used.
    static string? ExePath(int pid)
    {
        try { using var p = Process.GetProcessById(pid); return p.MainModule?.FileName; }
        catch (Exception e) when (e is ArgumentException or InvalidOperationException or System.ComponentModel.Win32Exception) { return null; }
    }

    // Null if unknown (a game run as administrator): then every connect backs up, as before.
    static DateTime? StartTime(int pid)
    {
        try { using var p = Process.GetProcessById(pid); return p.StartTime; }
        catch (Exception e) when (e is ArgumentException or InvalidOperationException or System.ComponentModel.Win32Exception) { return null; }
    }

    public const string Releases = "github.com/Kandro78/K78CheatHub/releases";

    // No answer: when the module's log says why it refused (another game version, a mod loaded), say that instead of
    // pointing at log files.
    async Task ConnectPipe(GameEntry g, int pid, string logPath, string noAnswer)
    {
        pipe = new NamedPipeClientStream(".", Protocol.PipeName(pid), PipeDirection.InOut, PipeOptions.Asynchronous);
        try { await pipe.ConnectAsync(15000); }
        catch (TimeoutException)
        {
            if (Logs.Refusal(logPath, began) is not { } why) throw new InvalidOperationException(noAnswer);
            throw new InvalidOperationException(L.F("{0} didn't start the cheats: {1}.", g.Title, why.TrimEnd('.'))
                + (Logs.LooksLikeGameUpdate(why) ? " " + L.F("If the game was updated, the hub needs an update too: {0}", Releases) : ""));
        }
        writer = new StreamWriter(pipe, new UTF8Encoding(false)) { AutoFlush = true };
        _ = Task.Run(ReadLoop);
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
        lock (writeLock) { writer = null; }
        pipe?.Dispose();
        session?.Dispose();
    }
}
