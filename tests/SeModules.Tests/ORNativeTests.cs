using System.Runtime.InteropServices;
using System.Text;
using Trainer.Core;
using Xunit;
using static SeModule;

// OR.Module.dll (x64, SeHost): Oblivion Remastered cheats without UE4SS or a mod. Offline tests verify the 90-row table
// against the mod's hub-sample.txt, the installed executable's PE stamp and function prologues, PE exports, stand-in refusal,
// FName decoding, and console-output number parsing.
public class ORNativeTests
{
    static string Out => Path.Combine(Root, @"src\Games\OR\out\x64");
    const string Sample = @"G:\Modding stuff\OblivionRemastered CheatMenu\tests\hub-sample.txt";
    const string InstalledExe = @"G:\SteamLibrary\steamapps\common\Oblivion Remastered\OblivionRemastered\Binaries\Win64\OblivionRemastered-Win64-Shipping.exe";

    [DllImport("kernel32", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr LoadLibraryW(string path);
    [DllImport("kernel32", CharSet = CharSet.Ansi)] static extern IntPtr GetProcAddress(IntPtr module, string name);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate int NameFn(byte[] entry, byte[] buf, int n);
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)] delegate int ParseFn([MarshalAs(UnmanagedType.LPStr)] string text, byte[] buf, int n);

    [Fact]
    public void OR_Rows_MatchModSample()
    {
        var rows = Rows(Out, "OR.Module.Test.dll");
        var cheats = Cheats("Oblivion Remastered", Out, "OR.Module.Test.dll");
        Assert.Equal(92, rows.Count);
        Assert.Equal(92, cheats.Length);
        Assert.Equal(rows.Count, rows.Select(r => r.Id).Distinct().Count());
        Assert.Equal(new[] { "Player", "Combat", "Items", "Magic", "World", "Quests", "Sandbox", "Settings" }, rows.Select(r => r.Tab).Distinct());
        Assert.DoesNotContain(rows, r => r.Label == "");
        Assert.Contains(cheats, c => c.Id == "World/Save current position" && c.Kind == CheatKind.Action);
        Assert.Contains(cheats, c => c.Id == "World/Saved positions" && c.Kind == CheatKind.List);

        if (!File.Exists(Sample)) return;
        var modParity = cheats.Where(c => c.Id != "World/Save current position" && c.Id != "World/Saved positions").ToArray();
        var sampleLines = File.ReadAllLines(Sample, Encoding.UTF8).Skip(3).Where(l => l.StartsWith("R\t")).ToArray();
        Assert.Equal(sampleLines.Length, modParity.Length);

        for (int i = 0; i < sampleLines.Length; i++)
        {
            var f = sampleLines[i].Split('\t');
            var c = modParity[i];
            Assert.Equal(f[1], c.Id);
            Assert.Equal(f[2], c.Group);
            Assert.Equal(f[4], c.Name);
            var expectedKind = f[3] switch
            {
                "toggle" => CheatKind.Toggle,
                "number" or "choice" => CheatKind.Number,
                "link" => CheatKind.List,
                "info" => CheatKind.Info,
                _ => CheatKind.Action
            };
            Assert.Equal(expectedKind, c.Kind);
            Assert.Equal(f[8].Length > 0 ? f[8].Split('|') : null, c.Options);
            Assert.Equal(f[9].Length > 0 ? f[9].Split('|') : null, c.Verbs);
            Assert.Equal(f[10].Length > 0 ? f[10] : null, c.Tip);
        }
    }

