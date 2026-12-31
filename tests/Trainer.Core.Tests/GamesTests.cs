using TrainerApp;
using Xunit;

public class GamesTests
{
    [Fact]
    public void Games_STS2Entry_UsesCoreClrRoute()
    {
        var g = Assert.Single(Games.All, e => e.ProcessName == "SlayTheSpire2");
        Assert.Equal(2868840, g.SteamAppId);
        Assert.StartsWith("coreclr|", g.ModuleType);
        Assert.Equal("coreclr|TrainerModule.Native, STS2.Module", g.ModuleType);
        Assert.Equal("StartNative", g.Method);
        Assert.Equal("STS2.Module.dll", g.ModuleDll);
    }

    [Fact]
    public void Games_EldenRing_StartsItsOwnExe() // Steam's Play starts Easy Anti-Cheat
    {
        Assert.Equal(@"Game\eldenring.exe", Assert.Single(Games.All, e => e.LaunchExe != null).LaunchExe);
        Assert.Equal(1245620, Games.All.Single(e => e.Name == "Elden Ring").SteamAppId);
    }

    [Fact]
    public void Games_PZEntry_UsesJniRoute()
    {
        var g = Assert.Single(Games.All, e => e.ProcessName == "ProjectZomboid64");
        Assert.Equal(108600, g.SteamAppId);
        Assert.Equal("jni|trainer.pz.Module", g.ModuleType);
        Assert.Equal("start", g.Method);
        Assert.Equal("TrainerPZ.jar", g.ModuleDll);
    }

    [Theory]
    [InlineData("VampireSurvivors", 1794680, "VampireSurvivors.Module.dll")]
    [InlineData("Vampire Crawlers", 3265700, "VampireCrawlers.Module.dll")]
    [InlineData("Fall of Avalon", 1466060, "TaintedGrail.Module.dll")]
    public void Games_IL2CPPEntries_UseBepInExRoute(string process, int appId, string dll)
    {
        var g = Assert.Single(Games.All, e => e.ProcessName == process);
        Assert.Equal(appId, g.SteamAppId);
        Assert.Equal("bepinex", g.ModuleType);
        Assert.Equal(dll, g.ModuleDll);
        Assert.InRange(g.InjectAfter.TotalSeconds, 3, 30); // measured per game (Games.cs)
    }

    [Fact]
    public void Games_OthersKeepStartMethod() =>
        Assert.All(Games.All.Where(e => e.Method != "StartNative" && e.Method != "trainer_start" && e.ProcessName != "ProjectZomboid64"), e => Assert.Equal("Start", e.Method));

    // Script-extender family: native modules (SeHost) started through their trainer_start export; games\<Name>\ holds them.
    [Theory]
    [InlineData("Skyrim Special Edition", "SkyrimSE", 489830, "Skyrim.Module.dll")]
    [InlineData("Enderal Special Edition", "SkyrimSE", 976620, "Enderal.Module.dll")]
    [InlineData("Fallout New Vegas", "FalloutNV", 22380, "FNV.Module.dll")]
    [InlineData("Fallout 3", "Fallout3", 22370, "FO3.Module.dll")]
    [InlineData("Fallout 4", "Fallout4", 377160, "FO4.Module.dll")]
    public void Games_ScriptExtenderEntries_UseNativeRoute(string name, string process, int appId, string dll)
    {
        var g = Assert.Single(Games.All, e => e.Name == name);
        Assert.Equal(process, g.ProcessName);
        Assert.Equal(appId, g.SteamAppId);
        Assert.Equal("native", g.ModuleType);
        Assert.Equal("trainer_start", g.Method);
        Assert.Equal(dll, g.ModuleDll);
        Assert.InRange(g.InjectAfter.TotalSeconds, 3, 30); // measured per game (Games.cs)
        Assert.NotEmpty(g.SaveDirs);
    }

    // Native family: Kenshi (two DLLs, Steam launch) and The Settlers 4 (Steam id 0 = attach-only, started through Ubisoft Connect).
    [Theory]
    [InlineData("Kenshi", "kenshi_x64", 233860, "Kenshi.Module.dll")]
    [InlineData("The Settlers 4", "S4_Main", 0, "Settlers4.Module.dll")]
    [InlineData("Europa Universalis IV", "eu4", 236850, "EU4.Module.dll")]
    public void Games_NativeFamilyEntries_UseNativeRoute(string name, string process, int appId, string dll)
    {
        var g = Assert.Single(Games.All, e => e.Name == name);
        Assert.Equal(process, g.ProcessName);
        Assert.Equal(appId, g.SteamAppId);
        Assert.Equal("native", g.ModuleType);
        Assert.Equal("trainer_start", g.Method);
        Assert.Equal(dll, g.ModuleDll);
        Assert.InRange(g.InjectAfter.TotalSeconds, 3, 30); // measured per game (Games.cs)
        Assert.NotEmpty(g.SaveDirs);
    }

