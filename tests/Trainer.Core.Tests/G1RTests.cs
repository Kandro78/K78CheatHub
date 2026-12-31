using System.Collections.Concurrent;
using System.Text;
using Trainer.Core;
using TrainerApp;
using Xunit;

// The Gothic 1 Remake route against a fake Cheat Menu bridge in a temp folder: the fake reads the AppIn slot with the
// session's own reader and answers in AppOut the way CMBridge.as does.
public class G1RTests
{
    [Fact]
    public void G1R_Slot_RoundTripsAndKeepsTheGameLayout()
    {
        var header = Encoding.ASCII.GetBytes("GVAS-header");
        var b = G1RSlotSession.Slot(header, new[] { "7", "run 0 1 god 0", "Zauberstäbe" });
        Assert.Equal(new[] { "7", "run 0 1 god 0", "Zauberstäbe" }, G1RSlotSession.Read(b));
        var s = Encoding.Latin1.GetString(b);
        // as the game writes a TArray<FString> (5.x property tags): class, 0 byte, name, type tree, size, flags
        Assert.StartsWith("GVAS-header" + "\x21\0\0\0/Script/Angelscript.CMBridgeSlot\0\0" + "\x06\0\0\0Lines\0" + "\x0E\0\0\0ArrayProperty\0\x01\0\0\0" + "\x0C\0\0\0StrProperty\0\0\0\0\0", s);
        Assert.EndsWith("\x05\0\0\0None\0\0\0\0\0", s);
        int size = BitConverter.ToInt32(b, header.Length + 4 + 33 + 1 + 10 + 18 + 4 + 16 + 4);
        Assert.Equal(b.Length - (header.Length + 4 + 33 + 1 + 10 + 18 + 4 + 16 + 4 + 4 + 1) - 13, size);
        Assert.Null(G1RSlotSession.Read(b[..(b.Length - 30)]));
    }

    [Fact]
    public void G1R_Header_FromAGameSlot()
    {
        using var d = new TempDir();
        var keys = Encoding.ASCII.GetBytes("GVAS1234").Concat(BitConverter.GetBytes(34)).Concat(Encoding.ASCII.GetBytes("/Script/Angelscript.CMKeySettings\0rest")).ToArray();
        File.WriteAllBytes(Path.Combine(d.Path, "Kandro78-G1RCheatMenu-Keys.sav"), keys);
        Assert.Equal("GVAS1234", Encoding.ASCII.GetString(G1RSlotSession.Header(d.Path)));
        Assert.Throws<InvalidOperationException>(() => G1RSlotSession.Header(Path.Combine(d.Path, "none")));
    }

    [Fact]
    public void G1R_Rows_TogglesStayRowsOnLongPages()
    {
        var data = new List<string> { "P\t0\tPlayer", "E\t0\t0\ttoggle\tGod\tGod mode\t1" };
        for (int i = 1; i <= 13; i++) data.Add($"E\t0\t{i}\taction\ta{i}\tAction {i}\t");
        var rows = G1RSlotSession.Rows(data);
        Assert.Equal(new[] { "g1r|0|0|God", "g1r|list|0" }, rows.Select(r => r.Id));
        Assert.Equal(1, rows[0].Value);
    }

    [Fact]
    public void G1R_Game_Entry()
    {
        var g = Assert.Single(Games.All, e => e.ProcessName == "G1R-Win64-Shipping");
        Assert.Equal("g1rslot", g.ModuleType);
        Assert.Equal("steam://rungameid/1297900", g.LaunchUri);
    }

