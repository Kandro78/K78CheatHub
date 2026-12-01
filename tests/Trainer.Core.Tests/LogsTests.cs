using System.IO.Compression;
using Trainer.Core;
using Xunit;

public class LogsTests
{
    static readonly DateTime T = new(2026, 11, 30, 12, 0, 0);

    static string Log(params string[] lines)
    {
        var p = Path.Combine(Scratch.Dir("logs-"), "x.log");
        File.WriteAllLines(p, lines);
        return p;
    }

    [Fact]
    public void Refusal_LastLineOfThisRun()
    {
        var p = Log("2026-11-30 11:00:00 refused: old run", "2026-11-30 12:00:05 refused: exe version 1.6.0.0 is not supported");
        Assert.Equal("exe version 1.6.0.0 is not supported", Logs.Refusal(p, T));
        Assert.True(Logs.LooksLikeGameUpdate(Logs.Refusal(p, T)!));
    }

    [Fact]
    public void Refusal_NoneForOldOrOrdinaryLines()
    {
        Assert.Null(Logs.Refusal(Log("2026-11-30 11:00:00 refused: old run"), T));
        Assert.Null(Logs.Refusal(Log("2026-11-30 12:00:05 serving Skyrim, 66 rows", "not a log line"), T));
        Assert.Null(Logs.Refusal(Path.Combine(Scratch.Dir("logs-"), "missing.log"), T));
        Assert.False(Logs.LooksLikeGameUpdate("SkyrimCheatMenu.dll is loaded"));
    }

    [Fact]
    public void Bundle_TakesInfoAndTheGamesLogs()
    {
        var app = Scratch.Dir("logs-");
        Directory.CreateDirectory(Path.Combine(app, "x64"));
        File.WriteAllText(Path.Combine(app, "x64", "bootstrap.log"), "boot");
        Directory.CreateDirectory(Path.Combine(app, "games", "Skyrim Special Edition"));
        File.WriteAllText(Path.Combine(app, "games", "Skyrim Special Edition", "Skyrim.Module.log"), "mod");
        Directory.CreateDirectory(Path.Combine(app, "games", "Fallout 4"));
        File.WriteAllText(Path.Combine(app, "games", "Fallout 4", "FO4.Module.log"), "other game");
        var g = new GameEntry("Skyrim Special Edition", "SkyrimSE", 489830, "Skyrim.Module.dll", "native", Array.Empty<string>());

        var zip = Logs.Bundle(app, g, null, Path.Combine(app, "logs"), "hub 1.0.7", T);

        using var z = ZipFile.OpenRead(zip);
        Assert.Equal(new[] { "game-Skyrim.Module.log", "info.txt", "x64-bootstrap.log" }, z.Entries.Select(e => e.FullName).OrderBy(n => n));
        using var r = new StreamReader(z.GetEntry("info.txt")!.Open());
        Assert.Equal("hub 1.0.7", r.ReadToEnd());
    }
}
