using System;
using System.Collections.Generic;
using System.Linq;
using HarmonyLib;
using Trainer.Core;
using TrainerModule;
using Xunit;

class FakeGame : IGameState
{
    public int NetMode { get; set; }
    public bool GameMenu { get; set; }
    public bool Foreground { get; set; } = true;
    public HashSet<string> Down = new HashSet<string>();
    public bool KeyDown(string key) => Down.Contains(key);
}

class FakeCheat : ICheat
{
    public CheatInfo Info { get; }
    public bool ThrowOnPatch;
    public Exception? ThrowOnApply, ThrowOnOff, ThrowOnRead;
    public string? Done;
    public int Patches, Offs;
    public List<(double value, string? args)> Applied = new List<(double, string?)>();
    public string? LastKey;
    public FakeCheat(string id, CheatKind kind, double min = 0, double max = 1) =>
        Info = new CheatInfo { Id = id, Name = id, Group = "Test", Kind = kind, Min = min, Max = max };
    public void Patch(Harmony h) { Patches++; if (ThrowOnPatch) throw new MissingMethodException("Terraria.Player", "Gone"); }
    public string? Apply(double value, string? args, string? key = null) { if (ThrowOnApply != null) throw ThrowOnApply; Applied.Add((value, args)); LastKey = key; return Done; }
    public void Off() { Offs++; if (ThrowOnOff != null) throw ThrowOnOff; }
    public double? Current;
    public double? Read() => ThrowOnRead != null ? throw ThrowOnRead : Current;
}

class FakeList : FakeCheat, IListSource
{
    public string? Parent;
    public FakeList(string id, CheatKind kind = CheatKind.List) : base(id, kind) { }
    public string[] Entries(string? parentKey) { Parent = parentKey; return new[] { "a\tAlpha", "b\tBeta" }; }
}

public class HostTests
{
    readonly FakeGame game = new FakeGame();
    readonly FakeCheat god = new FakeCheat("god", CheatKind.Toggle);
    readonly FakeCheat life = new FakeCheat("max-life", CheatKind.Number, 100, 500);
    readonly FakeCheat heal = new FakeCheat("heal", CheatKind.Action);
    readonly List<Message> sent = new List<Message>();

    Host NewHost(params FakeCheat[] extra)
    {
        var h = new Host(new ICheat[] { god, life, heal }.Concat(extra), game, new Harmony("test." + Guid.NewGuid()), sent.Add, "Terraria", "1.4.5.8");
        h.Init();
        return h;
    }

    static Message Set(string id, double v) => new Message { Type = "set", CheatId = id, Value = v };

    [Fact]
    public void Start_CalledTwice_PatchesOnce()
    {
        int built = 0;
        Func<Host> factory = () => { built++; return NewHost(); };
        Assert.Equal(0, ModuleStart.Run(factory));
        Assert.Equal(1, ModuleStart.Run(factory));
        Assert.Equal(1, built);
        Assert.Equal(1, god.Patches);
    }

    [Fact]
    public void Running_ReportsGameValues_WithoutWritingThem()
    {
        life.Current = 500;
        var h = NewHost();
        h.Enqueue(new Message { Type = "connected" });
        h.Tick();
        var state = sent.Last(m => m.Type == "state");
        Assert.Equal(500, state.Cheats!.Single(c => c.Id == "max-life").Value);
        Assert.Empty(life.Applied);
    }

    [Fact]
    public void Hello_CarriesItemNames()
    {
        var h = NewHost();
        h.ItemNames = () => new[] { "", "Iron Pickaxe" };
        h.Enqueue(new Message { Type = "connected" });
        h.Tick();
        Assert.Equal("Iron Pickaxe", sent.Single(m => m.Type == "hello").Items![1]);
    }

