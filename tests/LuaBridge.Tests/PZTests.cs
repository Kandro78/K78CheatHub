using Xunit;
using static BridgeTests;
using static HostTests;

// The PZ adapter with the Project Zomboid Cheat Menu's own files (Core, Actions, SecondChance, Loops; no UI.lua or
// PZCheatMenu_Main.lua) against stubs of the game's Lua globals. The game runs Kahlua (Lua 5.1 syntax, no `next`); offline
// this runs on Isaac's x86 LuaJIT lua51.dll with `next` removed by the target script.
[Trait("Category", "Integration")]
public class PZTests
{
    static string MenuDir => Path.GetFullPath(Path.Combine(Root, "..", "Project Zomboid CheatMenu", "mod", "PZCheatMenu", "42",
        "media", "lua", "client", "PZCheatMenu"));
    static readonly string[] MenuFiles = { "Core.lua", "Actions.lua", "SecondChance.lua", "Loops.lua" };

    // The layout Task 4 copies into games\Project Zomboid\: lua\ (init, json, host, adapter) and lua\PZCheatMenu\ (the four files).
    static Run StartPZ(string target = "pz_target.lua") =>
        StartWith(Isaac51, "5.1", "lua_pcall", target, 3000, 0, lua =>
        {
            var src = Path.Combine(Root, "src", "Lua");
            foreach (var f in new[] { "init.lua", "json.lua", "host.lua" }) File.Copy(Path.Combine(src, f), Path.Combine(lua, f));
            File.Copy(Path.Combine(Root, "src", "Games", "PZLua", "adapter.lua"), Path.Combine(lua, "adapter.lua"));
            var menu = Directory.CreateDirectory(Path.Combine(lua, "PZCheatMenu")).FullName;
            foreach (var f in MenuFiles) File.Copy(Path.Combine(MenuDir, f), Path.Combine(menu, f));
        });

    // The menu's tabs and controls (UI.lua build*), in order; All Cheats Off dropped (see the adapter).
    static readonly string[] Expected =
    {
        "god", "invisible", "carry", "endurance", "fastWalk", "noHunger", "noThirst", "noFatigue", "noBoredom", "noStress",
        "noPanic", "noPain", "noSickness", "noDrunk", "noWet", "comfyTemp", "heal", "weight", "skills", "maxSkills", "traits",
        "spawnItem", "repairHeld", "refillHeld", "durability", "ammo", "freshFood", "kit",
        "setTime", "skipDays", "season", "gameSpeed", "weather", "power", "water", "carKey", "debugMenu",
        "noAttack", "freeze", "oneHit", "clearZombies", "horde", "hordeSpot",
        "mapTeleport", "teleportSpot", "revealMap", "saveWaypoint", "waypoints",
        "repairVehicle", "refuel", "mechanics", "vehGod", "vehFuel", "spawnVehicle",
        "build", "instant", "recipes",
        "snapshots", "takeSnapshot", "autoSnap", "slots", "intercept", "revive",
    };

    [LuaFact(Isaac51)]
    public void PZ_RowsCoverMenu()
    {
        using var run = StartPZ();
        using var c = new Client(run);
        // The hello is a JSON object: encoding it needs `next`, which the target removed (Kahlua has none).
        var hello = c.Read("hello");
        Assert.Equal("Project Zomboid", hello.GetProperty("Game").GetString());
        CheatTexts.Dump("Project Zomboid", Trainer.Core.Protocol.Decode(hello.GetRawText()).Cheats!);
        Assert.Equal("42.22.2", hello.GetProperty("Version").GetString());
        var ids = hello.GetProperty("Cheats").EnumerateArray().Select(x => x.GetProperty("Id").GetString()).ToArray();
        Assert.Equal(Expected.Select(e => "pz." + e), ids);
        Assert.Equal(0, Cheat(hello, "pz.god").GetProperty("Kind").GetInt32());
        Assert.Equal(1, Cheat(hello, "pz.fastWalk").GetProperty("Kind").GetInt32());
        Assert.Equal(2, Cheat(hello, "pz.heal").GetProperty("Kind").GetInt32());
        Assert.Equal(3, Cheat(hello, "pz.spawnItem").GetProperty("Kind").GetInt32());
        Assert.Equal("Player", Cheat(hello, "pz.god").GetProperty("Group").GetString());
        Assert.Equal("Second Chance", Cheat(hello, "pz.revive").GetProperty("Group").GetString());
        Assert.Equal("Running", c.Read("paused").GetProperty("Text").GetString());
    }

