using System.Collections.Concurrent;
using System.Diagnostics;
using System.Text.Json;
using Trainer.Core;
using TrainerApp;
using Xunit;
using Xunit.Abstractions;

// Baldur's Gate 3: the hub's real session against the Cheat Menu's real Lua, run by plain Lua with a faked game
// (BG3 CheatMenu\tests\hub_offline.lua), so a change in the mod's rows or bridge shows up here through check-trainer.ps1.
public class BaldursGate3Tests
{
    readonly ITestOutputHelper log;
    public BaldursGate3Tests(ITestOutputHelper log) => this.log = log;

    const string Mod = @"G:\Modding stuff\BG3 CheatMenu";
    const string A = "00000000-0000-0000-0000-00000000000a", B = "00000000-0000-0000-0000-00000000000b", Shadowheart = "3ed74f06-3c60-42dc-83f6-f034cb47c679";

    sealed class Game : IDisposable
    {
        readonly OblivionRemasteredTests.Temp dir = new();
        readonly Process lua;
        int seen;
        public readonly BlockingCollection<Message> Got = new();
        public string Dir => dir.Path;

        public Game()
        {
            var info = new ProcessStartInfo("lua") { UseShellExecute = false, CreateNoWindow = true, RedirectStandardError = true };
            foreach (var a in new[] { Mod + @"\tests\hub_offline.lua", Mod + @"\src\Mods\K78CheatMenu\ScriptExtender\Lua", Dir }) info.ArgumentList.Add(a);
            lua = Process.Start(info)!;
        }

        public void Control(string s) => File.WriteAllText(Path.Combine(Dir, "ctl.txt"), s);

        // The next message that fits; earlier ones that do not are skipped.
        public Message Next(Func<Message, bool> fits)
        {
            var until = DateTime.UtcNow.AddSeconds(12);
            while (DateTime.UtcNow < until)
                if (Got.TryTake(out var m, 200)) { if (fits(m)) return m; }
                else if (lua.HasExited) throw new Exception("lua ended: " + lua.StandardError.ReadToEnd());
            throw new TimeoutException("message " + seen + " did not come");
        }

        // Sends one command and waits for its answer.
        public Message Do(PolledSession s, Message m)
        {
            seen++;
            s.Send(m);
            return Next(r => r.CheatId == m.CheatId && r.Type is "done" or "error" or "list");
        }

        public bool InGame(string line)
        {
            for (int i = 0; i < 40; i++, Thread.Sleep(50))
                try { if (File.ReadAllLines(Path.Combine(Dir, "game.txt")).Contains(line)) return true; } catch (IOException) { }
            return false;
        }

        public void Dispose()
        {
            try { Control("stop"); if (!lua.WaitForExit(3000)) lua.Kill(); } finally { lua.Dispose(); dir.Dispose(); }
        }
    }

    static Message Set(string id, double v) => new() { Type = "set", CheatId = id, Value = v };

