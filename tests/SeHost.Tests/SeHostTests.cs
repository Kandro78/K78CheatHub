using System.Diagnostics;
using System.IO.Pipes;
using System.Runtime.InteropServices;
using System.Text;
using Trainer.Core;
using Xunit;

// SeTarget.Module (SeHost + a fake game) injected through the real injector and the bootstrap's native route into
// SeTarget.exe, which calls its exported Frame() every 10 ms on its main thread; the tests talk to the module's pipe.
[Trait("Category", "Integration")]
public class SeHostTests
{
    static string Root => Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", ".."));

    static string Find(string relDir, string file) =>
        Directory.GetFiles(Path.Combine(Root, relDir), file, SearchOption.AllDirectories)
            .OrderByDescending(File.GetLastWriteTimeUtc).First();

    static bool WaitUntil(Func<bool> ok, int ms = 10000)
    {
        var sw = Stopwatch.StartNew();
        while (!ok()) { if (sw.ElapsedMilliseconds > ms) return false; Thread.Sleep(20); }
        return true;
    }

    // One run: an app-like folder (x86\ or x64\Bootstrap.dll + inject.txt) and the module folder (SeTarget.Module.dll, refuse.txt).
    sealed class Run : IDisposable
    {
        public string Arch = "", Bootstrap = "", ModuleDir = "";
        public Process Target = null!;
        public int MainTid;
        readonly List<string> stdout = new();
        public string BootstrapLog => Read(Path.Combine(Path.GetDirectoryName(Bootstrap)!, "bootstrap.log"));
        public string ModuleLog => Read(Path.Combine(ModuleDir, "SeTarget.Module.log"));
        static string Read(string f) { try { return File.Exists(f) ? File.ReadAllText(f) : ""; } catch (IOException) { return ""; } }

        public void OnLine(string s) { lock (stdout) stdout.Add(s); }
        public string[] Lines() { lock (stdout) return stdout.ToArray(); }
        public void Send(string cmd) => Target.StandardInput.WriteLine(cmd);

        // SeTarget's "info" line as numbers (byte is hex).
        public Dictionary<string, long> Info()
        {
            int before = Lines().Length;
            Send("info");
            string? line = null;
            Assert.True(WaitUntil(() => (line = Lines().Skip(before).FirstOrDefault(l => l.StartsWith("info "))) != null, 3000), "no info line");
            return line!.Substring(5).Split(' ').Select(p => p.Split('='))
                .ToDictionary(p => p[0], p => p[0] == "byte" ? Convert.ToInt64(p[1], 16) : long.Parse(p[1]));
        }

        public void AssertHealthy()
        {
            Assert.False(Target.HasExited, "SeTarget exited");
            Assert.DoesNotContain(Lines(), l => l.StartsWith("frame mismatch"));
        }

        public void Dispose() { try { if (!Target.HasExited) Target.Kill(); Target.WaitForExit(); } catch (InvalidOperationException) { } }
    }

