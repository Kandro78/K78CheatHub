using System;
using System.Linq;
using TrainerModule;
using Xunit;
using Kind = Trainer.Core.CheatKind;

// The recorder's helpers take the mod's Menu helper arguments (English labels, getters, setters, click actions).
public class RecorderTests
{
    static string said = "";
    static Recorder New(string group = "Player") => new Recorder(s => "T:" + s, () => { var m = said; said = ""; return m; }) { Group = group };
    static string[] Entries(ICheat c) => ((IListSource)c).Entries(null);

    [Fact]
    public void EachHelper_MapsToItsKind_Toggle()
    {
        bool on = false;
        int sets = 0;
        var rec = New();
        rec.Toggle(() => on, v => { on = v; sets++; }, "Infinite health", "HP stays full.");
        var r = Assert.Single(rec.Rows);
        Assert.Equal(Kind.Toggle, r.Info.Kind);
        Assert.Equal("T:Infinite health", r.Info.Name);
        Assert.Equal("T:HP stays full.", r.Info.Tip);
        Assert.Equal("Player", r.Info.Group);
        r.Apply(1, null);
        r.Apply(1, null); // every frame while on: set only on a change, as the mod's Toggle
        Assert.True(on);
        Assert.Equal(1, sets);
        r.Off();
        Assert.False(on);
    }

    [Fact]
    public void EachHelper_MapsToItsKind_Steps_NumberWithOptions()
    {
        float speed = 1f;
        var rec = New("Combat");
        rec.Steps("Enemy speed", () => speed, v => speed = v, new[] { 1f, 0.75f, 0f }, "Frozen");
        var r = Assert.Single(rec.Rows);
        Assert.Equal(Kind.Number, r.Info.Kind);
        Assert.Equal("T:Enemy speed", r.Info.Name);
        Assert.Equal(1.0, r.Info.Default); // the value at start: Reset and disconnect go back to it
        Assert.Equal(new[] { "x1=1", "x0" + System.Globalization.CultureInfo.CurrentCulture.NumberFormat.NumberDecimalSeparator + "75=0.75", "T:Frozen=0" }, r.Info.Options);
        r.Apply(0.75, null);
        Assert.Equal(0.75f, speed);
        Assert.Equal(0.75, r.Read());
        r.Apply(0.7, null); // not a step: the nearest one
        Assert.Equal(0.75f, speed);
        r.Off();
        Assert.Equal(1f, speed);
    }

    [Fact]
    public void EachHelper_MapsToItsKind_ActionButton_RequirementAndMessage()
    {
        bool inRun = false;
        int heals = 0;
        var rec = New();
        rec.Enable(() => inRun);
        rec.ActionButton("Full heal", () => { heals++; said = "Healed to full."; });
        rec.Enable(null);
        rec.ActionButton("Other", () => { });
        var r = rec.Rows[0];
        Assert.Equal(Kind.Action, r.Info.Kind);
        Assert.Equal(new[] { "T:Full heal" }, r.Info.Verbs);
        Assert.Throws<InvalidOperationException>(() => r.Apply(0, null)); // greyed out in the mod
        Assert.Equal(0, heals);
        inRun = true;
        Assert.Equal("Healed to full.", r.Apply(0, null)); // the mod's message line
        Assert.Equal("T:Other: done", rec.Rows[1].Apply(0, null));
    }

    [Fact]
    public void ActionThatThrows_IsReported_NotBroken()
    {
        var rec = New();
        rec.ActionButton("Kill", () => throw new NullReferenceException("x"));
        Assert.Throws<InvalidOperationException>(() => rec.Rows[0].Apply(0, null)); // the host reports it, the row stays usable
    }

    [Fact]
    public void EachHelper_MapsToItsKind_Note_GoesIntoTheTip()
    {
        var rec = New();
        rec.ActionButton("Max out all spells", () => { });
        rec.Note("Spells in your wands and your bag.");
        Assert.Equal("T:Spells in your wands and your bag.", Assert.Single(rec.Rows).Info.Tip);
    }

    [Fact]
    public void EachHelper_MapsToItsKind_NoteIf_IsInfoNamedLikeTheRowAbove()
    {
        bool endless = false;
        var rec = New("World");
        rec.ActionButton("Skip to boss", () => { });
        rec.NoteIf(() => endless, "Not in endless mode.");
        var info = rec.Rows[1];
        Assert.Equal(Kind.Info, info.Info.Kind);
        Assert.Equal("World/T:Skip to boss#2", info.Info.Id);
        Assert.Empty(Entries(info));
        endless = true;
        Assert.Equal(new[] { "T:Not in endless mode." }, Entries(info));
    }

