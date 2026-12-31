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
        ("nodamage", 0, "Player"), ("nodeath", 0, "Player"), ("stamina", 0, "Player"), ("fp", 0, "Player"),
        ("consumables", 0, "Player"), ("statusimmune", 0, "Player"), ("ember", 0, "Player"),
        ("nogravity", 0, "Player"), ("nocollision", 0, "Player"), ("speed", 1, "Player"),
        ("restore", 2, "Player"), ("clearhollow", 2, "Player"), ("souls", 2, "Player"), ("character", 4, "Player"),

        ("vigor", 1, "Stats"), ("attunement", 1, "Stats"), ("endurance", 1, "Stats"), ("vitality", 1, "Stats"), ("strength", 1, "Stats"),
        ("dexterity", 1, "Stats"), ("intelligence", 1, "Stats"), ("faith", 1, "Stats"), ("luck", 1, "Stats"),

        ("possess", 0, "Enemies and Bosses"), ("attacks", 3, "Enemies and Bosses"), ("onehit", 0, "Enemies and Bosses"), ("noenemies", 0, "Enemies and Bosses"), ("freeze", 0, "Enemies and Bosses"),
        ("noenemyatk", 0, "Enemies and Bosses"), ("noenemymove", 0, "Enemies and Bosses"), ("immortalenemies", 0, "Enemies and Bosses"),
        ("invisible", 0, "Enemies and Bosses"), ("enemyffa", 0, "Enemies and Bosses"), ("enemyspeed", 1, "Enemies and Bosses"),
        ("killnearby", 2, "Enemies and Bosses"), ("enemies", 3, "Enemies and Bosses"),

        ("preset", 1, "Balance"), ("dmgdealt", 1, "Balance"), ("dmgtaken", 1, "Balance"),
        ("stamcost", 1, "Balance"), ("fpcost", 1, "Balance"), ("soulsmult", 1, "Balance"), ("ngcycle", 1, "Balance"),

        ("travel", 2, "Travel"), ("levelup", 2, "Travel"), ("attune", 2, "Travel"), ("allotestus", 2, "Travel"),
        ("burnshard", 2, "Travel"), ("storage", 2, "Travel"), ("transposition", 2, "Travel"), ("sell", 2, "Travel"),
        ("repair", 2, "Travel"), ("rebirth", 2, "Travel"), ("posslot", 1, "Travel"), ("savepos", 2, "Travel"),
        ("loadpos", 2, "Travel"), ("bosses", 3, "Travel"), ("revivebosses", 2, "Travel"),

        ("browse", 2, "Items"), ("infusion", 1, "Items"), ("upgrade", 1, "Items"), ("items", 3, "Items"),
        ("weapons", 3, "Reinforce Weapon"), ("upgradeall", 2, "Reinforce Weapon"),
    };

    [Fact]
    public void DS3_Rows()
    {
        var rows = Rows(Out, "DS3.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), Cheats("Dark Souls III", Out, "DS3.Module.Test.dll").Select(c => c.Id));
        Assert.Equal(Expected.Select(e => ("ds3." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [Fact]
    public void DS3_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "DS3.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    [Fact]
    public void DS3_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "DS3.Module.dll", "-> 2");
        Assert.Contains("refused: not DarkSoulsIII.exe", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.False(t.Process.HasExited);
    }
}
