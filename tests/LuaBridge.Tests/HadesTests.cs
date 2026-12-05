using System.Diagnostics;
using System.Text.Json;
using Xunit;
using static BridgeTests;
using static HostTests;

// The Hades module: its adapter with the Hades Cheat Menu's own main.lua on Hades' lua52.dll (5.2, as the game's static
// copy) against stubs of the game, the bridge's re-init when a game replaces its Lua state, and the PDB lookup the bridge
// uses on the real x64 engine (Lua linked into EngineWin64s.dll, symbols from the shipped EngineWin64s.pdb).
[Trait("Category", "Integration")]
public class HadesTests
{
    const string Engine = Steam + @"Hades\x64\EngineWin64s.dll";
    static string ModSrc => Path.GetFullPath(Path.Combine(Root, "..", "Hades CheatMenu", "src"));

    static Run StartHades(string target = "hades_target.lua") =>
        StartWith(Hades52, "5.2", "lua_pcallk", target, 3000, 0, lua =>
        {
            var src = Path.Combine(Root, "src", "Lua");
            foreach (var f in new[] { "init.lua", "json.lua", "host.lua" }) File.Copy(Path.Combine(src, f), Path.Combine(lua, f));
            File.Copy(Path.Combine(Root, "src", "Games", "HadesLua", "adapter.lua"), Path.Combine(lua, "adapter.lua"));
            File.Copy(Path.Combine(Root, "src", "Games", "SupergiantLua", "rows.lua"), Path.Combine(lua, "rows.lua"));
            var mod = Directory.CreateDirectory(Path.Combine(lua, "mod")).FullName;
            File.Copy(Path.Combine(ModSrc, "main.lua"), Path.Combine(mod, "main.lua"));
            File.Copy(Path.Combine(ModSrc, "Text", "en.sjson"), Path.Combine(mod, "en.sjson"));
        });

    static int? Last(Run run, string prefix)
    {
        var l = run.Lines().LastOrDefault(x => x.StartsWith(prefix));
        return l == null ? null : int.Parse(l[prefix.Length..]);
    }

    // True when the stubbed hero's health stays put for 300 ms (the mod's Damage wrapper blocks it).
    static bool HpFrozen(Run run)
    {
        var a = Last(run, "hp ");
        Thread.Sleep(300);
        return a != null && a == Last(run, "hp ");
    }