    [Fact]
    public void EachHelper_MapsToItsKind_Choice_NumberPickList()
    {
        int door = 0;
        var rec = New("World");
        rec.Label("Doors lead to");
        rec.Choice(new[] { "Normal", "Spell", "Shop" }, () => door, i => door = i);
        var r = Assert.Single(rec.Rows);
        Assert.Equal(Kind.Number, r.Info.Kind);
        Assert.Equal("T:Doors lead to", r.Info.Name);
        Assert.Equal(new[] { "T:Normal=0", "T:Spell=1", "T:Shop=2" }, r.Info.Options);
        Assert.Equal(0.0, r.Info.Default);
        r.Apply(2, null);
        Assert.Equal(2, door);
        Assert.Equal(2, r.Read());
        r.Off();
        Assert.Equal(0, door);
    }

    [Fact]
    public void EachHelper_MapsToItsKind_Grid_ActionWithAVerbPerCell()
    {
        int room = -1;
        var rec = New("World");
        rec.Label("Go to a room now");
        rec.Grid(new[] { "Spell", "Relic" }, i => room = i);
        var r = Assert.Single(rec.Rows);
        Assert.Equal(Kind.Action, r.Info.Kind);
        Assert.Equal("T:Go to a room now", r.Info.Name);
        Assert.Equal(new[] { "T:Spell", "T:Relic" }, r.Info.Verbs);
        r.Apply(1, null);
        Assert.Equal(1, room);
        Assert.Throws<ArgumentException>(() => r.Apply(5, null));
    }

    [Fact]
    public void EachHelper_MapsToItsKind_NumberGrid_ActionWithAField()
    {
        int jumped = -1;
        var rec = New("World");
        rec.Label("Jump to stage");
        rec.NumberGrid(() => 8, i => jumped = i);
        var r = Assert.Single(rec.Rows);
        Assert.Equal(Kind.Action, r.Info.Kind);
        Assert.Equal("T:Jump to stage=n", r.Info.ArgsHint);
        r.Apply(0, "n=3");
        Assert.Equal(2, jumped); // the mod's cell index: stage 3
        Assert.Throws<ArgumentException>(() => r.Apply(0, "n=9"));
        Assert.Throws<ArgumentException>(() => r.Apply(0, "n=x"));
    }

    [Fact]
    public void EachHelper_MapsToItsKind_CountRow_ButtonsAndInfo()
    {
        int slots = 2;
        var rec = New();
        rec.Section("Wand slots");
        rec.CountRow(() => "You have " + slots + " wand slots.", "+1 slot", () => slots < 3, () => slots++, "-1 slot", () => slots > 1, () => slots--);
        Assert.Equal(2, rec.Rows.Count);
        var r = rec.Rows[0];
        Assert.Equal(Kind.Action, r.Info.Kind);
        Assert.Equal("T:Wand slots", r.Info.Name);
        Assert.Equal(new[] { "T:+1 slot", "T:-1 slot" }, r.Info.Verbs);
        r.Apply(0, null);
        Assert.Equal(3, slots);
        Assert.Throws<InvalidOperationException>(() => r.Apply(0, null)); // that button is greyed out in the mod
        r.Apply(1, null);
        Assert.Equal(2, slots);
        Assert.Equal(Kind.Info, rec.Rows[1].Info.Kind);
        Assert.Equal(new[] { "You have 2 wand slots." }, Entries(rec.Rows[1]));
    }

    [Fact]
    public void EachHelper_MapsToItsKind_SetRow_ActionWithAField()
    {
        int coins = 0;
        var rec = New("Resources");
        rec.SetRow("Coins", v => coins = v);
        var r = Assert.Single(rec.Rows);
        Assert.Equal(Kind.Action, r.Info.Kind);
        Assert.Equal(new[] { "T:Set" }, r.Info.Verbs);
        Assert.Equal("T:Coins=v", r.Info.ArgsHint);
        r.Apply(0, "v=999");
        Assert.Equal(999, coins);
        Assert.Throws<ArgumentException>(() => r.Apply(0, null));
    }

    [Fact]
    public void EachHelper_MapsToItsKind_CurrencyRow_SetAndAdds()
    {
        int crystals = 5;
        var rec = New("Resources");
        rec.CurrencyRow("Magic crystals", v => crystals = v, n => crystals += n);
        var r = Assert.Single(rec.Rows);
        Assert.Equal(new[] { "T:Set", "+100", "+1000" }, r.Info.Verbs);
        Assert.Equal("T:Magic crystals=v", r.Info.ArgsHint);
        r.Apply(1, null);
        r.Apply(2, null);
        Assert.Equal(1105, crystals);
        r.Apply(0, "v=7");
        Assert.Equal(7, crystals);
    }

    [Fact]
    public void Ids_AreUniqueAcrossTabs()
    {
        var rec = New("Player");
        rec.ActionButton("Full heal", () => { });
        rec.ActionButton("Full heal", () => { });
        rec.Group = "Combat";
        rec.ActionButton("Full heal", () => { });
        rec.Toggle(() => false, v => { }, "One-hit kills", "");
        var ids = rec.Rows.Select(r => r.Info.Id).ToArray();
        Assert.Equal(new[] { "Player/T:Full heal", "Player/T:Full heal#2", "Combat/T:Full heal", "Combat/T:One-hit kills" }, ids);
    }
}
