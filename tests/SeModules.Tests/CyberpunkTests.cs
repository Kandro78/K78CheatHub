using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using Xunit;
using static SeModule;

// Cyberpunk.Module.dll (x64, SeHost): the game's script functions through its RTTI (RED4ext SDK headers, addresses from the
// game's own cyberpunk2077_addresses.json). The game is not loaded here: the rows come from Cyberpunk.Module.Test.dll, and
// the address check reads the installed game's json and exe headers from disk (a game patch shows up here).
public class CyberpunkTests
{
    static string Out => Path.Combine(Root, @"src\Games\Cyberpunk\out\x64");
    static readonly string GameDir = new[] { @"G:\", @"F:\" }.Select(d => d + @"SteamLibrary\steamapps\common\Cyberpunk 2077\bin\x64").FirstOrDefault(Directory.Exists) ?? "";
    const uint FrameHash = 3592689218; // red::GameAppRunningState::OnTick, as adapter.cpp
    const uint RunScriptHash = 588193222; // the script bytecode runner (the five hook cheats), as adapter.cpp

    // Kinds: 0 Toggle, 2 Action, 3 List.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        ("god", 0, "Player"), ("stamina", 0, "Player"), ("ram", 0, "Player"), ("heal", 2, "Player"), ("money", 2, "Player"),
        ("level", 2, "Player"), ("attr", 2, "Player"), ("perk", 2, "Player"), ("cred", 2, "Player"), ("carry", 0, "Player"),
        ("speed", 0, "Player"), ("doublejump", 0, "Player"), ("capacity", 0, "Player"), ("xp2", 0, "Player"),
        ("attr_body", 2, "Character"), ("attr_reflexes", 2, "Character"), ("attr_tech", 2, "Character"), ("attr_int", 2, "Character"),
        ("attr_cool", 2, "Character"), ("skill_solo", 2, "Character"), ("skill_shinobi", 2, "Character"), ("skill_engineer", 2, "Character"),
        ("skill_netrunner", 2, "Character"), ("skill_headhunter", 2, "Character"), ("skill_max", 2, "Character"), ("respec", 2, "Character"), ("freecraft", 0, "Character"),
        ("onehit", 0, "Combat"), ("dmg5", 0, "Combat"), ("halfdmg", 0, "Combat"), ("ammo", 0, "Combat"), ("norecoil", 0, "Combat"), ("breach", 0, "Combat"), ("nocooldown", 0, "Combat"), ("charges", 0, "Combat"),
        ("noreload", 0, "Combat"), ("invisible", 0, "Combat"), ("freeze", 0, "Combat"), ("killtarget", 2, "Combat"), ("killhostile", 2, "Combat"),
        ("items", 3, "Items"),
        ("clearwanted", 2, "World"), ("nopolice", 0, "World"), ("tpmarker", 2, "World"), ("savepos", 2, "World"), ("saved", 3, "World"), ("hour", 2, "World"), ("morning", 2, "World"),
        ("night", 2, "World"), ("slowmo", 0, "World"),
        ("repairveh", 2, "Vehicles"), ("unlockveh", 2, "Vehicles"),
    };