    [Fact]
    public void Connected_SendsHello()
    {
        var h = NewHost();
        h.Enqueue(new Message { Type = "connected" });
        h.Tick();
        var hello = sent.Single(m => m.Type == "hello");
        Assert.Equal(3, hello.Cheats!.Length);
        Assert.Equal("1.4.5.8", hello.Version);
    }

    [Fact]
    public void Toggle_AppliesEveryFrame_WhileRunning()
    {
        var h = NewHost();
        h.Enqueue(Set("god", 1));
        h.Tick(); h.Tick();
        Assert.Equal(2, god.Applied.Count);
    }

    [Fact]
    public void Toggle_SwitchedOff_CallsOff()
    {
        var h = NewHost();
        h.Enqueue(Set("god", 1)); h.Tick();
        h.Enqueue(Set("god", 0)); h.Tick();
        Assert.Equal(1, god.Offs);
        Assert.Single(god.Applied);
    }

    [Fact]
    public void Number_AppliesOnce_Clamped()
    {
        var h = NewHost();
        h.Enqueue(Set("max-life", 9999));
        h.Tick(); h.Tick();
        Assert.Equal(new[] { (500.0, (string?)null) }, life.Applied);
    }

    [Fact]
    public void Action_RunsOnce_WithArgs()
    {
        var h = NewHost();
        h.Enqueue(new Message { Type = "action", CheatId = "heal", Text = "x=1" });
        h.Tick(); h.Tick();
        Assert.Equal(new[] { (0.0, (string?)"x=1") }, heal.Applied);
    }

    [Fact]
    public void Set_WhilePaused_IsStoredNotApplied()
    {
        game.GameMenu = true;
        var h = NewHost();
        h.Enqueue(Set("god", 1));
        h.Enqueue(Set("max-life", 300));
        h.Tick();
        Assert.Empty(god.Applied);
        Assert.Empty(life.Applied);
        game.GameMenu = false;
        h.Tick();
        Assert.Single(god.Applied);
        Assert.Equal(300, life.Applied.Single().value);
    }

    [Fact]
    public void Action_WhilePaused_IsRejected()
    {
        game.GameMenu = true;
        var h = NewHost();
        h.Enqueue(new Message { Type = "action", CheatId = "heal" });
        h.Tick();
        game.GameMenu = false;
        h.Tick();
        Assert.Empty(heal.Applied);
        Assert.Contains(sent, m => m.Type == "error" && m.CheatId == "heal");
    }

    [Fact]
    public void Multiplayer_PausesAndSwitchesOff_ThenResumes()
    {
        var h = NewHost();
        h.Enqueue(Set("god", 1)); h.Tick();
        game.NetMode = 1; h.Tick();
        Assert.Equal(1, god.Offs);
        Assert.Contains(sent, m => m.Type == "paused" && m.Text == "Multiplayer");
        Assert.Single(god.Applied);
        game.NetMode = 0; h.Tick();
        Assert.Equal(2, god.Applied.Count);
        Assert.Contains(sent, m => m.Type == "paused" && m.Text == "Running");
    }

    [Fact]
    public void Connected_TracksTheClient()
    {
        var h = NewHost();
        Assert.False(h.Connected);
        h.Enqueue(new Message { Type = "connected" }); h.Tick();
        Assert.True(h.Connected);
        h.Enqueue(new Message { Type = "disconnected" }); h.Tick();
        Assert.False(h.Connected);
    }

    [Fact]
    public void Disconnect_OneOffThrows_RestStillSwitchOff()
    {
        var bad = new FakeCheat("bad", CheatKind.Toggle) { ThrowOnOff = new NullReferenceException("no hero") };
        var god2 = new FakeCheat("god2", CheatKind.Toggle);
        var h = NewHost(bad, god2);
        h.Enqueue(Set("bad", 1)); h.Enqueue(Set("god", 1)); h.Enqueue(Set("god2", 1)); h.Tick();
        h.Enqueue(Set("max-life", 300)); h.Tick();
        h.Enqueue(new Message { Type = "disconnected" }); h.Tick();
        Assert.Equal(1, god.Offs);
        Assert.Equal(1, god2.Offs);
        Assert.Equal(1, life.Offs);
        Assert.True(h.Table.Get("bad").Broken);
    }

