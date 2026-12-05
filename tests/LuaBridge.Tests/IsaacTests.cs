using Xunit;
using static BridgeTests;
using static HostTests;

// The Isaac module: its adapter with the Isaac Cheat Menu's own main.lua against stubs of the game's Lua API, on the game's
// own x86 Lua5.3.3r.dll through the real bridge (lua_pcallk and lua_gc hooked, as in bridge.txt).
[Trait("Category", "Integration")]
public class IsaacTests
{
    static string ModMain => Path.GetFullPath(Path.Combine(Root, "..", "cheatmenu", "main.lua"));

    static Run StartIsaac(string target = "isaac_target.lua") =>
        StartWith(Isaac53, "5.3", "lua_pcallk,lua_gc", target, 3000, 0, lua =>
        {
            var src = Path.Combine(Root, "src", "Lua");
            foreach (var f in new[] { "init.lua", "json.lua", "host.lua" }) File.Copy(Path.Combine(src, f), Path.Combine(lua, f));
            File.Copy(Path.Combine(Root, "src", "Games", "IsaacLua", "adapter.lua"), Path.Combine(lua, "adapter.lua"));
            var mod = Directory.CreateDirectory(Path.Combine(lua, "mod")).FullName;
            File.Copy(ModMain, Path.Combine(mod, "main.lua"));
        });

    static string[] Items(HostTests.Client c, string id)
    {
        c.Send("{\"Type\":\"list\",\"CheatId\":\"" + id + "\"}");
        return c.Read("list", m => m.GetProperty("CheatId").GetString() == id).GetProperty("Items").EnumerateArray().Select(x => x.GetString()!).ToArray();
    }

    static void Printed(Run run, string line) =>
        Assert.True(WaitUntil(() => run.Lines().Contains(line)), $"no '{line}'; stdout: " + string.Join(" | ", run.Lines().TakeLast(8)) + " bridge.log: " + run.BridgeLog);

    [LuaFact(Isaac53)]
    public void AdapterRows()
    {
        using var run = StartIsaac();
        using var c = new Client(run);
        var hello = c.Read("hello");
        Assert.Equal("The Binding of Isaac Rebirth", hello.GetProperty("Game").GetString());
        CheatTexts.Dump("The Binding of Isaac Rebirth", Trainer.Core.Protocol.Decode(hello.GetRawText()).Cheats!);
        var cheats = hello.GetProperty("Cheats").EnumerateArray().ToArray();
        // Player 1 list; Toggles 12; Stats 6 numbers + reset + Info; Health & pickups 14; Items 3 browse lists + 3 other
        // actions (pickers and their "selected" actions dropped); Inventory 1 list; Pills 1 browse list + 4 actions;
        // Room & floor 8 actions + teleport, floor, machine and chest lists; Story & routes 11 actions.
        Assert.Equal(1 + 12 + 8 + 14 + 6 + 1 + 5 + 12 + 11, cheats.Length);
        Assert.Equal(cheats.Length, cheats.Select(x => x.GetProperty("Id").GetString()).Distinct().Count());
        Assert.Equal(0, Cheat(hello, "Toggles/Infinite coins/bombs/keys").GetProperty("Kind").GetInt32());
        Assert.Equal(1, Cheat(hello, "Stats/Damage").GetProperty("Kind").GetInt32());
        Assert.Equal(4, Cheat(hello, "Stats/Info").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "Health & pickups/+10 coins").GetProperty("Kind").GetInt32());
        Assert.Equal(3, Cheat(hello, "Items/Browse items (search & filters)").GetProperty("Kind").GetInt32());
        Assert.Equal(new[] { "Give", "Spawn on pedestal" },
            Cheat(hello, "Items/Browse items (search & filters)").GetProperty("Verbs").EnumerateArray().Select(x => x.GetString()).ToArray());
        Assert.Equal(3, Cheat(hello, "Room & floor/Spawn chest").GetProperty("Kind").GetInt32());
        Assert.Equal("Mom's room", Cheat(hello, "Story & routes/Open Boss Rush door").GetProperty("Tip").GetString());
        Assert.Equal("Running", c.Read("paused").GetProperty("Text").GetString());

        // An action runs in the next update (the mod's later()) and its message comes back as done.
        c.Send("{\"Type\":\"action\",\"CheatId\":\"Health & pickups/+10 coins\",\"Value\":0}");
        Assert.Equal("+10 coins", c.Read("done").GetProperty("Text").GetString());
        Printed(run, "coins 30");

