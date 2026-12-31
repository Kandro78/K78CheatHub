using System;
using System.Collections.Concurrent;
using System.IO;
using System.Linq;
using System.Net.Http;
using System.Text;
using System.Threading.Tasks;
using Trainer.Core;
using TrainerApp;
using Xunit;

public class HubFeaturesTests
{
    [Fact]
    public void Win32Key_FromVk_RoundTripsEverySupportedKey()
    {
        for (int vk = 0; vk <= 0xFF; vk++)
        {
            var name = Win32Key.FromVk(vk);
            if (name != null) Assert.Equal(vk, Win32Key.Vk(name));
        }
        Assert.Equal("F1", Win32Key.FromVk(0x70));
        Assert.Equal("F12", Win32Key.FromVk(0x7B));
        Assert.Equal("D5", Win32Key.FromVk('5'));
        Assert.Equal("NumPad7", Win32Key.FromVk(0x67));
        Assert.Equal("PageUp", Win32Key.FromVk(0x21));
        Assert.Equal("PageDown", Win32Key.FromVk(0x22));
        Assert.Equal("Delete", Win32Key.FromVk(0x2E));
        Assert.Null(Win32Key.FromVk(0x08)); // Backspace clears in the UI, never bound
        Assert.Null(Win32Key.FromVk(0x1B)); // Escape cancels in the UI, never bound
    }

