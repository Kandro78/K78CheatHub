using Xunit;
using static SeModule;

// ER.Module.dll (x64, SeHost): the Elden Ring Cheat Menu's own pages.h compiled with TRAINER, on the main menu's tick. The game is
// not loaded here: the row table comes from ER.Module.Test.dll, which builds rows only.
public class ERTests
{
    static string Out => Path.Combine(Root, @"src\Games\ER\out\x64");

    // Kinds: 0 Toggle, 1 Number, 2 Action, 3 List, 4 Info.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        ("nodamage", 0, "Player"), ("nodeath", 0, "Player"), ("stamina", 0, "Player"), ("fp", 0, "Player"), ("infitems", 0, "Player"),
        ("arrows", 0, "Player"), ("status", 0, "Player"), ("hidden", 0, "Player"), ("torrent", 0, "Player"), ("restore", 2, "Player"),
        ("runes", 2, "Player"), ("runearc", 1, "Player"), ("speed", 1, "Player"), ("nogravity", 0, "Player"), ("nocollision", 0, "Player"),
        ("character", 4, "Player"),

        ("vigor", 1, "Stats"), ("mind", 1, "Stats"), ("endurance", 1, "Stats"), ("strength", 1, "Stats"), ("dexterity", 1, "Stats"),
        ("intelligence", 1, "Stats"), ("faith", 1, "Stats"), ("arcane", 1, "Stats"), ("crimson", 1, "Stats"), ("cerulean", 1, "Stats"),
        ("scadutree", 1, "Stats"), ("spiritash", 1, "Stats"),

        ("onehit", 0, "Combat"), ("freeze", 0, "Combat"), ("noattack", 0, "Combat"), ("nomove", 0, "Combat"), ("immortal", 0, "Combat"),
        ("enemyspeed", 1, "Combat"), ("target", 2, "Combat"), ("enemies", 3, "Combat"), ("killnearby", 2, "Combat"),

        ("preset", 1, "Balance"), ("dmgdealt", 1, "Balance"), ("dmgtaken", 1, "Balance"), ("stamcost", 1, "Balance"), ("fpcost", 1, "Balance"),
        ("runegain", 1, "Balance"), ("journey", 1, "Balance"),

        ("items", 3, "Items"), ("affinity", 1, "Items"), ("upgrade", 1, "Items"), ("kinds", 3, "Items"), ("freeshops", 0, "Items"),

        ("graces", 3, "Travel"), ("savepos", 2, "Travel"), ("positions", 3, "Travel"), ("menus", 3, "Travel"),

        ("bosses", 3, "World"), ("unlocks", 3, "World"), ("time", 2, "World"), ("savegame", 2, "World"),
    };

    [Fact]
    public void ER_Rows()
    {
        var rows = Rows(Out, "ER.Module.Test.dll");
        var cheats = Cheats("Elden Ring", Out, "ER.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), cheats.Select(c => c.Id));
        Assert.Equal(Expected.Select(e => ("er." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.DoesNotContain(rows, r => r.Label == "");
        // The labels come from the menu's tables by index: these catch a cheat that moved in the mod.
        Assert.Equal("No Damage", rows.Single(r => r.Id == "er.nodamage").Label);
        Assert.Equal("Freeze Enemies", rows.Single(r => r.Id == "er.freeze").Label);
        Assert.Equal("Immortal Enemies", rows.Single(r => r.Id == "er.immortal").Label);
        Assert.Equal("Enemy Speed", rows.Single(r => r.Id == "er.enemyspeed").Label);
        Assert.Equal("Arcane", rows.Single(r => r.Id == "er.arcane").Label);
    }

    [Fact]
    public void ER_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "ER.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    [Fact]
    public void ER_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "ER.Module.dll", "-> 2");
        Assert.Contains("refused: not eldenring.exe", t.ModuleLog);
        Assert.False(t.Process.HasExited);
    }
}