    [LuaFact(Isaac51)]
    public void PZ_Toggle_CallsSetToggle()
    {
        using var run = StartPZ();
        using var c = new Client(run);
        c.Read("hello");
        c.Send("{\"Type\":\"set\",\"CheatId\":\"pz.god\",\"Value\":1}");
        Assert.True(WaitUntil(() => run.Lines().Contains("setGodMod true")), "stdout: " + string.Join(" | ", run.Lines().TakeLast(5)) + " bridge.log: " + run.BridgeLog);
        c.Send("{\"Type\":\"set\",\"CheatId\":\"pz.god\",\"Value\":0}");
        Assert.True(WaitUntil(() => run.Lines().Contains("setGodMod false")), "stdout: " + string.Join(" | ", run.Lines().TakeLast(5)));
    }

    [LuaFact(Isaac51)]
    public void PZ_SpawnItem_CallsSpawn()
    {
        using var run = StartPZ();
        using var c = new Client(run);
        c.Read("hello");
        c.Read("paused");
        c.Send("{\"Type\":\"action\",\"CheatId\":\"pz.spawnItem\",\"Value\":0,\"Text\":\"qty=2\",\"Key\":\"Base.Axe\"}");
        Assert.Equal("Spawn Items: done", c.Read("done").GetProperty("Text").GetString());
        Assert.Equal(2, run.Lines().Count(l => l == "additem Base.Axe"));
    }

    [LuaFact(Isaac51)]
    public void PZ_MainMenu_ActionGivesNotRunning()
    {
        using var run = StartPZ("pz_target_menu.lua");
        using var c = new Client(run);
        c.Read("hello");
        Assert.Equal("TitleScreen", c.Read("paused").GetProperty("Text").GetString());
        c.Send("{\"Type\":\"action\",\"CheatId\":\"pz.heal\",\"Value\":0}");
        Assert.Equal("load a save first", c.Read("error").GetProperty("Text").GetString());
    }

    [LuaFact(Isaac51)]
    public void PZ_Client_RefusesRows()
    {
        using var run = StartPZ("pz_target_mp.lua");
        using var c = new Client(run);
        c.Read("hello");
        Assert.Equal("Multiplayer", c.Read("paused").GetProperty("Text").GetString());
        c.Send("{\"Type\":\"set\",\"CheatId\":\"pz.god\",\"Value\":1}");
        c.Send("{\"Type\":\"action\",\"CheatId\":\"pz.heal\",\"Value\":0}");
        c.Read("error");
        Thread.Sleep(300);
        Assert.DoesNotContain(run.Lines(), l => l.StartsWith("setGodMod"));
        Assert.DoesNotContain(run.Lines(), l => l.StartsWith("event ")); // the menu's files were never run
    }

    [LuaFact(Isaac51)]
    public void PZ_LoadsWithoutUI()
    {
        using var run = StartPZ();
        using var c = new Client(run);
        c.Read("hello");
        c.Read("paused");
        c.Send("{\"Type\":\"list\",\"CheatId\":\"pz.skills\"}"); // the first list (or apply, action) loads the menu's files
        c.Read("list");
        Assert.True(WaitUntil(() => run.Lines().Contains("event OnPlayerUpdate")), "stdout: " + string.Join(" | ", run.Lines().TakeLast(5)) + " bridge.log: " + run.BridgeLog);
        var lines = run.Lines();
        // Loops and SecondChance registered their game events (the game fires them; nothing to drive from the host).
        foreach (var e in new[] { "OnCreatePlayer", "EveryHours", "OnHitZombie", "OnPlayerDeath", "OnPlayerGetDamage", "OnDeadBodySpawn" })
            Assert.Contains("event " + e, lines);
        // The menu's own requires never reach the game's require (it can't find the trainer's folder); vanilla ones do.
        Assert.DoesNotContain(lines, l => l.StartsWith("require PZCheatMenu/"));
        Assert.Contains("require ISUI/Maps/ISWorldMap", lines);
        Assert.DoesNotContain("load:", run.BridgeLog);
        Assert.False(File.Exists(Path.Combine(run.BridgeDir, "lua", "PZCheatMenu", "UI.lua")));
    }

