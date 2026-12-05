using Xunit;
using static SeModule;

// EU4.Module.dll (x64, SeHost): vanilla console commands through eu4.exe's console executor. The game is not loaded here:
// the row table comes from EU4.Module.Test.dll, which builds rows only.
public class Eu4Tests
{
    static string Out => Path.Combine(Root, @"src\Games\EU4\out\x64");

    [Fact]
    public void Eu4_Rows()
    {
        var rows = Rows(Out, "EU4.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), Cheats("Europa Universalis IV", Out, "EU4.Module.Test.dll").Select(c => c.Id)); // the hello's full rows, the same table
        var ids = new[] { "cash", "manpower", "sailors", "power", "stability", "prestige", "legitimacy", "tradition", "reform" };
        Assert.Equal(ids.Select(i => ("eu4." + i, 2, "Country")), rows.Take(ids.Length).Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.Equal(("eu4.console", 2, "Debug"), (rows[^1].Id, rows[^1].Kind, rows[^1].Tab));
        Assert.Equal(new[] { "Country", "Government", "Religion", "Court", "Diplomacy", "Provinces", "World", "Debug" }, rows.Select(r => r.Tab).Distinct());
        Assert.Equal(69, rows.Count);
        Assert.Equal(rows.Count, rows.Select(r => r.Id).Distinct().Count());
        Assert.All(rows, r => Assert.Equal(2, r.Kind)); // every row is a console command
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [Fact]
    public void Eu4_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "EU4.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    // SeTarget is not eu4.exe: refused before se::Start, nothing is hooked.
    [Fact]
    public void Eu4_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "EU4.Module.dll", "-> 2");
        Assert.Contains("this is not eu4.exe 1.37.5", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]);
        Assert.False(t.Process.HasExited);
    }
}
