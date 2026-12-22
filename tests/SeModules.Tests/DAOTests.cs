using Xunit;
using static SeModule;

// DAO.Module.dll (x86, SeHost): the DAO Cheat Menu's game script and item database through the engine's runscript. The
// game is not loaded here: the row table comes from DAO.Module.Test.dll, which builds rows only.
public class DAOTests
{
    static string Out => Path.Combine(Root, @"src\Games\DAO\out\x86");

    // Kinds: 0 Toggle, 2 Action, 3 List, 4 Info.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        ("god", 0, "Player"), ("mana", 0, "Player"), ("speed", 0, "Player"), ("persuade", 0, "Player"), ("gold", 2, "Player"),
        ("xp", 2, "Player"), ("attr", 2, "Player"), ("skill", 2, "Player"), ("talent", 2, "Player"), ("inventory", 2, "Player"),
        ("character", 4, "Player"),
        ("heal", 2, "Party"), ("injuries", 2, "Party"), ("stacks", 0, "Party"), ("ammo", 0, "Party"), ("approval", 3, "Party"),
        ("killall", 2, "Combat"), ("cooldowns", 0, "Combat"), ("onehit", 0, "Combat"), ("crit", 0, "Combat"), ("miss", 0, "Combat"),
        ("noaggro", 0, "Combat"), ("freeze", 0, "Combat"), ("revealmap", 2, "Combat"),
        ("items", 3, "Items"), ("member", 3, "Abilities"), ("abilities", 3, "Abilities"),
    };

    [Fact]
    public void DAO_Rows()
    {
        var rows = Rows(Out, "DAO.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), Cheats("Dragon Age Origins", Out, "DAO.Module.Test.dll").Select(c => c.Id)); // the hello's full rows, the same table
        Assert.Equal(Expected.Select(e => ("dao." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [Fact]
    public void DAO_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "DAO.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.True(IsX86(dll));
    }

    // SeTarget's exe is not DAOrigins.exe build 21245176: the byte check refuses before anything is written or hooked.
    [Fact]
    public void DAO_StartRefusesOnStandIn()
    {
        using var t = StartOnStandInAs("x86", Out, "DAO.Module.dll", "-> 2");
        Assert.Contains("is not the Steam build 21245176", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]);
        Assert.False(t.Process.HasExited);
    }
}