    // Runs one of pz_target.lua's commands in the game's frame (lua\cmd.txt) and waits for its answer.
    static void Cmd(Run run, string name)
    {
        var before = run.Lines().Count(l => l == "cmd " + name + " done");
        File.WriteAllText(Path.Combine(run.BridgeDir, "lua", "cmd.txt"), name);
        Assert.True(WaitUntil(() => run.Lines().Count(l => l == "cmd " + name + " done") > before), "cmd " + name + "; bridge.log: " + run.BridgeLog);
    }

    static string Dump(Run run, string prefix)
    {
        Cmd(run, "dump");
        return run.Lines().Last(l => l.StartsWith(prefix + " "));
    }

    // A command that answers with one "<name> ..." line.
    static string Ask(Run run, string name)
    {
        Cmd(run, name);
        return run.Lines().Last(l => l.StartsWith(name + " "));
    }

    // The host has entered the world (and read every row) once its last state is Running.
    static void WaitWorld(Run run) =>
        Assert.True(WaitUntil(() => Ask(run, "hoststate") == "hoststate Running"), "host never ran; bridge.log: " + run.BridgeLog);

    // The jar stays in the game after Disconnect and serves every later world: with no app connected, entering a world must
    // neither run the menu's files nor create the save's PZCheatMenu ModData (it lands in global_mod_data.bin).
    [LuaFact(Isaac51)]
    public void PZ_NoApp_WorldStaysUntouched()
    {
        using var run = StartPZ();
        WaitWorld(run);
        Thread.Sleep(300);
        Assert.Equal("hasdata false", Ask(run, "hasdata"));
        Assert.DoesNotContain(run.Lines(), l => l.StartsWith("event ")); // the menu's files never ran
    }

    // A save with toggles stored on (the mod used earlier, or a crash with the trainer): with no app nothing is re-applied;
    // with the app connected the row shows on and is applied, so a disconnect then switches it off (the recovery).
    [LuaFact(Isaac51)]
    public void PZ_StoredToggles_AppliedOnlyWithApp()
    {
        using var run = StartPZ("pz_target_stored.lua");
        WaitWorld(run);
        Thread.Sleep(300);
        Assert.DoesNotContain(run.Lines(), l => l.StartsWith("setGodMod") || l.StartsWith("event "));
        using var c = new Client(run);
        c.Read("hello");
        Assert.True(WaitUntil(() => run.Lines().Contains("setGodMod true")), "stored toggle not applied with the app; bridge.log: " + run.BridgeLog);
    }

    // The PZ Cheat Menu mod itself loaded: refuse instead of driving the mod's own table and ModData beside its F8 window.
    [LuaFact(Isaac51)]
    public void PZ_ModLoaded_Refuses()
    {
        using var run = StartPZ("pz_target_mod.lua");
        using var c = new Client(run);
        c.Read("hello");
        c.Send("{\"Type\":\"set\",\"CheatId\":\"pz.god\",\"Value\":1}");
        Assert.Contains("PZ Cheat Menu mod", c.Read("error").GetProperty("Text").GetString());
        Thread.Sleep(300);
        Assert.DoesNotContain(run.Lines(), l => l.StartsWith("setGodMod") || l.StartsWith("event "));
    }