        c.Send("{\"Type\":\"action\",\"CheatId\":\"Room & floor/Restock shops\",\"Value\":0}");
        Assert.Equal("Shops restocked", c.Read("done").GetProperty("Text").GetString());
        Printed(run, "command restock");

        c.Send("{\"Type\":\"set\",\"CheatId\":\"Toggles/Infinite coins/bombs/keys\",\"Value\":1}");
        Printed(run, "coins 99");

        c.Send("{\"Type\":\"set\",\"CheatId\":\"Stats/Damage\",\"Value\":2}");
        Assert.True(WaitUntil(() => Items(c, "Stats/Info")[0].StartsWith("Damage: < +2.00 >")), "stats: " + string.Join(" | ", Items(c, "Stats/Info")));

        Assert.Equal(new[] { "3\tSpoon Bender  (Q3)", "2\tThe Inner Eye  (Q2)", "1\tThe Sad Onion  (Q1)" },
            Items(c, "Items/Browse items (search & filters)"));
        c.Send("{\"Type\":\"action\",\"CheatId\":\"Items/Browse items (search & filters)\",\"Value\":0,\"Key\":\"3\"}");
        Assert.Equal("Gave Spoon Bender", c.Read("done").GetProperty("Text").GetString());
        Printed(run, "collectible 3");

        // Sorted by name as in the mod; key "<n>:<name>".
        Assert.Equal(new[] { "1:Spoon Bender\tSpoon Bender", "2:The Sad Onion\tThe Sad Onion" }, Items(c, "Inventory/Inventory"));
        c.Send("{\"Type\":\"action\",\"CheatId\":\"Inventory/Inventory\",\"Value\":0,\"Key\":\"2:The Sad Onion\"}");
        Assert.Equal("Removed The Sad Onion", c.Read("done").GetProperty("Text").GetString());
        Printed(run, "removed 1");
        Assert.Contains("1c\tDownpour I", Items(c, "Room & floor/Go to floor"));
        c.Send("{\"Type\":\"action\",\"CheatId\":\"Room & floor/Go to floor\",\"Value\":0,\"Key\":\"4c\"}");
        Printed(run, "command stage 4c");
        Assert.Equal("1\tStarting room", Items(c, "Room & floor/Teleport to")[0]);
        Assert.Equal("1\tDonation machine", Items(c, "Room & floor/Spawn machine")[0]);
        Assert.Equal(new[] { "1\tIsaac" }, Items(c, "Player/Player"));

        // Nothing reaches the game's mod list or the mod's save file; the menu's input and render callbacks are left out
        // (the one render callback is the trainer's own).
        var lines = run.Lines();
        Assert.DoesNotContain(lines, l => l.StartsWith("Isaac.RegisterMod") || l.StartsWith("Isaac.SaveModData") || l.StartsWith("Isaac.LoadModData") || l.StartsWith("Isaac.HasModData"));
        Assert.DoesNotContain(lines, l => l.StartsWith("callback 13 "));
        Assert.Single(lines, l => l.StartsWith("callback 2 "));
        Assert.Contains(lines, l => l.StartsWith("callback 8 0 Cheat Menu"));
    }

    // "Lua is resetting!": the new state's first frame comes before the game's scripts have defined anything; the trainer
    // must wait for them and serve the new state (a fresh hello), not break on a missing global.
    [LuaFact(Isaac53)]
    public void StateReset_HelloAgain()
    {
        using var run = StartIsaac("isaac_target_reset.lua");
        using var c = new Client(run);
        c.Read("hello");
        Assert.True(WaitUntil(() => run.Lines().Contains("state reset")), "LuaTarget never reset its state");
        Assert.Equal(70, c.Read("hello").GetProperty("Cheats").GetArrayLength());
        Assert.Contains("new Lua state", run.BridgeLog);
        Assert.DoesNotContain("init.lua:", run.BridgeLog);
    }

    [LuaFact(Isaac53)]
    public void ModOn_NoSecondCopy()
    {
        using var run = StartIsaac("isaac_target_mod.lua");
        Assert.True(WaitUntil(() => run.BridgeLog.Contains("Cheat Menu mod is on")), "bridge.log: " + run.BridgeLog);
        Assert.DoesNotContain(run.Lines(), l => l.StartsWith("callback "));
    }
}