    [LuaFact(Hades52)]
    public void AdapterRows()
    {
        using var run = StartHades();
        using var c = new Client(run);
        var hello = c.Read("hello");
        Assert.Equal("Hades", hello.GetProperty("Game").GetString());
        CheatTexts.Dump("Hades", Trainer.Core.Protocol.Decode(hello.GetRawText()).Cheats!);
        var cheats = hello.GetProperty("Cheats").EnumerateArray().ToArray();
        // Zagreus 7, Escape 6, Summon Boons 11, Olympians 8, Resources 8 (All + 7; UISkins has no ResourceData), Unlocks 2.
        Assert.Equal(42, cheats.Length);
        Assert.Equal(0, Cheat(hello, "Zagreus/Invulnerable").GetProperty("Kind").GetInt32());
        Assert.Equal(0, Cheat(hello, "Zagreus/Fivefold Damage").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "Escape/+100 Obols").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "Summon Boons/N:WeaponUpgrade").GetProperty("Kind").GetInt32());
        Assert.Equal(0, Cheat(hello, "Olympians/N:ZeusUpgrade").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "Resources/N:GemDrop").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "Unlocks/Unlock All Infernal Arms").GetProperty("Kind").GetInt32());
        Assert.Equal(cheats.Length, cheats.Select(x => x.GetProperty("Id").GetString()).Distinct().Count());
        Assert.Equal("Running", c.Read("paused").GetProperty("Text").GetString());

        Assert.False(HpFrozen(run), "hp should fall before the toggle; stdout: " + string.Join(" | ", run.Lines().TakeLast(5)));
        c.Send("{\"Type\":\"set\",\"CheatId\":\"Zagreus/Invulnerable\",\"Value\":1}");
        Assert.True(WaitUntil(() => HpFrozen(run)), "Invulnerable did not stop damage; bridge.log: " + run.BridgeLog);
        c.Send("{\"Type\":\"set\",\"CheatId\":\"Zagreus/Invulnerable\",\"Value\":0}");
        Assert.True(WaitUntil(() => !HpFrozen(run)), "damage did not come back after off; bridge.log: " + run.BridgeLog);

        c.Send("{\"Type\":\"action\",\"CheatId\":\"Escape/+100 Obols\",\"Value\":0}");
        Assert.Equal("+100 Obols: done", c.Read("done").GetProperty("Text").GetString());
        Assert.True(WaitUntil(() => Last(run, "money ") == 100), "stdout: " + string.Join(" | ", run.Lines().TakeLast(5)));

        // The trainer's globals stay out of the game's save; the mod's R + C hook was never installed.
        Assert.Contains("ignored", run.Lines());
        Assert.DoesNotContain("codex wrapped", run.Lines());
    }

    // ready() never turns true (the game's scripts never all load): the trainer's globals are in SaveIgnores anyway.
    [LuaFact(Hades52)]
    public void NotReady_GlobalsStillIgnored()
    {
        using var run = StartWith(Hades52, "5.2", "lua_pcallk", "hades_target_partial.lua", 3000, 0, lua =>
        {
            var src = Path.Combine(Root, "src", "Lua");
            foreach (var f in new[] { "init.lua", "json.lua", "host.lua" }) File.Copy(Path.Combine(src, f), Path.Combine(lua, f));
            File.Copy(Path.Combine(Root, "src", "Games", "HadesLua", "adapter.lua"), Path.Combine(lua, "adapter.lua"));
            File.Copy(Path.Combine(Root, "src", "Games", "SupergiantLua", "rows.lua"), Path.Combine(lua, "rows.lua"));
        });
        Assert.True(WaitUntil(() => run.Lines().Contains("ignored"), 5000), "bridge.log: " + run.BridgeLog);
    }

    // The mod installed through ModImporter: refuse instead of wrapping Damage a second time.
    [LuaFact(Hades52)]
    public void ModInstalled_Refuses()
    {
        using var run = StartHades("hades_target_mod.lua");
        using var c = new Client(run);
        Assert.StartsWith("Not started: adapter: the Hades Cheat Menu is installed", c.Read("paused").GetProperty("Text").GetString());
    }

    [LuaFact(Hades52)]
    public void NewLuaState_SendsSecondHello()
    {
        using var run = StartWith(Hades52, "5.2", "lua_pcallk", "target_reset.lua", 3000, 0, lua =>
        {
            var src = Path.Combine(Root, "src", "Lua");
            foreach (var f in new[] { "init.lua", "json.lua", "host.lua" }) File.Copy(Path.Combine(src, f), Path.Combine(lua, f));
            File.Copy(Path.Combine(Scripts, "host_hello.lua"), Path.Combine(lua, "adapter.lua"));
        });
        using var c = new Client(run);
        c.Read("hello");
        Assert.True(WaitUntil(() => run.Lines().Contains("state reset")), "LuaTarget never reset its state");
        c.Read("hello");
        Assert.Contains("new Lua state", run.BridgeLog);
    }

    [LuaFact(Engine)]
    public void Pdb_ResolvesLuaApiInEngine()
    {
        var probe = Directory.GetFiles(Path.Combine(Root, @"tests\LuaTarget\out\x64"), "PdbProbe.exe").Single();
        using var p = Process.Start(new ProcessStartInfo(probe, $"\"{Engine}\" 5.2 lua_pcallk") { RedirectStandardOutput = true, UseShellExecute = false })!;
        var output = p.StandardOutput.ReadToEnd().Trim();
        p.WaitForExit(30000);
        Assert.True(p.ExitCode == 0, "PdbProbe: " + output);
        // lua_pcallk sits at 0x180378440 with image base 0x180000000 (dumpbin /disasm with the PDB, 2026-11-18).
        Assert.Equal("ok lua_pcallk +378440", output);
    }
}
