using System;
using TrainerModule;
using Xunit;

public class ActionArgsTests
{
    [Theory]
    [InlineData(true, 53990, 53400)]  // day ends at 54000
    [InlineData(false, 32399, 31800)] // night ends at 32400
    [InlineData(true, 1000, 1000)]
    public void FreezePoint_StaysClearOfDayNightSwitch(bool day, double time, double expected) =>
        Assert.Equal((day, expected), CheatMath.FreezePoint(day, time));

    [Theory]
    [InlineData(28, 5, 28, 4, true)]   // one potion used
    [InlineData(28, 1, 0, 0, true)]    // last one used, slot turned to air
    [InlineData(28, 1, 28, 0, true)]   // stack hit 0 before the game cleared the slot
    [InlineData(205, 1, 206, 1, false)] // empty bucket became a water bucket
    [InlineData(28, 5, 28, 5, false)]  // nothing used
    [InlineData(28, 5, 28, 9, false)]  // picked more up
    [InlineData(0, 0, 28, 1, false)]   // slot was empty
    public void ShouldRestoreStack(int beforeType, int beforeStack, int afterType, int afterStack, bool expected) =>
        Assert.Equal(expected, CheatMath.ShouldRestoreStack(beforeType, beforeStack, afterType, afterStack));

    [Fact]
    public void ParseArgs_ReadsPairs()
    {
        var a = CheatMath.ParseArgs("itemId=29;stack=1");
        Assert.Equal(29, a["itemId"]);
        Assert.Equal(1, a["stack"]);
    }

    [Fact]
    public void ParseArgs_Empty_IsEmpty() => Assert.Empty(CheatMath.ParseArgs(null));

    [Fact]
    public void ParseArgs_BadInput_Throws() => Assert.Throws<FormatException>(() => CheatMath.ParseArgs("itemId=abc"));

    [Theory]
    [InlineData(0, 120)]    // missing: add for 2 s
    [InlineData(59, 120)]   // running out: top up
    [InlineData(60, 60)]
    [InlineData(28800, 28800)] // a drunk potion keeps its own time
    public void KeepBuff_TopsUpOnlyNearlyExpired(int timeLeft, int expected) => Assert.Equal(expected, CheatMath.KeepBuff(timeLeft));

    [Theory]
    [InlineData(true, 1, false, false, false, true)]  // Ironskin
    [InlineData(false, 1, false, false, false, false)] // not consumable (e.g. a pet item)
    [InlineData(true, 0, false, false, false, false)] // no buff (healing potion)
    [InlineData(true, 30, true, false, false, false)] // a debuff
    [InlineData(true, 40, false, true, false, false)] // pet
    [InlineData(true, 26, false, false, true, false)] // food (Well Fed)
    public void IsPotionBuff(bool consumable, int buffType, bool debuff, bool pet, bool fed, bool expected) =>
        Assert.Equal(expected, CheatMath.IsPotionBuff(consumable, buffType, debuff, pet, fed));

    [Theory]
    [InlineData(4.5, true, 0)]          // dawn: day starts at 4:30
    [InlineData(12, true, 27000)]       // noon
    [InlineData(19.5, false, 0)]        // dusk: night starts at 19:30
    [InlineData(0, false, 16200)]       // midnight
    [InlineData(24, false, 16200)]      // 24 wraps to midnight
    public void ClockToGame_MapsHours(double hours, bool day, double time)
    {
        var (isDay, t) = CheatMath.ClockToGame(hours);
        Assert.Equal(day, isDay);
        Assert.Equal(time, t, 3);
    }

    [Theory]
    [InlineData(0L, 0, 0, 0, 0)]
    [InlineData(12345678L, 12, 34, 56, 78)]
    [InlineData(99L, 0, 0, 0, 99)]
    public void SplitCoins_IntoFourCoinStacks(long copper, int plat, int gold, int silver, int rest) =>
        Assert.Equal((plat, gold, silver, rest), CheatMath.SplitCoins(copper));

    [Theory]
    [InlineData(71, 5, 5L)]          // copper
    [InlineData(72, 3, 300L)]        // silver
    [InlineData(73, 2, 20000L)]      // gold
    [InlineData(74, 1, 1000000L)]    // platinum
    [InlineData(28, 9, 0L)]          // not a coin
    public void CoinValue_InCopper(int type, int stack, long expected) =>
        Assert.Equal(expected, CheatMath.CoinValue(type, stack));
}

public class NewCheatTests
{
    [Theory]
    [InlineData("name=Base", "name", "Base")]
    [InlineData("x=1; name = My house ;y=2", "name", "My house")]
    [InlineData("name=", "name", null)]
    [InlineData(null, "name", null)]
    public void TextArg(string? args, string key, string? expected) => Assert.Equal(expected, CheatMath.TextArg(args, key));

    [Fact]
    public void Spots_SaveFindReplace_PerWorld()
    {
        var s = new SpotList();
        s.Save(7, "Base", 10, 20);
        s.Save(7, "base", 30, 40);   // same name, other case: replaces
        s.Save(8, "Base", 50, 60);   // other world
        Assert.Equal((30f, 40f), s.Find(7, "BASE"));
        Assert.Null(s.Find(7, "Mine"));
        Assert.Equal(new[] { "base" }, s.Names(7));
        var back = SpotList.Parse(s.Format());
        Assert.Equal((50f, 60f), back.Find(8, "Base"));
        Assert.Empty(SpotList.Parse("garbage\nmore").Names(7));
    }

    [Theory]
    [InlineData(true, false, false, false, false, false, false, -1, true, true)]   // plain enemy on screen
    [InlineData(true, false, false, false, false, false, false, -1, false, false)] // off screen
    [InlineData(true, true, false, false, false, false, false, -1, true, false)]   // friendly
    [InlineData(true, false, true, false, false, false, false, -1, true, false)]   // town NPC
    [InlineData(true, false, false, true, false, false, false, -1, true, false)]   // boss
    [InlineData(true, false, false, false, true, false, false, -1, true, false)]   // immortal (target dummy)
    [InlineData(true, false, false, false, false, true, false, -1, true, false)]   // can't take damage
    [InlineData(true, false, false, false, false, false, true, -1, true, false)]   // critter
    [InlineData(true, false, false, false, false, false, false, 3, true, false)]   // worm segment
    [InlineData(false, false, false, false, false, false, false, -1, true, false)] // inactive slot
    public void ShouldKill(bool active, bool friendly, bool town, bool boss, bool immortal, bool noDamage, bool critter, int realLife, bool onScreen, bool expected) =>
        Assert.Equal(expected, CheatMath.ShouldKill(active, friendly, town, boss, immortal, noDamage, critter, realLife, onScreen));
}
