using System.Security.Cryptography;
using Trainer.Core;
using Xunit;

public class BackupTests
{
    static string Temp() => Scratch.Dir("backup-");

    static string Hash(string dir) => string.Join("|", Directory.GetFiles(dir, "*", SearchOption.AllDirectories).OrderBy(f => f)
        .Select(f => Path.GetRelativePath(dir, f) + ":" + Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(f)))));

    static GameEntry Entry(params string[] saveDirs) => new GameEntry("Terraria", "Terraria", 105600, "Terraria.Module.dll", "TrainerModule.Entry", saveDirs);

    [Fact]
    public void Backup_CopiesAndKeepsTen()
    {
        var src = Temp();
        var players = Directory.CreateDirectory(Path.Combine(src, "Players")).FullName;
        File.WriteAllText(Path.Combine(players, "a.plr"), "player");
        Directory.CreateDirectory(Path.Combine(players, "a"));
        File.WriteAllText(Path.Combine(players, "a", "map.map"), "map");
        var mapDir = Path.Combine(players, "a");
        var before = Hash(mapDir);
        var root = Temp();

        string last = "";
        for (int i = 0; i < 11; i++)
        {
            File.WriteAllText(Path.Combine(players, "a.plr"), "player" + i); // a save between connects: a new backup each time
            last = Backup.Run(Entry(players), root, keep: 10)!;
            Assert.NotNull(last);
        }

        var folders = Directory.GetDirectories(Path.Combine(root, "Terraria"));
        Assert.Equal(10, folders.Length);
        Assert.Contains(last, folders);
        Assert.Equal("map", File.ReadAllText(Path.Combine(last, "Players", "a", "map.map")));
        Assert.Equal("player10", File.ReadAllText(Path.Combine(last, "Players", "a.plr")));
        Assert.Equal(before, Hash(mapDir)); // only read
    }

    [Fact]
    public void Backup_UnchangedSaves_NoSecondCopy_ChangedSaves_NewCopy()
    {
        var src = Temp();
        File.WriteAllText(Path.Combine(src, "x.plr"), "x");
        var root = Temp();
        Assert.NotNull(Backup.Run(Entry(src), root));
        Assert.Null(Backup.Run(Entry(src), root)); // same files, sizes, times
        File.WriteAllText(Path.Combine(src, "x.plr"), "xy"); // the game saved
        Assert.NotNull(Backup.Run(Entry(src), root));
        File.WriteAllText(Path.Combine(src, "y.plr"), "y"); // a new save file
        Assert.NotNull(Backup.Run(Entry(src), root));
        Assert.Equal(3, Directory.GetDirectories(Path.Combine(root, "Terraria")).Length);
    }

    [Fact]
    public void Backup_SameDirNames_KeepsBoth()
    {
        // Two Steam accounts: both cloud folders are called "remote".
        var a = Directory.CreateDirectory(Path.Combine(Temp(), "remote")).FullName;
        var b = Directory.CreateDirectory(Path.Combine(Temp(), "remote")).FullName;
        File.WriteAllText(Path.Combine(a, "x.plr"), "a");
        File.WriteAllText(Path.Combine(b, "x.plr"), "b");

        var folder = Backup.Run(Entry(a, b), Temp())!;

        Assert.Equal("a", File.ReadAllText(Path.Combine(folder, "remote", "x.plr")));
        Assert.Equal("b", File.ReadAllText(Path.Combine(folder, "remote_2", "x.plr")));
    }

    [Fact]
    public void Backup_LockedFile_SkippedAndListed_OthersCopied()
    {
        var src = Temp();
        var f = Path.Combine(src, "x.plr");
        File.WriteAllText(f, "x");
        File.WriteAllText(Path.Combine(src, "y.plr"), "y");
        var root = Temp();
        string? folder;
        using (new FileStream(f, FileMode.Open, FileAccess.Read, FileShare.None)) // the game holding a save open
            folder = Backup.Run(Entry(src), root);
        Assert.NotNull(folder);
        var copied = Path.Combine(folder!, new DirectoryInfo(src).Name);
        Assert.True(File.Exists(Path.Combine(copied, "y.plr")));
        Assert.False(File.Exists(Path.Combine(copied, "x.plr")));
        Assert.Contains("x.plr", File.ReadAllText(Path.Combine(folder!, "skipped.txt")));
    }

    [Fact]
    public void Backup_NoSourceExists_MakesNoFolder()
    {
        var root = Temp();
        Assert.Null(Backup.Run(Entry(Path.Combine(Temp(), "does-not-exist")), root));
        Assert.False(Directory.Exists(Path.Combine(root, "Terraria")));
    }

    [Fact]
    public void Backup_OncePerGameRun()
    {
        var src = Temp();
        File.WriteAllText(Path.Combine(src, "x.plr"), "x");
        var root = Temp();
        var start = DateTime.Now.AddSeconds(-1);
        Assert.NotNull(Backup.Run(Entry(src), root, since: start));
        Assert.Null(Backup.Run(Entry(src), root, since: start)); // a reconnect to the same run
        File.WriteAllText(Path.Combine(src, "x.plr"), "xy"); // played and saved before the next run
        Assert.NotNull(Backup.Run(Entry(src), root, since: DateTime.Now.AddSeconds(1))); // a later run
    }

    [Fact]
    public void Backup_DynamicSaveDirs_FindsLaterFolder_AndRetriesUnlockedFile()
    {
        var parent = Temp();
        var sub = Path.Combine(parent, "Profile1");
        var entry = new GameEntry("Terraria", "Terraria", 105600, "Terraria.Module.dll", "TrainerModule.Entry",
            () => Directory.Exists(sub) ? new[] { sub } : Array.Empty<string>());
        var root = Temp();
        Assert.Null(Backup.Run(entry, root)); // folder does not exist yet at construction time

        Directory.CreateDirectory(sub);
        var locked = Path.Combine(sub, "locked.plr");
        File.WriteAllText(locked, "secret");
        File.WriteAllText(Path.Combine(sub, "open.plr"), "ok");

        using (new FileStream(locked, FileMode.Open, FileAccess.Read, FileShare.None))
            Assert.NotNull(Backup.Run(entry, root));

        // Next connect after the lock is released: locked.plr was excluded from manifest.txt, so a fresh backup copies it.
        var second = Backup.Run(entry, root);
        Assert.NotNull(second);
        Assert.Equal("secret", File.ReadAllText(Path.Combine(second!, "Profile1", "locked.plr")));
    }
}

