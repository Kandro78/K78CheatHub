using Xunit;
using static SeModule;

// DS1.Module.dll (x64, SeHost): the DS1 Cheat Menu's own sources compiled with TRAINER, on the game's SteamAPI_RunCallbacks. The game
// is not loaded here: the row table comes from DS1.Module.Test.dll, which builds rows only.
public class DS1Tests
{
    static string Out => Path.Combine(Root, @"src\Games\DS1\out\x64");

    // Kinds: 0 Toggle, 1 Number, 2 Action, 3 List, 4 Info.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        ("god", 0, "Player"), ("nodeath", 0, "Player"), ("stamina", 0, "Player"), ("spells", 0, "Player"), ("infitems", 0, "Player"),
        ("durability", 0, "Player"), ("status", 0, "Player"), ("nofall", 0, "Player"), ("noweight", 0, "Player"), ("soulgain", 1, "Player"),
        ("restore", 2, "Player"), ("cure", 2, "Player"), ("souls", 2, "Player"), ("humanity", 2, "Player"), ("estus", 1, "Player"),

        ("vitality", 1, "Attributes"), ("attunement", 1, "Attributes"), ("endurance", 1, "Attributes"), ("strength", 1, "Attributes"),
        ("dexterity", 1, "Attributes"), ("resistance", 1, "Attributes"), ("intelligence", 1, "Attributes"), ("faith", 1, "Attributes"),
        ("all99", 2, "Attributes"), ("undoattributes", 2, "Attributes"),

        ("character", 4, "Character"), ("form", 1, "Character"), ("covenant", 1, "Character"), ("covenantpoints", 1, "Character"), ("journey", 1, "Character"),

        ("onehit", 0, "Combat"), ("dmgdealt", 1, "Combat"), ("dmgtaken", 1, "Combat"), ("freeze", 0, "Combat"), ("invisible", 0, "Combat"),
        ("nostagger", 0, "Combat"), ("killnearby", 2, "Combat"),

        ("items", 3, "Items"), ("upgrade", 1, "Items"), ("path", 1, "Items"), ("packs", 3, "Items"), ("gear", 3, "Items"), ("reinforceall", 2, "Items"),

        ("freeshops", 0, "Services"), ("repairall", 2, "Services"), ("services", 3, "Services"), ("merchants", 3, "Services"),

        ("lastbonfire", 2, "Travel"), ("bonfires", 3, "Travel"), ("unlockwarps", 2, "Travel"), ("kindleall", 2, "Travel"),
        ("savepos", 2, "Travel"), ("positions", 3, "Travel"),

        ("noclip", 0, "Movement"), ("nogravity", 0, "Movement"), ("speed", 1, "Movement"), ("gamespeed", 1, "Movement"),

        ("respawn", 2, "World"), ("bosses", 3, "World"), ("fov", 1, "World"), ("freecamera", 0, "World"),
    };

    [Fact]
    public void DS1_Rows()
    {
        var rows = Rows(Out, "DS1.Module.Test.dll");
        var cheats = Cheats("Dark Souls Remastered", Out, "DS1.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), cheats.Select(c => c.Id));
        Assert.Equal(Expected.Select(e => ("ds1." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.DoesNotContain(rows, r => r.Label == "");
        // The labels come from the menu's cheat table by index: these catch a cheat that moved in the mod.
        Assert.Equal("God Mode", rows.Single(r => r.Id == "ds1.god").Label);
        Assert.Equal("Freeze Enemies", rows.Single(r => r.Id == "ds1.freeze").Label);
        Assert.Equal("Game Speed", rows.Single(r => r.Id == "ds1.gamespeed").Label);
        // Part of the save: a disconnect must not change them back, so they have no default. The multipliers do.
        foreach (var id in new[] { "estus", "vitality", "faith", "form", "covenant", "covenantpoints", "journey" })
            Assert.Null(cheats.Single(c => c.Id == "ds1." + id).Default);
        Assert.Equal(3, cheats.Single(c => c.Id == "ds1.gamespeed").Default); // 1x
        Assert.Equal(0, cheats.Single(c => c.Id == "ds1.fov").Default);
    }

    [Fact]
    public void DS1_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "DS1.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    [Fact]
    public void DS1_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "DS1.Module.dll", "-> 2");
        Assert.Contains("refused: not DarkSoulsRemastered.exe", t.ModuleLog);
        Assert.False(t.Process.HasExited);
    }
}
