using System;
using System.Collections.Generic;
using System.Linq;
using Trainer.Core;
using UnderrailCheats;
using Xunit;

public class RecorderTests
{
    static KeyValuePair<string, Action<object>> Verb(string name, Action<object> a) => new KeyValuePair<string, Action<object>>(name, a);

    [Fact]
    public void Tabs_BecomeGroups_IdsStayUnique()
    {
        var w = new CheatWindow();
        w.Tab("Combat");
        w.Toggle("God mode", () => false, v => { });
        w.Toggle("God mode", () => false, v => { });
        Assert.Equal(new[] { "ur-combat-god-mode", "ur-combat-god-mode-2" }, w.Rows.Select(r => r.Info.Id));
        Assert.All(w.Rows, r => Assert.Equal("Combat", r.Info.Group));
        w.GroupPrefix = "Sandbox: ";
        w.Tab("Place");
        w.Toggle("See everything", () => false, v => { });
        Assert.Equal("Sandbox: Place", w.Rows.Last().Info.Group);
        Assert.Equal("ur-sandbox--place-see-everything", w.Rows.Last().Info.Id);
    }

    [Fact]
    public void Toggle_SetsOnlyWhenOff_OffClears()
    {
        bool on = false; int sets = 0;
        var w = new CheatWindow();
        w.Toggle("X", () => on, v => { on = v; sets++; });
        var r = w.Rows[0];
        r.Apply(1, null); r.Apply(1, null);
        Assert.True(on);
        Assert.Equal(1, sets);
        r.Off();
        Assert.False(on);
    }

    [Fact]
    public void List_ActsOnPickedEntry_ByIndexKey()
    {
        object got = null;
        var w = new CheatWindow();
        w.List("Place", () => new List<KeyValuePair<object, string>> { new KeyValuePair<object, string>("a", "Alpha"), new KeyValuePair<object, string>("b", "Beta") },
            Verb("Go", o => got = o), Verb("Drop", o => { }));
        var r = w.Rows[0];
        Assert.Equal(new[] { "0\tAlpha", "1\tBeta" }, r.Entries(null));
        Assert.Equal("Go: Beta", r.Apply(0, null, "1"));
        Assert.Equal("b", got);
    }

    [Fact]
    public void List_ActionBeforeListRead_OrNoPick_IsAnError()
    {
        var w = new CheatWindow();
        w.List("Place", () => new List<KeyValuePair<object, string>>(), Verb("Go", o => { }));
        var r = w.Rows[0];
        Assert.Throws<InvalidOperationException>(() => r.Apply(0, null, "0"));
        Assert.Throws<ArgumentException>(() => r.Apply(0, null, null));
    }

    [Fact]
    public void Numbers_ParseFields_MissingOnesKeepDefaults_JunkIsRejected()
    {
        int[] got = null;
        var w = new CheatWindow();
        w.Numbers("Skip time", new[] { 1, 30 }, new[] { "h", "min" }, "Skip", v => got = v);
        var r = w.Rows[0];
        Assert.Equal("h=a0;min=a1", r.Info.ArgsHint);
        r.Apply(0, "a0=5");
        Assert.Equal(new[] { 5, 30 }, got);
        Assert.Throws<ArgumentException>(() => r.Apply(0, "a0=five"));
    }

    [Fact]
    public void Slider_OptionsPerStep_ClampsAndResetsToOff()
    {
        int value = 100;
        var w = new CheatWindow();
        w.Slider("Damage", 50, 150, 50, () => value, v => value = v, v => v + "%", off: 100);
        var r = w.Rows[0];
        Assert.Equal(new[] { "50%=50", "100%=100", "150%=150" }, r.Info.Options);
        r.Apply(999, null);
        Assert.Equal(150, value);
        Assert.Equal(150, r.Read());
        r.Off();
        Assert.Equal(100, value);
    }

    [Fact]
    public void Action_ReturnsTheModsLogLines_ElseVerbAndName()
    {
        var w = new CheatWindow();
        w.Button("Merchants", "Restock", () => Log.Info("Restocked 3 merchants"));
        w.Button("Quiet", "Do", () => { });
        Assert.Equal("Restocked 3 merchants", w.Rows[0].Apply(0, null));
        Assert.Equal("Do", w.Rows[1].Apply(0, null));
    }

    [Fact]
    public void NotesAndValues_UnderOneHeader_ShareAnInfoRow_EmptyLinesHidden()
    {
        var w = new CheatWindow();
        w.Tab("Tools");
        w.Header("Target");
        w.Note("Under the mouse");
        w.Value(() => "");
        w.Value(() => throw new NullReferenceException());
        w.Value(() => "HP 10");
        var r = Assert.Single(w.Rows);
        Assert.Equal(CheatKind.Info, r.Info.Kind);
        Assert.Equal("Target", r.Info.Name);
        Assert.Equal(new[] { "Under the mouse", "HP 10" }, r.Entries(null));
    }
}
