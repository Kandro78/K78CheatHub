using System;
using System.Linq;
using TrainerModule;
using Xunit;
using Kind = Trainer.Core.CheatKind;

// The recorder's helpers take the mod's Menu helper arguments; col is a Unity RectTransform, always null here.
public class RecorderTests
{
    static Recorder New(string group = "Player") => new Recorder(id => "T:" + id) { Group = group };
    static string[] Entries(ICheat c) => ((IListSource)c).Entries(null);

    [Fact]
    public void EachHelper_MapsToItsKind_ToggleRow()
    {
        bool on = false;
        var rec = New();
        rec.ToggleRow(null, 0, "god_mode", () => on, v => on = v);
        var r = Assert.Single(rec.Rows);
        Assert.Equal(Kind.Toggle, r.Info.Kind);
        Assert.Equal("T:god_mode", r.Info.Name);
        Assert.Equal("Player", r.Info.Group);
        r.Apply(1, null);
        Assert.True(on);
        r.Apply(1, null); // every frame while on: no flip back
        Assert.True(on);
        r.Off();
        Assert.False(on);
    }

    [Fact]
    public void EachHelper_MapsToItsKind_SwitchRow_SettingBecomesNumberWithOptions()
    {
        int index = 0;
        string[] labels = { "Normal", "x1.5", "x2" };
        var rec = New();
        rec.SwitchRow(null, 0, "move_speed", () => labels[index], d => index = ((index + d) % 3 + 3) % 3, () => index != 0);
        var r = Assert.Single(rec.Rows);
        Assert.Equal(Kind.Number, r.Info.Kind);
        Assert.Equal(new[] { "Normal=0", "x1.5=1", "x2=2" }, r.Info.Options);
        Assert.Equal(0, r.Info.Default); // Reset and disconnect go back to the value at start
        Assert.Equal(0, index); // enumerating went once round the cycle
        r.Apply(2, null);
        Assert.Equal(2, index);
        Assert.Equal(2, r.Read());
        r.Apply(1, null);
        Assert.Equal(1, index);
        r.Off();
        Assert.Equal(0, index);
    }

    // The Balance rows stop at both ends instead of wrapping; the hub left every one of them on its lowest value (1.9.1).
    [Theory, InlineData(0), InlineData(2), InlineData(3)]
    public void SwitchRow_StepperWithEnds_KeepsItsValue_AndListsAllSteps(int start)
    {
        int index = start;
        string[] labels = { "Free", "x0.5", "Normal", "x2" };
        var rec = New();
        rec.SwitchRow(null, 0, "buy_prices", () => labels[index], d => index = Math.Max(0, Math.Min(3, index + d)), () => index != 2);
        Assert.Equal(start, index);
        var r = Assert.Single(rec.Rows);
        Assert.Equal(new[] { "Free=0", "x0.5=1", "Normal=2", "x2=3" }, r.Info.Options);
        Assert.Equal(start, r.Info.Default);
        Assert.Equal(start, r.Info.Value); // shown before a save is loaded
        r.Apply(1, null);
        Assert.Equal(1, index);
        index = 3; // a profile or preset moved it
        Assert.Equal(3, r.Read());
        r.Apply(0, null);
        Assert.Equal(0, index);
        r.Off();
        Assert.Equal(start, index);
    }

    [Fact]
    public void EachHelper_MapsToItsKind_SwitchRow_GameStepperBecomesArrowsAndInfo()
    {
        int hour = 6, steps = 0;
        var rec = New("World");
        // No highlight: a stepper over game state (time of day, character, teleport target), never stepped at start
        rec.SwitchRow(null, 0, "time_of_day", () => hour + ":00", d => { hour += d; steps++; });
        Assert.Equal(0, steps);
        Assert.Equal(2, rec.Rows.Count);
        var r = rec.Rows[0];
        Assert.Equal(Kind.Action, r.Info.Kind);
        Assert.Equal(new[] { "<", ">" }, r.Info.Verbs);
        r.Apply(1, null);
        Assert.Equal(7, hour);
        r.Apply(0, null);
        Assert.Equal(6, hour);
        var info = rec.Rows[1];
        Assert.Equal(Kind.Info, info.Info.Kind);
        Assert.Equal("T:time_of_day", info.Info.Name);
        Assert.Equal(new[] { "6:00" }, Entries(info));
    }

    [Fact]
    public void EachHelper_MapsToItsKind_PlusMinusRow()
    {
        int money = 10;
        var rec = New();
        rec.PlusMinusRow(null, 0, "Money", () => money.ToString(), n => money += n);
        Assert.Equal(2, rec.Rows.Count);
        var r = rec.Rows[0];
        Assert.Equal(Kind.Action, r.Info.Kind);
        Assert.Equal("Money", r.Info.Name); // labelText is already translated by the mod
        Assert.Equal(new[] { "-", "+" }, r.Info.Verbs);
        r.Apply(1, null);
        r.Apply(1, null);
        r.Apply(0, null);
        Assert.Equal(11, money);
        Assert.Equal(Kind.Info, rec.Rows[1].Info.Kind);
        Assert.Equal(new[] { "11" }, Entries(rec.Rows[1])); // the app re-reads info rows
    }

