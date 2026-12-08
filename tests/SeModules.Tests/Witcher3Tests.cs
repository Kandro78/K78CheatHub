using Xunit;
using static SeModule;

// Witcher3.Module.dll (x64, SeHost): vanilla exec functions run through the engine's console runner. The game is not
// loaded here: the row table comes from Witcher3.Module.Test.dll, which builds rows only.
public class Witcher3Tests
{
    static string Out => Path.Combine(Root, @"src\Games\Witcher3\out\x64");

    // Kinds: 0 Toggle, 1 Number, 2 Action, 3 List, 4 Info.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        ("god", 0, "Player"), ("stamina", 0, "Player"), ("heal", 2, "Player"), ("restoreStamina", 2, "Player"), ("killall", 2, "Player"),
        ("levelup", 2, "Character"), ("setlevel", 2, "Character"), ("addexp", 2, "Character"), ("skillpoints", 2, "Character"),
        ("money", 2, "Inventory"), ("additem", 3, "Inventory"),
        ("time", 4, "World"), ("wait", 2, "World"), ("speed", 1, "World"),
        ("boss", 0, "Player"), ("crit", 0, "Player"), ("bombs", 0, "Player"), ("bolts", 0, "Player"), ("pony", 0, "Player"),
        ("focus", 2, "Player"), ("cat", 2, "Player"), ("beard", 2, "Looks"), ("tattoo", 2, "Looks"),
        ("packs", 2, "Inventory"), ("recipes", 2, "Inventory"),
        ("weather", 2, "World"), ("ftanywhere", 2, "World"), ("ftall", 2, "World"), ("pins", 2, "World"), ("region", 2, "World"),
        ("teleport", 2, "World"), ("pos", 2, "World"), ("spawn", 3, "World"), ("gwent", 2, "World"), ("glossary", 2, "Character"),
        ("console", 2, "Debug"),
    };

    [Fact]
    public void W3_Rows()
    {
        var rows = Rows(Out, "Witcher3.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), Cheats("The Witcher 3", Out, "Witcher3.Module.Test.dll").Select(c => c.Id)); // the hello's full rows, the same table
        Assert.Equal(Expected.Select(e => ("w3." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [Fact]
    public void W3_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "Witcher3.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    // SeTarget's exe is not witcher3.exe 5.0: the byte check refuses before se::Start, nothing is hooked.
    [Fact]
    public void W3_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "Witcher3.Module.dll", "-> 2");
        Assert.Contains("is not 5.0.0.1145604", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]);
        Assert.False(t.Process.HasExited);
    }
}
