using System;
using System.IO;
using Trainer.Core;
using Xunit;

// The "bepinex" route's install step on a fake game folder (obj\scratch, never %TEMP%).
public class BepInExPluginTests : IDisposable
{
    // Scratch.Dir, not a path of its own: Scratch's first use wipes obj\scratch, which would race a folder made beside it.
    readonly string root = Scratch.Dir("bepinex-");
    readonly string source, game;

    public BepInExPluginTests()
    {
        source = Path.Combine(root, "games", "Fake");
        game = Path.Combine(root, "game");
        Directory.CreateDirectory(source);
        File.WriteAllText(Path.Combine(source, "Fake.Module.dll"), "module v1");
        File.WriteAllText(Path.Combine(source, "Trainer.Core.dll"), "core");
        Directory.CreateDirectory(Path.Combine(game, "BepInEx", "core"));
        File.WriteAllText(Path.Combine(game, "BepInEx", "core", "BepInEx.Unity.IL2CPP.dll"), "");
        File.WriteAllText(Path.Combine(game, "winhttp.dll"), "");
    }

    public void Dispose() { try { Directory.Delete(root, true); } catch (IOException) { } }

    [Fact]
    public void Install_NoBepInEx_AsksForIt_CopiesNothing()
    {
        File.Delete(Path.Combine(game, "winhttp.dll"));
        Assert.Contains("BepInEx 6.0.0-be.790", BepInExPlugin.Install(source, game));
        Assert.False(Directory.Exists(BepInExPlugin.PluginDir(game)));
    }

    [Fact]
    public void Install_CopiesThenReportsCurrent()
    {
        Assert.Contains("Restart the game", BepInExPlugin.Install(source, game));
        Assert.Equal("module v1", File.ReadAllText(Path.Combine(BepInExPlugin.PluginDir(game), "Fake.Module.dll")));
        Assert.Null(BepInExPlugin.Install(source, game));
    }

    [Fact]
    public void Install_ChangedModule_Updates()
    {
        BepInExPlugin.Install(source, game);
        File.WriteAllText(Path.Combine(source, "Fake.Module.dll"), "module v2");
        Assert.Contains("Restart the game", BepInExPlugin.Install(source, game));
        Assert.Equal("module v2", File.ReadAllText(Path.Combine(BepInExPlugin.PluginDir(game), "Fake.Module.dll")));
    }

    [Fact]
    public void Install_RemovesPre105Folder()
    {
        var old = Path.Combine(game, "BepInEx", "plugins", "Kandro78CheatHub");
        BepInExPlugin.Install(source, game);
        Directory.CreateDirectory(old);
        File.WriteAllText(Path.Combine(old, "Fake.Module.dll"), "module v0");
        Assert.Contains("Restart the game", BepInExPlugin.Install(source, game)); // current copy, but the old one must go
        Assert.False(Directory.Exists(old));
        Assert.Null(BepInExPlugin.Install(source, game));
        Directory.CreateDirectory(old);
        Assert.StartsWith("Removed", BepInExPlugin.Uninstall(game));
        Assert.False(Directory.Exists(old));
    }

    [Fact]
    public void Uninstall_RemovesOnlyHubFolder()
    {
        var other = Path.Combine(game, "BepInEx", "plugins", "OtherMod");
        Directory.CreateDirectory(other);
        BepInExPlugin.Install(source, game);
        Assert.StartsWith("Removed", BepInExPlugin.Uninstall(game));
        Assert.False(Directory.Exists(BepInExPlugin.PluginDir(game)));
        Assert.True(Directory.Exists(other));
        Assert.True(File.Exists(Path.Combine(game, "BepInEx", "core", "BepInEx.Unity.IL2CPP.dll")));
        Assert.Equal("The hub's plugin isn't in this game.", BepInExPlugin.Uninstall(game));
    }

    [Fact]
    public void Uninstall_LoadedCopy_AsksToCloseGame()
    {
        BepInExPlugin.Install(source, game);
        using (File.Open(Path.Combine(BepInExPlugin.PluginDir(game), "Fake.Module.dll"), FileMode.Open, FileAccess.Read, FileShare.Read))
            Assert.Contains("Close the game first", Assert.Throws<InvalidOperationException>(() => BepInExPlugin.Uninstall(game)).Message);
    }

    // libraryfolders.vdf escapes backslashes; the second library holds the game.
    [Fact]
    public void SteamGameDir_FindsGameInSecondLibrary()
    {
        string steam = Path.Combine(root, "steam"), lib = Path.Combine(root, "lib");
        Directory.CreateDirectory(Path.Combine(steam, "steamapps"));
        Directory.CreateDirectory(Path.Combine(lib, "steamapps", "common", "Fake Game"));
        File.WriteAllText(Path.Combine(steam, "steamapps", "libraryfolders.vdf"),
            "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"" + steam.Replace(@"\", @"\\") + "\"\n\t}\n\t\"1\"\n\t{\n\t\t\"path\"\t\t\"" + lib.Replace(@"\", @"\\") + "\"\n\t}\n}\n");
        File.WriteAllText(Path.Combine(lib, "steamapps", "appmanifest_42.acf"), "\"AppState\"\n{\n\t\"installdir\"\t\t\"Fake Game\"\n}\n");
        Assert.Equal(Path.GetFullPath(Path.Combine(lib, "steamapps", "common", "Fake Game")), Path.GetFullPath(BepInExPlugin.SteamGameDir(steam, 42)!));
        Assert.Null(BepInExPlugin.SteamGameDir(steam, 43));
    }

    [Fact]
    public void Install_LoadedOldCopy_AsksToCloseGame()
    {
        BepInExPlugin.Install(source, game);
        File.WriteAllText(Path.Combine(source, "Fake.Module.dll"), "module v2");
        using (File.Open(Path.Combine(BepInExPlugin.PluginDir(game), "Fake.Module.dll"), FileMode.Open, FileAccess.Read, FileShare.Read)) // as a loaded DLL
            Assert.Contains("Close the game", BepInExPlugin.Install(source, game));
    }
}
