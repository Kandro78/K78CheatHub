using System.Runtime.InteropServices;
using Xunit;
using static SeModule;

// G1R.Module.dll (x64, SeHost): the game's own Marvin commands and cheat helpers through ProcessEvent. The game is not
// loaded here: the row table and the name decoder come from G1R.Module.Test.dll.
public class G1RNativeTests
{
    static string Out => Path.Combine(Root, @"src\Games\G1R\out\x64");

    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr LoadLibraryW(string path);
    [DllImport("kernel32", CharSet = CharSet.Ansi)] static extern IntPtr GetProcAddress(IntPtr module, string name);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate int NameFn(byte[] entry, byte[] buf, int n);

    [Fact]
    public void G1R_Rows()
    {
        var rows = Rows(Out, "G1R.Module.Test.dll");
        Assert.Equal(new[] { ("g1r.god", 0, "Player"), ("g1r.invisible", 0, "Player"), ("g1r.fly", 2, "Player"), ("g1r.hyper", 0, "Player"),
            ("g1r.light", 1, "Player"), ("g1r.lightradius", 1, "Player"), ("g1r.openlock", 2, "World"),
            ("g1r.give", 2, "Items"), ("g1r.teleport", 2, "World") }, rows.Take(9).Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.Equal(66, rows.Count);
        Assert.Equal(rows.Count, rows.Select(r => r.Id).Distinct().Count());
        Assert.Equal(new[] { "Player", "World", "Items", "Stats", "Skills", "Faction", "Quests", "NPCs", "Achievements" }, rows.Select(r => r.Tab).Distinct());
        Assert.DoesNotContain(rows, r => r.Label == "");
        Assert.Equal(rows.Select(r => r.Id), Cheats("Gothic 1 Remake", Out, "G1R.Module.Test.dll").Select(c => c.Id)); // the hello's full rows
    }

    [Fact]
    public void G1R_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "G1R.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    // SeTarget is not the game: refused before se::Start, nothing is hooked.
    [Fact]
    public void G1R_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "G1R.Module.dll", "-> 2");
        Assert.Contains("this is not the Gothic 1 Remake build", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.False(t.Process.HasExited);
    }

    // Name pool entries: header bit 0 = wide, length = header >> 6 ("None" as read from the running game: 1E 01).
    [Theory]
    [InlineData(new byte[] { 0x1E, 0x01, (byte)'N', (byte)'o', (byte)'n', (byte)'e', (byte)'X' }, "None")]
    [InlineData(new byte[] { 0x81, 0x00, (byte)'A', 0, (byte)'b', 0, (byte)'X', 0 }, "Ab")]
    [InlineData(new byte[] { 0x00, 0x00, (byte)'X' }, "")]
    public void G1R_DecodesNames(byte[] entry, string expected)
    {
        var fn = Marshal.GetDelegateForFunctionPointer<NameFn>(GetProcAddress(LoadLibraryW(Path.Combine(Out, "G1R.Module.Test.dll")), "g1r_test_name"));
        var buf = new byte[64];
        int n = fn(entry, buf, buf.Length);
        Assert.Equal(expected, System.Text.Encoding.ASCII.GetString(buf, 0, n));
    }
    // A saved position line: "x y z<tab>name"; anything else is skipped.
    [Theory]
    [InlineData("103662 -58232 2427	Old gate", "103662|-58232|2427|Old gate")]
    [InlineData("1 2 3", "1|2|3|")]
    [InlineData("hello", "")]
    [InlineData("1 2", "")]
    public void Saved_position_lines(string line, string expected)
    {
        var fn = Marshal.GetDelegateForFunctionPointer<SpotFn>(GetProcAddress(LoadLibraryW(Path.Combine(Out, "G1R.Module.Test.dll")), "g1r_test_spot"));
        var buf = new byte[256];
        int n = fn(line, buf, buf.Length);
        Assert.Equal(expected, System.Text.Encoding.UTF8.GetString(buf, 0, n));
    }

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate int SpotFn([MarshalAs(UnmanagedType.LPStr)] string line, byte[] buf, int n);
}
