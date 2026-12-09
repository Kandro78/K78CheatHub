using Xunit;
using static SeModule;

// DS3.Module.dll (x64, SeHost): the DS3 Cheat Menu's CheatMenu.cpp compiled with TRAINER, on a Present hook. The game is not
// loaded here: the row table comes from DS3.Module.Test.dll, which builds rows only (it fails when the mod renames a row).
public class DS3Tests
{
    static string Out => Path.Combine(Root, @"src\Games\DS3\out\x64");

    // Kinds: 0 Toggle, 1 Number, 2 Action, 3 List, 4 Info.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        ("nodamage", 0, "Player"), ("nodeath", 0, "Player"), ("stamina", 0, "Player"), ("fp", 0, "Player"), ("consumables", 0, "Player"),
        ("ember", 0, "Player"), ("souls", 2, "Player"), ("character", 4, "Player"),
        ("vigor", 1, "Stats"), ("attunement", 1, "Stats"), ("endurance", 1, "Stats"), ("vitality", 1, "Stats"), ("strength", 1, "Stats"),
        ("dexterity", 1, "Stats"), ("intelligence", 1, "Stats"), ("faith", 1, "Stats"), ("luck", 1, "Stats"),
        ("onehit", 0, "Enemies and World"), ("freeze", 0, "Enemies and World"), ("nogravity", 0, "Enemies and World"),
        ("nocollision", 0, "Enemies and World"), ("speed", 1, "Enemies and World"),
        ("travel", 2, "Travel"), ("attune", 2, "Travel"), ("savepos", 2, "Travel"), ("loadpos", 2, "Travel"),
        ("browse", 2, "Items"), ("infusion", 1, "Items"), ("upgrade", 1, "Items"), ("items", 3, "Items"),
        ("weapons", 3, "Reinforce Weapon"), ("upgradeall", 2, "Reinforce Weapon"),
    };

    [Fact]
    public void DS3_Rows()
    {
        var rows = Rows(Out, "DS3.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), Cheats("Dark Souls III", Out, "DS3.Module.Test.dll").Select(c => c.Id)); // the hello's full rows, the same table
        Assert.Equal(Expected.Select(e => ("ds3." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [Fact]
    public void DS3_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "DS3.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll)); // not the mod's DirectInput8Create (TRAINER leaves the loader out)
        Assert.False(IsX86(dll));
    }

    // SeTarget.exe is not DarkSoulsIII.exe: refused before any scan, hook or thread.
    [Fact]
    public void DS3_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "DS3.Module.dll", "-> 2");
        Assert.Contains("refused: not DarkSoulsIII.exe", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.False(t.Process.HasExited);
    }
}
