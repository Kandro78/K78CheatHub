using System.Diagnostics;
using System.IO.Pipes;
using System.Text;
using Trainer.Core;
using Xunit;

// LuaBridge.dll injected through the real injector (bootstrap's native route) into LuaTarget, which runs a game's own
// Lua DLL (read only, loaded from the game folder) and calls frame() through the hooked export every 16 ms.
[Trait("Category", "Integration")]
public class BridgeTests
{
    internal const string Steam = @"F:\SteamLibrary\steamapps\common\"; // Steam library moved from G: by 2026-12-11
    internal const string Hades52 = Steam + @"Hades\x64\lua52.dll";
    internal const string Isaac53 = Steam + @"The Binding of Isaac Rebirth\Lua5.3.3r.dll";
    internal const string Isaac51 = Steam + @"The Binding of Isaac Rebirth\lua51.dll";

    // Skipped with the path when the game's Lua DLL isn't installed.
    internal sealed class LuaFactAttribute : FactAttribute
    {
        public LuaFactAttribute(string dll) { if (!File.Exists(dll)) Skip = "Lua DLL not installed: " + dll; }
    }

    internal static string Root => Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", ".."));
    internal static string Scripts => Path.Combine(AppContext.BaseDirectory, "scripts");

    static string Find(string relDir, string file) =>
        Directory.GetFiles(Path.Combine(Root, relDir), file, SearchOption.AllDirectories)
            .Where(p => !p.Contains($"{Path.DirectorySeparatorChar}obj{Path.DirectorySeparatorChar}"))
            .OrderByDescending(File.GetLastWriteTimeUtc).First();

    // One run: an app-like folder (x86\ or x64\Bootstrap.dll + inject.txt) and the bridge folder (LuaBridge.dll, bridge.txt, lua\).
    internal sealed class Run : IDisposable
    {
        public string Arch = "", Bootstrap = "", BridgeDir = "";
        public Process Target = null!;
        public readonly List<string> Stdout = new();
        public string BridgeLog => Read(Path.Combine(BridgeDir, "bridge.log"));
        public string BootstrapLog => Read(Path.Combine(Path.GetDirectoryName(Bootstrap)!, "bootstrap.log"));
        static string Read(string f) { try { return File.Exists(f) ? File.ReadAllText(f) : ""; } catch (IOException) { return ""; } }

        public string[] Lines() { lock (Stdout) return Stdout.ToArray(); }

        public void Dispose() { try { if (!Target.HasExited) Target.Kill(); Target.WaitForExit(); } catch (InvalidOperationException) { } }
    }

    static Run Start(string luaDll, string version, string hook, string targetScript, int frames, int delayMs, params string[] luaScripts) =>
        StartWith(luaDll, version, hook, targetScript, frames, delayMs, lua =>
        {
            for (int i = 0; i < luaScripts.Length; i++)
                File.Copy(Path.Combine(Scripts, luaScripts[i]), Path.Combine(lua, i == 0 ? "init.lua" : luaScripts[i]));
        });

    // The DLL's PE machine field (Hades II keeps its x64 lua52.dll in Ship\, not x64\).
    static bool IsX64(string dll)
    {
        using var r = new BinaryReader(File.OpenRead(dll));
        r.BaseStream.Position = 0x3C;
        r.BaseStream.Position = r.ReadInt32() + 4;
        return r.ReadUInt16() == 0x8664;
    }

