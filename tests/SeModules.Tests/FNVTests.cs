using Xunit;
using static SeModule;

// FNV.Module.dll (Win32): the FNV Cheat Menu's cheats (Tabs.cpp and Game.cpp with TRAINER) on SeHost, without xNVSE.
// Console lines go through the game's own Script functions (xNVSE's RunScriptLine2 source), reads through the engine.
public class FNVTests
{
    static string Out => Path.Combine(Root, @"src\Games\FNV\out\x86");
    static string ModDir => Path.GetFullPath(Path.Combine(Root, @"..\FNV Mod Sources\CheatMenu"));

    // The mod's 8 tabs (Tabs.cpp TABS) as app rows. Kinds: 0 Toggle, 1 Number, 2 Action, 3 List, 4 Info.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        // Player: Cheats, Instant
        ("godMode", 0, "Player"), ("unlimitedAp", 0, "Player"), ("unlimitedAmmo", 0, "Player"), ("ammoSkipsThrown", 0, "Player"),
        ("noReload", 0, "Player"), ("perfectVats", 0, "Player"), ("noRadiation", 0, "Player"), ("noNeeds", 0, "Player"),
        ("unlimitedCarry", 0, "Player"), ("walkThroughWalls", 0, "Player"),
        ("healFully", 2, "Player"), ("removeRadiation", 2, "Player"), ("resetNeeds", 2, "Player"),
        // Character: Level and money (XP, caps, karma), S.P.E.C.I.A.L., Skills, Appearance
        ("addXp", 2, "Character"), ("caps", 2, "Character"), ("karma", 2, "Character"),
        ("special", 3, "Character"), ("skills", 3, "Character"), ("changeAppearance", 2, "Character"),
        // Perks: the Traits page, then the perks
        ("traits", 3, "Perks"), ("perks", 3, "Perks"),
        // Items: every item type as one list
        ("items", 3, "Items"),
        // Reputation: every faction with its fame / infamy page as verbs
        ("factions", 3, "Reputation"),
        // World
        ("teleport", 3, "World"), ("savepos", 2, "World"), ("saved", 3, "World"), ("spawn", 3, "World"), ("removeSpawned", 2, "World"), ("showMapMarkers", 2, "World"),
        ("timeOfDay", 1, "World"), ("timeScale", 1, "World"),
        ("unlockTarget", 2, "World"), ("killTarget", 2, "World"), ("resurrectTarget", 2, "World"),
        // Tweaks: the five game settings, their reset, movement speed
        ("baseCarryWeight", 1, "Tweaks"), ("jumpHeight", 1, "Tweaks"), ("levelCap", 1, "Tweaks"), ("levelsPerPerk", 1, "Tweaks"),
        ("skillPointsPerLevel", 1, "Tweaks"), ("resetSettings", 2, "Tweaks"), ("speedMult", 1, "Tweaks"),
        // Debug
        ("whereAmI", 4, "Debug"), ("aiOff", 0, "Debug"), ("combatAiOff", 0, "Debug"), ("undetectable", 0, "Debug"),
        ("questTarget", 2, "Debug"), ("killAll", 2, "Debug"), ("crippleLimbs", 2, "Debug"),
        ("freeCamera", 0, "Debug"), ("hideHud", 0, "Debug"), ("collisionGeometry", 0, "Debug"),
        ("grassOff", 0, "Debug"), ("treesOff", 0, "Debug"), ("skyOff", 0, "Debug"), ("freeCellMemory", 2, "Debug"),
    };

    // Left out: needs xNVSE with no engine replacement, the menu's own UI, or what the app does itself.
    static readonly string[] Dropped =
    {
        "Character > Level +1 (the missing XP comes from the vanilla GetXPForNextLevel, which only a script can read)",
        "Character > the value cells of Caps and Karma (no read without xNVSE's GetItemCount; the rows are -/+ buttons)",
        "Items, World > Teleport, Spawn: Search (the app's filter box), Amount and Shift+click (Give / Spawn verbs)",
        "Items > the 11 type pages and the item card (one list, the type in each label)",
        "World > the spawn hotkey ([Settings] SpawnHotkey; needs JIP's GetReticlePos) and the F8 hotkey (the app's hotkeys)",
        "Tweaks > 'kept for every save' through the plugin INI (the app re-sends its numbers; nothing is written to the game folder)",
        "Player > saved toggles restored from the INI once per launch (the app remembers toggles)",
        "the pause-menu entry, the XML panel, controller and arrow-key navigation, the DirectInput key hook, the self-test",
    };

    [Fact]
    public void FNV_RowsCoverMenu()
    {
        var rows = Rows(Out, "FNV.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), Cheats("Fallout New Vegas", Out, "FNV.Module.Test.dll").Select(c => c.Id)); // the hello's full rows, the same table
        Assert.Equal(Expected.Select(e => ("fnv." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.NotEmpty(Dropped);
        // labels are the mod's own English texts
        Assert.Equal("God mode", rows.Single(r => r.Id == "fnv.godMode").Label);
        Assert.Equal("Unlimited carry weight", rows.Single(r => r.Id == "fnv.unlimitedCarry").Label);
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [Fact]
    public void FNV_ModuleExportsStart()
    {
        var exports = Exports(Path.Combine(Out, "FNV.Module.dll"));
        Assert.Contains("trainer_start", exports);
        Assert.DoesNotContain("se_test_rows", exports);      // the row-table export is in the test DLL only
        Assert.DoesNotContain("NVSEPlugin_Load", exports);   // the mod's xNVSE entry stays out
        Assert.DoesNotContain("NVSEPlugin_Query", exports);
        using var pe = new System.Reflection.PortableExecutable.PEReader(File.OpenRead(Path.Combine(Out, "FNV.Module.dll")));
        Assert.Equal(System.Reflection.PortableExecutable.Machine.I386, pe.PEHeaders.CoffHeader.Machine); // FalloutNV.exe is x86
    }

    [Fact]
    public void FNV_StartRefusesOnStandIn()
    {
        using var t = StartOnStandInAs("x86", Out, "FNV.Module.dll", "-> 2");
        Assert.Contains("refused: exe version 1.2.3.4 is not supported", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]); // SeTarget's Frame untouched
        var frames = t.Info()["frames"];
        Assert.True(WaitUntil(() => t.Info()["frames"] > frames + 10), "SeTarget stopped");
        Assert.False(t.Process.HasExited);
    }

    // The achievement guard (JIP's 2-byte nop at 0x5D3B69) on read-only code pages: patches a short jz/jnz, leaves
    // 66 90 alone, refuses anything else with the warning the app gets, and puts the page protection back each time.
    [Fact]
    public void FNV_AchievementPatch_OnlyOverShortJcc()
    {
        var dir = Scratch.Dir("guard-");
        File.Copy(Path.Combine(Out, "FNV.Module.Test.dll"), Path.Combine(dir, "FNV.Module.Test.dll"));
        var lines = RunDll32(dir, "FNV.Module.Test.dll", "se_test_guard_file").Split('\n', StringSplitOptions.RemoveEmptyEntries);
        const string warn = "achievement check not patched: 0x5D3B69 holds {0}, not a short jz/jnz; Steam achievements may be disabled by the console rows";
        Assert.Equal(new[]
        {
            "74 05 -> 66 90 prot=1 ok",
            "75 12 -> 66 90 prot=1 ok",
            "66 90 -> 66 90 prot=1 ok",
            "E9 00 -> E9 00 prot=1 " + string.Format(warn, "E9 00"),
            "90 90 -> 90 90 prot=1 " + string.Format(warn, "90 90"),
        }, lines);
    }

    // The mod's own release build (FNVCheatMenu.vcxproj, Release|Win32, v143, no TRAINER) still builds and has no trainer
    // export. It builds a copy of the project and its src (working tree) in this test's obj folder against the mod's xNVSE
    // sources and already built common_vc9.lib (BuildProjectReferences off: nothing is written into _ref), with
    // FalloutNVPath pointing into obj, so its post-build copy can never reach the game.
    // God mode, Walk through walls and the console rows sync engine switches: one no row has set never writes (a tgm the
    // user typed stays), an off is applied once and then the game's state is left alone.
    [Fact]
    public void FNV_UntouchedSyncNeverWrites()
    {
        var dir = Scratch.Dir("sync-");
        File.Copy(Path.Combine(Out, "FNV.Module.Test.dll"), Path.Combine(dir, "FNV.Module.Test.dll"));
        Assert.Equal("ok", RunDll32(dir, "FNV.Module.Test.dll", "se_test_sync_file"));
    }

    [Fact]
    public void FNV_ReleaseBuildUnchanged()
    {
        var work = Path.Combine(Root, @"tests\SeModules.Tests\obj\fnv-release");
        var noGame = Directory.CreateDirectory(Path.Combine(work, "no-game")).FullName; // has no Data\NVSE\Plugins
        var xnvse = Path.GetFullPath(Path.Combine(ModDir, @"..\_ref\xNVSE"));
        var proj = ReleaseBuild(work, ModDir, "FNVCheatMenu.vcxproj", $"\"/p:XNVSE={xnvse}\" \"/p:FalloutNVPath={noGame}\" /p:BuildProjectReferences=false");
        var dll = Path.Combine(proj, @"bin\Release\FNVCheatMenu.dll");
        var exports = Exports(dll);
        Assert.Contains("NVSEPlugin_Load", exports);
        Assert.Contains("NVSEPlugin_Query", exports);
        Assert.DoesNotContain("trainer_start", exports);
        Assert.False(Directory.Exists(Path.Combine(noGame, @"Data\NVSE\Plugins")));
    }
}
