using Xunit;
using static BridgeTests;
using static HostTests;

// The TWW3 module: its adapter with the TWW3 Cheat Menu's own script files against stubs of a campaign script
// environment. The game exports PUC Lua 5.1 from Warhammer3.exe (x64); offline this runs on Isaac's x86 lua51.dll, which
// is LuaJIT 2.1 (same 5.1 API, setfenv/getfenv and debug.getupvalue): a cross-version check, not the game's own Lua.
[Trait("Category", "Integration")]
public class TWW3Tests
{
    static string ModDir => Path.GetFullPath(Path.Combine(Root, "..", "TWW3 CheatMenu", "src", "pack", "script", "_lib", "mod"));

    // The generated item file of the mod's build, cut down: two items, one Regiment of Renown, one resource with a factor.
    const string Items = "kcm_items = { {\"anc_axe\", \"weapon\"}, {\"anc_banner\", \"banner\"} }\n" +
        "kcm_resources = { [\"wh3_main_kho_skulls\"] = \"other\" }\nkcm_ror = { \"ror_unit\" }\n" +
        "kcm_units = { kho = { \"ror_unit\" } }\nkcm_unit_races = { kho = \"wh3_main_sc_kho_khorne\" }\n";

    static Run StartTWW3(string target = "tww3_target.lua") =>
        StartWith(Isaac51, "5.1", "lua_pcall", target, 3000, 0, lua =>
        {
            var src = Path.Combine(Root, "src", "Lua");
            foreach (var f in new[] { "init.lua", "json.lua", "host.lua" }) File.Copy(Path.Combine(src, f), Path.Combine(lua, f));
            File.Copy(Path.Combine(Root, "src", "Games", "TWW3Lua", "adapter.lua"), Path.Combine(lua, "adapter.lua"));
            var mod = Directory.CreateDirectory(Path.Combine(lua, "mod")).FullName;
            foreach (var f in Directory.GetFiles(ModDir, "*.lua")) File.Copy(f, Path.Combine(mod, Path.GetFileName(f)));
            File.WriteAllText(Path.Combine(mod, "kandro_cheat_menu_items.lua"), Items);
        });