    [Fact]
    public void SharedTheme_StaleWindowCannotUndoThemeOrOverwriteGamesOnThemeEdit()
    {
        var dir = Path.Combine(AppContext.BaseDirectory, "obj_theme_" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(dir);
        try
        {
            var path = Path.Combine(dir, "settings.json");
            var first = new Settings();
            first.SaveShared(path);
            var second = Settings.Load(path);
            first.For("Hades").AutoConnect = false;
            first.SoundCues = false;
            first.SaveShared(path);
            second.SaveShared(path, s => { s.Theme = "Violet"; s.EffectsPaused = true; });
            Assert.False(Settings.Load(path).SoundCues);
            Assert.False(Settings.Load(path).For("Hades").AutoConnect);
            Assert.True(first.SaveShared(path));
            Assert.True(first.EffectsPaused);
            Assert.Equal("Violet", Settings.Load(path).Theme);
            first.SaveShared(path, s => s.FavoriteThemes = new() { "Venom" });
            second.SaveShared(path, s => s.ThemeMode = "random");
            Assert.Equal(new[] { "Venom" }, second.FavoriteThemes);
            Assert.Equal("random", Settings.Load(path).ThemeMode);
            File.WriteAllText(path, "{");
            Assert.Throws<IOException>(() => first.SaveShared(path, s => s.Theme = "Abyss"));
            Assert.Equal("{", File.ReadAllText(path));
        }
        finally { Directory.Delete(dir, true); }
    }

    [Fact]
    public void Settings_PinnedAndSoundCues_PersistAndDefaultCleanly()
    {
        var dir = Path.Combine(AppContext.BaseDirectory, "obj_hubfeat_" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(dir);
        try
        {
            var p = Path.Combine(dir, "settings.json");
            File.WriteAllText(p, "{\"Games\":{\"Hades\":{\"AutoConnect\":true}}}");
            var loaded = Settings.Load(p);
            Assert.True(loaded.SoundCues);
            Assert.Null(loaded.Theme);
            Assert.Empty(loaded.For("Hades").Pinned);

            loaded.SoundCues = false;
            loaded.Theme = "Abyss";
            loaded.ThemeMode = "random";
            loaded.FavoriteThemes = new() { "Venom", "Blood Moon" };
            loaded.For("Hades").Pinned.Add("z.god");
            loaded.Save(p);

            var again = Settings.Load(p);
            Assert.False(again.SoundCues);
            Assert.Equal("Abyss", again.Theme);
            Assert.Equal("random", again.ThemeMode);
            Assert.Equal(new[] { "Venom", "Blood Moon" }, again.FavoriteThemes);
            Assert.Equal(new[] { "z.god" }, again.For("Hades").Pinned);
        }
        finally { Directory.Delete(dir, true); }
    }

    [Fact]
    public void Backup_Latest_ReportsNewestFolderAndSkippedCount()
    {
        var dir = Path.Combine(AppContext.BaseDirectory, "obj_bk_" + Guid.NewGuid().ToString("N"));
        var saves = Path.Combine(dir, "saves");
        var backups = Path.Combine(dir, "backups");
        Directory.CreateDirectory(saves);
        try
        {
            var entry = new GameEntry("TestGame", "test", 1, "m.dll", "native", new[] { saves });
            Assert.Null(Backup.Latest(entry, backups));

            File.WriteAllText(Path.Combine(saves, "slot1.sav"), "one");
            var first = Backup.Run(entry, backups)!;
            Assert.Equal((first, 0), (Backup.Latest(entry, backups)!.Value.Path, Backup.Latest(entry, backups)!.Value.Skipped));

            File.WriteAllText(Path.Combine(saves, "slot1.sav"), "two");
            var second = Backup.Run(entry, backups)!;
            File.WriteAllLines(Path.Combine(second, "skipped.txt"), new[] { "locked1.sav", "locked2.sav" });
            var latest = Backup.Latest(entry, backups)!.Value;
            Assert.Equal(second, latest.Path);
            Assert.Equal(2, latest.Skipped);
        }
        finally { Directory.Delete(dir, true); }
    }

    [Fact]
    public void SoundCue_BuildWav_ProducesValidRiffPcmSamples()
    {
        var wav = SoundCue.BuildWav(587.33, 783.99, 0.13);
        Assert.Equal("RIFF", Encoding.ASCII.GetString(wav, 0, 4));
        Assert.Equal("WAVEfmt ", Encoding.ASCII.GetString(wav, 8, 8));
        Assert.Equal("data", Encoding.ASCII.GetString(wav, 36, 4));
        int dataBytes = BitConverter.ToInt32(wav, 40);
        Assert.Equal(wav.Length - 44, dataBytes);
        Assert.Equal(0, BitConverter.ToInt16(wav, 44)); // cosine fade starts at 0 (no click)
        bool anyLoud = false;
        for (int off = 44; off < wav.Length; off += 2)
            if (Math.Abs(BitConverter.ToInt16(wav, off)) > 1000) anyLoud = true;
        Assert.True(anyLoud);
    }

    [Fact]
    public void QrCode_Encode_DecodesExactUrlAndZeroReedSolomonSyndromes()
    {
        const string url = "http://192.168.178.25:54321/?t=0123456789abcdef01234567";
        var m = QrCode.Encode(url);
        Assert.Equal(33, m.GetLength(0));
        Assert.Equal(33, m.GetLength(1));
        Assert.True(m[3, 3] && m[29, 3] && m[3, 29] && m[26, 26]);
        Assert.False(m[7, 0] || m[0, 7] || m[25, 0] || m[0, 25]);
        Assert.True(m[8, 25]);
        Assert.True(m[8, 6] && !m[9, 6] && m[10, 6]);

        bool[] copy1 = { m[8,0], m[8,1], m[8,2], m[8,3], m[8,4], m[8,5], m[8,7], m[8,8], m[7,8], m[5,8], m[4,8], m[3,8], m[2,8], m[1,8], m[0,8] };
        bool[] copy2 = { m[32,8], m[31,8], m[30,8], m[29,8], m[28,8], m[27,8], m[26,8], m[25,8], m[8,26], m[8,27], m[8,28], m[8,29], m[8,30], m[8,31], m[8,32] };
        Assert.Equal(copy1, copy2);

        // Decode format bits -> ECC level L (01) and mask (0..7).
        int fmtBits = 0;
        for (int i = 0; i < 15; i++) if (copy1[i]) fmtBits |= 1 << i;
        int unmaskedFmt = fmtBits ^ 0x5412;
        Assert.Equal(0b01, (unmaskedFmt >> 13) & 0b11);
        int mask = (unmaskedFmt >> 10) & 0b111;

        // Reconstruct function-module map for v4 (33x33) and read all 100 codewords in zigzag order.
        bool IsFunc(int x, int y) =>
            (x <= 8 && y <= 8) || (x >= 25 && y <= 8) || (x <= 8 && y >= 25) ||
            (x == 6 || y == 6) || (x >= 24 && x <= 28 && y >= 24 && y <= 28);
        bool Mask(int x, int y) => mask switch
        {
            0 => (x + y) % 2 == 0, 1 => y % 2 == 0, 2 => x % 3 == 0, 3 => (x + y) % 3 == 0,
            4 => (y / 2 + x / 3) % 2 == 0, 5 => x * y % 2 + x * y % 3 == 0,
            6 => (x * y % 2 + x * y % 3) % 2 == 0, _ => ((x + y) % 2 + x * y % 3) % 2 == 0,
        };
        var bits = new System.Collections.Generic.List<int>(800);
        for (int right = 32; right >= 1; right -= 2)
        {
            if (right == 6) right = 5;
            bool up = ((32 - right) / 2) % 2 == 0;
            for (int v = 0; v < 33; v++)
            {
                int y = up ? 32 - v : v;
                for (int j = 0; j < 2; j++)
                {
                    int x = right - j;
                    if (IsFunc(x, y)) continue;
                    bool bit = m[x, y] ^ Mask(x, y);
                    bits.Add(bit ? 1 : 0);
                }
            }
        }
        Assert.Equal(807, bits.Count); // 800 codeword bits + 7 v4 remainder bits
        Assert.All(bits.Skip(800), b => Assert.Equal(0, b));
        var cw = new byte[100];
        for (int i = 0; i < 100; i++)
            for (int b = 0; b < 8; b++) cw[i] = (byte)((cw[i] << 1) | bits[i * 8 + b]);

        // Verify all 20 Reed-Solomon syndromes over GF(256) with primitive polynomial 0x11D are zero.
        static byte GfMul(byte a, byte b)
        {
            int r = 0;
            for (int i = 7; i >= 0; i--) { r = (r << 1) ^ ((r >> 7) * 0x11D); if (((b >> i) & 1) != 0) r ^= a; }
            return (byte)r;
        }
        byte root = 1;
        for (int j = 0; j < 20; j++)
        {
            byte syn = 0;
            foreach (byte c in cw) syn = (byte)(GfMul(syn, root) ^ c);
            Assert.Equal(0, syn);
            root = GfMul(root, 2);
        }

        // Verify byte-mode header (0100), 8-bit byte count, and exact UTF-8 URL payload.
        Assert.Equal(0x4, cw[0] >> 4);
        int len = ((cw[0] & 0xF) << 4) | (cw[1] >> 4);
        Assert.Equal(url.Length, len);
        var decoded = new byte[len];
        for (int i = 0; i < len; i++) decoded[i] = (byte)(((cw[i + 1] & 0xF) << 4) | (cw[i + 2] >> 4));
        Assert.Equal(url, Encoding.UTF8.GetString(decoded));

        Assert.Throws<ArgumentOutOfRangeException>(() => QrCode.Encode(new string('a', 79)));
    }

    [Fact]
    public async Task RemoteServer_EnforcesTokenAndDispatchesCommands()
    {
        var cmds = new ConcurrentQueue<RemoteServer.RemoteCommand>();
        using var srv = new RemoteServer(cmds.Enqueue, loopbackOnly: true);
        srv.UpdateSnapshot("{\"game\":\"Hades\",\"connected\":true,\"rows\":[]}");

        using var http = new HttpClient();
        var baseUri = $"http://127.0.0.1:{srv.Port}";

        Assert.Equal(System.Net.HttpStatusCode.Forbidden, (await http.GetAsync(baseUri + "/")).StatusCode);
        Assert.Equal(System.Net.HttpStatusCode.Forbidden, (await http.GetAsync(baseUri + "/?t=wrong")).StatusCode);
        Assert.Equal(System.Net.HttpStatusCode.Forbidden, (await http.GetAsync(baseUri + "/state")).StatusCode);

        var page = await http.GetAsync(srv.Url);
        Assert.Equal(System.Net.HttpStatusCode.OK, page.StatusCode);
        Assert.False(page.Headers.Contains("Access-Control-Allow-Origin"));
        Assert.Contains(srv.Token, await page.Content.ReadAsStringAsync());

        var stReq = new HttpRequestMessage(HttpMethod.Get, baseUri + "/state");
        stReq.Headers.Add("X-K78-Token", srv.Token);
        var stResp = await http.SendAsync(stReq);
        Assert.Equal("{\"game\":\"Hades\",\"connected\":true,\"rows\":[]}", await stResp.Content.ReadAsStringAsync());

        var cmdReq = new HttpRequestMessage(HttpMethod.Post, baseUri + "/cmd")
        {
            Content = new StringContent("{\"op\":\"toggle\",\"id\":\"god\",\"value\":1}", Encoding.UTF8, "application/json")
        };
        cmdReq.Headers.Add("X-K78-Token", srv.Token);
        Assert.Equal(System.Net.HttpStatusCode.OK, (await http.SendAsync(cmdReq)).StatusCode);
        Assert.True(cmds.TryDequeue(out var got));
        Assert.Equal(("toggle", "god", 1.0), (got!.Op, got.Id, got.Value));
    }

    [Fact]
    public void OfflinePreviews_ExistAndDecodeForEveryGame()
    {
        foreach (var g in Games.All)
        {
            var rows = L.Preview(g.Name);
            Assert.True(rows.Length > 0, "empty offline preview for " + g.Name);
        }
    }

    [Fact]
    public void GameReadiness_DetectsWarningsAndReadyStates()
    {
        L.Use("en");
        var dir = Path.Combine(AppContext.BaseDirectory, "obj_ready_" + Guid.NewGuid().ToString("N"));
        var gameDir = Path.Combine(dir, "Skyrim");
        var backups = Path.Combine(dir, "backups");
        Directory.CreateDirectory(gameDir);
        try
        {
            var skyrim = Games.All.Single(g => g.Name == "Skyrim Special Edition");
            var missing = GameReadiness.Inspect(skyrim, gameDir, backups);
            Assert.Contains(missing, x => x.Tone == "Wait" && x.Text.Contains("versionlib-1-7-104-0.bin"));

            var bin = Path.Combine(gameDir, "Data", "SKSE", "Plugins");
            Directory.CreateDirectory(bin);
            File.WriteAllText(Path.Combine(bin, "versionlib-1-7-104-0.bin"), "ok");
            var ready = GameReadiness.Inspect(skyrim, gameDir, backups);
            Assert.Contains(ready, x => x.Tone == "Good" && x.Text.Contains("Address Library"));
            var er = Games.All.Single(g => g.Name == "Elden Ring");
            Assert.DoesNotContain(GameReadiness.Inspect(er, gameDir, backups), x => x.Tone == "Wait");
            var erDir = Path.Combine(dir, "EldenRing");
            Directory.CreateDirectory(Path.Combine(erDir, "Game"));
            File.WriteAllText(Path.Combine(erDir, "Game", "dinput8.dll"), "");
            File.WriteAllText(Path.Combine(erDir, "Game", "ERCheatMenu.log"), "");
            Assert.Contains(GameReadiness.Inspect(er, erDir, backups), x => x.Tone == "Wait" && x.Text.Contains("Elden Ring Cheat Menu"));
            var ds3 = Games.All.Single(g => g.Name == "Dark Souls III");
            var souls = GameReadiness.Inspect(ds3, gameDir, backups);
            Assert.Contains(souls, x => x.Text.Contains("Play starts the game offline"));
            Directory.CreateDirectory(Path.Combine(gameDir, "Game"));
            File.WriteAllText(Path.Combine(gameDir, "Game", "dinput8.dll"), "");
            File.WriteAllText(Path.Combine(gameDir, "Game", "DS3CheatMenu.log"), "");
            Assert.Contains(GameReadiness.Inspect(ds3, gameDir, backups),
                x => x.Tone == "Wait" && x.Text.Contains("DS3 Cheat Menu"));
            var sekiro = Games.All.Single(g => g.Name == "Sekiro");
            Assert.DoesNotContain(GameReadiness.Inspect(sekiro, gameDir, backups), x => x.Tone == "Wait");
            File.WriteAllText(Path.Combine(gameDir, "dinput8.dll"), "");
            File.WriteAllText(Path.Combine(gameDir, "SekiroCheatMenu.log"), "");
            Assert.Contains(GameReadiness.Inspect(sekiro, gameDir, backups),
                x => x.Tone == "Wait" && x.Text.Contains("Sekiro Cheat Menu"));
            var ds1 = Games.All.Single(g => g.Name == "Dark Souls Remastered");
            Assert.True(Connector.StartsOffline(ds1));
            Assert.DoesNotContain(GameReadiness.Inspect(ds1, gameDir, backups), x => x.Tone == "Wait"); // another game's dinput8.dll
            File.WriteAllText(Path.Combine(gameDir, "DS1CheatMenu.log"), "");
            Assert.Contains(GameReadiness.Inspect(ds1, gameDir, backups),
                x => x.Tone == "Wait" && x.Text.Contains("DS1 Cheat Menu"));
        }
        finally { Directory.Delete(dir, true); }
    }
}
