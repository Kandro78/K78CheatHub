using Trainer.Core;
using Xunit;

public class ProtocolTests
{
    static Message Hello() => new Message
    {
        Type = "hello", Game = "Terraria", Version = "1.4.5.8",
        Cheats = new[]
        {
            new CheatInfo { Id = "god", Name = "God mode", Group = "Player", Kind = CheatKind.Toggle, Value = 1, Min = 0, Max = 1 },
            new CheatInfo { Id = "max-life", Name = "Max health", Group = "Player", Kind = CheatKind.Number, Value = 400, Min = 100, Max = 500, Broken = true, Error = "missing" },
        },
    };

    [Fact]
    public void Encode_Decode_RoundTrip_Hello()
    {
        var back = Protocol.Decode(Protocol.Encode(Hello()));
        Assert.Equal("hello", back.Type);
        Assert.Equal("Terraria", back.Game);
        Assert.Equal("1.4.5.8", back.Version);
        Assert.Equal(2, back.Cheats!.Length);
        var g = back.Cheats[0];
        Assert.Equal(("god", "God mode", "Player", CheatKind.Toggle, 1.0), (g.Id, g.Name, g.Group, g.Kind, g.Value));
        var m = back.Cheats[1];
        Assert.Equal((CheatKind.Number, 400.0, 100.0, 500.0, true, "missing"), (m.Kind, m.Value, m.Min, m.Max, m.Broken, m.Error));
    }

    [Fact]
    public void Encode_Decode_KeepsActionOptionsAndHint()
    {
        var m = new Message { Type = "hello", Cheats = new[] { new CheatInfo { Id = "summon-boss", Kind = CheatKind.Action, Options = new[] { "King Slime=npc=50" }, ArgsHint = "npc=N" } } };
        var c = Protocol.Decode(Protocol.Encode(m)).Cheats![0];
        Assert.Equal(new[] { "King Slime=npc=50" }, c.Options);
        Assert.Equal("npc=N", c.ArgsHint);
    }

    [Fact]
    public void Encode_Decode_KeepsDefault()
    {
        var m = new Message { Type = "hello", Cheats = new[] { new CheatInfo { Id = "damage-mult", Default = 1 }, new CheatInfo { Id = "max-life" } } };
        var c = Protocol.Decode(Protocol.Encode(m)).Cheats!;
        Assert.Equal(1, c[0].Default);
        Assert.Null(c[1].Default);
    }

    [Fact]
    public void ArgFields_ParsesLabelsAndKeys() =>
        Assert.Equal(new[] { ("Item ID", "itemId"), ("Amount", "stack") }, ArgFields.Parse("Item ID=itemId;Amount=stack"));

    [Fact]
    public void ArgFields_BuildsArgs_TrimsAndSkipsEmpty() =>
        Assert.Equal("itemId=29;stack=5", ArgFields.Build(new[] { "itemId", "stack", "x" }, new[] { " 29", "5 ", "" }));

    [Fact]
    public void Encode_HasNoNewline()
    {
        var line = Protocol.Encode(new Message { Type = "error", Text = "a\nb" });
        Assert.DoesNotContain('\n', line);
        Assert.Equal("a\nb", Protocol.Decode(line).Text);
    }

    [Fact]
    public void Decode_Garbage_Throws() => Assert.Throws<FormatException>(() => Protocol.Decode("{not json"));

    [Fact]
    public void PipeName_UsesPid() => Assert.Equal("TrainerApp-1234", Protocol.PipeName(1234));
}
