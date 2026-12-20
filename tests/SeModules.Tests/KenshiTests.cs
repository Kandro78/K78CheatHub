using System.Runtime.InteropServices;
using Xunit;
using static SeModule;

// Kenshi.Module.dll (x64, VS 2022, SeHost) and Kenshi.Cheats.dll (v100: the Kenshi Cheat Menu's own cheat sources with
// TRAINER, KenshiLib calls stubbed to the 1.0.68 addresses). Neither the game, RE_Kenshi, KenshiLib nor the cheats DLL is
// loaded here: the row table comes from Kenshi.Module.Test.dll, which builds rows only.
public class KenshiTests
{
    static string Out => Path.Combine(Root, @"src\Games\Kenshi\out\x64");
    static string ModDir => Path.GetFullPath(Path.Combine(Root, @"..\Kenshi Mod Sources\CheatMenu"));

    // The mod's windows as app rows, in its order. Kinds: 0 Toggle, 1 Number, 2 Action, 3 List.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        // the main window's quick cheats
        ("god", 0, "Quick cheats"), ("noHunger", 0, "Quick cheats"), ("noEncumbrance", 0, "Quick cheats"),
        ("healSquad", 2, "Quick cheats"), ("addCats", 2, "Quick cheats"), ("setCats", 2, "Quick cheats"),
        // Squad (the XP-per-skill window as one list)
        ("weatherImmune", 0, "Squad"), ("perfectStealth", 0, "Squad"), ("weightless", 0, "Squad"), ("infiniteSupplies", 0, "Squad"),
        ("xpSkill", 3, "Squad"),
        ("restoreLimbs", 2, "Squad"), ("wakeUp", 2, "Squad"), ("fillHunger", 2, "Squad"), ("clearBounties", 2, "Squad"),
        ("freeSlaves", 2, "Squad"), ("squadSize", 1, "Squad"),
        // Selected character (the skill editor as one list)
        ("maxSkills", 2, "Selected character"), ("skills", 3, "Selected character"),
        ("renameCharacter", 2, "Selected character"), ("renameSquad", 2, "Selected character"),
        ("noHungerSelected", 2, "Selected character"), ("teleport", 2, "Selected character"), ("clone", 2, "Selected character"),
        ("animalAge", 2, "Selected character"), ("recruitSelected", 2, "Selected character"),
        ("recruitNewSquad", 2, "Selected character"), ("knockOut", 2, "Selected character"), ("removeLimbs", 2, "Selected character"),
        ("kill", 2, "Selected character"), ("restockTrader", 2, "Selected character"), ("despawn", 2, "Selected character"),
        // Base and research
        ("instantResearch", 0, "Base and research"), ("freeResearch", 0, "Base and research"), ("learnBlueprints", 2, "Base and research"), ("research", 3, "Base and research"),
        ("freeConstruction", 0, "Base and research"), ("freePower", 0, "Base and research"), ("fillStorages", 2, "Base and research"),
        ("finishBuildings", 2, "Base and research"), ("growFarms", 2, "Base and research"),
        // Balance (2.0.0: every multiplier in one window, both ways, plus the presets)
        ("damage", 1, "Balance"), ("damageTaken", 1, "Balance"), ("moveSpeed", 1, "Balance"), ("xp", 1, "Balance"),
        ("buildSpeed", 1, "Balance"), ("productionSpeed", 1, "Balance"), ("researchSpeed", 1, "Balance"),
        ("bleeding", 1, "Balance"), ("bloodRecovery", 1, "Balance"), ("woundHealing", 1, "Balance"),
        ("knockoutTime", 1, "Balance"), ("starving", 1, "Balance"), ("itemPrices", 1, "Balance"),
        ("carryWeight", 1, "Balance"), ("prisonTime", 1, "Balance"), ("presets", 3, "Balance"),
        // World and travel (Travel to town as a list)
        ("travel", 3, "World and travel"), ("revealTowns", 2, "World and travel"), ("gameSpeed", 1, "World and travel"),
        ("skipMorning", 2, "World and travel"), ("skipNight", 2, "World and travel"), ("nextWeather", 2, "World and travel"),
        ("unlockDoors", 2, "World and travel"), ("spots", 3, "World and travel"),
        // Experimental
        ("nextSeason", 2, "Experimental"), ("setHour", 2, "Experimental"), ("freezeTime", 0, "Experimental"), ("removeAllLimbs", 2, "Experimental"),
        ("takeOverTown", 2, "Experimental"), ("alarmOn", 2, "Experimental"), ("alarmOff", 2, "Experimental"),
        ("ruinBuildings", 2, "Experimental"), ("repairRuins", 2, "Experimental"),
        // Factions
        ("allyAll", 2, "Factions"), ("factions", 3, "Factions"),
        // Fun modes
        ("npcBeasts", 0, "Fun modes"), ("npcWeaklings", 0, "Fun modes"), ("npcInvincible", 0, "Fun modes"), ("npcFast", 0, "Fun modes"),
        ("npcStrong", 0, "Fun modes"), ("randomSkills", 2, "Fun modes"), ("chaos", 0, "Fun modes"), ("raids", 0, "Fun modes"),
        ("factionWar", 2, "Fun modes"), ("hatesYou", 2, "Fun modes"), ("healNearby", 2, "Fun modes"), ("recruitNearby", 2, "Fun modes"),
        ("knockOutNearby", 2, "Fun modes"), ("killNearby", 2, "Fun modes"), ("removeLimbsNearby", 2, "Fun modes"),
        // the spawner windows as lists
        ("items", 3, "Spawn items"), ("weaponMaker", 3, "Spawn items"), ("weaponModel", 3, "Spawn items"), ("weapons", 3, "Spawn items"), ("squads", 3, "Spawn squad"),
    };

    // Left out: need an address the probe could not find with evidence (ruling 3), or are the menu itself.
    static readonly string[] Dropped =
    {
        "Experimental > Free camera (KingOfRenderThread 'au' not found in 1.0.68)",
        "Selected character > Edit appearance (the character editor needs the 'gui' global, not found)",
        "Experimental > Level editor (opens the editor UI)",
        "Options > Menu key (the app's hotkeys), the category buttons that open side windows, the search boxes (the app's filter box)",
        "the item spawner's category tabs and quality list (one list with a level field), the self-test, translations",
        "Balance > the three custom preset slots (menu only, CheatMenu_presets.cfg)",
    };

    // What the game saves (task-1 report): the mod's README list (skills, relations, items, cats, recruits, clones,
    // blueprints, explored towns, appearance, race, names, towns taken over, ruined buildings, cut-off limbs), the fun
    // modes that rewrite NPC skills or relations, and the world changes below. Hooks, weightless and the con rules are not saved.
    static readonly string[] Saved =
    {
        "addCats", "setCats", "maxSkills", "skills", "renameCharacter", "renameSquad", "clone", "recruitSelected",
        "recruitNewSquad", "removeLimbs", "learnBlueprints", "research", "fillStorages", "revealTowns", "removeAllLimbs", "takeOverTown",
        "ruinBuildings", "repairRuins", "allyAll", "factions", "npcBeasts", "npcWeaklings", "randomSkills", "chaos", "factionWar",
        "hatesYou", "recruitNearby", "removeLimbsNearby", "items", "weapons",
        // fix round 1: limbs, bounties, slaves, trader stock, buildings, farms, doors and spawned squads are save state too;
        // Item prices bakes the scaled price into items made while on (the mod's notes, 2026-11-15)
        "restoreLimbs", "clearBounties", "freeSlaves", "restockTrader", "finishBuildings", "growFarms", "unlockDoors",
        "squads", "raids", "itemPrices",
    };

    [Fact]
    public void Kenshi_RowsCoverMenu()
    {
        var rows = Rows(Out, "Kenshi.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), Cheats("Kenshi", Out, "Kenshi.Module.Test.dll").Select(c => c.Id)); // the hello's full rows, the same table
        Assert.Equal(Expected.Select(e => ("kenshi." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.NotEmpty(Dropped);
        Assert.Equal("God mode (squad)", rows.Single(r => r.Id == "kenshi.god").Label); // the mod's own English labels
        Assert.DoesNotContain(rows, r => r.Label == "" || r.Label.Contains("appearance", StringComparison.OrdinalIgnoreCase)
            || r.Label.Contains("Free camera") || r.Label.Contains("Level editor"));
    }

    [Fact]
    public void Kenshi_SavedRows_StripOrSayPermanent()
    {
        var descs = Text("se_test_descs").Split('\n', StringSplitOptions.RemoveEmptyEntries)
            .Select(l => l.Split('\t', 2)).ToDictionary(p => p[0], p => p[1]);
        foreach (var id in Saved)
            Assert.True(descs["kenshi." + id].Contains("Permanent", StringComparison.OrdinalIgnoreCase), id + ": " + descs["kenshi." + id]);
        // and no other row claims it
        foreach (var (id, desc) in descs)
            if (!Saved.Contains(id["kenshi.".Length..])) Assert.DoesNotContain("Permanent", desc);
    }

    // A disconnect before Kenshi.Cheats.dll loaded (main menu): SeHost calls every row's off; none may throw (it would
    // mark the row broken), and no read reports a value.
    [Fact]
    public void Kenshi_OffBeforeCheatsLoad_BreaksNoRow()
    {
        var fn = Marshal.GetDelegateForFunctionPointer<IntFn>(NativeLibrary.GetExport(TestDll(), "se_test_off_unloaded"));
        Assert.Equal(0, fn());
    }

    [Fact]
    public void Kenshi_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "Kenshi.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    // Cheats DLL: only the C API out, and in only the game's own DLLs (Ogre, the VS2010 runtime, KERNEL32): never
    // KenshiLib.dll or RE_Kenshi.dll. Read with dumpbin; never loaded.
    [Fact]
    public void Kenshi_CheatsDllImportsAndExports()
    {
        var dll = Path.Combine(Out, "Kenshi.Cheats.dll");
        Assert.Equal(new[] { "kc_act", "kc_entries", "kc_init", "kc_live", "kc_read", "kc_set", "kc_tick" }, Exports(dll).OrderBy(n => n, StringComparer.Ordinal));
        var (code, output) = Cmd(@"call D:\VS2022BuildTools\VC\Auxiliary\Build\vcvars64.bat >nul && dumpbin /nologo /imports " + $"\"{dll}\"", Out, 120000);
        Assert.True(code == 0, output);
        var imported = output.Split('\n').Select(l => l.Trim()).Where(l => l.EndsWith(".dll", StringComparison.OrdinalIgnoreCase) && !l.Contains(' '))
            .Select(l => l.ToUpperInvariant()).OrderBy(l => l).ToArray();
        Assert.Equal(new[] { "KERNEL32.DLL", "MSVCP100.DLL", "MSVCR100.DLL", "OGREMAIN_X64.DLL" }, imported);
        Assert.False(IsX86(dll));
    }

    // SeTarget's exe is not Kenshi 1.0.68: the PE stamp check refuses before se::Start, nothing is hooked.
    [Fact]
    public void Kenshi_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "Kenshi.Module.dll", "-> 2", "Kenshi.Cheats.dll");
        Assert.Contains("refused: exe stamp", t.ModuleLog);
        Assert.Contains("is not Kenshi 1.0.68", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]); // SeTarget's Frame untouched
        var frames = t.Info()["frames"];
        Assert.True(WaitUntil(() => t.Info()["frames"] > frames + 10), "SeTarget stopped");
        Assert.False(t.Process.HasExited);
    }

    [Fact]
    public void Kenshi_RefusesWithReKenshi()
    {
        foreach (var name in new[] { "RE_Kenshi.dll", "KenshiLib.dll", "CheatMenu.dll", "re_kenshi.DLL" })
            Assert.Equal(1, Blocked(name));
        foreach (var name in new[] { "kenshi_x64.exe", "OgreMain_x64.dll", "Kenshi.Cheats.dll", "Kenshi.Module.dll" })
            Assert.Equal(0, Blocked(name));
    }

    // The mod's own release build (Release|x64, v100, no TRAINER) still builds from a copy of its project in this test's
    // obj folder, is still a KenshiLib plugin with its menu, and has no trainer code.
    [Fact]
    public void Kenshi_ReleaseBuildUnchanged()
    {
        var proj = Path.Combine(Root, @"tests\SeModules.Tests\obj\kenshi-release\CheatMenu");
        if (Directory.Exists(proj)) Directory.Delete(proj, true);
        Directory.CreateDirectory(proj);
        foreach (var f in Directory.GetFiles(ModDir).Where(f => f.EndsWith(".cpp") || f.EndsWith(".inl") || f.EndsWith(".vcxproj")))
            File.Copy(f, Path.Combine(proj, Path.GetFileName(f)));
        var deps = Path.GetFullPath(Path.Combine(ModDir, @"..\deps\KenshiLib_Examples_deps"));
        var (code, output) = Cmd($"set \"KENSHILIB_DIR={deps}\\KenshiLib\" && set \"KENSHILIB_DEPS_DIR={deps}\" && set \"BOOST_INCLUDE_PATH={deps}\\boost_1_60_0\""
            + @" && ""D:\VS2022BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe"" CheatMenu.vcxproj /p:Configuration=Release /p:Platform=x64 /nologo /v:m", proj, 1_200_000);
        Assert.True(code == 0, output.Length > 4000 ? output[^4000..] : output);
        var dll = Path.Combine(proj, @"x64\Release\CheatMenu.dll");
        Assert.DoesNotContain("trainer_start", Exports(dll));
        Assert.DoesNotContain("kc_init", Exports(dll));
        var (dcode, imports) = Cmd(@"call D:\VS2022BuildTools\VC\Auxiliary\Build\vcvars64.bat >nul && dumpbin /nologo /imports " + $"\"{dll}\"", proj, 120000);
        Assert.True(dcode == 0, imports);
        Assert.Contains("KenshiLib.dll", imports);
        Assert.Contains("MyGUIEngine_x64.dll", imports);
    }

    // RE_Kenshi can load after trainer_start (auto-connect injects during the launcher dialog): the cheats step checks the
    // loaded modules again before Kenshi.Cheats.dll loads and throws naming the DLL, so SeHost drops it and marks every
    // row ("*") broken. 0 = threw with the name and the cheats DLL never loaded.
    [Fact]
    public void Kenshi_BlockedModuleAfterStart_StopsCheatsStep()
    {
        var fn = Marshal.GetDelegateForFunctionPointer<IntFn>(NativeLibrary.GetExport(TestDll(), "se_test_blocked_late"));
        Assert.Equal(0, fn());
    }

    // A disconnect calls every Number row's off: an untouched Game speed must not set the game to x1 (a paused or 3x game
    // would unpause). Off sets x1 only after the trainer set the row. 0 = as expected.
    [Fact]
    public void Kenshi_GameSpeedOff_UntouchedDoesNothing()
    {
        var fn = Marshal.GetDelegateForFunctionPointer<IntFn>(NativeLibrary.GetExport(TestDll(), "se_test_speed_off"));
        Assert.Equal(0, fn());
    }

    // The installed 1.0.68 exe read as a file (never loaded): PE stamp and image size as the module's constants, and every
    // K_FUNCS/K_RAW/K_CHECKS site's bytes as addresses.h says.
    const string Exe = @"G:\SteamLibrary\steamapps\common\Kenshi\kenshi_x64.exe";

    sealed class ExeFactAttribute : FactAttribute
    {
        public ExeFactAttribute() { if (!File.Exists(Exe)) Skip = "Kenshi exe not installed: " + Exe; }
    }

    [ExeFact]
    public void Kenshi_SitesMatchExe()
    {
        var lines = Text("se_test_sites").Split('\n', StringSplitOptions.RemoveEmptyEntries).Select(l => l.Split('\t')).ToList();
        using var pe = new System.Reflection.PortableExecutable.PEReader(File.OpenRead(Exe));
        Assert.Equal(Convert.ToUInt32(lines[0][0], 16), (uint)pe.PEHeaders.CoffHeader.TimeDateStamp);
        Assert.Equal(Convert.ToUInt32(lines[0][1], 16), (uint)pe.PEHeaders.PEHeader!.SizeOfImage);
        var sites = lines.Skip(1).ToList();
        Assert.True(sites.Count > 50, "sites: " + sites.Count);
        foreach (var p in sites)
        {
            var bytes = pe.GetSectionData(Convert.ToInt32(p[1], 16)).GetContent(0, p[2].Length / 2).ToArray();
            Assert.True(p[2] == Convert.ToHexString(bytes), $"{p[0]} at {p[1]}: exe {Convert.ToHexString(bytes)}, table {p[2]}");
        }
    }

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate int TextFn(byte[] buf, int n);

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate int IntFn();

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate int BlockedFn([MarshalAs(UnmanagedType.LPWStr)] string name);

    static IntPtr TestDll()
    {
        var dir = Scratch.Dir("kenshi-");
        File.Copy(Path.Combine(Out, "Kenshi.Module.Test.dll"), Path.Combine(dir, "Kenshi.Module.Test.dll"));
        return NativeLibrary.Load(Path.Combine(dir, "Kenshi.Module.Test.dll"));
    }

    static string Text(string export)
    {
        var fn = Marshal.GetDelegateForFunctionPointer<TextFn>(NativeLibrary.GetExport(TestDll(), export));
        var buf = new byte[1 << 20];
        int len = fn(buf, buf.Length);
        Assert.True(len > 0, export + " returned " + len);
        return System.Text.Encoding.UTF8.GetString(buf, 0, len);
    }

    static int Blocked(string name) => Marshal.GetDelegateForFunctionPointer<BlockedFn>(NativeLibrary.GetExport(TestDll(), "se_test_blocked"))(name);
}
