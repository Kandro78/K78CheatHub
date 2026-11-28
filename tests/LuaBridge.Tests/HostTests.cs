using System.Text.Json;
using Xunit;
using static BridgeTests;

// src\Lua (init.lua, json.lua, host.lua) with a stub adapter, on LuaTarget through the real bridge; the test plays the app.
// The stub adapters log "[apply]", "[off]" and "[tick]" to bridge.log, which is how the tests see the game side.
[Trait("Category", "Integration")]
public class HostTests
{
    static Run StartHost(string dll, string version, string hook, string adapter, string target = "target.lua") =>
        StartWith(dll, version, hook, target, 3000, 0, lua =>
        {
            var src = Path.Combine(Root, "src", "Lua");
            foreach (var f in new[] { "init.lua", "json.lua", "host.lua" }) File.Copy(Path.Combine(src, f), Path.Combine(lua, f));
            File.Copy(Path.Combine(Scripts, adapter), Path.Combine(lua, "adapter.lua"));
        });

    internal sealed class Client : IDisposable
    {
        readonly Run run; readonly System.IO.Pipes.NamedPipeClientStream pipe; readonly StreamReader reader; readonly StreamWriter writer;
        public Client(Run run) { this.run = run; (pipe, reader, writer) = Connect(run); }
        public void Send(string json) => writer.WriteLine(json);
        // Reads until a message of this type (and for which ok holds) arrives.
        public JsonElement Read(string type, Func<JsonElement, bool>? ok = null)
        {
            for (int i = 0; i < 100; i++)
            {
                var line = ReadLine(reader);
                Assert.True(line != null, $"no '{type}' message; bridge.log: {run.BridgeLog}");
                var doc = JsonDocument.Parse(line!).RootElement;
                if (doc.GetProperty("Type").GetString() == type && (ok == null || ok(doc))) return doc;
            }
            throw new Xunit.Sdk.XunitException("too many messages before " + type);
        }
        public void Dispose() => pipe.Dispose();
    }

    internal static int Count(Run run, string tag) => run.BridgeLog.Split('\n').Count(l => l.Contains(tag));

    internal static JsonElement Cheat(JsonElement msg, string id) =>
        msg.GetProperty("Cheats").EnumerateArray().First(c => c.GetProperty("Id").GetString() == id);

    static void Hello(string dll, string version, string hook)
    {
        using var run = StartHost(dll, version, hook, "host_hello.lua");
        using var c = new Client(run);
        var hello = c.Read("hello");
        Assert.Equal("StubGame", hello.GetProperty("Game").GetString());
        Assert.Equal("1.2", hello.GetProperty("Version").GetString());
        var cheats = hello.GetProperty("Cheats").EnumerateArray().ToArray();
        Assert.Equal(2, cheats.Length);
        Assert.Equal(0, cheats[0].GetProperty("Kind").GetInt32());
        Assert.Equal(2, cheats[1].GetProperty("Kind").GetInt32());
        Assert.Equal("Running", c.Read("paused").GetProperty("Text").GetString());
    }

    [LuaFact(Hades52)] public void host_hello() => Hello(Hades52, "5.2", "lua_pcallk");
    [LuaFact(Isaac51)] public void host_hello_lua51() => Hello(Isaac51, "5.1", "lua_pcall");
    [LuaFact(Isaac53)] public void host_hello_lua53() => Hello(Isaac53, "5.3", "lua_pcallk");

    // Isaac without mods calls no Lua function per frame, only lua_gc on each room load: with lua_gc as a second hooked
    // export, init.lua still runs and the app gets its hello from frames that are lua_gc calls alone.
    [LuaFact(Isaac53)]
    public void GcOnlyFrames_HelloArrives()
    {
        using var run = StartHost(Isaac53, "5.3", "lua_pcallk,lua_gc", "host_hello.lua", "target_gc.lua");
        using var c = new Client(run);
        Assert.Equal("StubGame", c.Read("hello").GetProperty("Game").GetString());
        Assert.Contains("hooked lua_pcallk,lua_gc", run.BridgeLog);
        var gcs = run.Lines().Where(l => l.StartsWith("gc ")).ToArray();
        Assert.NotEmpty(gcs);
        foreach (var g in gcs) { var p = g.Split(' '); Assert.True(p[2] == p[3], "stack top changed: " + g); }
        Assert.DoesNotContain(run.Lines(), l => l.StartsWith("frame "));
    }

    // An adapter that can't load yet (the game's scripts not there at the trainer's first frame) is retried on later
    // frames; the state must not count as ready meanwhile, or it would be served without a host and drop every line.
    [LuaFact(Isaac53)]
    public void AdapterLoadFails_RetriedLater()
    {
        using var run = StartWith(Isaac53, "5.3", "lua_pcallk", "target_late.lua", 3000, 0, lua =>
        {
            var src = Path.Combine(Root, "src", "Lua");
            foreach (var f in new[] { "init.lua", "json.lua", "host.lua" }) File.Copy(Path.Combine(src, f), Path.Combine(lua, f));
            File.Copy(Path.Combine(Scripts, "host_late_adapter.lua"), Path.Combine(lua, "adapter.lua"));
            File.Copy(Path.Combine(Scripts, "host_hello.lua"), Path.Combine(lua, "stub_hello.lua"));
        });
        using var c = new Client(run);
        Assert.Equal("StubGame", c.Read("hello").GetProperty("Game").GetString());
        Assert.Contains("late_global not there yet", run.BridgeLog);
    }