    [Fact]
    public void OR_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "OR.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    [Fact]
    public void OR_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "OR.Module.dll", "-> 2");
        Assert.Contains("this is not the Oblivion Remastered build", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.False(t.Process.HasExited);
    }

    [Fact]
    public void OR_InstalledExeMatchesPinnedSignatures()
    {
        if (!File.Exists(InstalledExe)) return;
        using var fs = File.OpenRead(InstalledExe);
        using var br = new BinaryReader(fs);
        fs.Position = 0x3C;
        int pe = br.ReadInt32();
        fs.Position = pe + 4;
        ushort machine = br.ReadUInt16();
        ushort nsec = br.ReadUInt16();
        uint stamp = br.ReadUInt32();
        fs.Position = pe + 20;
        ushort optSize = br.ReadUInt16();
        fs.Position = pe + 24 + 56;
        uint sizeOfImage = br.ReadUInt32();

        Assert.Equal((ushort)0x8664, machine);
        Assert.Equal(0xF19077A4u, stamp);
        Assert.Equal(0x09E1E000u, sizeOfImage);

        var secs = new (uint va, uint vsz, uint roff)[nsec];
        fs.Position = pe + 24 + optSize;
        for (int i = 0; i < nsec; i++)
        {
            fs.Position += 8;
            uint vsz = br.ReadUInt32(), va = br.ReadUInt32(), rsz = br.ReadUInt32(), roff = br.ReadUInt32();
            secs[i] = (va, Math.Max(vsz, rsz), roff);
            fs.Position += 16;
        }
        byte[] ReadRva(uint rva, int len)
        {
            foreach (var s in secs)
                if (rva >= s.va && rva + len <= s.va + s.vsz)
                {
                    fs.Position = s.roff + (rva - s.va);
                    return br.ReadBytes(len);
                }
            throw new InvalidOperationException($"RVA 0x{rva:X} not found");
        }

        Assert.Equal(new byte[] { 0x44, 0x88, 0x44, 0x24, 0x18, 0x53, 0x57, 0x41, 0x54, 0x41, 0x56, 0x48, 0x81, 0xEC, 0xD8, 0x00 }, ReadRva(0x31C4D60, 16));
        Assert.Equal(new byte[] { 0x40, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0x10 }, ReadRva(0x10F3EA0, 16));
        Assert.Equal(new byte[] { 0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x81, 0xEC, 0xD0, 0x00 }, ReadRva(0x6555280, 16));
        Assert.Equal(new byte[] { 0x48, 0x89, 0x5C, 0x24, 0x20, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57 }, ReadRva(0x6633400, 16));
        Assert.Equal(new byte[] { 0x33, 0xD2, 0xE9, 0x69, 0xA5 }, ReadRva(0x0D989D0, 5));
    }

    [Theory]
    [InlineData(new byte[] { 0x10, 0x01, (byte)'N', (byte)'o', (byte)'n', (byte)'e', (byte)'X' }, "None")]
    [InlineData(new byte[] { 0x81, 0x00, (byte)'A', 0, (byte)'b', 0, (byte)'X', 0 }, "Ab")]
    [InlineData(new byte[] { 0x00, 0x00, (byte)'X' }, "")]
    public void OR_DecodesNames(byte[] entry, string expected)
    {
        var fn = Marshal.GetDelegateForFunctionPointer<NameFn>(GetProcAddress(LoadLibraryW(Path.Combine(Out, "OR.Module.Test.dll")), "or_test_name"));
        var buf = new byte[64];
        int n = fn(entry, buf, buf.Length);
        Assert.Equal(expected, Encoding.ASCII.GetString(buf, 0, n));
    }

    [Theory]
    [InlineData("GetLevel >> 12.00\n", "12")]
    [InlineData("GetActorValue: Strength >> 55.00 \r\n", "55")]
    [InlineData("GetPos: X >> -144797.25\n", "-144797.25")]
    [InlineData("Script 'SysWindowCompileAndRun', line 1: syntax error\n", "")]
    [InlineData("", "")]
    public void OR_ParsesTrailingConsoleNumbers(string consoleOut, string expected)
    {
        var fn = Marshal.GetDelegateForFunctionPointer<ParseFn>(GetProcAddress(LoadLibraryW(Path.Combine(Out, "OR.Module.Test.dll")), "or_test_parse_num"));
        var buf = new byte[64];
        int n = fn(consoleOut, buf, buf.Length);
        Assert.Equal(expected, Encoding.UTF8.GetString(buf, 0, n));
    }
}
