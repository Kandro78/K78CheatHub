using System.Diagnostics;
using Xunit;
using static BridgeTests;
using static HostTests;

// The Hades II module: its adapter with the Hades II Cheat Menu's own main.lua (a Hell2Modding plugin, run here with
// stand-ins for `rom`) on Hades II's lua52.dll (5.2.2, as the copy linked into Hades2.exe) against stubs of the game, and
// the PDB lookup the bridge uses on the real Hades2.exe (Lua linked in, symbols from the shipped Hades2.pdb).
[Trait("Category", "Integration")]
public class HadesIITests
{
    const string Ship = Steam + @"Hades II\Ship\";
    const string Lua52 = Ship + "lua52.dll";
    static string ModDir => Path.GetFullPath(Path.Combine(Root, "..", "Hades II CheatMenu"));

    static Run StartHadesII(string target = "hades2_target.lua") =>
        StartWith(Lua52, "5.2", "lua_pcallk", target, 3000, 0, lua =>
        {
            var src = Path.Combine(Root, "src", "Lua");
            foreach (var f in new[] { "init.lua", "json.lua", "host.lua" }) File.Copy(Path.Combine(src, f), Path.Combine(lua, f));
            File.Copy(Path.Combine(Root, "src", "Games", "HadesIILua", "adapter.lua"), Path.Combine(lua, "adapter.lua"));
            File.Copy(Path.Combine(Root, "src", "Games", "SupergiantLua", "rows.lua"), Path.Combine(lua, "rows.lua"));
            var mod = Directory.CreateDirectory(Path.Combine(lua, "mod")).FullName;
            File.Copy(Path.Combine(ModDir, "src", "main.lua"), Path.Combine(mod, "main.lua"));
            File.Copy(Path.Combine(ModDir, "data", "Hell2Modding-SJSON", "Text", "en", "HelpText.en.Kandro78-CheatMenu.sjson"),
                Path.Combine(mod, "en.sjson"));
        });

    [LuaFact(Lua52)]
    public void AdapterRows()
    {
        using var run = StartHadesII();
        using var c = new Client(run);
        var hello = c.Read("hello");
        Assert.Equal("Hades II", hello.GetProperty("Game").GetString());
        CheatTexts.Dump("Hades II", Trainer.Core.Protocol.Decode(hello.GetRawText()).Cheats!);
        var cheats = hello.GetProperty("Cheats").EnumerateArray().ToArray();
        // Melinoë 8, Night 6, Summon Boons 7 (3 gods + Hermes, Selene, Chaos, Hammer), Olympian Pool 3,
        // two resource tabs 2 + 2 (the pins tab has none), Unlocks 4.
        Assert.Equal(32, cheats.Length);
        Assert.Equal(0, Cheat(hello, "Melinoë/Invulnerable").GetProperty("Kind").GetInt32());
        Assert.Equal(0, Cheat(hello, "Melinoë/Slay in One Strike").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "Night/+10 Change of Fate").GetProperty("Kind").GetInt32());
        Assert.Equal(0, Cheat(hello, "Night/Boons Always Epic").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "Summon Boons/N:SpellDrop").GetProperty("Kind").GetInt32());
        Assert.Equal(0, Cheat(hello, "Olympian Pool/N:HeraUpgrade").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "N:InventoryScreen_SeedsTab/+100 of Every Resource").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "N:InventoryScreen_OreTab/N:MetaCurrency").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "Unlocks/Reveal All Incantations").GetProperty("Kind").GetInt32());
        Assert.Equal(cheats.Length, cheats.Select(x => x.GetProperty("Id").GetString()).Distinct().Count());
        Assert.Equal("Running", c.Read("paused").GetProperty("Text").GetString());

        c.Send("{\"Type\":\"set\",\"CheatId\":\"Melinoë/Invulnerable\",\"Value\":1}");
        Assert.True(WaitUntil(() => run.Lines().LastOrDefault(x => x.StartsWith("taken ")) == "taken 0"),
            "Invulnerable did not set DamageTakenMultiplier 0; bridge.log: " + run.BridgeLog);
        c.Send("{\"Type\":\"set\",\"CheatId\":\"Melinoë/Invulnerable\",\"Value\":0}");
        Assert.True(WaitUntil(() => run.Lines().LastOrDefault(x => x.StartsWith("taken ")) == "taken 1"),
            "off did not restore DamageTakenMultiplier; bridge.log: " + run.BridgeLog);

        c.Send("{\"Type\":\"action\",\"CheatId\":\"Night/+10 Change of Fate\",\"Value\":0}");
        Assert.Equal("+10 Change of Fate: done", c.Read("done").GetProperty("Text").GetString());
        Assert.True(WaitUntil(() => run.Lines().Contains("rerolls 10")), "stdout: " + string.Join(" | ", run.Lines().TakeLast(5)));

        // The mod's game-side handlers exist, its `rom` stand-in is gone again.
        Assert.Contains("mod loaded", run.Lines());
        Assert.DoesNotContain("rom leaked", run.Lines());
    }

    [LuaFact(Lua52)]
    public void ModAlreadyLoaded_NoSecondCopy()
    {
        using var run = StartHadesII("hades2_target_h2m.lua");
        using var c = new Client(run);
        Assert.True(WaitUntil(() => run.BridgeLog.Contains("Hell2Modding on")), "bridge.log: " + run.BridgeLog);
        Assert.DoesNotContain(run.Lines(), l => l.StartsWith("taken ") && l != "taken 1");
    }

    [LuaFact(Ship + "Hades2.exe")]
    public void Pdb_ResolvesLuaApiInExe()
    {
        var probe = Directory.GetFiles(Path.Combine(Root, @"tests\LuaTarget\out\x64"), "PdbProbe.exe").Single();
        using var p = Process.Start(new ProcessStartInfo(probe, $"\"{Ship}Hades2.exe\" 5.2 lua_pcallk") { RedirectStandardOutput = true, UseShellExecute = false })!;
        var output = p.StandardOutput.ReadToEnd().Trim();
        p.WaitForExit(30000);
        Assert.True(p.ExitCode == 0, "PdbProbe: " + output);
        // lua_pcallk sits at 0x140315680 with image base 0x140000000 (dumpbin /disasm with Hades2.pdb, 2026-11-18).
        Assert.Equal("ok lua_pcallk +315680", output);
    }
}
