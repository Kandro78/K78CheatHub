using Trainer.Core;
using Xunit;

public class ItemPickTests
{
    static readonly string?[] Names = { "", "Iron Pickaxe", "Dirt Block", "Stone Block", "Iron Bar", "Zenith" };

    [Theory]
    [InlineData("Zenith (5)", 5)]   // picked from the list
    [InlineData("4", 4)]            // typed an ID
    [InlineData("dirt block", 2)]   // typed a full name, any case
    [InlineData(" Zenith ", 5)]
    [InlineData("iron", null)]      // only part of a name
    [InlineData("99", null)]        // no such ID
    [InlineData("0", null)]
    [InlineData("Zenith (99999999999)", null)] // overflows int
    [InlineData("", null)]
    public void Resolve(string text, int? expected) => Assert.Equal(expected, ItemPick.Resolve(text, Names));

    [Fact]
    public void Matches_ContainsAnyCase_StartsFirst_Capped()
    {
        Assert.Equal(new[] { "Iron Bar (4)", "Iron Pickaxe (1)" }, ItemPick.Matches("iron", Names, 10));
        Assert.Equal(new[] { "Dirt Block (2)", "Stone Block (3)" }, ItemPick.Matches("block", Names, 10));
        Assert.Single(ItemPick.Matches("o", Names, 1));
        Assert.Empty(ItemPick.Matches(" ", Names, 10));
    }

    [Fact]
    public void Encode_Decode_KeepsItems()
    {
        var m = Protocol.Decode(Protocol.Encode(new Message { Type = "hello", Items = new[] { "", "Iron Pickaxe" } }));
        Assert.Equal("Iron Pickaxe", m.Items![1]);
    }
}
