using System.Collections.Concurrent;
using System.Globalization;
using System.Text;
using Trainer.Core;
using TrainerApp;
using Xunit;

// The Oblivion Remastered route: rows parsed from the mod's own sample (written by its in-game "hub" check, so a change in
// the mod's bridge shows up here through tools\check-trainer.ps1), and the session against a fake bridge in a temp folder.
public class OblivionRemasteredTests
{
    const string Sample = @"G:\Modding stuff\OblivionRemastered CheatMenu\tests\hub-sample.txt";

    [Fact]
    public void OR_Rows_FromTheModsSample()
    {
        var lines = File.ReadAllLines(Sample, Encoding.UTF8);
        Assert.Equal("ok", lines[1]);
        Assert.Equal("END", lines[^1]);
        var kinds = new Dictionary<string, string>();
        var rows = ORFileSession.Rows(lines.Skip(3), kinds).ToDictionary(r => r.Id);
        CheatTexts.Dump("Oblivion Remastered", rows.Values);
        Assert.True(rows.Count >= 60, rows.Count + " rows");
        Assert.Equal(CheatKind.Toggle, rows["Player/God mode"].Kind);
        var luck = rows["Player/Luck"];
        Assert.Equal((CheatKind.Number, 1.0, 255.0), (luck.Kind, luck.Min, luck.Max));
        var jump = rows["Player/Jump height"];
        Assert.Equal(CheatKind.Number, jump.Kind);
        Assert.Equal("Normal=1", jump.Options![0]);
        Assert.Equal(1, jump.Default);
        Assert.Null(rows["World/Weather"].Default); // no "Normal": nothing to reset to
        var gold = rows["Items/Add gold"];
        Assert.Equal(CheatKind.Action, gold.Kind);
        Assert.Contains("1,000=1000", gold.Options!);
        Assert.Equal("amount", kinds["Items/Add gold"]);
        var items = rows["Items/Browse all items"];
        Assert.Equal(CheatKind.List, items.Kind);
        Assert.Equal(new[] { "Give 1", "Give 10", "Give 100" }, items.Verbs);
        Assert.Equal(new[] { "Learn" }, rows["Magic/Destruction"].Verbs);
        Assert.Equal(new[] { "Player", "Combat", "Items", "Magic", "World", "Quests", "Sandbox", "Settings" }, rows.Values.Select(r => r.Group).Distinct());
        Assert.DoesNotContain("Settings/Menu key", rows.Keys);
    }

    [Fact]
    public void OR_Game_Entry()
    {
        var g = Assert.Single(Games.All, e => e.ProcessName == "OblivionRemastered-Win64-Shipping");
        Assert.Equal("orfile", g.ModuleType);
        Assert.Equal("OR.Module.dll", g.ModuleDll);
        Assert.Equal("trainer_start", g.Method);
        Assert.Equal("steam://rungameid/2623190", g.LaunchUri);
        Assert.EndsWith(@"ue4ss\Mods\ORCheatMenu", ORFileSession.ModDir(@"C:\G\OblivionRemastered\Binaries\Win64"));
    }

    [Fact]
    public void OR_ModEnabled_ChecksUe4ssAndEnabledMarker()
    {
        using var d = new Temp();
        var modDir = ORFileSession.ModDir(d.Path);
        Directory.CreateDirectory(Path.Combine(modDir, "Scripts"));
        Assert.False(ORFileSession.ModEnabled(d.Path));

        File.WriteAllText(Path.Combine(modDir, "Scripts", "main.lua"), "");
        Assert.False(ORFileSession.ModEnabled(d.Path)); // no UE4SS proxy DLL

        File.WriteAllText(Path.Combine(Path.GetDirectoryName(modDir)!, "mods.txt"), "ORCheatMenu : 1 ; enabled\n");
        Assert.True(ORFileSession.ModEnabled(d.Path, ue4ssLoaded: true)); // custom UE4SS proxy DLL already loaded in process
        Assert.False(ORFileSession.ModEnabled(d.Path));

        File.WriteAllText(Path.Combine(d.Path, "dwmapi.dll"), "");
        Assert.True(ORFileSession.ModEnabled(d.Path));

        File.WriteAllText(Path.Combine(Path.GetDirectoryName(modDir)!, "mods.txt"), "ORCheatMenu : 0\n");
        Assert.False(ORFileSession.ModEnabled(d.Path));

        File.WriteAllText(Path.Combine(modDir, "enabled.txt"), "");
        Assert.True(ORFileSession.ModEnabled(d.Path));
    }