    [Fact]
    public void Games_Settlers4_AttachOnly()
    {
        var s4 = Assert.Single(Games.All, e => e.Name == "The Settlers 4");
        Assert.Equal(0, s4.SteamAppId);
        Assert.Null(s4.LaunchUri);
        Assert.Equal("Start The Settlers IV: History Edition through Ubisoft Connect; the app connects when it runs", s4.LaunchNote);
        Assert.Equal("Settlers IV: History Edition", s4.SortTitle); // listed under S, not T
        Assert.Equal("The Settlers 4", s4.Name); // folder and settings key unchanged
        var kenshi = Assert.Single(Games.All, e => e.Name == "Kenshi");
        Assert.Equal("steam://rungameid/233860", kenshi.LaunchUri);
        Assert.Null(kenshi.LaunchNote);
    }

    // Skyrim SE and Enderal SE run the same SkyrimSE.exe: the game folder decides (Enderal's .esm in Data).
    [Fact]
    public void Games_SkyrimAndEnderal_ToldApartByFolder()
    {
        var skyrimDir = Scratch.Dir("skyrim-");
        var enderalDir = Scratch.Dir("enderal-");
        Directory.CreateDirectory(Path.Combine(enderalDir, "Data"));
        File.WriteAllText(Path.Combine(enderalDir, "Data", "Enderal - Forgotten Stories.esm"), "");
        string skyrimExe = Path.Combine(skyrimDir, "SkyrimSE.exe"), enderalExe = Path.Combine(enderalDir, "SkyrimSE.exe");
        var skyrim = Assert.Single(Games.All, e => e.Name == "Skyrim Special Edition");
        var enderal = Assert.Single(Games.All, e => e.Name == "Enderal Special Edition");

        Assert.True(skyrim.MatchesExe(skyrimExe));
        Assert.False(skyrim.MatchesExe(enderalExe));
        Assert.True(enderal.MatchesExe(enderalExe));
        Assert.False(enderal.MatchesExe(skyrimExe));
        Assert.False(skyrim.MatchesExe(null)); // path unreadable: neither is picked
        Assert.False(enderal.MatchesExe(null));
        Assert.All(Games.All.Where(e => e.ProcessName is not ("SkyrimSE" or "KingdomCome" or "G1R-Win64-Shipping")), e => Assert.True(e.MatchesExe(null)));
        // Gothic 1 Remake: the exe in the game folder is a stub that starts the real one under the same name.
        var g1r = Assert.Single(Games.All, e => e.Name == "Gothic 1 Remake");
        Assert.True(g1r.MatchesExe(@"G:\Gothic 1 Remake\G1R\Binaries\Win64\G1R-Win64-Shipping.exe"));
        Assert.False(g1r.MatchesExe(@"G:\Gothic 1 Remake\G1R-Win64-Shipping.exe"));
    }

    // KCD1 and KCD2 both run KingdomCome.exe: the exe's folder decides (KCD2 ships it in Bin\Win64MasterMasterSteamPGO).
    [Fact]
    public void Games_Kcd1AndKcd2_ToldApartByExeFolder()
    {
        var kcd1 = Assert.Single(Games.All, e => e.SteamAppId == 379430);
        var kcd2 = Assert.Single(Games.All, e => e.SteamAppId == 1771300);
        const string exe1 = @"G:\SteamLibrary\steamapps\common\KingdomComeDeliverance\Bin\Win64\KingdomCome.exe";
        const string exe2 = @"G:\SteamLibrary\steamapps\common\KingdomComeDeliverance2\Bin\Win64MasterMasterSteamPGO\KingdomCome.exe";
        Assert.True(kcd1.MatchesExe(exe1));
        Assert.False(kcd1.MatchesExe(exe2));
        Assert.True(kcd2.MatchesExe(exe2));
        Assert.False(kcd2.MatchesExe(exe1));
        Assert.False(kcd1.MatchesExe(null));
        Assert.Equal(("native", "trainer_start", "KCD.Module.dll"), (kcd2.ModuleType, kcd2.Method, kcd2.ModuleDll));
    }
}