    [Fact]
    public void CP_Rows()
    {
        var rows = Rows(Out, "Cyberpunk.Module.Test.dll");
        Assert.Equal(rows.Select(r => r.Id), Cheats("Cyberpunk 2077", Out, "Cyberpunk.Module.Test.dll").Select(c => c.Id)); // the hello's full rows, the same table
        Assert.Equal(Expected.Select(e => ("cp." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.DoesNotContain(rows, r => r.Label == "");
    }

    [Fact]
    public void CP_ModuleExportsStart()
    {
        var dll = Path.Combine(Out, "Cyberpunk.Module.dll");
        Assert.Equal(new[] { "trainer_start" }, Exports(dll));
        Assert.False(IsX86(dll));
    }

    // SeTarget.exe is not Cyberpunk2077.exe: refused before the 150 MB address file is read, nothing hooked.
    [Fact]
    public void CP_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "Cyberpunk.Module.dll", "-> 2");
        Assert.Contains("refused: not Cyberpunk2077.exe", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.False(t.Process.HasExited);
    }

    [UnmanagedFunctionPointer(CallingConvention.Cdecl, CharSet = CharSet.Unicode)]
    delegate int AddrFn(string json, string exe, [MarshalAs(UnmanagedType.LPStr)] string hashes, byte[] buf, int n);

    static string Addresses(string json, IEnumerable<uint> hashes)
    {
        var dir = Scratch.Dir("cp-");
        File.Copy(Path.Combine(Out, "Cyberpunk.Module.Test.dll"), Path.Combine(dir, "Cyberpunk.Module.Test.dll"));
        var fn = Marshal.GetDelegateForFunctionPointer<AddrFn>(
            NativeLibrary.GetExport(NativeLibrary.Load(Path.Combine(dir, "Cyberpunk.Module.Test.dll")), "cp_test_addresses"));
        var buf = new byte[1 << 16];
        int len = fn(json, Path.Combine(GameDir, "Cyberpunk2077.exe"), string.Join(",", hashes), buf, buf.Length);
        return System.Text.Encoding.UTF8.GetString(buf, 0, Math.Max(len, 0));
    }

    // Every RED4ext SDK hash the shipped module contains, plus the frame and the script runner, has an address on the installed
    // game (its address file, or our stand-in for a function the patch inlined), is checked before connecting, and the file was
    // made for the installed exe (its stamp). Fails after a game patch that drops a function the module calls.
    [Fact]
    public void CP_AddressFileCoversUsedHashes()
    {
        var json = Path.Combine(GameDir, "cyberpunk2077_addresses.json");
        Assert.True(File.Exists(json), "Cyberpunk 2077 not installed at " + GameDir);
        var header = Directory.GetFiles(Path.Combine(Root, @"src\Games\Cyberpunk\build"), "AddressHashes.hpp", SearchOption.AllDirectories).Single();
        var dll = File.ReadAllBytes(Path.Combine(Out, "Cyberpunk.Module.dll"));
        var hashes = Regex.Matches(File.ReadAllText(header), @"constexpr std::uint32_t (\w+) = (0x[0-9A-Fa-f]+|\d+)(?:UL)?;")
            .Select(m => (name: m.Groups[1].Value, hash: Convert.ToUInt32(m.Groups[2].Value, m.Groups[2].Value.StartsWith("0x") ? 16 : 10)))
            .Where(h => dll.AsSpan().IndexOf(BitConverter.GetBytes(h.hash)) >= 0)
            .ToDictionary(h => h.hash, h => h.name);
        Assert.True(hashes.Count >= 10, "only " + hashes.Count + " SDK hashes found in the module");
        hashes[FrameHash] = "GameAppRunningState_OnTick";
        hashes[RunScriptHash] = "script runner";

        var answer = Addresses(json, hashes.Keys);
        Assert.StartsWith("entries=", answer);
        Assert.Contains("stamp=match", answer);
        Assert.Contains(" refusal=none", answer);
        string Names(string key) => string.Join(", ", Regex.Match(answer, " " + key + "=(\\S*)").Groups[1].Value
            .Split(',', StringSplitOptions.RemoveEmptyEntries).Select(h => hashes[uint.Parse(h)]));
        Assert.Equal("", Names("missing"));
        Assert.Equal("", string.Join(", ", Names("unchecked").Split(", ").Except(new[] { "script runner" }))); // only its five rows need it
    }

    // A file without the needed functions (a later patch): the module refuses and names them.
    [Fact]
    public void CP_RefusesWhenAddressesAreMissing()
    {
        var json = Path.Combine(Scratch.Dir("cp-"), "addresses.json");
        File.WriteAllText(json, "{\"Linker map timestamp\": \"00000001 (x)\", \"Addresses\": [{\"hash\": \"" + FrameHash + "\", \"offset\": \"0001:00001000\"}]}");
        var refusal = Regex.Match(Addresses(json, new[] { FrameHash }), "refusal=(.*)").Groups[1].Value;
        Assert.StartsWith("this game version is not supported yet", refusal);
        Assert.Contains("CRTTISystem_Get", refusal);
        Assert.Contains("Handle_DecWeakRef", refusal); // its stand-in has nothing to call either
        Assert.DoesNotContain("GameAppRunningState", refusal);
        Assert.True(Trainer.Core.Logs.LooksLikeGameUpdate(refusal)); // the hub then says an update is needed
    }
}
