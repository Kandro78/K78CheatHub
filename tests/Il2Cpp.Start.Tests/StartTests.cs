using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Pipes;
using System.Linq;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using HarmonyLib;
using Trainer.Core;
using TrainerModule;
using Xunit;

// Il2CppStart with fake seams: the main thread and the game module record what they are asked to do.
// One class, so xunit runs these one after another (Il2CppStart is process-wide state).
public class StartTests : IDisposable
{
    readonly List<string> order = new List<string>();
    readonly List<string> log = new List<string>();
    readonly string pipeName = "TrainerApp-il2cpp-test-" + Guid.NewGuid().ToString("N");
    readonly List<FakeMainThread> mains = new List<FakeMainThread>();

    public StartTests()
    {
        Il2CppStart.ResetForTests();
        Il2CppStart.Log = line => { lock (log) log.Add(line); };
    }

    public void Dispose()
    {
        foreach (var m in mains) m.Stop = true;
        foreach (var m in mains) m.Thread?.Join(1000);
        Il2CppStart.ResetForTests();
    }

    void Record(string step) { lock (order) order.Add(step); }
    string[] Order() { lock (order) return order.ToArray(); }

    FakeMainThread Main(bool runTicks = true)
    {
        var m = new FakeMainThread(this) { RunTicks = runTicks };
        mains.Add(m);
        return m;
    }

    class FakeGame : IGameModule
    {
        readonly StartTests t;
        readonly ICheat[] rows;
        public string? Missing;
        public bool RowsThrow;
        public int Ticks, Patches;
        public readonly List<int> SetupThreads = new List<int>();
        public FakeGame(StartTests t, params ICheat[] rows) { this.t = t; this.rows = rows; }
        public string Name => "Fake";
        public string Version() => "1.0";
        public IEnumerable<ICheat> Rows() => RowsThrow ? throw new InvalidOperationException("rows broke") : rows;
        public void ApplyPatches() { Patches++; SetupThreads.Add(Environment.CurrentManagedThreadId); t.Record("patches"); }
        public void Tick() => Interlocked.Increment(ref Ticks);
        public string? CheckInterop() { SetupThreads.Add(Environment.CurrentManagedThreadId); t.Record("check"); return Missing; }
    }

    // The game's main thread: ticks on its own thread every 5 ms once hooked (RunTicks), or only through TickOnce.
    class FakeMainThread : IMainThread
    {
        readonly StartTests t;
        public int Hooks;
        public Action? Tick;
        public Thread? Thread;
        public bool RunTicks;
        public volatile bool Stop;
        public FakeMainThread(StartTests t) { this.t = t; }

        public void Hook(Action tick)
        {
            Hooks++;
            Tick = tick;
            t.Record("hook");
            if (!RunTicks) return;
            Thread = new Thread(() => { while (!Stop) { tick(); Thread.Sleep(5); } }) { IsBackground = true, Name = "fake main" };
            Thread.Start();
        }
    }

    static bool PipeUp(string name, int timeoutMs = 1000)
    {
        try
        {
            using var c = new NamedPipeClientStream(".", name, PipeDirection.InOut);
            c.Connect(timeoutMs);
            return true;
        }
        catch (TimeoutException) { return false; }
    }

    // Host.Init calls each row's Patch: recorded as the host's own patches.
    class RowCheat : ICheat
    {
        readonly StartTests? t;
        public int ApplyThread = -1;
        public RowCheat(StartTests? t = null) { this.t = t; }
        public CheatInfo Info { get; } = new CheatInfo { Id = "t.act", Name = "Act", Kind = CheatKind.Action };
        public void Patch(Harmony h) => t?.Record("host patches");
        public string? Apply(double value, string? args, string? key = null) { ApplyThread = Environment.CurrentManagedThreadId; return "ok"; }
        public void Off() { }
        public double? Read() => null;
    }