    [Fact]
    public async Task OR_Session_SetsRunsListsAndSwitchesOffOnLeaving()
    {
        using var d = new Temp();
        using var game = new FakeBridge(d.Path);
        var got = new BlockingCollection<Message>();
        var s = await ORFileSession.ConnectAsync(d.Path, 5000, 3000);
        s.Received += got.Add;
        s.Start();
        var hello = Take(got);
        Assert.Equal("hello", hello.Type);
        Assert.Equal("paused", Take(got).Type);
        Assert.Equal(new[] { "Player/God mode", "Player/Luck", "Player/Jump height", "Items/Add gold", "Items/Browse all items" }, hello.Cheats!.Select(c => c.Id));

        s.Send(new Message { Type = "set", CheatId = "Player/God mode", Value = 1 });
        Assert.Equal(1, Assert.Single(Take(got).Cheats!).Value); // state
        Assert.Equal("God mode: On", Take(got).Text);
        Assert.True(game.God);

        s.Send(new Message { Type = "set", CheatId = "Player/Luck", Value = 57 });
        Assert.Equal("state", Take(got).Type);
        Take(got);
        Assert.Equal("set\tPlayer/Luck\t57", game.Last);

        s.Send(new Message { Type = "set", CheatId = "Player/Jump height", Value = 3 });
        Take(got); Take(got);
        Assert.Equal(3, game.Jump);

        s.Send(new Message { Type = "action", CheatId = "Items/Add gold", Text = "1000" });
        Assert.Equal("Added 1,000 gold", Take(got).Text);
        Assert.Equal("run\tItems/Add gold\t1000", game.Last);

        s.Send(new Message { Type = "list", CheatId = "Items/Browse all items" });
        var list = Take(got);
        Assert.Equal(new[] { "1:3084\tIron Longsword", "1:3085\tIron Dagger" }, list.Items);
        s.Send(new Message { Type = "action", CheatId = "Items/Browse all items", Key = "1:3084", Value = 1 });
        Assert.Equal("Added 10 x Iron Longsword", Take(got).Text);

        s.Send(new Message { Type = "action", CheatId = "Items/Browse all items" });
        Assert.Equal("pick an entry first", Take(got).Text);

        s.Dispose(); // leaving switches god mode off and the multiplier back to Normal, then removes the files
        Assert.False(game.God);
        Assert.Equal(1, game.Jump);
        Assert.False(File.Exists(Path.Combine(d.Path, ORFileSession.InName)));
    }

    [Fact]
    public async Task OR_NoMod_And_NoSave_SayWhatIsNeeded()
    {
        var e = await Assert.ThrowsAsync<InvalidOperationException>(() => ORFileSession.ConnectAsync(@"C:\nowhere\ORCheatMenu", 0, 300));
        Assert.Contains("isn't installed", e.Message);
        using var d = new Temp();
        using var game = new FakeBridge(d.Path) { Loaded = false };
        e = await Assert.ThrowsAsync<InvalidOperationException>(() => ORFileSession.ConnectAsync(d.Path, 0, 1500));
        Assert.Contains("Load a save", e.Message);
    }

