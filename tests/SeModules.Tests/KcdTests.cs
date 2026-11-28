using Xunit;
using static SeModule;

// KCD.Module.dll (x64, SeHost): Lua through CryEngine's script system in KCD1 and KCD2. The game is not loaded here:
// the row table comes from KCD.Module.Test.dll, which builds rows only.
public class KcdTests
{
    static string Out => Path.Combine(Root, @"src\Games\KCD\out\x64");

    // Kinds: 0 Toggle, 2 Action.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        ("health", 0, "Player"), ("stamina", 0, "Player"), ("needs", 0, "Player"), ("heal", 2, "Player"), ("money", 2, "Player"),
        ("stats", 2, "Character"), ("skills", 2, "Character"),
        ("skip", 2, "World"), ("hour", 2, "World"),
        ("lua", 2, "Debug"),
    };

    [Fact]
    public void Kcd_Rows()
    {
        var rows = Rows(Out, "KCD.Module.Test.dll");
        Assert.Equal(Expected.Select(e => ("kcd." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [Fact]
    public void Kcd_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "KCD.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    // SeTarget has no WHGame.dll: refused before se::Start, nothing is hooked.
    [Fact]
    public void Kcd_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "KCD.Module.dll", "-> 2");
        Assert.Contains("WHGame.dll is not loaded", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]);
        Assert.False(t.Process.HasExited);
    }
}