    // An automatic snapshot at the slot limit drops the oldest and shifts every position; Delete must still hit the one picked.
    [LuaFact(Isaac51)]
    public void PZ_Snapshots_KeyedBySnapshot()
    {
        using var run = StartPZ();
        using var c = new Client(run);
        c.Read("hello");
        c.Read("paused");
        Cmd(run, "snaps");
        c.Send("{\"Type\":\"list\",\"CheatId\":\"pz.snapshots\"}");
        var entries = c.Read("list").GetProperty("Items").EnumerateArray().Select(x => x.GetString()!).ToArray();
        Assert.Equal(3, entries.Length); // newest first: C, B, A
        var keyB = entries.Single(e => e.Split('	')[1].StartsWith("B ")).Split('	')[0];
        Cmd(run, "autosnap"); // A dropped, D added: B, C, D
        c.Send("{\"Type\":\"action\",\"CheatId\":\"pz.snapshots\",\"Value\":1,\"Key\":\"" + keyB + "\"}");
        c.Read("done");
        Assert.Equal("snapshots C,D", Dump(run, "snapshots"));
    }

    // A waypoint deleted elsewhere shifts every later position; Delete must still hit the one picked.
    [LuaFact(Isaac51)]
    public void PZ_Waypoints_KeyedByWaypoint()
    {
        using var run = StartPZ();
        using var c = new Client(run);
        c.Read("hello");
        c.Read("paused");
        Cmd(run, "wps");
        c.Send("{\"Type\":\"list\",\"CheatId\":\"pz.waypoints\"}");
        var entries = c.Read("list").GetProperty("Items").EnumerateArray().Select(x => x.GetString()!).ToArray();
        var keyB = entries.Single(e => e.Split('	')[1].StartsWith("B ")).Split('	')[0];
        Cmd(run, "dropwp"); // A gone: B, C
        c.Send("{\"Type\":\"action\",\"CheatId\":\"pz.waypoints\",\"Value\":1,\"Key\":\"" + keyB + "\"}");
        c.Read("done");
        Assert.Equal("waypoints C", Dump(run, "waypoints"));
    }

    // On disconnect the setting rows undo only what this session changed: the save's own power setting (already never
    // shuts off) and the menu's default-on revive button stay; water, switched on here, goes back.
    [LuaFact(Isaac51)]
    public void PZ_SettingRows_UndoOnlyOwnChanges()
    {
        using var run = StartPZ();
        var c = new Client(run);
        var hello = c.Read("hello");
        c.Read("paused");
        c.Send("{\"Type\":\"set\",\"CheatId\":\"pz.water\",\"Value\":1}");
        Assert.True(WaitUntil(() => Dump(run, "elec") == "elec 2147483647 water 2147483647"), "water not switched on");
        c.Dispose();
        Assert.True(WaitUntil(() => Dump(run, "elec").EndsWith("water 14")), "water not switched back; " + Dump(run, "elec"));
        Assert.Equal("elec 2147483647 water 14", Dump(run, "elec"));
        Assert.Equal("revive true", Dump(run, "revive"));
    }

    // Ruling R3: quitting the world switches off what the trainer applied before the game saves, so God Mode etc. don't
    // stay in a save later played without it. Core.quit is wrapped through the class metatables.
    [LuaFact(Isaac51)]
    public void PZ_Quit_SwitchesTogglesOffBeforeSave()
    {
        using var run = StartPZ();
        using var c = new Client(run);
        c.Read("hello");
        c.Send("{\"Type\":\"set\",\"CheatId\":\"pz.god\",\"Value\":1}");
        Assert.True(WaitUntil(() => run.Lines().Contains("setGodMod true")), "bridge.log: " + run.BridgeLog);
        Cmd(run, "quit");
        Thread.Sleep(300);
        var lines = run.Lines().ToList();
        var quit = lines.IndexOf("core quit");
        Assert.True(quit >= 0);
        Assert.Equal("setGodMod false", lines.Take(quit).Last(l => l.StartsWith("setGodMod")));
        Assert.DoesNotContain("setGodMod true", lines.Skip(quit));
    }
}