    // fillLua gets the bridge's lua\ folder before the injection (init.lua and what it loads).
    internal static Run StartWith(string luaDll, string version, string hook, string targetScript, int frames, int delayMs, Action<string> fillLua)
    {
        var arch = IsX64(luaDll) ? "x64" : "x86";
        var app = Directory.CreateDirectory(Path.Combine(AppContext.BaseDirectory, "runs", Guid.NewGuid().ToString("N")[..8])).FullName;
        var (_, bootstrap) = Inject.Paths(app, arch == "x64" ? Inject.Arch.X64 : Inject.Arch.X86);
        Directory.CreateDirectory(Path.GetDirectoryName(bootstrap)!);
        File.Copy(Find(@"src\Bootstrap\out\" + arch, "Bootstrap.dll"), bootstrap);
        var bridgeDir = Directory.CreateDirectory(Path.Combine(app, "bridge")).FullName;
        File.Copy(Find(@"src\LuaBridge\out\" + arch, "LuaBridge.dll"), Path.Combine(bridgeDir, "LuaBridge.dll"));
        File.WriteAllLines(Path.Combine(bridgeDir, "bridge.txt"), new[] { Path.GetFileName(luaDll), version, hook });
        var lua = Directory.CreateDirectory(Path.Combine(bridgeDir, "lua")).FullName;
        fillLua(lua);

        var run = new Run { Arch = arch, Bootstrap = bootstrap, BridgeDir = bridgeDir };
        var psi = new ProcessStartInfo(Find(@"tests\LuaTarget\out\" + arch, "LuaTarget.exe"),
            $"\"{luaDll}\" \"{Path.Combine(Scripts, targetScript)}\" {frames} {delayMs}")
            { RedirectStandardOutput = true, RedirectStandardInput = true, CreateNoWindow = true, UseShellExecute = false };
        run.Target = Process.Start(psi)!;
        run.Target.OutputDataReceived += (_, e) => { if (e.Data != null) lock (run.Stdout) run.Stdout.Add(e.Data); };
        run.Target.BeginOutputReadLine();
        Assert.True(WaitUntil(() => run.Lines().Contains("ready")), "LuaTarget: " + string.Join(" | ", run.Lines()));
        InjectBridge(run, bootstrap);
        Assert.True(WaitUntil(() => run.BootstrapLog.Contains("-> 0")), "bootstrap.log: " + run.BootstrapLog + " bridge.log: " + run.BridgeLog);
        run.Target.StandardInput.WriteLine("go");
        return run;
    }

    static void InjectBridge(Run run, string bootstrap)
    {
        var injector = run.Arch == "x64" ? Find(@"src\Injector\bin64", "Injector64.exe") : Find(@"src\Injector\bin", "Injector.exe");
        Trainer.Core.Inject.WriteConfig(bootstrap, Path.Combine(run.BridgeDir, "LuaBridge.dll"), "native", "Start", "TrainerApp-" + run.Target.Id);
        using var p = Process.Start(new ProcessStartInfo(injector, $"{run.Target.Id} \"{bootstrap}\"") { RedirectStandardOutput = true, UseShellExecute = false })!;
        var output = p.StandardOutput.ReadToEnd();
        p.WaitForExit(15000);
        Assert.True(p.ExitCode == 0, "injector: " + output);
    }

    internal static bool WaitUntil(Func<bool> ok, int ms = 10000)
    {
        var sw = Stopwatch.StartNew();
        while (!ok()) { if (sw.ElapsedMilliseconds > ms) return false; Thread.Sleep(50); }
        return true;
    }

    internal static (NamedPipeClientStream pipe, StreamReader reader, StreamWriter writer) Connect(Run run)
    {
        var pipe = new NamedPipeClientStream(".", "TrainerApp-" + run.Target.Id, PipeDirection.InOut, PipeOptions.Asynchronous);
        pipe.Connect(3000);
        var utf8 = new UTF8Encoding(false);
        return (pipe, new StreamReader(pipe, utf8), new StreamWriter(pipe, utf8) { AutoFlush = true });
    }

    internal static string? ReadLine(StreamReader r, int ms = 5000)
    {
        var t = r.ReadLineAsync();
        return t.Wait(ms) ? t.Result : null;
    }

    static void Echo(string dll, string version, string hook)
    {
        using var run = Start(dll, version, hook, "target.lua", 2000, 0, "echo.lua");
        var (pipe, reader, writer) = Connect(run);
        using (pipe)
        {
            Assert.Equal("{\"Type\":\"connected\"}", ReadLine(reader));
            writer.WriteLine("{\"Type\":\"ping\"}");
            Assert.True("{\"Type\":\"ping\"}" == ReadLine(reader), "bridge.log: " + run.BridgeLog);
        }
    }

    [LuaFact(Hades52)] public void Hades52_x64_Echo() => Echo(Hades52, "5.2", "lua_pcallk");
    [LuaFact(Isaac53)] public void Isaac53_x86_Echo() => Echo(Isaac53, "5.3", "lua_pcallk");
    [LuaFact(Isaac51)] public void Isaac51_x86_Echo() => Echo(Isaac51, "5.1", "lua_pcall");

    // bridge.txt line 4 "fenv:core": the frame runs in the called function's own environment when it holds `core`
    // (TWW3's campaign scripts); without the line it runs in the thread's globals, which have none.
    [LuaFact(Isaac51)] public void Fenv_FrameUsesTheCalleesEnvironment() => Fenv("lua_pcall\nfenv:core", "true");
    [LuaFact(Isaac51)] public void Fenv_WithoutTheLine_ThreadGlobals() => Fenv("lua_pcall", "nil");

    static void Fenv(string hookLines, string core)
    {
        using var run = Start(Isaac51, "5.1", hookLines, "fenv_target.lua", 2000, 0, "fenv_echo.lua");
        var (pipe, reader, _) = Connect(run);
        using (pipe) Assert.True("{\"Type\":\"env\",\"Text\":\"" + core + "\"}" == ReadLine(reader), "bridge.log: " + run.BridgeLog);
    }

    [LuaFact(Hades52)]
    public void ConnectBeforeFirstFrame_HelloArrivesLater()
    {
        using var run = Start(Hades52, "5.2", "lua_pcallk", "target.lua", 2000, 2000, "echo.lua");
        var sw = Stopwatch.StartNew();
        var (pipe, reader, _) = Connect(run); // the pipe is up from Start, before any frame
        using (pipe)
        {
            Assert.True(sw.ElapsedMilliseconds < 1000, "connect took " + sw.ElapsedMilliseconds + " ms");
            Assert.DoesNotContain(run.Lines(), l => l.StartsWith("frame "));
            Assert.Equal("{\"Type\":\"connected\"}", ReadLine(reader));
            Assert.True(sw.ElapsedMilliseconds >= 1500, "hello came after " + sw.ElapsedMilliseconds + " ms");
            Assert.Contains(run.Lines(), l => l.StartsWith("frame "));
        }
    }

    [LuaFact(Hades52)]
    public void Reconnect_GetsSecondHello()
    {
        using var run = Start(Hades52, "5.2", "lua_pcallk", "target.lua", 2000, 0, "echo.lua");
        var (pipe, reader, _) = Connect(run);
        using (pipe) Assert.Equal("{\"Type\":\"connected\"}", ReadLine(reader));
        var (pipe2, reader2, _) = Connect(run);
        using (pipe2)
        {
            // When both lines reach the same frame, the echo of "disconnected" goes to the new client first.
            var first = ReadLine(reader2);
            Assert.Equal("{\"Type\":\"connected\"}", first == "{\"Type\":\"disconnected\"}" ? ReadLine(reader2) : first);
        }
        var recv = run.BridgeLog.Split('\n').Where(l => l.Contains("recv ")).Select(l => l[(l.IndexOf("recv ") + 5)..].Trim()).ToArray();
        Assert.Equal(new[] { "{\"Type\":\"connected\"}", "{\"Type\":\"disconnected\"}", "{\"Type\":\"connected\"}" }, recv);
    }

    static int Ticks(Run run) => run.BridgeLog.Split('\n').Count(l => l.Contains("tick "));

    [LuaFact(Hades52)]
    public void NestedCalls_RunWorkOnce()
    {
        using var run = Start(Hades52, "5.2", "lua_pcallk", "target_nested.lua", 20, 0, "ticks.lua");
        Assert.True(run.Target.WaitForExit(10000), "LuaTarget did not finish");
        run.Target.WaitForExit(); // flush stdout events
        var frames = run.Lines().Where(l => l.StartsWith("frame ")).ToArray();
        Assert.Equal(20, frames.Length);
        foreach (var f in frames) { var p = f.Split(' '); Assert.True(p[2] == p[3], "stack top changed: " + f); }
        Assert.Equal(20, Ticks(run));
    }

    [LuaFact(Hades52)]
    public void SecondStart_ReturnsOne()
    {
        using var run = Start(Hades52, "5.2", "lua_pcallk", "target.lua", 2000, 0, "echo.lua");
        // The injector refuses a second Bootstrap.dll by name, so a renamed copy runs the bootstrap a second time.
        var second = Path.Combine(Path.GetDirectoryName(run.Bootstrap)!, "Bootstrap2.dll");
        File.Copy(run.Bootstrap, second);
        InjectBridge(run, second);
        Assert.True(WaitUntil(() => run.BootstrapLog.Contains("-> 1")), "bootstrap.log: " + run.BootstrapLog);
        Assert.Single(run.BridgeLog.Split('\n'), l => l.Contains("hooked"));
    }

    // The bridge reads and writes its globals raw: a strict _G (errors on undefined reads and new writes) must neither
    // abort the game nor stop the ticks, with trainer_recv undefined and a client connected.
    static void StrictGlobals(string dll, string version, string hook)
    {
        using var run = Start(dll, version, hook, "target_strict.lua", 40, 0, "strict_ticks.lua");
        var (pipe, _, _) = Connect(run);
        using (pipe)
        {
            Assert.True(run.Target.WaitForExit(10000), "LuaTarget did not finish");
            run.Target.WaitForExit();
            Assert.True(run.Target.ExitCode == 0, "exit " + run.Target.ExitCode + " stdout: " + string.Join(" | ", run.Lines().TakeLast(3)) + " bridge.log: " + run.BridgeLog);
            Assert.Equal(40, run.Lines().Count(l => l.StartsWith("frame ")));
            Assert.Equal(40, Ticks(run));
        }
    }

    [LuaFact(Hades52)] public void StrictGlobals_Hades52() => StrictGlobals(Hades52, "5.2", "lua_pcallk");
    [LuaFact(Isaac53)] public void StrictGlobals_Isaac53() => StrictGlobals(Isaac53, "5.3", "lua_pcallk");
    [LuaFact(Isaac51)] public void StrictGlobals_Isaac51() => StrictGlobals(Isaac51, "5.1", "lua_pcall");

    // Lines wait in the bridge's queue until the state's host has started (trainer_ready), none are handed to a state
    // that can't take them yet.
    [LuaFact(Isaac51)]
    public void LinesWaitUntilReady()
    {
        using var run = Start(Isaac51, "5.1", "lua_pcall", "target.lua", 2000, 0, "ready_late.lua");
        var (pipe, reader, _) = Connect(run);
        using (pipe)
        {
            Assert.Equal("{\"Type\":\"connected\"}", ReadLine(reader));
            Assert.True(run.Lines().Count(l => l.StartsWith("frame ")) >= 29, "echo after " + run.Lines().Count(l => l.StartsWith("frame ")) + " frames");
            Assert.Contains("recv at 30 ", run.BridgeLog);
        }
    }

    // Two states alive at once (TWW3 keeps script environments side by side): the newer one gets the lines and ticks.
    [LuaFact(Isaac51)]
    public void TwoStates_NewestServes()
    {
        using var run = Start(Isaac51, "5.1", "lua_pcall", "two_states.lua", 2000, 0, "which_state.lua");
        var (pipe, reader, writer) = Connect(run);
        using (pipe)
        {
            // "connected" can reach state 1 in the very first frame, before state 2 is set up; later lines go to state 2.
            Assert.NotNull(ReadLine(reader));
            // bridge.log lines can be lost while the test reads the file: count lines, don't wait for one.
            Assert.True(WaitUntil(() => run.BridgeLog.Split('\n').Count(l => l.Contains("tick of 2")) >= 20), "bridge.log: " + run.BridgeLog);
            writer.WriteLine("{\"Type\":\"ping\"}");
            Assert.Equal("{\"Type\":\"from\",\"Text\":\"2\"}", ReadLine(reader));
            Assert.True(run.BridgeLog.Split('\n').Count(l => l.Contains("tick of 1")) <= 1, "bridge.log: " + run.BridgeLog);
        }
    }

    // A newer state whose init.lua raised (TRAINER_BROKEN) is never served: the older working state keeps the lines.
    [LuaFact(Isaac51)]
    public void BrokenInit_NotServed()
    {
        using var run = Start(Isaac51, "5.1", "lua_pcall", "two_states.lua", 2000, 0, "broken_second.lua");
        var (pipe, reader, writer) = Connect(run);
        using (pipe)
        {
            Assert.NotNull(ReadLine(reader)); // the reply to "connected"
            // State 2 runs right after state 1 in each frame, so a few frames in its init has failed (bridge.log lines can be
            // lost while the test reads the file: don't wait for one).
            Assert.True(WaitUntil(() => run.Lines().Count(l => l.StartsWith("frame ")) >= 5), "stdout: " + string.Join(" | ", run.Lines().TakeLast(3)));
            writer.WriteLine("{\"Type\":\"ping\"}");
            Assert.Equal("{\"Type\":\"from\",\"Text\":\"1\"}", ReadLine(reader));
        }
    }

    [LuaFact(Hades52)]
    public void LuaError_DoesNotStopTicks()
    {
        using var run = Start(Hades52, "5.2", "lua_pcallk", "target.lua", 6, 0, "fail3.lua", "ticks.lua");
        Assert.True(run.Target.WaitForExit(10000), "LuaTarget did not finish");
        Assert.Equal(0, run.Target.ExitCode);
        var log = run.BridgeLog;
        Assert.Contains("boom at 3", log);
        Assert.Contains("tick 4", log);
        Assert.Contains("tick 5", log);
    }
}