    [LuaFact(Hades52)]
    public void host_toggle_applies_each_tick()
    {
        using var run = StartHost(Hades52, "5.2", "lua_pcallk", "host_toggle.lua");
        using var c = new Client(run);
        c.Read("hello");
        c.Send("{\"Type\":\"set\",\"CheatId\":\"G/T\",\"Value\":1}");
        Assert.True(WaitUntil(() => Count(run, "[apply]") >= 3), "bridge.log: " + run.BridgeLog);
        Assert.Equal(0, Count(run, "[off]"));
        c.Send("{\"Type\":\"set\",\"CheatId\":\"G/T\",\"Value\":0}");
        Assert.True(WaitUntil(() => Count(run, "[off]") == 1), "bridge.log: " + run.BridgeLog);
        var applied = Count(run, "[apply]");
        Thread.Sleep(300);
        Assert.Equal(applied, Count(run, "[apply]"));
        Assert.Equal(1, Count(run, "[off]"));
    }

    [LuaFact(Hades52)]
    public void host_disconnect_switches_off()
    {
        using var run = StartHost(Hades52, "5.2", "lua_pcallk", "host_toggle.lua");
        var c = new Client(run);
        c.Read("hello");
        c.Send("{\"Type\":\"set\",\"CheatId\":\"G/T\",\"Value\":1}");
        Assert.True(WaitUntil(() => Count(run, "[apply]") >= 1), "bridge.log: " + run.BridgeLog);
        c.Dispose();
        Assert.True(WaitUntil(() => Count(run, "[off]") == 1), "bridge.log: " + run.BridgeLog);
        using var c2 = new Client(run);
        Assert.Equal(0, Cheat(c2.Read("hello"), "G/T").GetProperty("Value").GetDouble());
    }

    [LuaFact(Hades52)]
    public void host_action_outside_save_errors()
    {
        using var run = StartHost(Hades52, "5.2", "lua_pcallk", "host_menu.lua");
        using var c = new Client(run);
        c.Read("hello");
        c.Send("{\"Type\":\"action\",\"CheatId\":\"G/Do\",\"Value\":0}");
        Assert.Equal("load a save first", c.Read("error").GetProperty("Text").GetString());
        Assert.Equal(0, Count(run, "[apply]"));
    }

    [LuaFact(Hades52)]
    public void host_row_error_marks_broken()
    {
        using var run = StartHost(Hades52, "5.2", "lua_pcallk", "host_broken.lua");
        using var c = new Client(run);
        c.Read("hello");
        c.Send("{\"Type\":\"set\",\"CheatId\":\"G/T\",\"Value\":1}");
        c.Send("{\"Type\":\"action\",\"CheatId\":\"G/Boom\",\"Value\":0}");
        var state = c.Read("state", s => Cheat(s, "G/Boom").TryGetProperty("Broken", out var b) && b.GetBoolean()); // absent until set
        Assert.Contains("boom", Cheat(state, "G/Boom").GetProperty("Error").GetString());
        var ticks = Count(run, "[tick]");
        Assert.True(WaitUntil(() => Count(run, "[tick]") >= ticks + 3), "ticks stopped; bridge.log: " + run.BridgeLog);
    }

    [LuaFact(Hades52)]
    public void host_json_roundtrip()
    {
        using var run = StartHost(Hades52, "5.2", "lua_pcallk", "host_json.lua");
        using var c = new Client(run);
        var hello = c.Read("hello");
        var row = Cheat(hello, "a/b");
        Assert.Equal("say \"hi\"\nthere", row.GetProperty("Name").GetString());
        var options = row.GetProperty("Options");
        Assert.Equal(JsonValueKind.Array, options.ValueKind);
        Assert.Equal(new[] { "A=1", "B=2" }, options.EnumerateArray().Select(o => o.GetString()).ToArray());

        // The hotkeys message is decoded and stored (no key is pressed: nothing to press it in).
        c.Send("{\"Type\":\"hotkeys\",\"Hotkeys\":{\"a/b\":\"F5\"}}");
        c.Send("{\"Type\":\"dump\"}");
        Assert.Equal("F5", c.Read("echo").GetProperty("Text").GetString());

        c.Send("{\"Type\":\"list\",\"CheatId\":\"G/L\",\"Key\":\"p\"}");
        Assert.Equal(new[] { "p\tOne", "two\tTwo" }, c.Read("list").GetProperty("Items").EnumerateArray().Select(o => o.GetString()).ToArray());
    }
}