    [Fact]
    public void OR_ConnectorOnDispatcher_DeliversHelloAfterAssign_HandlesHotkeys_AndKeepsOptions()
    {
        Exception? err = null;
        var t = new Thread(() =>
        {
            var disp = System.Windows.Threading.Dispatcher.CurrentDispatcher;
            System.Windows.Threading.DispatcherSynchronizationContext.SetSynchronizationContext(
                new System.Windows.Threading.DispatcherSynchronizationContext(disp));
            var frame = new System.Windows.Threading.DispatcherFrame();
            _ = RunAsync(disp, frame);
            System.Windows.Threading.Dispatcher.PushFrame(frame);
        });
        t.SetApartmentState(ApartmentState.STA);
        t.Start();
        Assert.True(t.Join(15000), "dispatcher test timed out");
        if (err != null) System.Runtime.ExceptionServices.ExceptionDispatchInfo.Capture(err).Throw();

        async Task RunAsync(System.Windows.Threading.Dispatcher disp, System.Windows.Threading.DispatcherFrame frame)
        {
            try
            {
                var dir = Scratch.Dir("or-conn-");
                using var game = new FakeBridge(dir);
                Connector? active = null;
                var seen = new List<Message>();
                var c = new Connector();
                try
                {
                    c.Received += m => disp.BeginInvoke(() => { if (active == c) seen.Add(m); });
                    await c.ConnectOrFileAsync(dir);
                    active = c;
                    c.Start();

                    await WaitFor(() => seen.Any(m => m.Type == "hello") && seen.Any(m => m.Type == "paused"));
                    c.Send(new Message { Type = "hotkeys", Hotkeys = new Dictionary<string, string> { ["Player/God mode"] = "F1" } });
                    c.Send(new Message { Type = "set", CheatId = "Player/Jump height", Value = 3 });
                    await WaitFor(() => seen.Any(m => m.Type == "state" && m.Cheats?.Any(x => x.Id == "Player/Jump height") == true));

                    Assert.DoesNotContain(seen, m => m.Type == "error");
                    var jumpState = seen
                        .Where(m => m.Type == "state" && m.Cheats != null)
                        .SelectMany(m => m.Cheats!)
                        .First(x => x.Id == "Player/Jump height");
                    Assert.NotNull(jumpState.Options);
                    Assert.Contains("Normal=1", jumpState.Options!);
                }
                finally { await Task.Run(c.Dispose); }
            }
            catch (Exception ex) { err = ex; }
            finally { frame.Continue = false; }
        }

        static async Task WaitFor(Func<bool> ok)
        {
            var sw = System.Diagnostics.Stopwatch.StartNew();
            while (!ok())
            {
                if (sw.ElapsedMilliseconds > 5000) throw new TimeoutException("expected message never arrived on Dispatcher");
                await Task.Delay(20);
            }
        }
    }

