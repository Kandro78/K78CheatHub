using Xunit;
using static SeModule;

// Sekiro.Module.dll (x64, SeHost): the Sekiro Cheat Menu's CheatMenu.cpp compiled with TRAINER, on the game's input step. The game
// is not loaded here: the row table comes from Sekiro.Module.Test.dll, which builds rows only.
public class SekiroTests
{
    static string Out => Path.Combine(Root, @"src\Games\Sekiro\out\x64");

    // Kinds: 0 Toggle, 1 Number, 2 Action, 3 List, 4 Info.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        ("nodeath", 0, "Player"), ("nodamage", 0, "Player"), ("posture", 0, "Player"), ("status", 0, "Player"), ("emblems", 0, "Player"),
        ("infitems", 0, "Player"), ("revive", 0, "Player"), ("unseen", 0, "Player"), ("restore", 2, "Player"), ("gourd", 2, "Player"),
        ("sen", 2, "Player"), ("skillpoints", 2, "Player"), ("vitality", 1, "Player"), ("attackpower", 1, "Player"),
        ("speed", 1, "Player"), ("sengain", 1, "Player"), ("expgain", 1, "Player"), ("character", 4, "Player"),

        ("onehit", 0, "Combat"), ("oneposture", 0, "Combat"), ("noattack", 0, "Combat"), ("nomove", 0, "Combat"), ("freeze", 0, "Combat"),
        ("dmgdealt", 1, "Combat"), ("dmgtaken", 1, "Combat"), ("posturedealt", 1, "Combat"), ("posturetaken", 1, "Combat"),
        ("enemyspeed", 1, "Combat"), ("target", 2, "Combat"), ("enemies", 3, "Combat"), ("killnearby", 2, "Combat"),

        ("acquireskills", 2, "Progress"), ("upgradetools", 2, "Progress"), ("changeform", 2, "Progress"), ("journey", 1, "Progress"),
        ("charm", 1, "Progress"), ("belldemon", 1, "Progress"), ("allskills", 2, "Progress"), ("allarts", 2, "Progress"), ("alltools", 2, "Progress"),

        ("idols", 3, "Travel"), ("unlockidols", 2, "Travel"), ("savepos", 2, "Travel"), ("positions", 3, "Travel"),
        ("refights", 3, "Travel"), ("unlockrefights", 2, "Travel"), ("quitbattle", 2, "Travel"),

        ("items", 3, "Items"), ("itemscreens", 3, "Items"),
    };

    [Fact]
    public void Sekiro_Rows()
    {
        var rows = Rows(Out, "Sekiro.Module.Test.dll");
        var cheats = Cheats("Sekiro", Out, "Sekiro.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), cheats.Select(c => c.Id));
        Assert.Equal(Expected.Select(e => ("sekiro." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.DoesNotContain(rows, r => r.Label == "");
        // The labels come from the menu's switch table by index: these catch a switch that moved in the mod.
        Assert.Equal("No Death", rows.Single(r => r.Id == "sekiro.nodeath").Label);
        Assert.Equal("Freeze Enemies", rows.Single(r => r.Id == "sekiro.freeze").Label);
        Assert.Equal("Enemy Speed", rows.Single(r => r.Id == "sekiro.enemyspeed").Label);
        // Part of the save: a journey or charm change must survive a disconnect, so these rows have no default to go back to.
        Assert.All(new[] { "journey", "charm", "belldemon" }, id => Assert.Equal(1, rows.Single(r => r.Id == "sekiro." + id).Kind));
    }

    [Fact]
    public void Sekiro_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "Sekiro.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    [Fact]
    public void Sekiro_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "Sekiro.Module.dll", "-> 2");
        Assert.Contains("refused: not sekiro.exe", t.ModuleLog);
        Assert.False(t.Process.HasExited);
    }
}