    [Fact]
    public void ReadThrows_RowBroken_StateStillSent_QueuedNumberNotRun()
    {
        var h = NewHost();
        game.GameMenu = true; h.Tick();
        h.Enqueue(Set("max-life", 300)); h.Tick();
        life.ThrowOnRead = new InvalidOperationException("no hero yet");
        sent.Clear();
        game.GameMenu = false; h.Tick();
        Assert.True(h.Table.Get("max-life").Broken);
        Assert.Contains(sent, m => m.Type == "state");
        Assert.Empty(life.Applied);
    }

    [Fact]
    public void PipeClosed_SwitchesAllOff()
    {
        var h = NewHost();
        h.Enqueue(Set("god", 1)); h.Tick();
        h.Enqueue(new Message { Type = "disconnected" }); h.Tick();
        Assert.Equal(1, god.Offs);
        Assert.Equal(0, h.Table.Get("god").Value);
        h.Tick();
        Assert.Single(god.Applied);
    }

    [Fact]
    public void Patch_MissingMethod_MarksCheatBroken()
    {
        var broken = new FakeCheat("bad", CheatKind.Toggle) { ThrowOnPatch = true };
        var h = NewHost(broken);
        Assert.True(h.Table.Get("bad").Broken);
        Assert.Contains("Gone", h.Table.Get("bad").Error);
        h.Enqueue(Set("bad", 1)); h.Enqueue(Set("god", 1)); h.Tick();
        Assert.Empty(broken.Applied);
        Assert.Single(god.Applied);
    }

    [Fact]
    public void UnknownMessage_GoesToExtraHandler_OnGameThread()
    {
        var h = NewHost();
        h.Extra = m => new Message { Type = "probe", Text = "echo " + m.Text };
        h.Enqueue(new Message { Type = "probe", Text = "hi" });
        Assert.DoesNotContain(sent, m => m.Type == "probe");
        h.Tick();
        Assert.Contains(sent, m => m.Type == "probe" && m.Text == "echo hi");
    }

    [Fact]
    public void Hotkey_UnknownCheatId_IsIgnored()
    {
        var h = NewHost();
        h.Enqueue(new Message { Type = "hotkeys", Hotkeys = new Dictionary<string, string> { ["gone"] = "F2" } });
        h.Enqueue(Set("god", 1));
        game.Down.Add("F2");
        h.Tick(); h.Tick();
        Assert.Equal(2, god.Applied.Count);
    }

    [Fact]
    public void Hotkey_TogglesOnKeyPress_OnlyInForeground()
    {
        var h = NewHost();
        h.Enqueue(new Message { Type = "hotkeys", Hotkeys = new Dictionary<string, string> { ["god"] = "F1" } });
        h.Tick();
        game.Foreground = false; game.Down.Add("F1"); h.Tick();
        Assert.Equal(0, h.Table.Get("god").Value);
        game.Down.Clear(); h.Tick();
        game.Foreground = true; game.Down.Add("F1"); h.Tick();
        Assert.Equal(1, h.Table.Get("god").Value);
        h.Tick(); // still held: no second toggle
        Assert.Equal(1, h.Table.Get("god").Value);
    }
    [Fact]
    public void Action_Success_ReportsWhatItDid()
    {
        var h = NewHost();
        heal.Done = "Rain started";
        h.Enqueue(new Message { Type = "action", CheatId = "heal" }); h.Tick();
        Assert.Contains(sent, m => m.Type == "done" && m.CheatId == "heal" && m.Text == "Rain started");
    }

