using System.Runtime.InteropServices;
using Xunit;
using static SeModule;

// KCD.Module.dll (x64, SeHost): Lua through CryEngine's script system in KCD1 and KCD2. The game is not loaded here:
// the row table comes from KCD.Module.Test.dll, which builds rows only.
public class KcdTests
{
    static string Out => Path.Combine(Root, @"src\Games\KCD\out\x64");

    // Kinds: 0 Toggle, 2 Action, 3 List. Without a game the module lists both games' rows.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        ("health", 0, "Player"), ("stamina", 0, "Player"), ("needs", 0, "Player"), ("heal", 2, "Player"), ("money", 2, "Player"),
        ("stats", 2, "Character"), ("skills", 2, "Character"),
        ("skip", 2, "World"), ("hour", 2, "World"),
        ("cure", 2, "Player"), ("wash", 2, "Player"), ("reading", 0, "Player"), ("night", 0, "Player"), ("save", 2, "Player"),
        ("spot", 2, "Player"), ("forgive", 2, "Player"), ("reputation", 2, "Player"),
        ("looks", 2, "Character"), ("perks", 2, "Character"), ("packs", 2, "Items"), ("items", 3, "Items"),
        ("freeze", 0, "World"), ("weather", 2, "World"), ("pos", 2, "World"), ("teleport", 2, "World"), ("savepos", 2, "World"), ("saved", 3, "World"), ("town", 2, "World"),
        ("marker", 2, "World"), ("unlock", 2, "World"), ("traders", 2, "World"),
        ("person", 2, "NPCs"), ("scare", 2, "NPCs"), ("animals", 2, "NPCs"), ("horse", 2, "Companions"), ("dog", 2, "Companions"),
        ("lua", 2, "Debug"),
    };

    [Fact]
    public void Kcd_Rows()
    {
        var rows = Rows(Out, "KCD.Module.Test.dll");
        // the hello's full rows per game: each a part of the both-games table above
        foreach (var (game, n) in new[] { ("Kingdom Come Deliverance", 1), ("Kingdom Come Deliverance II", 2) })
            Assert.Subset(rows.Select(r => r.Id).ToHashSet(), KcdCheats(game, n, Out, "KCD.Module.Test.dll").Select(c => c.Id).ToHashSet());
        Assert.Equal(Expected.Select(e => ("kcd." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [DllImport("lua51", CallingConvention = CallingConvention.Cdecl)] static extern IntPtr luaL_newstate();
    [DllImport("lua51", CallingConvention = CallingConvention.Cdecl)] static extern int luaL_loadbuffer(IntPtr L, byte[] buf, nuint size, string name);
    [DllImport("lua51", CallingConvention = CallingConvention.Cdecl)] static extern IntPtr lua_tolstring(IntPtr L, int index, IntPtr len);
    [DllImport("lua51", CallingConvention = CallingConvention.Cdecl)] static extern void lua_settop(IntPtr L, int index);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate int LuaFn(int game, byte[] buf, int n);

    // Every chunk the rows run in either game compiles as Lua 5.1 (the games' Lua; the KCD1 Cheat Menu's tool DLL, x64).
    // Only compiled, never run: what the chunks do is checked in the games.
    [Theory]
    [InlineData(1, 30)]
    [InlineData(2, 50)]
    public void Kcd_EveryChunkCompiles(int game, int atLeast)
    {
        var dir = Scratch.Dir("kcdlua-");
        File.Copy(Path.Combine(Out, "KCD.Module.Test.dll"), Path.Combine(dir, "KCD.Module.Test.dll"));
        var fn = Marshal.GetDelegateForFunctionPointer<LuaFn>(NativeLibrary.GetExport(NativeLibrary.Load(Path.Combine(dir, "KCD.Module.Test.dll")), "se_test_lua"));
        var buf = new byte[8 << 20];
        int len = fn(game, buf, buf.Length);
        Assert.True(len > 0, "se_test_lua returned " + len);
        var chunks = System.Text.Encoding.UTF8.GetString(buf, 0, len).Split("\n--K78--\n", StringSplitOptions.RemoveEmptyEntries);
        Assert.True(chunks.Length >= atLeast, chunks.Length + " chunks");
        NativeLibrary.Load(Path.GetFullPath(Path.Combine(Root, @"..\KCD1 Mod Sources\CheatMenu\tools\lua51.dll")));
        var L = luaL_newstate();
        foreach (var c in chunks)
        {
            var bytes = System.Text.Encoding.UTF8.GetBytes(c);
            int rc = luaL_loadbuffer(L, bytes, (nuint)bytes.Length, "k78");
            Assert.True(rc == 0, rc == 0 ? "" : Marshal.PtrToStringUTF8(lua_tolstring(L, -1, IntPtr.Zero)) + "\n" + c[^Math.Min(400, c.Length)..]);
            lua_settop(L, 0);
        }
    }

    [Fact]
    public void Kcd_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "KCD.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    // SeTarget has no WHGame.dll: refused before se::Start, nothing is hooked.
    [Fact]
    public void Kcd_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "KCD.Module.dll", "-> 2");
        Assert.Contains("WHGame.dll is not loaded", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]);
        Assert.False(t.Process.HasExited);
    }
}
