using System.Text;
using Xunit;
using static SeModule;

// Settlers4.Module.dll (Win32): the Settlers IV Cheat Menu's cheats (main.cpp with TRAINER) on SeHost. It binds the
// S4ModApi.dll the game already loaded (Settlers United) by GetModuleHandle + GetProcAddress, never loads it; the per-frame
// hook is S4_Main.exe's GameTick (0x503390, called by `while (GameTick())` in CreateApplication). No game, S4ModApi or mod
// binary is loaded here: the row table and the state checks come from Settlers4.Module.Test.dll through rundll32.
public class Settlers4Tests
{
    static string Out => Path.Combine(Root, @"src\Games\Settlers4\out\x86");
    static string ModDir => Path.GetFullPath(Path.Combine(Root, @"..\Settlers4 Mod Sources\CheatMenu"));
    const string TestDll = "Settlers4.Module.Test.dll";

    // The mod's 5 tabs (BuildLines) as app rows. Kinds: 0 Toggle, 1 Number, 2 Action, 3 List.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        ("goods", 3, "Goods"), ("pickSpot", 0, "Goods"),
        ("settlers", 3, "Settlers"), ("noStrike", 0, "Settlers"), ("maxSelection", 1, "Settlers"),
        ("warriors", 3, "Military"), ("vehicles", 3, "Military"), ("godMode", 0, "Military"), ("killEnemies", 2, "Military"),
        ("healSelected", 2, "Military"), ("killSelected", 2, "Military"), ("maxStrength", 2, "Military"),
        ("mana", 2, "Magic & Map"), ("spells", 3, "Magic & Map"), ("revealMap", 0, "Magic & Map"), ("enemyAiOff", 0, "Magic & Map"),
        ("showOre", 0, "Magic & Map"), ("refill", 2, "Magic & Map"), ("winMap", 2, "Magic & Map"),
        ("buildings", 3, "Buildings"), ("crush", 2, "Buildings"), ("makeGreen", 2, "Buildings"), ("makeDark", 2, "Buildings"),
    };

    // Left out: the menu itself, or what the app does instead.
    static readonly string[] Dropped =
    {
        "the popup window, its F8 hotkey and Escape, the title drag and the ini (Hotkey, Language, PosX/PosY)",
        "the 14 menu languages and the game-language unit names (the app is English: the mod's English column and names)",
        "the dropdown and list icons, the amount steppers (Drop/Spawn/Add verbs with fixed amounts instead)",
        "'Target: right-click on the map' on every tab (one row, on Goods)",
        "the 'Disabled in multiplayer' footer (the app shows the paused state)",
    };

    // Rows whose change the game keeps in a save (S4 has no save hook in the module): their tooltips say "Permanent".
    // Not saved: the target picker (module state) and the selection limit (S4ModApi's selection patch).
    static readonly string[] NotSaved = { "pickSpot", "maxSelection" };

    [Fact]
    public void S4_RowsCoverMenu()
    {
        var rows = Rows(Out, TestDll);
        Assert.Equal(rows.Select(r => r.Id), Cheats("The Settlers 4", Out, TestDll).Select(c => c.Id)); // the hello's full rows, the same table
        Assert.Equal(Expected.Select(e => ("s4." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.NotEmpty(Dropped);
        Assert.Equal("God mode (heal soldiers)", rows.Single(r => r.Id == "s4.godMode").Label); // the mod's English texts
        Assert.Equal("Carriers never strike", rows.Single(r => r.Id == "s4.noStrike").Label);
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [Fact]
    public void S4_SavedRows_SayPermanent()
    {
        var descs = Text("se_test_descs_file").Split('\n', StringSplitOptions.RemoveEmptyEntries)
            .Select(l => l.Split('\t', 2)).ToDictionary(p => p[0], p => p[1]);
        Assert.Equal(Expected.Length, descs.Count);
        foreach (var (id, desc) in descs)
        {
            bool saved = !NotSaved.Contains(id["s4.".Length..]);
            Assert.True(saved == desc.Contains("Permanent", StringComparison.Ordinal), id + ": " + desc);
        }
    }

    [Fact]
    public void S4_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "Settlers4.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.True(IsX86(dll)); // S4_Main.exe is x86
        // never a static import of S4ModApi.dll (that would load it): only Windows DLLs
        var (code, output) = Cmd(@"call D:\VS2022BuildTools\VC\Auxiliary\Build\vcvars32.bat >nul && dumpbin /nologo /imports " + $"\"{dll}\"", Out, 120000);
        Assert.True(code == 0, output);
        var imported = output.Split('\n').Select(l => l.Trim()).Where(l => l.EndsWith(".dll", StringComparison.OrdinalIgnoreCase) && !l.Contains(' '))
            .Select(l => l.ToUpperInvariant()).OrderBy(l => l).ToArray();
        // ADVAPI32: the pipe's per-user security descriptor (since 1.0.2)
        Assert.Equal(new[] { "ADVAPI32.DLL", "KERNEL32.DLL", "USER32.DLL", "VERSION.DLL" }, imported);
        // test-only code stays in the test DLL
        var bytes = File.ReadAllBytes(dll);
        foreach (var s in new[] { "se_test", "1.2.3.4" })
            Assert.True(IndexOf(bytes, Encoding.ASCII.GetBytes(s)) < 0, s + " in the release DLL");
    }

    // SeTarget's exe is 1.2.3.4, not S4_Main 2.50.1516: refused before anything is bound or hooked.
    [Fact]
    public void S4_StartRefusesOnStandIn()
    {
        using var t = StartOnStandInAs("x86", Out, "Settlers4.Module.dll", "-> 2");
        Assert.Contains("refused: exe version 1.2.3.4 is not supported", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]); // SeTarget's Frame untouched
        var frames = t.Info()["frames"];
        Assert.True(WaitUntil(() => t.Info()["frames"] > frames + 10), "SeTarget stopped");
        Assert.False(t.Process.HasExited);
    }

    // The test DLL lets SeTarget's 1.2.3.4 pass the version check (SE_TEST only); no S4ModApi.dll is loaded in SeTarget,
    // so the module refuses and names it.
    [Fact]
    public void S4_RefusesWithoutModApi()
    {
        using var t = StartOnStandInAs("x86", Out, TestDll, "-> 2");
        Assert.Contains("refused: S4ModApi.dll is not loaded", t.ModuleLog);
        Assert.Contains("Settlers United", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]);
        Assert.False(t.Process.HasExited);
    }

    // The state function on a stand-in CStateGame: its +0xA4 network flag set means "Multiplayer" (rows off, actions
    // answer the paused state); clear means "Running"; outside a map "TitleScreen"; in a map with no CStateGame "Loading".
    [Fact]
    public void S4_NetworkGame_IsNotRunning()
    {
        Assert.Equal("Multiplayer|Running|TitleScreen|Loading", Text("se_test_state_file"));
    }

    // A "tick" step that faults is dropped by SeHost without calling any off, so the strike hook's player must be reset as
    // the fault passes (Carriers never strike pass-through). The stand-in has no S4ModApi: OnTick faults on its first call.
    // "fault|0" = the step faulted and left no strike player.
    [Fact]
    public void S4_FailedTick_ResetsStrikePlayer()
    {
        Assert.Equal("fault|0", Text("se_test_strike_file"));
    }

    // The mod's .asi in the process (its own menu would run every cheat twice) refuses the start.
    [Fact]
    public void S4_RefusesWithCheatMenuAsi()
    {
        // S4CheatMenu.asi, s4cheatmenu.ASI | S4_Main.exe, S4ModApi.dll, S3Tribes.asi, Settlers4.Module.dll
        Assert.Equal("11|0000", Text("se_test_blocked_file"));
    }

    // The mod's own release build (its build.cmd: cl x86 against sdk\S4ModApi.lib, no TRAINER) from a copy of build.cmd,
    // src and sdk in this test's obj folder (build.cmd copies to the game only with "deploy", never passed here): still the
    // S4ModApi plugin with its menu, no trainer export.
    [Fact]
    public void S4_ReleaseBuildUnchanged()
    {
        var proj = Path.Combine(Root, @"tests\SeModules.Tests\obj\s4-release\CheatMenu");
        if (Directory.Exists(proj)) Directory.Delete(proj, true);
        Directory.CreateDirectory(proj);
        File.Copy(Path.Combine(ModDir, "build.cmd"), Path.Combine(proj, "build.cmd"));
        CopyDir(Path.Combine(ModDir, "src"), Path.Combine(proj, "src"));
        CopyDir(Path.Combine(ModDir, "sdk"), Path.Combine(proj, "sdk"));
        var (code, output) = Cmd(@".\build.cmd", proj, 600_000);
        Assert.True(code == 0, output.Length > 4000 ? output[^4000..] : output);
        var asi = Path.Combine(proj, @"build\S4CheatMenu.asi");
        Assert.DoesNotContain("trainer_start", Exports(asi));
        var (dcode, imports) = Cmd(@"call D:\VS2022BuildTools\VC\Auxiliary\Build\vcvars32.bat >nul && dumpbin /nologo /imports " + $"\"{asi}\"", proj, 120000);
        Assert.True(dcode == 0, imports);
        Assert.Contains("S4ModApi.dll", imports);
        Assert.Contains("GDI32.dll", imports); // the menu's drawing is still in
        Assert.Contains("S4CheatMenuOverlay", Encoding.Unicode.GetString(File.ReadAllBytes(asi)));
    }

    static string Text(string export)
    {
        var dir = Scratch.Dir("s4-");
        File.Copy(Path.Combine(Out, TestDll), Path.Combine(dir, TestDll));
        return RunDll32(dir, TestDll, export);
    }

    static int IndexOf(byte[] hay, byte[] needle)
    {
        for (int i = 0; i + needle.Length <= hay.Length; i++)
            if (hay.AsSpan(i, needle.Length).SequenceEqual(needle)) return i;
        return -1;
    }
}