    [Fact]
    public void EachHelper_MapsToItsKind_ActionRow()
    {
        int unlocked = 0;
        bool can = true;
        var rec = New("World");
        rec.ActionRow(null, 0, "Tech", () => unlocked + " / 5", "unlock", () => { unlocked = 5; return "5 unlocked"; }, confirm: true, enabled: () => can);
        Assert.Equal(2, rec.Rows.Count);
        var r = rec.Rows[0];
        Assert.Equal(Kind.Action, r.Info.Kind);
        Assert.Equal("Tech", r.Info.Name);
        Assert.Equal(new[] { "T:unlock" }, r.Info.Verbs);
        Assert.Equal("T:sure", r.Info.Tip); // the mod's confirm text
        Assert.Equal("5 unlocked", r.Apply(0, null));
        Assert.Equal(new[] { "5 / 5" }, Entries(rec.Rows[1]));
        can = false;
        Assert.Throws<InvalidOperationException>(() => r.Apply(0, null)); // button greyed out in the mod
    }

    [Fact]
    public void ActionRow_WithoutLabel_IsNamedAfterItsButton_NullResultNamesIt()
    {
        var rec = New("World");
        rec.ActionRow(null, 4, "", null, "skip_days", () => null);
        var r = Assert.Single(rec.Rows);
        Assert.Equal("T:skip_days", r.Info.Name);
        Assert.Null(r.Info.Tip);
        Assert.Equal("T:skip_days: done", r.Apply(0, null));
    }

    [Fact]
    public void EachHelper_MapsToItsKind_RedButton()
    {
        bool healed = false;
        var rec = New();
        Assert.Null(rec.RedButton(null, 0, 0, 150, "Heal", () => healed = true));
        var r = Assert.Single(rec.Rows);
        Assert.Equal(Kind.Action, r.Info.Kind);
        Assert.Equal("Heal", r.Info.Name);
        Assert.Equal(new[] { "Heal" }, r.Info.Verbs);
        r.Apply(0, null);
        Assert.True(healed);
    }

    [Fact]
    public void EachHelper_MapsToItsKind_ValueRow()
    {
        var rec = New("Graveyard");
        rec.ValueRow(null, 0, "Zombies", () => "<sprite name=\"wskull\"> 3");
        var r = Assert.Single(rec.Rows);
        Assert.Equal(Kind.Info, r.Info.Kind);
        Assert.Equal(new[] { "[wskull] 3" }, Entries(r)); // game font icons as their names
    }

    [Fact]
    public void InfoRow_ThatThrows_IsEmpty()
    {
        var rec = New();
        rec.ValueRow(null, 0, "Day", () => throw new NullReferenceException());
        Assert.Empty(Entries(rec.Rows[0])); // values that need a loaded save
    }

    [Fact]
    public void ActionThatThrows_IsReported_NotBroken()
    {
        var rec = New();
        rec.ActionRow(null, 0, "Corpse", null, "spawn", () => throw new NullReferenceException("x"));
        Assert.Throws<InvalidOperationException>(() => rec.Rows[0].Apply(0, null)); // the host reports it, the row stays usable
    }

    [Fact]
    public void Ids_AreUniqueAcrossTabs()
    {
        var rec = New("Graveyard");
        rec.ActionRow(null, 0, "Zombie", null, "spawn", () => null);
        rec.ActionRow(null, 1, "Zombie", null, "spawn", () => null);
        rec.Group = "Village";
        rec.ActionRow(null, 0, "Zombie", null, "spawn", () => null);
        rec.ActionRow(null, 1, "Perfect Body <sprite name=\"wskull\">", null, "apply", () => null);
        var ids = rec.Rows.Select(r => r.Info.Id).ToArray();
        Assert.Equal(new[] { "Graveyard/Zombie", "Graveyard/Zombie#2", "Village/Zombie", "Village/Perfect Body [wskull]" }, ids);
    }

    [Fact]
    public void SwitchRow_StepperThrowsMidCycle_RollsBackExactStepCount()
    {
        int pos = 0;
        var rec = New();
        rec.SwitchRow(null, 0, "speed",
            () => pos == 2 ? throw new InvalidOperationException("bad label") : "L" + pos,
            d => pos += d,
            () => pos != 0);
        Assert.Equal(0, pos); // stepped +1 twice before throwing on pos==2, so rolled back -2 to 0
    }
}