    [Fact]
    public async Task ConnectPipe_RefusalInLog_AbortsBeforeFullTimeout()
    {
        var dir = Scratch.Dir("pipe-refusal-");
        var log = Path.Combine(dir, "module.log");
        var start = DateTime.Now.AddSeconds(-5);
        File.WriteAllText(log, DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss ") + "refused: exe version 9.9.9 is not supported\r\n");
        using var c = new Connector();
        var sw = System.Diagnostics.Stopwatch.StartNew();
        var ex = await Assert.ThrowsAsync<InvalidOperationException>(() =>
            c.ConnectPipe(Games.All[0], 999999, log, start, "timed out"));
        Assert.True(sw.ElapsedMilliseconds < 4000, $"took {sw.ElapsedMilliseconds} ms");
        Assert.Contains("9.9.9", ex.Message);
    }

    // Against the running game: only when the mod's test runner sets OR_LIVE_DIR (selftest.ps1 -Only hubidle). Elsewhere it
    // returns at once and counts as passed.
    [Fact]
    public async Task OR_Live_GodModeGoldAndLeaving()
    {
        var dir = Environment.GetEnvironmentVariable("OR_LIVE_DIR");
        if (string.IsNullOrEmpty(dir)) return;
        var got = new BlockingCollection<Message>();
        var s = await ORFileSession.ConnectAsync(dir, 30000, 5000);
        try
        {
            s.Received += got.Add;
            s.Start();
            var hello = Take(got);
            Assert.Contains(hello.Cheats!, c => c.Id == "Player/God mode" && c.Kind == CheatKind.Toggle);
            Take(got); // paused
            s.Send(new Message { Type = "set", CheatId = "Player/God mode", Value = 1 });
            var st = Take(got);
            Assert.Equal("state", st.Type);
            Assert.Equal(1, st.Cheats!.Single(c => c.Id == "Player/God mode").Value);
            Take(got); // done
            s.Send(new Message { Type = "action", CheatId = "Items/Add gold", Text = "100" });
            Assert.Equal("done", Take(got).Type);
        }
        finally { s.Dispose(); } // switches god mode off again, also after a failed assert
    }

    static Message Take(BlockingCollection<Message> c) =>
        c.TryTake(out var m, 5000) ? m : throw new TimeoutException("no message");

    internal sealed class Temp : IDisposable
    {
        public readonly string Path = System.IO.Path.Combine(System.IO.Path.GetTempPath(), "ortest-" + Guid.NewGuid().ToString("N"));
        public Temp() => Directory.CreateDirectory(Path);
        public void Dispose() { try { Directory.Delete(Path, true); } catch (IOException) { } }
    }

    // Answers hub-in.txt the way the mod's Hub.poll does, for a few rows.
    sealed class FakeBridge : IDisposable
    {
        readonly string dir;
        readonly CancellationTokenSource stop = new();
        public bool God, Loaded = true;
        public int Jump = 1;
        public string Last = "";
        string? seen;

        public FakeBridge(string dir) { this.dir = dir; Task.Run(Loop); }

        async Task Loop()
        {
            while (!stop.IsCancellationRequested)
            {
                await Task.Delay(30);
                string text;
                try { text = File.ReadAllText(Path.Combine(dir, ORFileSession.InName)); } catch (IOException) { continue; }
                var l = text.Split('\n');
                if (l.Length < 2 || l[0] == seen) continue;
                seen = l[0];
                Last = l[1];
                var (status, msg, data) = Answer(l[1].Split('\t'));
                File.WriteAllText(Path.Combine(dir, ORFileSession.OutName), string.Join("\n", new[] { l[0], status, msg }.Concat(data).Append("END")) + "\n");
            }
        }

        (string, string, string[]) Answer(string[] f)
        {
            if (!Loaded) return ("noload", "Load a save first.", Array.Empty<string>());
            switch (f[0])
            {
                case "rows":
                    return ("ok", "", new[] {
                        $"R\tPlayer/God mode\tPlayer\ttoggle\tGod mode\t{(God ? 1 : 0)}\t\t\t\t\tNo damage.",
                        "R\tPlayer/Luck\tPlayer\tnumber\tLuck\t50.0\t1\t255\t\t\t",
                        $"R\tPlayer/Jump height\tPlayer\tchoice\tJump height\t{Jump}\t\t\tNormal=1|2x=2|3x=3\t\t",
                        "R\tItems/Add gold\tItems\tamount\tAdd gold\t2\t\t\t100=100|1,000=1000\t\t",
                        "R\tItems/Browse all items\tItems\tlink\tBrowse all items\t\t\t\t\tGive 1|Give 10|Give 100\t" });
                case "set" when f[1] == "Player/God mode":
                    God = f[2] != "0";
                    return ("ok", "God mode: " + (God ? "On" : "Off"), new[] { $"V\tPlayer/God mode\t{(God ? 1 : 0)}" });
                case "set" when f[1] == "Player/Jump height":
                    Jump = int.Parse(f[2], CultureInfo.InvariantCulture);
                    return ("ok", "Jump height", new[] { "V\tPlayer/God mode\t0", $"V\tPlayer/Jump height\t{Jump}" });
                case "set": return ("ok", f[1], new[] { $"V\t{f[1]}\t{f[2]}" });
                case "run": return ("ok", "Added 1,000 gold", Array.Empty<string>());
                case "list": return ("ok", "", new[] { "I\t1:3084\tIron Longsword", "I\t1:3085\tIron Dagger" });
                case "pick": return ("ok", f[3] == "1" ? "Added 10 x Iron Longsword" : "Added 1 x Iron Longsword", Array.Empty<string>());
            }
            return ("error", "unknown", Array.Empty<string>());
        }

        public void Dispose() { stop.Cancel(); Thread.Sleep(60); }
    }
}