    [Fact]
    public async Task BG3_Session_AgainstTheModsLua()
    {
        using var game = new Game();
        var s = await BG3FileSession.ConnectAsync(game.Dir, 15000, 3000);
        s.Received += game.Got.Add;
        s.Start();

        // the main menu: all rows, nothing to switch yet
        var hello = game.Next(m => m.Type == "hello").Cheats!;
        CheatTexts.Dump(BG3FileSession.BG3Game, hello);
        Assert.Equal("Loading", game.Next(m => m.Type == "paused").Text);
        Assert.Contains("load a save", game.Do(s, new Message { Type = "action", CheatId = "heal" }).Text);

        var rows = hello.ToDictionary(r => r.Id);
        Assert.Equal(new[] { "Character", "Combat", "Dice", "Items", "Spells", "Party", "Travel", "World", "Camp", "Settings" }, hello.Select(r => r.Group).Distinct());
        Assert.All(new[] { "key", "keep1", "load1", "romance_Gale", "all_items" }, id => Assert.DoesNotContain(id, rows.Keys));
        Assert.Equal(CheatKind.Info, rows["who"].Kind);
        Assert.Equal(CheatKind.Toggle, rows["god"].Kind);
        var speed = rows["speed"];
        Assert.Equal((CheatKind.Number, "100%=2", 2.0, 2.0), (speed.Kind, speed.Options![1], speed.Value, speed.Default));
        Assert.Equal(new[] { "Relaxed=1", "Normal=2", "Tough=3", "Brutal=4" }, rows["profile"].Options);
        Assert.Equal("Ability checks (Lowest d20 result)", rows["min_check"].Name);
        Assert.Equal((CheatKind.Number, -50.0, 100.0, (string[]?)null, (double?)null),
            (rows["approval_Laezel"].Kind, rows["approval_Laezel"].Min, rows["approval_Laezel"].Max, rows["approval_Laezel"].Options, rows["approval_Laezel"].Default));
        Assert.StartsWith("Lae'zel (", rows["approval_Laezel"].Name);
        Assert.Equal(new[] { "Add 1,000" }, rows["gold"].Verbs);
        Assert.Equal(new[] { "Add 1", "Add 5", "Add 10", "Add 25", "Add 100" }, rows["items/weapons"].Verbs);
        Assert.Equal(new[] { "Remove" }, rows["spells/known"].Verbs);
        Assert.DoesNotContain(hello, r => r.Tip != null && (r.Tip.Contains("Press twice") || r.Tip.Contains("menu closes")));

        // a save loads: the mod's Lua starts anew, the hub gets a fresh hello
        game.Control("load");
        await Task.Delay(300);
        s.Send(new Message { Type = "list", CheatId = "who" });
        Assert.Equal(7, game.Next(m => m.Type == "hello").Cheats!.Single(r => r.Id == "approval_Shadowheart").Value);
        Assert.Equal("Running", game.Next(m => m.Type == "paused").Text);
        Assert.Contains("level 3", game.Do(s, new Message { Type = "list", CheatId = "who" }).Items![0]);

        // switches and pick lists, read back from the faked game
        Assert.Equal("done", game.Do(s, Set("god", 1)).Type);
        Assert.True(game.InGame(A + " Invulnerable()"));
        s.Send(Set("Strength", 4));
        Assert.Equal(4, game.Next(m => m.Type == "state").Cheats!.Single(c => c.Id == "Strength").Value);
        Assert.True(game.InGame(A + " Ability(Strength,4)"));
        s.Send(Set("profile", 4)); // sets both damage rows
        var after = game.Next(m => m.Type == "state" && m.Cheats!.Single(c => c.Id == "profile").Value == 4).Cheats!;
        Assert.Equal((4, 9), ((int)after.Single(c => c.Id == "dmg_out").Value, (int)after.Single(c => c.Id == "dmg_in").Value));
        s.Send(Set("dmg_in", 6)); // now it fits no profile
        Assert.Equal(0, game.Next(m => m.Type == "state" && m.Cheats!.Single(c => c.Id == "dmg_in").Value == 6).Cheats!.Single(c => c.Id == "profile").Value);

        // the game's own state: any whole number for approval, romance by name
        Assert.Equal("done", game.Do(s, Set("approval_Shadowheart", 37)).Type);
        Assert.True(game.InGame("approval " + Shadowheart + " 37"));
        Assert.Contains(game.Do(s, new Message { Type = "list", CheatId = "romance" }).Items!, i => i.StartsWith("romance_Shadowheart\t") && i.EndsWith("(Off)"));
        game.Do(s, new Message { Type = "action", CheatId = "romance", Key = "romance_Shadowheart", Value = 0 });
        Assert.True(game.InGame("flag_" + Shadowheart));

        // lists: found by category, asked from the game once
        Assert.Equal(new[] { "item1\tPotion of Tests (Rare)" }, game.Do(s, new Message { Type = "list", CheatId = "items/potions" }).Items);
        Assert.Equal("Added 5 x Potion of Tests", game.Do(s, new Message { Type = "action", CheatId = "items/potions", Key = "item1", Value = 1 }).Text);
        Assert.Equal("error", game.Do(s, new Message { Type = "action", CheatId = "items/potions", Key = "gone", Value = 0 }).Type);
        Assert.Contains("Nothing saved", game.Do(s, new Message { Type = "action", CheatId = "go1" }).Text);

        // another character is selected: the hub shows that one
        game.Control("char " + B);
        await Task.Delay(100);
        s.Send(new Message { Type = "list", CheatId = "who" });
        var other = game.Next(m => m.Type == "state").Cheats!;
        Assert.Equal((0, 1), ((int)other.Single(c => c.Id == "god").Value, (int)other.Single(c => c.Id == "Strength").Value));
        game.Do(s, Set("fall", 1));
        Assert.True(game.InGame(B + " FallDamageMultiplier(0)"));

        // back to the main menu: paused, still connected
        game.Control("menu");
        await Task.Delay(100);
        s.Send(new Message { Type = "list", CheatId = "who" });
        Assert.Equal("Loading", game.Next(m => m.Type == "paused").Text);
        game.Control("load");
        await Task.Delay(300);
        s.Send(new Message { Type = "list", CheatId = "who" });
        Assert.Equal("Running", game.Next(m => m.Type == "paused").Text);

        // leaving: the cheats go off both characters, the story's own values stay, no file is left
        s.Dispose();
        await Task.Delay(100);
        Assert.Equal(new[] { "approval " + Shadowheart + " 37", "flag_" + Shadowheart }, File.ReadAllLines(Path.Combine(game.Dir, "game.txt")));
        Assert.False(File.Exists(Path.Combine(game.Dir, ORFileSession.InName)) || File.Exists(Path.Combine(game.Dir, ORFileSession.OutName)));
    }

