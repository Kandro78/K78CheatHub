using Trainer.Core;
using Xunit;

public class ListEntriesTests
{
    [Fact]
    public void Parse_SplitsKeyAndLabel_LabelOnlyKeepsItAsKey()
    {
        var e = ListEntries.Parse(new[] { "a\\x\tAlpha", "Beta" });
        Assert.Equal(("a\\x", "Alpha"), e[0]);
        Assert.Equal(("Beta", "Beta"), e[1]);
    }

    [Fact]
    public void Filter_MatchesAnyCase_StartsFirst_EmptyKeepsAll()
    {
        var e = ListEntries.Parse(new[] { "1\tIron Sword", "2\tSword of Iron", "3\tShield" });
        Assert.Equal(new[] { "2", "1" }, ListEntries.Filter(e, "SWORD").Select(x => x.key));
        Assert.Equal(3, ListEntries.Filter(e, " ").Length);
        Assert.Empty(ListEntries.Filter(e, "axe"));
    }
}