    [Fact]
    public void Action_BadInput_ReportsError_AndStaysUsable()
    {
        var h = NewHost();
        heal.ThrowOnApply = new ArgumentException("pick a boss from the list");
        h.Enqueue(new Message { Type = "action", CheatId = "heal" }); h.Tick();
        Assert.Contains(sent, m => m.Type == "error" && m.CheatId == "heal" && m.Text == "pick a boss from the list");
        Assert.False(h.Table.Get("heal").Broken);
        heal.ThrowOnApply = null;
        h.Enqueue(new Message { Type = "action", CheatId = "heal" }); h.Tick();
        Assert.Single(heal.Applied);
    }

    [Fact]
    public void PipeClosed_ResetsNumberCheats()
    {
        var h = NewHost();
        h.Enqueue(Set("max-life", 300)); h.Tick();
        h.Enqueue(new Message { Type = "disconnected" }); h.Tick();
        Assert.Equal(1, life.Offs);
    }

    [Fact]
    public void List_Running_SendsEntries_WithParentKey()
    {
        var feats = new FakeList("feats");
        var h = NewHost(feats);
        h.Enqueue(new Message { Type = "list", CheatId = "feats", Key = "region1" });
        h.Tick();
        var reply = sent.Single(m => m.Type == "list");
        Assert.Equal("feats", reply.CheatId);
        Assert.Equal(new[] { "a\tAlpha", "b\tBeta" }, reply.Items);
        Assert.Equal("region1", feats.Parent);
    }

    [Fact]
    public void List_InMenu_SendsEmptyList()
    {
        var feats = new FakeList("feats");
        var h = NewHost(feats);
        game.GameMenu = true;
        h.Enqueue(new Message { Type = "list", CheatId = "feats" });
        h.Tick();
        Assert.Empty(sent.Single(m => m.Type == "list").Items!);
        Assert.Null(feats.Parent);
    }

    [Fact]
    public void Action_OnList_PassesVerbAndKey_ThenRereadsNumbers()
    {
        var feats = new FakeList("feats");
        var h = NewHost(feats);
        h.Tick();
        life.Current = 321;
        sent.Clear();
        h.Enqueue(new Message { Type = "action", CheatId = "feats", Value = 1, Key = "b" });
        h.Tick();
        Assert.Equal(1, feats.Applied.Single().value);
        Assert.Equal("b", feats.LastKey);
        Assert.Equal(321, sent.Last(m => m.Type == "state").Cheats!.Single(c => c.Id == "max-life").Value);
    }

    [Fact]
    public void Hotkey_SharedByTwoCheats_TogglesBoth()
    {
        var god2 = new FakeCheat("god2", CheatKind.Toggle);
        var h = NewHost(god2);
        h.Enqueue(new Message { Type = "hotkeys", Hotkeys = new Dictionary<string, string> { ["god"] = "F1", ["god2"] = "F1" } });
        h.Tick();
        game.Down.Add("F1");
        h.Tick();
        Assert.Equal(1, h.Table.Get("god").Value);
        Assert.Equal(1, h.Table.Get("god2").Value);
    }

    [Fact]
    public void Toggle_ActiveAcrossMenuTransition_NotWipedByZeroEngineRead()
    {
        god.Current = 0; // engine state resets during loading screen before apply runs
        var h = NewHost();
        h.Enqueue(Set("god", 1));
        h.Tick();
        Assert.Equal(1, h.Table.Get("god").Value);
        game.GameMenu = true;
        h.Tick();
        game.GameMenu = false;
        h.Tick();
        Assert.Equal(1, h.Table.Get("god").Value);
        Assert.Equal(2, god.Applied.Count);
    }

    [Fact]
    public void SpotList_TabAndNewlineInName_RoundTrips()
    {
        var s = new SpotList();
        s.Save(42, "Boss\tArena\nOne", 12.5f, 34.5f);
        var back = SpotList.Parse(s.Format());
        Assert.Equal((12.5f, 34.5f), back.Find(42, "Boss Arena One"));
    }
}