    [Fact]
    public async Task G1R_Session_RowsTogglesValuesLists()
    {
        using var d = new TempDir();
        using var game = new FakeBridge(d.Path);
        var got = new BlockingCollection<Message>();
        var s = await G1RSlotSession.ConnectAsync(d.Path, 5000, 3000);
        s.Received += got.Add;
        s.Start();
        var hello = Take(got);
        Assert.Equal("hello", hello.Type);
        Assert.Equal("paused", Take(got).Type);
        var c = hello.Cheats!;
        Assert.Equal(new[] { "g1r|0|0|god", "g1r|0|1|speed", "g1r|0|2|heal", "g1r|list|0.3" }, c.Select(x => x.Id));
        Assert.Equal(CheatKind.Toggle, c[0].Kind);
        Assert.Equal(new[] { "−", "+" }, c[1].Verbs);
        Assert.Equal("Player / Items", c[3].Group);

        s.Send(new Message { Type = "set", CheatId = "g1r|0|0|god", Value = 1 });
        var st = Take(got);
        Assert.Equal("state", st.Type);
        Assert.Equal(1, st.Cheats!.Single().Value);
        Assert.Equal("God mode: ON", Take(got).Text);
        Assert.True(game.God);

        s.Send(new Message { Type = "action", CheatId = "g1r|0|1|speed", Value = 1 });
        Assert.Equal("state", Take(got).Type); // every run sends the page's toggles
        Assert.Equal("Speed 2x (now 2x)", Take(got).Text);
        s.Send(new Message { Type = "list", CheatId = "g1r|list|0.3" });
        var list = Take(got);
        Assert.Equal(15, list.Items!.Length);
        Assert.Equal("3|item3\tItem 3", list.Items[3]);
        s.Send(new Message { Type = "action", CheatId = "g1r|list|0.3", Key = "3|item3" });
        Assert.Equal("Added Item 3", Take(got).Text);
        Assert.Equal("list", Take(got).Type);
        s.Send(new Message { Type = "action", CheatId = "g1r|list|0.3", Key = "4|moved" });
        Assert.Contains("changed", Take(got).Text);

        s.Dispose(); // leaving switches off what the app switched on and removes the slots
        Assert.False(game.God);
        Assert.False(File.Exists(Path.Combine(d.Path, G1RSlotSession.InName)));
    }

    // The game stops answering while it is paused or loads. As long as it runs, the connection and its switches stay; the
    // command is withdrawn (it must not run by itself later), its switch goes back and the window can send meanwhile.
    [Fact]
    public async Task G1R_PausedGame_KeepsTheSession()
    {
        using var d = new TempDir();
        using var game = new FakeBridge(d.Path);
        var got = new BlockingCollection<Message>();
        using var s = await G1RSlotSession.ConnectAsync(d.Path, 5000, 500, Environment.ProcessId);
        bool lost = false;
        s.Received += got.Add;
        s.Disconnected += () => lost = true;
        s.Start();
        Take(got); Take(got); // hello, paused
        game.Paused = true;
        s.Send(new Message { Type = "set", CheatId = "g1r|0|0|god", Value = 1 });
        await Task.Delay(100);
        var watch = System.Diagnostics.Stopwatch.StartNew();
        s.Send(new Message { Type = "action", CheatId = "g1r|0|1|speed", Value = 1 });
        Assert.True(watch.ElapsedMilliseconds < 200, "Send waited for the game");
        var back = Take(got);
        Assert.Equal("state", back.Type);
        Assert.Equal(0, back.Cheats!.Single().Value);
        Assert.Equal("error", Take(got).Type);
        Assert.Equal("error", Take(got).Type);
        game.Paused = false;
        await Task.Delay(300);
        Assert.False(game.God);
        Assert.False(lost);

        s.Send(new Message { Type = "set", CheatId = "g1r|0|0|god", Value = 1 });
        Assert.Equal("state", Take(got).Type);
        Assert.Equal("God mode: ON", Take(got).Text);
    }

    // No answer and no game (pid 0): the session reports itself lost, and leaving still switches off.
    [Fact]
    public async Task G1R_LostSession_DisposeStillSwitchesOff()
    {
        using var d = new TempDir();
        using var game = new FakeBridge(d.Path);
        var got = new BlockingCollection<Message>();
        var s = await G1RSlotSession.ConnectAsync(d.Path, 5000, 500);
        var lost = new TaskCompletionSource();
        s.Received += got.Add;
        s.Disconnected += () => lost.TrySetResult();
        s.Start();
        Take(got); Take(got); // hello, paused
        s.Send(new Message { Type = "set", CheatId = "g1r|0|0|god", Value = 1 });
        Take(got); Take(got);
        Assert.True(game.God);

        game.Paused = true;
        s.Send(new Message { Type = "action", CheatId = "g1r|0|2|heal" });
        Assert.Same(lost.Task, await Task.WhenAny(lost.Task, Task.Delay(5000)));
        game.Paused = false;

        s.Dispose();
        Assert.False(game.God);
        Assert.False(File.Exists(Path.Combine(d.Path, G1RSlotSession.InName)));
    }