    [Theory]
    [InlineData("A", 0x41)] [InlineData("D7", 0x37)] [InlineData("NumPad3", 0x63)] [InlineData("F1", 0x70)] [InlineData("F24", 0x87)]
    [InlineData("PageDown", 0x22)] [InlineData("F25", null)] [InlineData("F", 0x46)] [InlineData("a", null)] [InlineData("Space", null)]
    public void Vk_AppKeyNames(string key, int? vk) => Assert.Equal(vk, Win32GameState.Vk(key));

    // Ruling R5: HubPlugin.Load hooks only and returns at once (it runs on the main thread); the first tick runs the
    // checks, patches, host and pipe on the hooked thread; a second load hooks nothing.
    [Fact]
    public void StartInLoader_HooksOnly_TickStartsPipe()
    {
        var game = new FakeGame(this, new RowCheat(this));
        var main = Main(runTicks: false);
        Il2CppStart.StartInLoader(pipeName, game, main);
        Il2CppStart.StartInLoader(pipeName, game, main);
        Assert.Equal(1, main.Hooks);
        Assert.Equal(new[] { "hook" }, Order());
        main.Tick!();
        Assert.Equal(new[] { "hook", "check", "patches", "host patches" }, Order());
        Assert.True(PipeUp(pipeName));
        main.Tick!();
        Assert.Equal(1, game.Patches);
    }

    [Fact]
    public void StartInLoader_InteropMissing_LogsNoPatchesNoPipe()
    {
        var game = new FakeGame(this) { Missing = "GM" };
        var main = Main(runTicks: false);
        Il2CppStart.StartInLoader(pipeName, game, main);
        main.Tick!();
        main.Tick!();
        lock (log) Assert.Contains("interop assemblies out of date for this game build: GM", log);
        Assert.Equal(0, game.Patches);
        Assert.Equal(0, game.Ticks);
        Assert.False(PipeUp(pipeName, 200));
    }

    // A failure after ApplyPatches is final: later ticks neither patch again nor tick the game.
    [Fact]
    public void StartInLoader_FailsAfterPatching_NoSecondPatching()
    {
        var game = new FakeGame(this) { RowsThrow = true };
        var main = Main(runTicks: false);
        Il2CppStart.StartInLoader(pipeName, game, main);
        main.Tick!();
        game.RowsThrow = false;
        main.Tick!();
        lock (log) Assert.Contains(log, l => l.StartsWith("start failed after patching; restart the game"));
        Assert.Equal(1, game.Patches);
        Assert.Equal(0, game.Ticks);
        Assert.False(PipeUp(pipeName, 200));
    }

    [Fact]
    public async Task Tick_RunsOnlyOnHookThread()
    {
        var cheat = new RowCheat();
        var game = new FakeGame(this, cheat);
        var main = Main();
        Il2CppStart.StartInLoader(pipeName, game, main);
        int startThread = Environment.CurrentManagedThreadId;

        using var c = new NamedPipeClientStream(".", pipeName, PipeDirection.InOut, PipeOptions.Asynchronous);
        c.Connect(2000);
        var utf8 = new UTF8Encoding(false);
        var w = new StreamWriter(c, utf8) { AutoFlush = true };
        var rd = new StreamReader(c, utf8);
        w.WriteLine(Protocol.Encode(new Message { Type = "action", CheatId = "t.act" }));

        // hello (from the tick that handled "connected"), then paused/state, then done.
        var deadline = DateTime.UtcNow.AddSeconds(5);
        Message? done = null;
        while (done == null && DateTime.UtcNow < deadline)
        {
            var line = await rd.ReadLineAsync().WaitAsync(TimeSpan.FromSeconds(5));
            if (line == null) break;
            var m = Protocol.Decode(line);
            if (m.Type == "done") done = m;
        }
        Assert.NotNull(done);
        Assert.Equal(main.Thread!.ManagedThreadId, cheat.ApplyThread);
        Assert.NotEqual(startThread, cheat.ApplyThread);
        Assert.True(game.Ticks > 0);
    }
}
