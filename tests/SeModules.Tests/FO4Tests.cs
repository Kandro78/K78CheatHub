using Xunit;
using static SeModule;

// FO4.Module.dll (x64): the FO4 Cheat Menu's cheats (Game.cpp with TRAINER) on SeHost, without F4SE. Console lines go
// through the game's own console execute function (0x1036250, the one the console movie's executeCommand calls).
public class FO4Tests
{
    static string Out => Path.Combine(Root, @"src\Games\FO4\out\x64");
    static string ModDir => Path.GetFullPath(Path.Combine(Root, @"..\FO4 Mod Sources\CheatMenu"));
    const string Exe = @"G:\SteamLibrary\steamapps\common\Fallout 4\Fallout4.exe";

    // The mod's 6 tabs as app rows. Kinds: 0 Toggle, 1 Number, 2 Action, 3 List, 4 Info.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        // Player: the mod's 9 toggles in its order, Heal
        ("godMode", 0, "Player"), ("immortal", 0, "Player"), ("noClip", 0, "Player"), ("unlimitedAp", 0, "Player"),
        ("noRadiation", 0, "Player"), ("unlimitedCarry", 0, "Player"), ("noNeeds", 0, "Player"), ("unlimitedAmmo", 0, "Player"),
        ("noReload", 0, "Player"), ("heal", 2, "Player"),
        // Character
        ("levelUp", 2, "Character"), ("addXp", 2, "Character"), ("special", 3, "Character"),
        // Perks
        ("perks", 3, "Perks"),
        // Items: the 9 categories as one list, the two Misc buttons
        ("items", 3, "Items"), ("npcs", 3, "Items"), ("despawn", 2, "Items"), ("addAllJunk", 2, "Items"), ("addAllComponents", 2, "Items"),
        // World: target, map, time, weather, teleport
        ("unlockTarget", 2, "World"), ("killTarget", 2, "World"), ("resurrectTarget", 2, "World"), ("showMapMarkers", 2, "World"),
        ("timeScale", 1, "World"), ("hour", 1, "World"), ("day", 1, "World"), ("month", 1, "World"), ("year", 1, "World"),
        ("weather", 2, "World"), ("teleport", 3, "World"), ("savepos", 2, "World"), ("saved", 3, "World"),
        // Tweaks: the four game settings, no travel time, their reset, movement speed
        ("baseCarryWeight", 1, "Tweaks"), ("jumpHeight", 1, "Tweaks"), ("fallHeight", 1, "Tweaks"), ("sprintApDrain", 1, "Tweaks"),
        ("noTravelTime", 0, "Tweaks"), ("resetSettings", 2, "Tweaks"), ("speed", 1, "Tweaks"),
    };

    // Left out: the menu's own UI, or what the app does itself.
    static readonly string[] Dropped =
    {
        "World > the four 'Set Time to' buttons (Morning, Noon, Evening, Midnight): the Hour number does the same",
        "Items > the plugin filter, Search and the amount per click (the app's filter box, Give verbs), the item card and 3D preview",
        "Character, Tweaks > the value cells' left/right steps (number fields; S.P.E.C.I.A.L. is a list with +1/-1)",
        "the counts footer and Reset All (the app's Reset/Disconnect), the last tab and category (INI [General])",
        "INI persistence: [Cheats] toggles, [Tweaks] settings, bNoTravelTime (the app remembers toggles and numbers; nothing is written)",
        "the MCM page (bEnabled, the pause entry's position; MCM is an F4SE plugin; the page needs no ESP)",
        "CheatMenu.swf, PauseHook.swf, the pause-menu entry, the F8 hotkey and pad input hooks, translations, the self-test",
    };

    [Fact]
    public void FO4_RowsCoverMenu()
    {
        var rows = Rows(Out, "FO4.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), Cheats("Fallout 4", Out, "FO4.Module.Test.dll").Select(c => c.Id)); // the hello's full rows, the same table
        Assert.Equal(Expected.Select(e => ("fo4." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.NotEmpty(Dropped);
        // labels are the mod's own English texts
        Assert.Equal("God Mode", rows.Single(r => r.Id == "fo4.godMode").Label);
        Assert.Equal("Unlimited Carry Weight", rows.Single(r => r.Id == "fo4.unlimitedCarry").Label);
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [Fact]
    public void FO4_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "FO4.Module.dll");
        var exports = Exports(dll);
        Assert.Contains("trainer_start", exports);
        Assert.DoesNotContain("se_test_rows", exports);       // test exports are in the test DLL only
        Assert.DoesNotContain("se_test_sites", exports);
        Assert.DoesNotContain("F4SEPlugin_Load", exports);    // the mod's F4SE entry (main.cpp) stays out
        Assert.DoesNotContain("F4SEPlugin_Query", exports);
        Assert.DoesNotContain("F4SEPlugin_Version", exports);
        Assert.False(IsX86(dll)); // Fallout4.exe is x64
    }

    // The module does not import WritePrivateProfileString* (the mod's INI writes) or SHGetFolderPath* (the mod's
    // Documents log folder). Only that: it is no proof that nothing else writes. Read with dumpbin; never loaded.
    [Fact]
    public void FO4_NoIniWriteOrDocumentsPathImports()
    {
        var (code, output) = Cmd(@"call D:\VS2022BuildTools\VC\Auxiliary\Build\vcvars64.bat >nul && dumpbin /nologo /imports "
            + $"\"{Path.Combine(Out, "FO4.Module.dll")}\"", Out, 120000);
        Assert.True(code == 0, output);
        Assert.Contains("KERNEL32.dll", output);
        Assert.DoesNotContain("WritePrivateProfileString", output);
        Assert.DoesNotContain("SHGetFolderPath", output);
    }

    // Every site ResolveFrame checks (the frame function, the console runner, the save/load functions, the engine toggles'
    // state bytes) has the expected bytes in the installed 1.11.240 exe. A file read of .text (plain on disk, the
    // SteamStub only wraps the entry point); the exe is never loaded or run.
    [Fact]
    public void FO4_SitesMatchExe()
    {
        if (!File.Exists(Exe)) return; // shortcut: needs the installed game; silent pass without it
        using var pe = new System.Reflection.PortableExecutable.PEReader(File.OpenRead(Exe));
        var sites = SitesText();
        Assert.Equal(7, sites.Count);
        foreach (var (rva, hex) in sites)
        {
            var bytes = pe.GetSectionData(rva).GetContent(0, hex.Length / 2).ToArray();
            Assert.Equal(hex, Convert.ToHexString(bytes));
        }
    }

    static List<(int rva, string hex)> SitesText()
    {
        var dir = Scratch.Dir("sites-");
        File.Copy(Path.Combine(Out, "FO4.Module.Test.dll"), Path.Combine(dir, "FO4.Module.Test.dll"));
        var fn = System.Runtime.InteropServices.Marshal.GetDelegateForFunctionPointer<TextFn>(System.Runtime.InteropServices.NativeLibrary.GetExport(
            System.Runtime.InteropServices.NativeLibrary.Load(Path.Combine(dir, "FO4.Module.Test.dll")), "se_test_sites"));
        var buf = new byte[1 << 16];
        int len = fn(buf, buf.Length);
        Assert.True(len > 0, "se_test_sites returned " + len);
        return System.Text.Encoding.ASCII.GetString(buf, 0, len).Split('\n', StringSplitOptions.RemoveEmptyEntries)
            .Select(l => l.Split(' ')).Select(p => (Convert.ToInt32(p[0], 16), p[1])).ToList();
    }

    [System.Runtime.InteropServices.UnmanagedFunctionPointer(System.Runtime.InteropServices.CallingConvention.Cdecl)]
    delegate int TextFn(byte[] buf, int n);

    // No Reload's records: kept through a frame without a parent cell, dropped without writing when the world is gone
    // (main menu, no player) or a load ran off the main thread, put back by a save or a main-thread load.
    [Fact]
    public void FO4_RecordsNeverOutliveTheirWorld()
    {
        Assert.Equal(0, CallTest(Out, "FO4.Module.Test.dll", "se_test_records"));
        Assert.DoesNotContain("se_test_records", Exports(Path.Combine(Out, "FO4.Module.dll")));
    }

    [Fact]
    public void FO4_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "FO4.Module.dll", "-> 2");
        Assert.Contains("refused: exe version 1.2.3.4 is not supported", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]); // SeTarget's Frame untouched
        var frames = t.Info()["frames"];
        Assert.True(WaitUntil(() => t.Info()["frames"] > frames + 10), "SeTarget stopped");
        Assert.False(t.Process.HasExited);
    }

    // The mod's own release build (next-gen, no TRAINER, no self-test) still builds, keeps its F4SE entry and has no
    // trainer export. Out of source: the mod's tree with a build folder in this test's obj folder (configure_file and
    // the f4se subproject write there only); F4SE_COPY_OUTPUT off, and the mod's CMake has no copy step of its own.
    [Fact]
    public void FO4_ReleaseBuildUnchanged()
    {
        var bin = Path.Combine(Root, @"tests\SeModules.Tests\obj\fo4-release\build");
        var (code, output) = Cmd(@"call D:\VS2022BuildTools\VC\Auxiliary\Build\vcvars64.bat >nul"
            + $" && cmake -S \"{ModDir}\" -B \"{bin}\" -G \"Visual Studio 17 2022\" -A x64 -DCHEATMENU_SELFTEST=OFF -DF4SE_COPY_OUTPUT=OFF"
            + $" && cmake --build \"{bin}\" --config Release --target FO4CheatMenu", ModDir, 2_700_000);
        Assert.True(code == 0, output.Length > 4000 ? output[^4000..] : output);
        var exports = Exports(Path.Combine(bin, @"Release\FO4CheatMenu.dll"));
        Assert.Contains("F4SEPlugin_Version", exports);
        Assert.Contains("F4SEPlugin_Load", exports);
        Assert.DoesNotContain("trainer_start", exports);
    }
}
