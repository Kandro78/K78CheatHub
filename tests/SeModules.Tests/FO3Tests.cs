using Xunit;
using static SeModule;

// FO3.Module.dll (Win32): the FO3 Cheat Menu's cheats (Tabs.cpp and Game.cpp with TRAINER) on SeHost, without FOSE.
// Console lines go through the game's own Script functions (the mod's RunLine), numbers through its console capture.
public class FO3Tests
{
    static string Out => Path.Combine(Root, @"src\Games\FO3\out\x86");
    static string ModDir => Path.GetFullPath(Path.Combine(Root, @"..\FO3 Mod Sources\CheatMenu"));

    // The mod's 7 tabs (Tabs.cpp TABS) as app rows. Kinds: 0 Toggle, 1 Number, 2 Action, 3 List, 4 Info.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        // Player: Cheats (the mod's order), Instant
        ("godMode", 0, "Player"), ("unlimitedAp", 0, "Player"), ("unlimitedAmmo", 0, "Player"), ("noRadiation", 0, "Player"),
        ("unlimitedCarry", 0, "Player"), ("walkThroughWalls", 0, "Player"),
        ("healFully", 2, "Player"), ("removeRadiation", 2, "Player"),
        // Character: Level and money (level, XP, caps, karma), S.P.E.C.I.A.L., Skills, Appearance
        ("levelUp", 2, "Character"), ("addXp", 2, "Character"), ("caps", 2, "Character"), ("karma", 2, "Character"),
        ("special", 3, "Character"), ("skills", 3, "Character"), ("changeAppearance", 2, "Character"),
        // Perks (FO3 has no traits page)
        ("perks", 3, "Perks"),
        // Items: every item type as one list
        ("items", 3, "Items"),
        // World
        ("teleport", 3, "World"), ("savepos", 2, "World"), ("saved", 3, "World"), ("spawn", 3, "World"), ("removeSpawned", 2, "World"), ("showMapMarkers", 2, "World"),
        ("timeOfDay", 1, "World"), ("timeScale", 1, "World"),
        ("unlockTarget", 2, "World"), ("killTarget", 2, "World"), ("resurrectTarget", 2, "World"),
        // Tweaks: the four game settings, their reset, movement speed
        ("baseCarryWeight", 1, "Tweaks"), ("jumpHeight", 1, "Tweaks"), ("levelCap", 1, "Tweaks"),
        ("skillPointsPerLevel", 1, "Tweaks"), ("resetSettings", 2, "Tweaks"), ("speedMult", 1, "Tweaks"),
        // Debug
        ("whereAmI", 4, "Debug"), ("aiOff", 0, "Debug"), ("combatAiOff", 0, "Debug"), ("undetectable", 0, "Debug"),
        ("questTarget", 2, "Debug"), ("killAll", 2, "Debug"), ("crippleLimbs", 2, "Debug"),
        ("freeCamera", 0, "Debug"), ("hideHud", 0, "Debug"), ("collisionGeometry", 0, "Debug"),
        ("grassOff", 0, "Debug"), ("treesOff", 0, "Debug"), ("skyOff", 0, "Debug"), ("freeCellMemory", 2, "Debug"),
    };

    // Left out: the menu's own UI, or what the app does itself.
    static readonly string[] Dropped =
    {
        "Character > Level -1 (the mod only says 'Levels can't be lowered') and the value cells of Level, Caps and Karma (the rows are buttons)",
        "Perks > each perk's description above the click hint (an app list entry has a label only)",
        "Items, World > Teleport, Spawn: Search (the app's filter box), Amount and Shift+click (Give / Spawn verbs)",
        "Items > the 8 type pages and the item card (one list, the type in each label)",
        "World > the spawn hotkey ([Settings] SpawnHotkey and [Spawn] Last in the plugin INI) and the F8 hotkey (the app's hotkeys)",
        "Tweaks > 'kept for every save' through the plugin INI (the app re-sends its numbers; nothing is written to the game folder)",
        "Player > saved toggles restored from the INI once per launch (the app remembers toggles)",
        "the pause-menu entry, the XML panel, controller and arrow-key navigation, the DirectInput key hook, translations, the self-test",
    };

    [Fact]
    public void FO3_RowsCoverMenu()
    {
        var rows = Rows(Out, "FO3.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), Cheats("Fallout 3", Out, "FO3.Module.Test.dll").Select(c => c.Id)); // the hello's full rows, the same table
        Assert.Equal(Expected.Select(e => ("fo3." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.NotEmpty(Dropped);
        // labels are the mod's own English texts
        Assert.Equal("God mode", rows.Single(r => r.Id == "fo3.godMode").Label);
        Assert.Equal("Unlimited carry weight", rows.Single(r => r.Id == "fo3.unlimitedCarry").Label);
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [Fact]
    public void FO3_ModuleExportsStart()
    {
        var exports = Exports(Path.Combine(Out, "FO3.Module.dll"));
        Assert.Contains("trainer_start", exports);
        Assert.DoesNotContain("se_test_rows", exports);      // the row-table export is in the test DLL only
        Assert.DoesNotContain("FOSEPlugin_Load", exports);   // the mod's FOSE entry stays out
        Assert.DoesNotContain("FOSEPlugin_Query", exports);
        using var pe = new System.Reflection.PortableExecutable.PEReader(File.OpenRead(Path.Combine(Out, "FO3.Module.dll")));
        Assert.Equal(System.Reflection.PortableExecutable.Machine.I386, pe.PEHeaders.CoffHeader.Machine); // Fallout3.exe is x86
    }

    // Eval's read check (Game::HasNumber): a number after ">>" or in the text counts; nothing captured (the print hook
    // missing), a compile error or ">>" with no number does not, so Eval throws instead of handing 0 to a write.
    [Fact]
    public void FO3_EvalReadCheck()
    {
        var dir = Scratch.Dir("hasnumber-");
        File.Copy(Path.Combine(Out, "FO3.Module.Test.dll"), Path.Combine(dir, "FO3.Module.Test.dll"));
        Assert.Equal("111100000", RunDll32(dir, "FO3.Module.Test.dll", "se_test_hasnumber_file"));
    }

    [Fact]
    public void FO3_StartRefusesOnStandIn()
    {
        using var t = StartOnStandInAs("x86", Out, "FO3.Module.dll", "-> 2");
        Assert.Contains("refused: exe version 1.2.3.4 is not supported", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]); // SeTarget's Frame untouched
        var frames = t.Info()["frames"];
        Assert.True(WaitUntil(() => t.Info()["frames"] > frames + 10), "SeTarget stopped");
        Assert.False(t.Process.HasExited);
    }

    // The mod's own release build (FO3CheatMenu.vcxproj, Release|Win32, no TRAINER) still builds, keeps its FOSE entry and
    // has no trainer export. A copy of the project and its src (working tree) in this test's obj folder, against the mod's
    // FOSE sources; the project has no post-build copy, so nothing can reach the game.
    // God mode, Walk through walls and the console rows sync engine switches: one no row has set never writes (a tgm the
    // user typed stays), an off is applied once and then the game's state is left alone.
    [Fact]
    public void FO3_UntouchedSyncNeverWrites()
    {
        var dir = Scratch.Dir("sync-");
        File.Copy(Path.Combine(Out, "FO3.Module.Test.dll"), Path.Combine(dir, "FO3.Module.Test.dll"));
        Assert.Equal("ok", RunDll32(dir, "FO3.Module.Test.dll", "se_test_sync_file"));
    }

    [Fact]
    public void FO3_ReleaseBuildUnchanged()
    {
        var fose = Path.GetFullPath(Path.Combine(ModDir, @"..\_ref\FOSE\src"));
        var proj = ReleaseBuild(Path.Combine(Root, @"tests\SeModules.Tests\obj\fo3-release"), ModDir, "FO3CheatMenu.vcxproj", $"\"/p:FOSE={fose}\"");
        var exports = Exports(Path.Combine(proj, @"bin\Release\FO3CheatMenu.dll"));
        Assert.Contains("FOSEPlugin_Load", exports);
        Assert.Contains("FOSEPlugin_Query", exports);
        Assert.DoesNotContain("trainer_start", exports);
    }
}
