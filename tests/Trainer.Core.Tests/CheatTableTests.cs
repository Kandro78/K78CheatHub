using Trainer.Core;
using Xunit;

public class CheatTableTests
{
    static CheatTable Table()
    {
        var t = new CheatTable();
        t.Add(new CheatInfo { Id = "god", Kind = CheatKind.Toggle, Min = 0, Max = 1 });
        t.Add(new CheatInfo { Id = "max-life", Kind = CheatKind.Number, Min = 100, Max = 500, Value = 100 });
        return t;
    }

    [Fact]
    public void Set_ClampsToMax()
    {
        var t = Table();
        Assert.True(t.Set("max-life", 9999));
        Assert.Equal(500, t.Get("max-life").Value);
    }

    [Fact]
    public void Set_ClampsToMin()
    {
        var t = Table();
        t.Set("max-life", 1);
        Assert.Equal(100, t.Get("max-life").Value);
    }

    [Fact]
    public void Set_ToggleWithoutMax_TurnsOn() // VS/VC rows leave Max at 0 (found in the first VS run, 2026-11-22)
    {
        var t = new CheatTable();
        t.Add(new CheatInfo { Id = "god", Kind = CheatKind.Toggle });
        t.Set("god", 1);
        Assert.Equal(1, t.Get("god").Value);
        Assert.Single(t.ActiveToggles);
    }

    [Fact]
    public void Set_UnknownId_ReturnsFalse() => Assert.False(Table().Set("nope", 1));

    [Fact]
    public void Set_BrokenCheat_ReturnsFalse()
    {
        var t = Table();
        t.MarkBroken("god", "missing method");
        Assert.False(t.Set("god", 1));
        Assert.Equal(0, t.Get("god").Value);
        Assert.Equal("missing method", t.Get("god").Error);
    }

    [Fact]
    public void AllOff_ResetsTogglesOnly()
    {
        var t = Table();
        t.Set("god", 1);
        t.Set("max-life", 300);
        t.AllOff();
        Assert.Equal(0, t.Get("god").Value);
        Assert.Equal(300, t.Get("max-life").Value);
        Assert.Empty(t.ActiveToggles);
    }
}

public class GuardTests
{
    [Fact]
    public void Guard_Multiplayer_PausesAndResumes()
    {
        Assert.Equal(GuardState.Multiplayer, Guard.Evaluate(1, false));
        Assert.Equal(GuardState.Running, Guard.Evaluate(0, false));
    }

    [Fact]
    public void Guard_TitleScreen_PausesCheats() => Assert.Equal(GuardState.TitleScreen, Guard.Evaluate(0, true));

    [Fact]
    public void Guard_MultiplayerWins_OverTitleScreen() => Assert.Equal(GuardState.Multiplayer, Guard.Evaluate(2, true));
}

public class ReviewFixTests
{
    [Theory]
    [InlineData(double.NaN)]
    [InlineData(double.PositiveInfinity)]
    [InlineData(double.NegativeInfinity)]
    public void Set_NonFinite_IsRejected(double v)
    {
        var t = new CheatTable();
        t.Add(new CheatInfo { Id = "max-life", Kind = CheatKind.Number, Min = 100, Max = 500, Value = 100 });
        Assert.False(t.Set("max-life", v));
        Assert.Equal(100, t.Get("max-life").Value);
    }

    [Theory]
    [InlineData(false, 60, 5, false)] // no main window yet: game still starting up
    [InlineData(true, 1, 5, false)]   // window just appeared
    [InlineData(true, 6, 5, true)]
    [InlineData(true, 20, 30, false)] // Unity game: window up long before the main menu
    [InlineData(true, 30, 30, true)]
    [InlineData(true, 59, 60, false)] // Bannerlord: still loading
    public void ReadyToInject_NeedsWindowAndGameAge(bool hasWindow, int ageSeconds, int minSeconds, bool expected) =>
        Assert.Equal(expected, Guard.ReadyToInject(hasWindow, System.TimeSpan.FromSeconds(ageSeconds), System.TimeSpan.FromSeconds(minSeconds)));

    [Fact]
    public void GameEntry_InjectAfter_DefaultsToFiveSeconds()
    {
        Assert.Equal(System.TimeSpan.FromSeconds(5), new GameEntry("T", "t", 1, "m.dll", "E", new string[0]).InjectAfter);
        Assert.Equal(System.TimeSpan.FromSeconds(60), new GameEntry("B", "b", 2, "m.dll", "E", new string[0], injectAfterSeconds: 60).InjectAfter);
    }

    [Theory]
    [InlineData("F1", "F1")]
    [InlineData("a", "a")]
    [InlineData("D1", "Alpha1")]
    [InlineData("d0", "Alpha0")]
    [InlineData("NumPad1", "Keypad1")]
    [InlineData("numpad9", "Keypad9")]
    [InlineData("Delete", "Delete")]
    [InlineData("1", null)]      // Enum.TryParse would take it as KeyCode value 1
    [InlineData("-5", null)]
    [InlineData("A,B", null)]    // Enum.TryParse flag list
    [InlineData("", null)]
    public void UnityKey_MapsAppNames(string app, string? unity) => Assert.Equal(unity, UnityKey.Name(app));
}