    [Fact]
    public void BG3_Game_Entry()
    {
        var g = Assert.Single(Games.All, e => e.ProcessNames.Contains("bg3_dx11"));
        Assert.Equal((BG3FileSession.BG3Game, "Baldur's Gate 3", "steam://rungameid/1086940"), (g.Name, g.Title, g.LaunchUri));
        Assert.Equal(new[] { "bg3", "bg3_dx11" }, g.ProcessNames);
        Assert.EndsWith("PlayerProfiles", Assert.Single(g.SaveDirs));
    }

    [Fact]
    public void BG3_ModInstalled_NeedsExtenderAndLoadOrder()
    {
        using var d = new OblivionRemasteredTests.Temp();
        var settings = Path.Combine(d.Path, "modsettings.lsx");
        File.WriteAllText(settings, "<attribute id=\"UUID\" value=\"7d0f6c52-3f0e-4c0b-9a55-6b1f4f8e7b78\"/>");
        Assert.False(BG3FileSession.ModInstalled(d.Path, settings));
        Directory.CreateDirectory(Path.Combine(d.Path, "bin"));
        File.WriteAllText(Path.Combine(d.Path, "bin", "DWrite.dll"), "");
        Assert.True(BG3FileSession.ModInstalled(d.Path, settings));
        File.WriteAllText(settings, "<nothing/>");
        Assert.False(BG3FileSession.ModInstalled(d.Path, settings));
    }

    [Fact]
    public async Task BG3_NoAnswer_NamesTheMenuAndItsVersion()
    {
        using var d = new OblivionRemasteredTests.Temp();
        var e = await Assert.ThrowsAsync<InvalidOperationException>(() => BG3FileSession.ConnectAsync(Path.Combine(d.Path, "new"), 0, 300));
        Assert.Contains("1.1.0", e.Message);
    }