    // The game can't write its answer while someone reads the file, and an answer lost that way drops the connection and
    // with it every switch (seen 2026-12-30: Fly went off in mid-air). So the file stays free until it changes.
    [Fact]
    public async Task G1R_WaitingForTheAnswer_LeavesTheFileFree()
    {
        using var d = new TempDir();
        using var game = new FakeBridge(d.Path);
        var s = await G1RSlotSession.ConnectAsync(d.Path, 5000, 3000);
        s.Start();
        game.Paused = true;
        s.Send(new Message { Type = "action", CheatId = "g1r|0|2|heal" });
        var path = Path.Combine(d.Path, G1RSlotSession.OutName);
        int refused = 0;
        for (var until = DateTime.UtcNow.AddSeconds(2); DateTime.UtcNow < until;)
            try { using var f = new FileStream(path, FileMode.Open, FileAccess.Write, FileShare.None); }
            catch (IOException) { refused++; }
        game.Paused = false;
        s.Dispose();
        Assert.Equal(0, refused);
    }

    [Fact]
    public async Task G1R_NoBridge_SaysWhatIsNeeded()
    {
        using var d = new TempDir();
        File.WriteAllBytes(Path.Combine(d.Path, G1RSlotSession.OutName), FakeBridge.Out(new[] { "old", "ok" }));
        var e = await Assert.ThrowsAsync<InvalidOperationException>(() => G1RSlotSession.ConnectAsync(d.Path, 0, 500));
        Assert.Contains("2.8.0", e.Message);
    }

    static Message Take(BlockingCollection<Message> q) =>
        q.TryTake(out var m, 5000) ? m : throw new TimeoutException("no message from the session");

    sealed class TempDir : IDisposable
    {
        public readonly string Path = System.IO.Path.Combine(System.IO.Path.GetTempPath(), "g1rtest-" + Guid.NewGuid().ToString("N"));
        public TempDir() => Directory.CreateDirectory(Path);
        public void Dispose() { try { Directory.Delete(Path, true); } catch (IOException) { } }
    }

    sealed class FakeBridge : IDisposable
    {
        public static readonly byte[] Header = Encoding.ASCII.GetBytes("GVAS-fake");
        public bool God;
        public volatile bool Paused; // the game's timers stopped: commands wait unanswered
        string speed = "1x";
        readonly string dir;
        readonly CancellationTokenSource stop = new();
        string last = "";

        public FakeBridge(string dir)
        {
            this.dir = dir;
            File.WriteAllBytes(Path.Combine(dir, G1RSlotSession.OutName), Out(new[] { "0", "ok" }));
            _ = Task.Run(Serve);
        }

        public static byte[] Out(string[] lines) => G1RSlotSession.Slot(Header, lines);

        async Task Serve()
        {
            while (!stop.IsCancellationRequested)
            {
                await Task.Delay(30);
                List<string>? l;
                try { l = G1RSlotSession.Read(File.ReadAllBytes(Path.Combine(dir, G1RSlotSession.InName))); }
                catch (IOException) { continue; }
                if (Paused || l is not { Count: >= 2 } || l[0] == last) continue;
                last = l[0];
                var data = new List<string>();
                var status = Handle(l[1].Split(' '), data);
                File.WriteAllBytes(Path.Combine(dir, G1RSlotSession.OutName), Out(new[] { last, status }.Concat(data).ToArray()));
            }
        }

        void Page(string path, List<string> data)
        {
            if (path == "0")
            {
                data.Add($"E\t0\t0\ttoggle\tgod\tGod mode\t{(God ? 1 : 0)}");
                data.Add($"E\t0\t1\tvalue\tspeed\tSpeed\t{speed}");
                data.Add("E\t0\t2\taction\theal\tHeal\t");
                data.Add("E\t0\t3\tpage\titems\tItems\t");
            }
            else
                for (int i = 0; i < 15; i++) data.Add($"E\t0.3\t{i}\taction\titem{i}\tItem {i}\t");
        }

        string Handle(string[] w, List<string> data)
        {
            switch (w[0])
            {
                case "pages":
                    data.Add("P\t0\tPlayer"); Page("0", data);
                    data.Add("P\t0.3\tItems"); Page("0.3", data);
                    return "ok";
                case "page": Page(w[1], data); return "ok";
                case "set" or "run":
                    if (w[3] is not ("god" or "speed" or "heal") && !w[3].StartsWith("item")) return "changed";
                    string line;
                    if (w[3] == "god") { if (w[0] == "run" || God != (w[4] == "1")) God = !God; line = "God mode: " + (God ? "ON" : "OFF"); }
                    else if (w[3] == "speed") { speed = w[4] == "1" ? "2x" : "1x"; line = "Speed " + speed; }
                    else line = w[3] == "heal" ? "Healed" : "Added Item " + w[3][4..];
                    data.Add(line);
                    Page(w[1], data);
                    return "ok";
            }
            return "unknown command " + w[0];
        }

        public void Dispose() => stop.Cancel();
    }
}
