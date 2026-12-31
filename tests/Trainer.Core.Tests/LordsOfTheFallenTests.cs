using System.Text;
using Trainer.Core;
using TrainerApp;
using Xunit;

// Lords of the Fallen: the Oblivion Remastered file route (ORFileSession) on the LotF Cheat Menu's bridge. Rows come from
// the mod's own sample, written by its in-game "hub" self-test check, so a change in the mod's rows shows up here through
// tools\check-trainer.ps1. The session's set/run/list/leave logic is the one OblivionRemasteredTests drive.
public class LordsOfTheFallenTests
{
    const string Sample = @"G:\Modding stuff\LordsOfTheFallen CheatMenu\tests\hub-sample.txt";

    [Fact]
    public void LotF_Rows_FromTheModsSample()
    {
        var lines = File.ReadAllLines(Sample, Encoding.UTF8);
        Assert.Equal("ok", lines[1]);
        Assert.Equal("END", lines[^1]);
        var kinds = new Dictionary<string, string>();
        var rows = ORFileSession.Rows(lines.Skip(3), kinds).ToDictionary(r => r.Id);
        CheatTexts.Dump(ORFileSession.LotFGame, rows.Values);
        Assert.True(rows.Count >= 38, rows.Count + " rows");
        Assert.Equal(CheatKind.Toggle, rows["Player/God Mode"].Kind);
        var str = rows["Stats/Strength"];
        Assert.Equal((CheatKind.Number, 0.0, 999.0), (str.Kind, str.Min, str.Max));
        var speed = rows["World/Game Speed"]; // the x1 entry is the default the hub puts back on leaving
        Assert.Equal(CheatKind.Number, speed.Kind);
        Assert.Equal("x1=10", speed.Options![9]);
        Assert.Equal(10, speed.Default);
        Assert.Equal(1, rows["Combat/Damage"].Default);
        Assert.Equal(("+0/s=1", 1.0), (rows["Player/Health Regeneration"].Options![0], rows["Player/Health Regeneration"].Default)); // off, not +1
        var vigor = rows["Player/Add Vigor"];
        Assert.Equal(CheatKind.Action, vigor.Kind);
        Assert.Contains("10,000=10000", vigor.Options!);
        Assert.Equal("amount", kinds["Player/Add Vigor"]);
        var weapons = rows["Items/Weapons"];
        Assert.Equal(CheatKind.List, weapons.Kind);
        Assert.Equal(new[] { "Give 1", "Give 5", "Give 10", "Give 99", "Discard 1" }, weapons.Verbs);
        Assert.Equal(new[] { "Player", "Stats", "Combat", "World", "Items", "Settings" }, rows.Values.Select(r => r.Group).Distinct());
        Assert.DoesNotContain("Settings/Menu Key", rows.Keys);
    }

    [Fact]
    public void LotF_Game_Entry()
    {
        var g = Assert.Single(Games.All, e => e.ProcessName == "LOTF2-Win64-Shipping");
        Assert.Equal((ORFileSession.LotFGame, "orfile", ""), (g.Name, g.ModuleType, g.ModuleDll));
        Assert.Null(g.LaunchUri); // Steam's Play starts the EAC exe, which stops a game with UE4SS
        Assert.Contains("Easy Anti-Cheat", g.LaunchNote);
        Assert.Equal(ORFileSession.LotFFolder, ORFileSession.Folder(g.Name));
        Assert.Equal("ORCheatMenu", ORFileSession.Folder("Oblivion Remastered"));
    }

    [Fact]
    public void LotF_ModEnabled_ReadsItsOwnModsTxtLine()
    {
        using var d = new OblivionRemasteredTests.Temp();
        var modDir = ORFileSession.ModDir(d.Path, ORFileSession.LotFFolder);
        Directory.CreateDirectory(Path.Combine(modDir, "Scripts"));
        File.WriteAllText(Path.Combine(modDir, "Scripts", "main.lua"), "");
        File.WriteAllText(Path.Combine(d.Path, "dwmapi.dll"), "");
        File.WriteAllText(Path.Combine(Path.GetDirectoryName(modDir)!, "mods.txt"), "ORCheatMenu : 1\nLOTFCheatMenu : 0\n");
        Assert.False(ORFileSession.ModEnabled(d.Path, folder: ORFileSession.LotFFolder));
        File.WriteAllText(Path.Combine(Path.GetDirectoryName(modDir)!, "mods.txt"), "LOTFCheatMenu : 1\n");
        Assert.True(ORFileSession.ModEnabled(d.Path, folder: ORFileSession.LotFFolder));
        Assert.False(ORFileSession.ModEnabled(d.Path)); // OR's folder is not there
    }

    [Fact]
    public async Task LotF_NoMod_NamesTheLotFMenu()
    {
        var e = await Assert.ThrowsAsync<InvalidOperationException>(() => ORFileSession.ConnectAsync(@"C:\nowhere\LOTFCheatMenu", 0, 300, game: ORFileSession.LotFGame));
        Assert.Contains("Lords of the Fallen Cheat Menu", e.Message);
    }
}