    // The same session against the running game: BG3 CheatMenu\tools\selftest.ps1 -Only hub in one shell, this test with
    // K78_BG3_LIVE=1 in another. What the game shows comes from the test code in the game (hub-test.json), not from the bridge.
    [Fact]
    public async Task BG3_Live_HubSwitchesTheRunningGame()
    {
        if (Environment.GetEnvironmentVariable("K78_BG3_LIVE") != "1") return;
        string dir = BG3FileSession.BridgeDir, seenFile = Path.Combine(dir, "hub-test.json");
        JsonElement seen = default;
        bool Look()
        {
            try
            {
                if (DateTime.UtcNow - File.GetLastWriteTimeUtc(seenFile) > TimeSpan.FromSeconds(10)) return false;
                using var fs = new FileStream(seenFile, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
                seen = JsonDocument.Parse(fs).RootElement.Clone();
                return true;
            }
            catch (Exception e) when (e is IOException or JsonException) { return false; }
        }
        void Wait(string what, Func<bool> ok, int seconds = 15)
        {
            var until = DateTime.UtcNow.AddSeconds(seconds);
            while (!ok()) { if (DateTime.UtcNow > until) throw new TimeoutException(what + "; the game shows " + seen); Thread.Sleep(150); }
            log.WriteLine("ok: " + what);
        }
        void InGame(string what, Func<bool> ok, int seconds = 15) => Wait(what, () => Look() && ok(), seconds);
        double Num(string name) => seen.GetProperty(name).GetDouble();
        string Selected() => seen.GetProperty("Char").GetString()!;
        string On(string who) => " " + seen.GetProperty("Party").GetProperty(who).GetString() + " ";
        void AskGame(string s) => File.WriteAllText(Path.Combine(dir, "hub-test-ask.txt"), s); // overwrites the game's file

        Wait("the game's test code is there", Look, 900);
        var got = new BlockingCollection<Message>();
        var s = await BG3FileSession.ConnectAsync(dir, 30000);
        Message Next(string what, Func<Message, bool> fits, int seconds = 15)
        {
            var until = DateTime.UtcNow.AddSeconds(seconds);
            while (DateTime.UtcNow < until) if (got.TryTake(out var m, 200) && fits(m)) { log.WriteLine("ok: " + what); return m; }
            throw new TimeoutException(what);
        }
        Message Do(Message m) { s.Send(m); var r = Next(m.Type + " " + m.CheatId, r => r.CheatId == m.CheatId && r.Type is "done" or "error" or "list"); Assert.True(r.Type != "error", r.Text); return r; }
        Message Act(string id, string? key = null, double verb = 0) => Do(new Message { Type = "action", CheatId = id, Key = key, Value = verb });
        try
        {
            s.Received += got.Add;
            s.Start();
            var hello = Next("hello", m => m.Type == "hello").Cheats!;
            Assert.Equal("Running", Next("running", m => m.Type == "paused").Text);
            log.WriteLine(Do(new Message { Type = "list", CheatId = "who" }).Items![0]);

            InGame("a look before", () => true);
            string first = Selected();
            double gold = Num("Gold"), strength = Num("Strength"), move = Num("Move"), potions = Num("Potions"), approval = Num("Approval");
            Do(Set("god", 1)); InGame("Invulnerable is on", () => On(first).Contains(" god "));
            Do(Set("Strength", hello.Single(c => c.Id == "Strength").Options!.ToList().FindIndex(o => o.StartsWith("+4=")) + 1));
            InGame("Strength +4", () => Num("Strength") == strength + 4);
            Do(Set("speed", hello.Single(c => c.Id == "speed").Options!.ToList().FindIndex(o => o.StartsWith("200%=")) + 1));
            InGame("Movement 200%", () => Math.Abs(Num("Move") - 2 * move) < 0.1);
            Do(Set("nocrime", 1)); InGame("No crimes", () => Num("NoCrime") == 1);
            Act("gold"); InGame("1,000 gold", () => Num("Gold") == gold + 1000);
            Do(Set("approval_Shadowheart", 37)); InGame("approval 37", () => Num("Approval") == 37);

            var key = seen.GetProperty("Potion").GetString()!;
            var potion = Assert.Single(Do(new Message { Type = "list", CheatId = "items/potions" }).Items!, i => i.StartsWith(key + "\t"));
            log.WriteLine(potion + " -> " + Act("items/potions", key, 1).Text);
            InGame("5 potions more", () => Num("Potions") == potions + 5);
            Assert.Contains(Do(new Message { Type = "list", CheatId = "spells/level34" }).Items!, i => i.StartsWith("Projectile_Fireball\t"));
            Act("spells/level34", "Projectile_Fireball"); InGame("Fireball learned", () => seen.GetProperty("Spell").GetBoolean());
            Act("spells/known", "Projectile_Fireball"); InGame("Fireball gone", () => !seen.GetProperty("Spell").GetBoolean());
            foreach (var id in new[] { "waypoints/all", "scenes/all", "romance", "passives/feats", "passives/all", "items/weapons", "items/other", "spells/actions" })
                log.WriteLine(id + ": " + Do(new Message { Type = "list", CheatId = id }).Items!.Length);

            // another party member: the hub follows, and leaving clears both
            AskGame("key F2"); InGame("another character is selected", () => Selected() != first);
            string second = Selected();
            s.Send(new Message { Type = "list", CheatId = "who" });
            Assert.Equal(0, Next("the hub shows that one", m => m.Type == "state" && m.Cheats!.Any(c => c.Id == "god")).Cheats!.Single(c => c.Id == "god").Value);
            Do(Set("fall", 1)); InGame("No fall damage on the second", () => On(second).Contains(" fall ") && On(first).Contains(" god "));

            // a quick save and load while connected: the mod's Lua starts anew, the hub stays
            AskGame("load");
            Message? again = null;
            var limit = DateTime.UtcNow.AddSeconds(200);
            while (again == null && DateTime.UtcNow < limit)
            {
                s.Send(new Message { Type = "list", CheatId = "who" }); // as the window does
                Thread.Sleep(2000);
                while (got.TryTake(out var m)) if (m.Type == "hello") again = m; else if (m.Type == "paused") log.WriteLine("state: " + m.Text);
            }
            Assert.NotNull(again);
            InGame("the cheats came back with the save", () => On(first).Contains(" god ") && On(second).Contains(" fall "), 60);
            Do(Set("jump", 3)); InGame("switching still works", () => On(Selected()).Contains(" jump "));
            // the profile and the party's damage are on nobody's own list
            s.Dispose();
            InGame("leaving took every boost off", () => seen.GetProperty("Party").EnumerateObject().All(p => p.Value.GetString() == "") && Num("NoCrime") == 0);
            Assert.Equal(37, Num("Approval")); // the story's own value stays
        }
        finally { s.Dispose(); AskGame("end"); }
    }
}
