using Xunit;
using static SeModule;

// DS2.Module.dll (x64, SeHost): the DS2 Cheat Menu's dllmain.cpp compiled with TRAINER, on its FeManager::Update tick. The game is
// not loaded here: the row table comes from DS2.Module.Test.dll, which builds rows only (it fails when the mod renames a function).
public class DS2Tests
{
    static string Out => Path.Combine(Root, @"src\Games\DS2\out\x64");

    // Kinds: 0 Toggle, 1 Number, 2 Action, 3 List, 4 Info.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        ("god", 0, "Player"), ("stamina", 0, "Player"), ("goods", 0, "Player"), ("spells", 0, "Player"), ("durability", 0, "Player"),
        ("heal", 2, "Player"), ("humanity", 2, "Player"), ("repair", 2, "Player"), ("souls", 2, "Player"), ("clearsin", 2, "Player"),
        ("character", 4, "Player"),
        ("vigor", 1, "Attributes"), ("endurance", 1, "Attributes"), ("vitality", 1, "Attributes"), ("attunement", 1, "Attributes"),
        ("strength", 1, "Attributes"), ("dexterity", 1, "Attributes"), ("adaptability", 1, "Attributes"), ("intelligence", 1, "Attributes"),
        ("faith", 1, "Attributes"), ("maxattr", 2, "Attributes"), ("undoattr", 2, "Attributes"),
        ("covenant", 1, "Character"), ("covrank", 1, "Character"), ("journey", 1, "Character"), ("equipload", 0, "Character"),
        ("noclip", 0, "Movement"), ("nogravity", 0, "Movement"), ("speed", 1, "Movement"), ("gamespeed", 1, "Movement"),
        ("savepos", 2, "Movement"), ("loadpos", 2, "Movement"),
        ("onehit", 0, "Combat & World"), ("damage", 1, "Combat & World"), ("freeze", 0, "Combat & World"), ("poison", 0, "Combat & World"),
        ("respawn", 0, "Combat & World"), ("invisible", 0, "Combat & World"), ("killnearby", 2, "Combat & World"),
        ("warplast", 2, "Bonfire Travel"), ("unlockbonfires", 2, "Bonfire Travel"), ("undobonfires", 2, "Bonfire Travel"), ("bonfires", 3, "Bonfire Travel"),
        ("packs", 2, "Items"), ("upgrade", 1, "Items"), ("items", 3, "Items"), ("giveall", 3, "Items"),
        ("weapons", 3, "Reinforce Weapons"), ("reinforceall", 2, "Reinforce Weapons"),
    };

    [Fact]
    public void DS2_Rows()
    {
        var rows = Rows(Out, "DS2.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), Cheats("Dark Souls II", Out, "DS2.Module.Test.dll").Select(c => c.Id)); // the hello's full rows, the same table
        Assert.Equal(Expected.Select(e => ("ds2." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [Fact]
    public void DS2_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "DS2.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll)); // not the mod's DirectInput8Create (TRAINER leaves the loader out)
        Assert.False(IsX86(dll));
    }

    // SeTarget.exe is not DarkSoulsII.exe: refused before any scan, hook or thread.
    [Fact]
    public void DS2_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "DS2.Module.dll", "-> 2");
        Assert.Contains("refused: not DarkSoulsII.exe", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.False(t.Process.HasExited);
    }
}
