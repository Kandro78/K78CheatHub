using System;
using System.Collections.Generic;
using System.Linq;
using BannerlordCheatMenu;
using TrainerModule;
using Xunit;
using Kind = Trainer.Core.CheatKind;

public class RecorderTests
{
    static CheatButton B(string label, Func<string> run) => new CheatButton(label, run);

    [Fact]
    public void Toggle_BecomesToggleRow()
    {
        bool on = false;
        var tab = new CheatTab("Battle", "").Header("Your Hero").Toggle("God Mode", "No damage.", () => on, v => on = v);
        var r = Assert.Single(Recorder.Rows(new[] { tab }));
        Assert.Equal(Kind.Toggle, r.Info.Kind);
        Assert.Equal("Battle", r.Info.Group);
        Assert.Equal("God Mode", r.Info.Name);
        Assert.Contains("No damage.", r.Info.Tip);
        r.Apply(1, null);
        Assert.True(on);
        r.Off();
        Assert.False(on);
    }

    [Fact]
    public void Slider_BecomesListOfSteps()
    {
        float value = 1f;
        var tab = new CheatTab("Party", "").Slider("Map Speed", "", new RangeAttribute(1f, 2f), 0.5f,
            () => value, v => value = v, v => v <= 1.01f ? "Off" : "x" + v.ToString("0.#", System.Globalization.CultureInfo.InvariantCulture));
        var r = Assert.Single(Recorder.Rows(new[] { tab }));
        Assert.Equal(new[] { "Off=1", "x1.5=1.5", "x2=2" }, r.Info.Options);
        Assert.Equal(1, r.Info.Default); // the slider's off value: what Reset and disconnect go back to
        r.Apply(1.4, null);
        Assert.Equal(1.5f, value);
        Assert.Equal(1.5, r.Read());
        r.Apply(99, null);
        Assert.Equal(2f, value);
        r.Off();
        Assert.Equal(1f, value);
    }

    [Fact]
    public void Buttons_BecomeActionVerbs()
    {
        int gold = 5;
        var tab = new CheatTab("Character", "").Buttons("Denars", "Adds denars.", () => gold.ToString(),
            B("+1", () => { gold += 1; return "+1 denars"; }),
            B("+10", () => { gold += 10; return null; }));
        var r = Recorder.Rows(new[] { tab })[0];
        Assert.Equal(Kind.Action, r.Info.Kind);
        Assert.Equal("Character/Denars", r.Info.Id);
        Assert.Equal(new[] { "+1", "+10" }, r.Info.Verbs);
        Assert.Equal("+1 denars", r.Apply(0, null));
        Assert.Equal("Denars: +10", r.Apply(1, null)); // no message from the mod: name and verb
        Assert.Equal(16, gold);
        Assert.Contains("Adds denars.", r.Info.Tip);
    }

    [Fact]
    public void Buttons_InfoFunc_BecomesInfoRow_ReadLive()
    {
        int gold = 5;
        var tab = new CheatTab("Character", "").Buttons("Denars", "", () => gold.ToString("N0", System.Globalization.CultureInfo.InvariantCulture),
            B("+1,000", () => { gold += 1000; return null; }));
        var rows = Recorder.Rows(new[] { tab });
        Assert.Equal(2, rows.Count);
        var info = rows[1];
        Assert.Equal(Kind.Info, info.Info.Kind);
        Assert.Equal("Character", info.Info.Group);
        Assert.Equal(new[] { "5" }, ((IListSource)info).Entries(null));
        rows[0].Apply(0, null);
        Assert.Equal(new[] { "1,005" }, ((IListSource)info).Entries(null)); // the app re-reads info rows every 2 s
    }

    [Fact]
    public void InfoRow_Unavailable_IsEmpty()
    {
        var tab = new CheatTab("Character", "").Requires(() => false).Buttons("Denars", "", () => throw new NullReferenceException(), B("+1", () => null));
        var info = Recorder.Rows(new[] { tab })[1];
        Assert.Empty(((IListSource)info).Entries(null));
    }

    [Fact]
    public void Ids_AreUniqueAcrossTabs()
    {
        var a = new CheatTab("Character", "").Buttons("Gold", "", null, B("+1", () => null)).Buttons("Gold", "", null, B("+1", () => null));
        var b = new CheatTab("Clan", "").Buttons("Gold", "", null, B("+1", () => null));
        var ids = Recorder.Rows(new[] { a, b }).Select(r => r.Info.Id).ToArray();
        Assert.Equal(new[] { "Character/Gold", "Character/Gold#2", "Clan/Gold" }, ids);
    }

    [Fact]
    public void Requires_False_ReportsHint()
    {
        bool ran = false;
        var tab = new CheatTab("Character", "").Requires(() => false).Buttons("Heal", "", null, B("Heal", () => { ran = true; return null; }));
        var r = Assert.Single(Recorder.Rows(new[] { tab }));
        var e = Assert.Throws<InvalidOperationException>(() => r.Apply(0, null));
        Assert.Equal("load a save first", e.Message);
        Assert.False(ran);
    }

    [Fact]
    public void ActionThatThrows_IsReported_NotBroken()
    {
        var tab = new CheatTab("Character", "").Buttons("Heal", "", null, B("Heal", () => throw new NullReferenceException("x")));
        var r = Assert.Single(Recorder.Rows(new[] { tab }));
        Assert.Throws<InvalidOperationException>(() => r.Apply(0, null)); // the host reports it, the row stays usable
    }

    [Fact]
    public void SearchAndPicker_BecomeOneList_PickSelects()
    {
        var picker = new CheatPicker<string>(() => new[] { "Alpha", "Beta" }, s => s);
        picker.Search = "Al";
        var tab = new CheatTab("Kingdom", "").Search("Search Lord", "", picker).Picker("Lord", "", picker);
        var r = Assert.Single(Recorder.Rows(new[] { tab })); // the app's filter box replaces the search box
        Assert.Equal(Kind.List, r.Info.Kind);
        Assert.Equal(new[] { "0\tAlpha", "1\tBeta" }, ((IListSource)r).Entries(null)); // search cleared: every choice
        r.Apply(0, null, "1");
        Assert.Equal("Beta", picker.Selected);
        Assert.Throws<ArgumentException>(() => r.Apply(0, null, null));
    }
}