public class SettingsTests
{
    [Fact]
    public void Settings_RoundTrip()
    {
        var path = Path.Combine(Scratch.Dir("settings-"), "settings.json");
        var s = new Settings();
        var g = s.For("Terraria");
        g.AutoConnect = false;
        g.ActiveToggles.Add("god");
        g.Hotkeys["god"] = "F1";
        s.Window = new[] { 10.0, 20, 800, 600 };
        s.Save(path);
        Assert.Equal(new[] { 10.0, 20, 800, 600 }, Settings.Load(path).Window);

        var back = Settings.Load(path).For("Terraria");
        Assert.False(back.AutoConnect);
        Assert.Equal(new[] { "god" }, back.ActiveToggles);
        Assert.Equal("F1", back.Hotkeys["god"]);
    }

    // A hello re-sends only remembered toggles it lists (a TWW3 battle hello lacks the campaign ids); the rest stay remembered.
    [Fact]
    public void ToResend_OnlyIdsInHello()
    {
        var g = new GameSettings();
        g.ActiveToggles.AddRange(new[] { "camp/god", "battle/god", "gone", "battle/broken" });
        var hello = new[]
        {
            new CheatInfo { Id = "battle/god", Kind = CheatKind.Toggle },
            new CheatInfo { Id = "battle/broken", Kind = CheatKind.Toggle, Broken = true },
            new CheatInfo { Id = "battle/other", Kind = CheatKind.Toggle },
        };
        Assert.Equal(new[] { "battle/god" }, g.ToResend(hello));
        Assert.Equal(4, g.ActiveToggles.Count);
    }

    [Fact]
    public void Settings_MissingFile_GivesDefaults()
    {
        var g = Settings.Load(Path.Combine(Scratch.Dir("settings-"), "settings.json")).For("Terraria");
        Assert.True(g.AutoConnect);
        Assert.Empty(g.ActiveToggles);
    }

    [Fact]
    public void Settings_OldFileWithoutFields_GivesDefaults()
    {
        var path = Path.Combine(Scratch.Dir("settings-"), "settings.json");
        File.WriteAllText(path, "{\"Games\":{\"Terraria\":{}}}");
        var g = Settings.Load(path).For("Terraria");
        Assert.True(g.AutoConnect);
        Assert.Empty(g.Hotkeys);
    }

    [Fact]
    public void Settings_CorruptFile_GivesDefaults_AndKeepsCopy()
    {
        var path = Path.Combine(Scratch.Dir("settings-"), "settings.json");
        File.WriteAllText(path, "{\"Games\":{\"Terr");
        var g = Settings.Load(path).For("Terraria");
        Assert.True(g.AutoConnect);
        Assert.Equal("{\"Games\":{\"Terr", File.ReadAllText(path + ".bad"));
    }
}