    // Starts SeTarget and injects the module; refuse = refuse.txt's lines, or none for the module's default (1.2.3.4 allowed).
    static Run Start(string arch, string[]? refuse = null, string expect = "-> 0", bool makeFail = false)
    {
        var app = Scratch.Dir("se-");
        var (_, bootstrap) = Inject.Paths(app, arch == "x64" ? Inject.Arch.X64 : Inject.Arch.X86);
        Directory.CreateDirectory(Path.GetDirectoryName(bootstrap)!);
        File.Copy(Find(@"src\Bootstrap\out\" + arch, "Bootstrap.dll"), bootstrap);
        var moduleDir = Directory.CreateDirectory(Path.Combine(app, "module")).FullName;
        File.Copy(Find(@"tests\SeTarget.Module\out\" + arch, "SeTarget.Module.dll"), Path.Combine(moduleDir, "SeTarget.Module.dll"));
        if (refuse != null) File.WriteAllLines(Path.Combine(moduleDir, "refuse.txt"), refuse);

        var run = new Run { Arch = arch, Bootstrap = bootstrap, ModuleDir = moduleDir };
        var psi = new ProcessStartInfo(Find(@"tests\SeTarget\out\" + arch, "SeTarget.exe"))
            { RedirectStandardOutput = true, RedirectStandardInput = true, CreateNoWindow = true, UseShellExecute = false };
        if (makeFail) psi.Environment["SETARGET_MAKE_FAIL"] = "1";
        run.Target = Process.Start(psi)!;
        run.Target.OutputDataReceived += (_, e) => { if (e.Data != null) run.OnLine(e.Data); };
        run.Target.BeginOutputReadLine();
        try
        {
            Assert.True(WaitUntil(() => run.Lines().Contains("ready")), "SeTarget: " + string.Join(" | ", run.Lines()));
            run.MainTid = int.Parse(run.Lines().First(l => l.StartsWith("main ")).Substring(5));
            InjectModule(run, bootstrap);
            Assert.True(WaitUntil(() => run.BootstrapLog.Contains(expect)), "bootstrap.log: " + run.BootstrapLog + " module log: " + run.ModuleLog);
            return run;
        }
        catch { run.Dispose(); throw; } // a live SeTarget holds the test runner's output open
    }

    static void InjectModule(Run run, string bootstrap)
    {
        var injector = run.Arch == "x64" ? Find(@"src\Injector\bin64", "Injector64.exe") : Find(@"src\Injector\bin", "Injector.exe");
        Inject.WriteConfig(bootstrap, Path.Combine(run.ModuleDir, "SeTarget.Module.dll"), "native", "trainer_start", Protocol.PipeName(run.Target.Id));
        using var p = Process.Start(new ProcessStartInfo(injector, $"{run.Target.Id} \"{bootstrap}\"") { RedirectStandardOutput = true, UseShellExecute = false })!;
        var output = p.StandardOutput.ReadToEnd();
        Assert.True(p.WaitForExit(15000), "injector hung");
        Assert.True(p.ExitCode == 0, "injector: " + output);
    }

    sealed class Client : IDisposable
    {
        readonly NamedPipeClientStream pipe;
        readonly StreamReader reader;
        readonly StreamWriter writer;
        public readonly List<Message> Seen = new();

        public Client(Run run)
        {
            pipe = new NamedPipeClientStream(".", Protocol.PipeName(run.Target.Id), PipeDirection.InOut, PipeOptions.Asynchronous);
            pipe.Connect(3000);
            var utf8 = new UTF8Encoding(false);
            reader = new StreamReader(pipe, utf8);
            writer = new StreamWriter(pipe, utf8) { AutoFlush = true };
        }

        public void Send(Message m) => writer.WriteLine(Protocol.Encode(m));

        // Reads until a message matches; the others are kept in Seen.
        public Message Wait(Func<Message, bool> match, int ms = 5000)
        {
            var sw = Stopwatch.StartNew();
            while (sw.ElapsedMilliseconds < ms)
            {
                var t = reader.ReadLineAsync();
                if (!t.Wait(Math.Max(1, ms - (int)sw.ElapsedMilliseconds)) || t.Result == null) break;
                var m = Protocol.Decode(t.Result);
                Seen.Add(m);
                if (match(m)) return m;
            }
            throw new Xunit.Sdk.XunitException("no matching message; seen: " + string.Join(" | ", Seen.Select(Protocol.Encode)));
        }

        public Message Paused(string text) => Wait(m => m.Type == "paused" && m.Text == text);

        public void Dispose() => pipe.Dispose();
    }

    static Message Set(string id, double v) => new() { Type = "set", CheatId = id, Value = v };
    static Message Act(string id, double verb = 0, string? text = null, string? key = null) => new() { Type = "action", CheatId = id, Value = verb, Text = text, Key = key };

    [Theory]
    [InlineData("x64")]
    [InlineData("x86")]
    public void SeHost_Hello_ListsRows(string arch)
    {
        using var run = Start(arch);
        using var c = new Client(run);
        var hello = c.Wait(m => m.Type == "hello");
        Assert.Equal("SeTarget", hello.Game);
        Assert.Equal("1.2.3.4", hello.Version);
        Assert.Equal(new[] { ("fake.toggle", CheatKind.Toggle), ("fake.number", CheatKind.Number), ("fake.action", CheatKind.Action),
            ("fake.list", CheatKind.List), ("fake.info", CheatKind.Info), ("fake.crash", CheatKind.Action), ("fake.badlist", CheatKind.List),
            ("fake.savepos", CheatKind.Action), ("fake.saved", CheatKind.List) },
            hello.Cheats!.Select(x => (x.Id, x.Kind)));
        var number = hello.Cheats!.Single(x => x.Id == "fake.number");
        Assert.Equal((0.0, 10.0, (double?)1.0), (number.Min, number.Max, number.Default));
        var toggle = hello.Cheats!.Single(x => x.Id == "fake.toggle");
        Assert.Equal(("Toggle", "Fake", "runs every frame while on", 1.0), (toggle.Name, toggle.Group, toggle.Tip, toggle.Max));
        Assert.Equal(new[] { "Go", "Bad" }, hello.Cheats!.Single(x => x.Id == "fake.action").Verbs);
        Assert.Equal("Text=text", hello.Cheats!.Single(x => x.Id == "fake.action").ArgsHint);
        c.Paused("Running");
        Assert.Equal(0xE9, run.Info()["byte"]); // MinHook's jump on Frame
        run.AssertHealthy();
    }

    // A module whose make() faults tells each connecting app why, instead of "Connected" with no rows.
    [Fact]
    public void SeHost_MakeFailed_ToldOnEveryConnect()
    {
        using var run = Start("x64", makeFail: true);
        using (var c = new Client(run))
            Assert.StartsWith("Not started: make test failure", c.Wait(m => m.Type == "paused").Text);
        using var c2 = new Client(run);
        Assert.StartsWith("Not started: make test failure", c2.Wait(m => m.Type == "paused").Text);
    }

    [Fact]
    public void SeHost_Hello_SendsItems()
    {
        using var run = Start("x64");
        using var c = new Client(run);
        Assert.Equal(new[] { "Sword", "Shield" }, c.Wait(m => m.Type == "hello").Items);
        run.AssertHealthy();
    }

    // host.lua's extra: unknown types go to the game; its reply is sent, a throw becomes "<Type>: <text>", "" sends nothing.
    [Fact]
    public void SeHost_Extra_HandlesUnknownTypes()
    {
        using var run = Start("x64");
        using var c = new Client(run);
        c.Paused("Running");
        c.Send(new Message { Type = "probe", Text = "hi" });
        Assert.Equal("probe hi", c.Wait(m => m.Type == "done" && m.CheatId == "extra").Text);
        c.Send(new Message { Type = "probe-fail" });
        var err = c.Wait(m => m.Type == "error");
        Assert.Equal(("probe-fail: boom", (string?)null), (err.Text, err.CheatId));
        int before = c.Seen.Count;
        c.Send(new Message { Type = "other" });
        c.Send(new Message { Type = "probe", Text = "after" });
        Assert.Equal("probe after", c.Wait(m => m.Type == "done" && m.CheatId == "extra").Text);
        Assert.Single(c.Seen.Skip(before)); // "other" got no reply
        run.AssertHealthy();
    }

    // game.frame: once per frame (not once per state() call), also outside Running, with the state just read.
    [Fact]
    public void SeHost_FrameCallback_OncePerFrame()
    {
        using var run = Start("x64");
        using var c = new Client(run);
        c.Paused("Running");
        (long calls, string state) Frames()
        {
            c.Send(new Message { Type = "frames" });
            var p = c.Wait(m => m.Type == "done" && m.CheatId == "frames").Text!.Split(' ');
            return (long.Parse(p[0]), p[1]);
        }
        var a = Frames(); var fa = run.Info()["frames"];
        for (int i = 0; i < 20; i++) c.Send(new Message { Type = "other" }); // more state() calls in some frames
        Thread.Sleep(1000);
        var b = Frames(); var fb = run.Info()["frames"];
        Assert.Equal("Running", b.state);
        Assert.True(Math.Abs((b.calls - a.calls) - (fb - fa)) <= 3, $"{b.calls - a.calls} calls for {fb - fa} frames");
        run.Send("state Loading");
        c.Paused("Loading");
        Assert.True(WaitUntil(() => Frames().state == "Loading"), "frame not called while loading");
        run.AssertHealthy();
    }

    // A frame step that throws is dropped alone: an error names it, the rows it lists turn broken, the other steps keep running.
    [Fact]
    public void SeHost_FrameStepFault_DropsOnlyThatStep()
    {
        using var run = Start("x64");
        using var c = new Client(run);
        c.Paused("Running");
        c.Send(new Message { Type = "frame-fail" });
        Assert.Equal("boom stopped: step failed", c.Wait(m => m.Type == "error" && m.CheatId == null).Text);
        var state = c.Wait(m => m.Type == "state");
        Assert.True(state.Cheats!.Single(x => x.Id == "fake.toggle").Broken);
        Assert.False(state.Cheats!.Single(x => x.Id == "fake.number").Broken);
        long Calls() { c.Send(new Message { Type = "frames" }); return long.Parse(c.Wait(m => m.Type == "done" && m.CheatId == "frames").Text!.Split(' ')[0]); }
        var before = Calls();
        Assert.True(WaitUntil(() => Calls() > before + 10), "the count step stopped too");
        Assert.Single(run.ModuleLog.Split('\n'), l => l.Contains("frame step boom dropped"));
        run.AssertHealthy();
    }

    // A number set while loading is queued; a step that breaks the row before Running returns must keep it from running.
    [Fact]
    public void SeHost_QueuedValueOfBrokenRow_NeverRuns()
    {
        using var run = Start("x64");
        using var c = new Client(run);
        c.Paused("Running");
        run.Send("state Loading");
        c.Paused("Loading");
        c.Send(Set("fake.number", 7));
        c.Wait(m => m.Type == "state" && m.Cheats!.Single(x => x.Id == "fake.number").Value == 7);
        c.Send(new Message { Type = "number-fail" });
        Assert.Equal("numboom stopped: number step failed", c.Wait(m => m.Type == "error" && m.CheatId == null).Text);
        Assert.True(c.Wait(m => m.Type == "state").Cheats!.Single(x => x.Id == "fake.number").Broken);
        run.Send("state Running");
        c.Paused("Running");
        var frames = run.Info()["frames"];
        Assert.True(WaitUntil(() => run.Info()["frames"] > frames + 10), "frames stopped");
        c.Send(new Message { Type = "number" });
        Assert.Equal("1", c.Wait(m => m.Type == "done" && m.CheatId == "number").Text);
        run.AssertHealthy();
    }

    [Fact]
    public void SeHost_ListFault_MarksBroken()
    {
        using var run = Start("x64");
        using var c = new Client(run);
        c.Paused("Running");
        c.Send(new Message { Type = "list", CheatId = "fake.list", Key = "bad" });
        Assert.Equal("bad key", c.Wait(m => m.Type == "error" && m.CheatId == "fake.list").Text); // input error: not broken
        Assert.Empty(c.Wait(m => m.Type == "list" && m.CheatId == "fake.list").Items!);
        c.Send(new Message { Type = "list", CheatId = "fake.list" });
        Assert.Equal(new[] { "a\tAlpha", "b\tSt\u00e4rke" }, c.Wait(m => m.Type == "list" && m.CheatId == "fake.list").Items!); // the code-page umlaut arrives as text

        c.Send(new Message { Type = "list", CheatId = "fake.badlist" });
        Assert.Contains("C0000005", c.Wait(m => m.Type == "error" && m.CheatId == "fake.badlist").Text);
        var state = c.Wait(m => m.Type == "state");
        Assert.True(state.Cheats!.Single(x => x.Id == "fake.badlist").Broken);
        Assert.False(state.Cheats!.Single(x => x.Id == "fake.list").Broken);
        Assert.Empty(c.Wait(m => m.Type == "list" && m.CheatId == "fake.badlist").Items!);
        var frames = run.Info()["frames"];
        Assert.True(WaitUntil(() => run.Info()["frames"] > frames + 10), "frames stopped");
        run.AssertHealthy();
    }

    [Fact]
    public void SeHost_CheatsRunOnFrameThread()
    {
        using var run = Start("x64");
        using var c = new Client(run);
        c.Paused("Running");
        c.Send(Act("fake.action", 0, "x"));
        Assert.Equal("did x", c.Wait(m => m.Type == "done" && m.CheatId == "fake.action").Text);
        Assert.Equal(run.MainTid, run.Info()["rowTid"]);
        c.Send(new Message { Type = "list", CheatId = "fake.info" });
        Assert.Equal(new[] { "tid\t" + run.MainTid }, c.Wait(m => m.Type == "list" && m.CheatId == "fake.info").Items);
        c.Send(Act("fake.list", 0, null, "b"));
        Assert.Equal("picked b", c.Wait(m => m.Type == "done" && m.CheatId == "fake.list").Text);
        c.Send(Set("fake.number", 7));
        Assert.True(WaitUntil(() => run.Info()["rowTid"] == run.MainTid));
        c.Send(Set("fake.toggle", 1));
        Assert.True(WaitUntil(() => run.Info()["runs"] > 0), "toggle never ran");
        Assert.Equal(run.MainTid, run.Info()["rowTid"]);
        run.AssertHealthy();
    }

    [Fact]
    public void SeHost_NumberInputError_ReportsAndReadsBack()
    {
        using var run = Start("x64");
        using var c = new Client(run);
        c.Paused("Running");
        bool Is(string want) => WaitUntil(() => { c.Send(new Message { Type = "number" }); return c.Wait(m => m.Type == "done" && m.CheatId == "number").Text == want; });
        c.Send(Set("fake.number", 4));
        Assert.True(Is("4"), "4 never applied");
        c.Send(Set("fake.number", 9));
        Assert.Equal("not now", c.Wait(m => m.Type == "error" && m.CheatId == "fake.number").Text);
        var row = c.Wait(m => m.Type == "state" && m.Cheats!.Single(x => x.Id == "fake.number").Value == 4).Cheats!.Single(x => x.Id == "fake.number");
        Assert.False(row.Broken);
        Assert.True(Is("4"), "the refused 9 changed the value");
        c.Send(Set("fake.number", 6));
        Assert.True(Is("6"), "the row stopped working after the refusal");
        run.AssertHealthy();
    }

    [Fact]
    public void SeHost_SecondStart_ReturnsOne()
    {
        using var run = Start("x64");
        using var c = new Client(run);
        c.Paused("Running");
        // The injector refuses a second Bootstrap.dll by name, so a renamed copy runs the bootstrap a second time.
        var second = Path.Combine(Path.GetDirectoryName(run.Bootstrap)!, "Bootstrap2.dll");
        File.Copy(run.Bootstrap, second);
        InjectModule(run, second);
        Assert.True(WaitUntil(() => run.BootstrapLog.Contains("-> 1")), "bootstrap.log: " + run.BootstrapLog);
        Assert.Single(run.ModuleLog.Split('\n'), l => l.Contains("hooked"));

        // Same pipe and client; one tick per frame (a second detour would run the toggle twice per frame).
        c.Send(Set("fake.toggle", 1));
        Assert.True(WaitUntil(() => run.Info()["runs"] > 0), "toggle never ran");
        var a = run.Info();
        Thread.Sleep(1000);
        var b = run.Info();
        long frames = b["frames"] - a["frames"], runs = b["runs"] - a["runs"];
        Assert.True(frames > 20, "frames " + frames);
        Assert.True(Math.Abs(runs - frames) <= 2, $"runs {runs} for {frames} frames");
        run.AssertHealthy();
    }

    [Fact]
    public void SeHost_ActionWhileNotRunning()
    {
        using var run = Start("x64");
        using var c = new Client(run);
        c.Paused("Running");
        run.Send("state Loading");
        c.Paused("Loading");
        c.Send(Act("fake.action", 0, "x"));
        Assert.Equal("load a save first", c.Wait(m => m.Type == "error" && m.CheatId == "fake.action").Text);
        c.Send(new Message { Type = "list", CheatId = "fake.list" });
        Assert.Empty(c.Wait(m => m.Type == "list" && m.CheatId == "fake.list").Items!);
        run.AssertHealthy();
    }

    [Theory]
    [InlineData("x64")]
    [InlineData("x86")]
    public void SeHost_ToggleReappliedAfterLoad(string arch)
    {
        using var run = Start(arch);
        using var c = new Client(run);
        c.Paused("Running");
        c.Send(Set("fake.toggle", 1));
        Assert.True(WaitUntil(() => run.Info()["runs"] > 0), "toggle never ran");
        run.Send("state Loading");
        c.Paused("Loading");
        Assert.True(WaitUntil(() => run.Info()["offs"] == 1), "off not called");
        var runs = run.Info()["runs"];
        Thread.Sleep(300);
        Assert.Equal(runs, run.Info()["runs"]); // nothing runs while loading
        run.Send("state Running");
        c.Paused("Running");
        Assert.True(WaitUntil(() => run.Info()["runs"] > runs), "toggle not applied again");
        Assert.Equal(1, run.Info()["offs"]);
        run.AssertHealthy();
    }

    [Theory]
    [InlineData("x64")]
    [InlineData("x86")]
    public void SeHost_RowFault_MarksBroken(string arch)
    {
        using var run = Start(arch);
        using var c = new Client(run);
        c.Paused("Running");
        c.Send(Act("fake.crash"));
        Assert.Contains("C0000005", c.Wait(m => m.Type == "error" && m.CheatId == "fake.crash").Text);
        Assert.True(c.Wait(m => m.Type == "state").Cheats!.Single(x => x.Id == "fake.crash").Broken);
        var frames = run.Info()["frames"];
        Assert.True(WaitUntil(() => run.Info()["frames"] > frames + 10), "frames stopped");
        c.Send(Act("fake.crash"));
        Assert.Equal("unknown or broken action", c.Wait(m => m.Type == "error" && m.CheatId == "fake.crash").Text);
        c.Send(Act("fake.action", 1));
        Assert.Equal("bad input", c.Wait(m => m.Type == "error" && m.CheatId == "fake.action").Text); // input error: not broken
        c.Send(Act("fake.action", 0, "y"));
        Assert.Equal("did y", c.Wait(m => m.Type == "done" && m.CheatId == "fake.action").Text);
        run.AssertHealthy();
    }

    // ---- refuse checks: the pure helpers through the module's se_test_* exports (loaded here, nothing started) ----

    [UnmanagedFunctionPointer(CallingConvention.Cdecl, CharSet = CharSet.Unicode)]
    delegate int VersionAllowedFn(string found, string versions);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl, CharSet = CharSet.Unicode)]
    delegate void BlockedFn(string loaded, string blocked, StringBuilder hit, int n);

    static T Export<T>(string name) where T : Delegate
    {
        var copy = Path.Combine(Scratch.Dir("se-unit-"), "SeTarget.Module.dll");
        File.Copy(Find(@"tests\SeTarget.Module\out\" + (Environment.Is64BitProcess ? "x64" : "x86"), "SeTarget.Module.dll"), copy);
        return Marshal.GetDelegateForFunctionPointer<T>(NativeLibrary.GetExport(NativeLibrary.Load(copy), name));
    }

    // Starts with a refusing refuse.txt: the start returns 2, the log names why, Frame keeps its bytes, no pipe.
    static void AssertRefused(string[] refuse, string logged)
    {
        var app = Start("x64", refuse, "-> 2");
        using (app)
        {
            Assert.Contains(logged, app.ModuleLog, StringComparison.OrdinalIgnoreCase);
            Assert.DoesNotContain("hooked", app.ModuleLog);
            var info = app.Info();
            Assert.NotEqual(0xE9, info["byte"]);
            Thread.Sleep(200);
            Assert.Equal(0, app.Info()["runs"]);
            using var pipe = new NamedPipeClientStream(".", Protocol.PipeName(app.Target.Id), PipeDirection.InOut);
            Assert.Throws<TimeoutException>(() => pipe.Connect(300));
            app.AssertHealthy();
        }
    }

    [Fact]
    public void SeHost_RefuseVersion()
    {
        var allowed = Export<VersionAllowedFn>("se_test_version_allowed");
        Assert.Equal(1, allowed("1.2.3.4", "1.2.3.4"));
        Assert.Equal(1, allowed("1.7.104.0", "1.6.1170.0,1.7.104.*"));
        Assert.Equal(1, allowed("1.2.3.4", "*"));
        Assert.Equal(0, allowed("1.2.3.40", "1.2.3.4"));
        Assert.Equal(0, allowed("1.2.3.4", "1.2.3.5"));
        Assert.Equal(0, allowed("1.2.3.4", "")); // an empty list allows none
        Assert.Equal(0, allowed("", "1.2.3.4"));
        AssertRefused(new[] { "9.9.9.9", "" }, "exe version 1.2.3.4");
    }

    [Fact]
    public void SeHost_RefuseBlockedModule()
    {
        var blocked = Export<BlockedFn>("se_test_blocked");
        string Hit(string loaded, string patterns) { var sb = new StringBuilder(260); blocked(loaded, patterns, sb, sb.Capacity); return sb.ToString(); }
        Assert.Equal("skse64_1_6_1170.dll", Hit("SkyrimSE.exe,ntdll.dll,skse64_1_6_1170.dll", "skse64_*.dll,f4se_*.dll"));
        Assert.Equal("F4SE_1_10_163.DLL", Hit("Fallout4.exe,F4SE_1_10_163.DLL", "f4se_*.dll"));
        Assert.Equal("CheatMenu.dll", Hit("a.dll,CheatMenu.dll", "cheatmenu.dll"));
        Assert.Equal("", Hit("SkyrimSE.exe,skse64_loader.exe", "skse64_*.dll"));
        Assert.Equal("", Hit("a.dll", ""));
        AssertRefused(new[] { "1.2.3.4", "nvse_*.dll,kernel*.dll" }, "kernel32.dll");
    }

    [Fact]
    public void SeHost_SavedPositions_SaveOverwriteTravelDelete()
    {
        using var run = Start("x64");
        using var c = new Client(run);
        c.Paused("Running");
        c.Send(Act("fake.savepos", 0, "name=Camp"));
        Assert.Contains("Saved: Camp  (Outdoors, 10 20 30)", c.Wait(m => m.Type == "done" && m.CheatId == "fake.savepos").Text);
        // Saving again with the same name in the same area updates in place instead of taking a second slot.
        c.Send(Act("fake.savepos", 0, "name=Camp"));
        Assert.Contains("Saved: Camp", c.Wait(m => m.Type == "done" && m.CheatId == "fake.savepos").Text);
        c.Send(new Message { Type = "list", CheatId = "fake.saved" });
        var items = c.Wait(m => m.Type == "list" && m.CheatId == "fake.saved").Items!;
        Assert.Single(items);
        Assert.Equal("0\tCamp  (Outdoors, 10 20 30)", items[0]);
        c.Send(Act("fake.saved", 0, null, "0"));
        Assert.Equal("went 10", c.Wait(m => m.Type == "done" && m.CheatId == "fake.saved").Text);
        c.Send(Act("fake.saved", 1, null, "0"));
        Assert.Contains("Deleted: Camp", c.Wait(m => m.Type == "done" && m.CheatId == "fake.saved").Text);
        c.Send(new Message { Type = "list", CheatId = "fake.saved" });
        Assert.Empty(c.Wait(m => m.Type == "list" && m.CheatId == "fake.saved").Items!);
        run.AssertHealthy();
    }
}