    [LuaFact(Isaac51)]
    public void AdapterRows()
    {
        using var run = StartTWW3();
        using var c = new Client(run);
        var hello = c.Read("hello");
        Assert.Equal("Total War WARHAMMER III", hello.GetProperty("Game").GetString());
        CheatTexts.Dump("Total War WARHAMMER III", Trainer.Core.Protocol.Decode(hello.GetRawText()).Cheats!); // campaign mode only
        var cheats = hello.GetProperty("Cheats").EnumerateArray().ToArray();
        // Faction 10, Toggles 9, Resources 1 (the unnamed one hidden), Character 6, Settlement 5, Items 1 list,
        // Diplomacy 5, Battle (setup) 4 + 2, Debug 1 (log switch, console, resources dump and reset dropped), plus an Info
        // row in each tab but Debug (8).
        // +3: the mod's Renown tab (1.0.3): Info, the All races switch, the regiments list; +2: its Units tab (1.0.7): Info
        // and one list of every race's units (the production buttons need a selected settlement, so none at start)
        // +2: Character tab teleport buttons (1.0.8): to the selected settlement, to the screen centre
        // +9 (1.0.15): Win every auto-resolve; -1 rank, Experience gain -50%/+50%, Normal experience gain;
        // Destroy settlement; Destroy faction, Improve/Worsen relations
        // +62 (2.0.0): Balance tab (Info, Presets list, Reset balance, 44 number sliders = 47); Faction +2 (Recover wounded,
        // Upgrade & repair all buildings); Toggles +2 (Immune to attrition, Free & sure hero actions); Character +1 (Wound);
        // Settlement +3 (Upgrade & repair all slots, +5 population surplus, Force rebellion); Units +1 (Heroes list);
        // Diplomacy +5 (NAP, Trade, Access, Defensive alliance, Break all treaties); Battle +1 (Perfect vigour).
        // +1 (2.0.1): Character "Heroes in army +10 rank"
        Assert.Equal(131, cheats.Length);
        Assert.Equal(3, Cheat(hello, "Units/Units").GetProperty("Kind").GetInt32());
        Assert.Equal(3, Cheat(hello, "Units/Heroes").GetProperty("Kind").GetInt32());
        Assert.Equal(3, Cheat(hello, "Balance/Presets").GetProperty("Kind").GetInt32());
        Assert.Equal(1, Cheat(hello, "Balance/Building income").GetProperty("Kind").GetInt32());
        Assert.Equal(0, Cheat(hello, "Renown/All races").GetProperty("Kind").GetInt32());
        Assert.Equal(3, Cheat(hello, "Renown/Renown").GetProperty("Kind").GetInt32());
        Assert.Equal(cheats.Length, cheats.Select(x => x.GetProperty("Id").GetString()).Distinct().Count());
        Assert.Equal(2, Cheat(hello, "Faction/+10,000 gold").GetProperty("Kind").GetInt32());
        Assert.Equal(0, Cheat(hello, "Toggles/Infinite gold").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "Resources/Skulls  +100").GetProperty("Kind").GetInt32());
        Assert.Equal(3, Cheat(hello, "Items/Items").GetProperty("Kind").GetInt32());
        Assert.Equal(0, Cheat(hello, "Battle/God mode (your units)").GetProperty("Kind").GetInt32());
        Assert.Equal(0, Cheat(hello, "Battle/Faster units in battle").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "Debug/Log selection info").GetProperty("Kind").GetInt32());
        Assert.Equal("Running", c.Read("paused").GetProperty("Text").GetString());
        Assert.Equal(4, Cheat(hello, "Faction/Info").GetProperty("Kind").GetInt32());

        // The tab's info line, read when asked (the treasury after the start).
        c.Read("state");
        c.Send("{\"Type\":\"list\",\"CheatId\":\"Faction/Info\"}");
        Assert.EndsWith("Treasury: 5000", c.Read("list").GetProperty("Items")[0].GetString());

        // The faction interface the rows were built with is stale by now (the stub raises): the press must ask again.
        c.Send("{\"Type\":\"action\",\"CheatId\":\"Faction/+10,000 gold\",\"Value\":0}");
        Assert.Equal("+10,000 gold: done", c.Read("done").GetProperty("Text").GetString());
        c.Read("state");
        Assert.True(WaitUntil(() => run.Lines().Contains("treasury 15000")), "stdout: " + string.Join(" | ", run.Lines().TakeLast(5)));

        c.Send("{\"Type\":\"set\",\"CheatId\":\"Toggles/Infinite gold\",\"Value\":1}");
        c.Read("state");
        Assert.True(WaitUntil(() => run.Lines().Contains("treasury 100000")), "Infinite gold did not top up; bridge.log: " + run.BridgeLog);

        c.Send("{\"Type\":\"set\",\"CheatId\":\"Toggles/One-turn construction\",\"Value\":1}");
        c.Read("state");
        Assert.True(WaitUntil(() => run.Lines().Contains("bundle wh2_dlc14_bundle_dust_cooldown_dummy")),
            "Bundle key was not remapped to vanilla; stdout: " + string.Join(" | ", run.Lines().TakeLast(5)));

        c.Send("{\"Type\":\"set\",\"CheatId\":\"Balance/Building income\",\"Value\":-25}");
        var balState = c.Read("state", m => Cheat(m, "Balance/Building income").GetProperty("Value").GetDouble() == -25);
        Assert.Equal(-25, Cheat(balState, "Balance/Building income").GetProperty("Value").GetDouble());

        c.Send("{\"Type\":\"action\",\"CheatId\":\"Character/Restore movement\",\"Value\":0}");
        Assert.Equal("Select a character on the campaign map first.", c.Read("error").GetProperty("Text").GetString());

        c.Send("{\"Type\":\"list\",\"CheatId\":\"Items/Items\"}");
        var items = c.Read("list").GetProperty("Items").EnumerateArray().Select(x => x.GetString()).ToArray();
        Assert.Equal(new[] { "banner:1\tBänner  (Banners)", "weapon:1\tAxe of Khorne  (Weapons)" }, items);
        // Regiments of Renown: the stub's race has no list of its own, so all of them, as in the mod.
        c.Send("{\"Type\":\"list\",\"CheatId\":\"Renown/Renown\"}");
        Assert.Equal(new[] { "Bloodcrushers\tBloodcrushers" }, c.Read("list").GetProperty("Items").EnumerateArray().Select(x => x.GetString()).ToArray());
        // Units: one list over the races, key "<race code>:<index>", the race in brackets.
        c.Send("{\"Type\":\"list\",\"CheatId\":\"Units/Units\"}");
        var units = c.Read("list").GetProperty("Items").EnumerateArray().Select(x => x.GetString()).ToArray();
        Assert.Single(units);
        Assert.StartsWith("kho:1\tBloodcrushers  (", units[0]);
        c.Send("{\"Type\":\"action\",\"CheatId\":\"Items/Items\",\"Value\":0,\"Key\":\"weapon:1\"}");
        Assert.True(WaitUntil(() => run.Lines().Contains("ancillary anc_axe")), "stdout: " + string.Join(" | ", run.Lines().TakeLast(5)));

        // No file access, the menu's listeners left out, the mod's game listeners in, a real timer for frames, globals
        // in the environment, not in the shared table.
        var lines = run.Lines();
        Assert.DoesNotContain(lines, l => l.StartsWith("io.open"));
        Assert.Contains("timer trainer_tick 100", lines);
        var listeners = lines.Single(l => l.StartsWith("listeners "));
        Assert.Contains("kcm_char_sel", listeners);
        Assert.Contains("kcm_turn", listeners);
        Assert.DoesNotContain("kcm_shortcut", listeners);
        Assert.DoesNotContain("kcm_click", listeners);
        Assert.DoesNotContain("leaked into _G", lines);
    }

    [LuaFact(Isaac51)]
    public void Multiplayer_RowsRefused()
    {
        using var run = StartTWW3("tww3_target_mp.lua");
        using var c = new Client(run);
        c.Read("hello");
        Assert.Equal("Multiplayer", c.Read("paused").GetProperty("Text").GetString());
        c.Send("{\"Type\":\"action\",\"CheatId\":\"Faction/+10,000 gold\",\"Value\":0}");
        c.Read("error");
        Assert.DoesNotContain(run.Lines(), l => l.StartsWith("treasury "));
    }

    [LuaFact(Isaac51)]
    public void ModPackOn_NoSecondCopy()
    {
        using var run = StartTWW3("tww3_target_pack.lua");
        // The app gets the reason as its status line, not only bridge.log (it showed "Connected" and no rows, 2026-11-20),
        // also when it connects after the refusal, and again on a later connect.
        Assert.True(WaitUntil(() => run.BridgeLog.Contains("Cheat Menu pack is on")), "bridge.log: " + run.BridgeLog);
        using (var c = new Client(run))
            Assert.StartsWith("Not started: adapter: the Cheat Menu pack is on", c.Read("paused").GetProperty("Text").GetString());
        using var c2 = new Client(run);
        Assert.StartsWith("Not started: adapter: the Cheat Menu pack is on", c2.Read("paused").GetProperty("Text").GetString());
    }

    [LuaFact(Isaac51)]
    public void Frontend_BattleSetupRowsWork()
    {
        using var run = StartTWW3("tww3_target_frontend.lua");
        using var c = new Client(run);
        var hello = c.Read("hello");
        Assert.Equal("Running", c.Read("paused").GetProperty("Text").GetString());
        Assert.Equal(6, hello.GetProperty("Cheats").GetArrayLength());
        c.Send("{\"Type\":\"set\",\"CheatId\":\"Battle/God mode (your units)\",\"Value\":1}");
        var state = c.Read("state", m => Cheat(m, "Battle/God mode (your units)").GetProperty("Value").GetDouble() == 1);
        Assert.Equal(1, Cheat(state, "Battle/God mode (your units)").GetProperty("Value").GetDouble());
    }

    [LuaFact(Isaac51)]
    public void Reload_PreservesBalanceAndToggles()
    {
        using var run = StartTWW3("tww3_target_reload.lua");
        using var c = new Client(run);
        var hello = c.Read("hello");
        Assert.Equal("Running", c.Read("paused").GetProperty("Text").GetString());
        Assert.Equal(1, Cheat(hello, "Toggles/One-turn construction").GetProperty("Default").GetDouble());
        var state = c.Read("state");
        Assert.Equal(-25, Cheat(state, "Balance/Building income").GetProperty("Value").GetDouble());
        Assert.Equal(1, Cheat(state, "Toggles/One-turn construction").GetProperty("Value").GetDouble());
        Assert.True(WaitUntil(() => run.Lines().Contains("bundle wh2_dlc14_bundle_dust_cooldown_dummy")),
            "Bundle not reapplied on reload; stdout: " + string.Join(" | ", run.Lines().TakeLast(5)));
    }
}
