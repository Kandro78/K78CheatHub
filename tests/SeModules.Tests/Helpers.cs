using System.Diagnostics;
using System.Reflection.PortableExecutable;
using System.Runtime.InteropServices;
using Trainer.Core;
using Xunit;

// Shared by the game module tests: PE export reads, the row table through a module's *.Test.dll, and the
// stand-in start (a module injected into tests\SeTarget through the real Injector64 + Bootstrap native route).
static class SeModule
{
    public static string Root => Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", ".."));

    public static string Find(string relDir, string file) =>
        Directory.GetFiles(Path.Combine(Root, relDir), file, SearchOption.AllDirectories).OrderByDescending(File.GetLastWriteTimeUtc).First();

    public static bool WaitUntil(Func<bool> ok, int ms = 10000)
    {
        var sw = Stopwatch.StartNew();
        while (!ok()) { if (sw.ElapsedMilliseconds > ms) return false; Thread.Sleep(20); }
        return true;
    }

    // Export names from the PE export table (file read only; the DLL is never loaded).
    public static List<string> Exports(string dll)
    {
        using var pe = new PEReader(File.OpenRead(dll));
        var dir = pe.PEHeaders.PEHeader!.ExportTableDirectory;
        var names = new List<string>();
        if (dir.Size == 0) return names;
        var table = pe.GetSectionData(dir.RelativeVirtualAddress).GetReader();
        table.Offset = 24;
        int count = table.ReadInt32();
        table.Offset = 32;
        var namesRva = table.ReadInt32();
        for (int i = 0; i < count; i++)
        {
            var nameRva = pe.GetSectionData(namesRva + 4 * i).GetReader().ReadInt32();
            var r = pe.GetSectionData(nameRva).GetReader();
            names.Add(r.ReadUTF8(r.IndexOf(0)));
        }
        return names;
    }

    // SysWOW64's rundll32 calls a 32-bit test DLL's `export(hwnd, hinst, path, show)`, which writes its result to path.
    public static string RunDll32(string dir, string dll, string export)
    {
        var file = Path.Combine(dir, export + ".txt");
        var rundll = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.SystemX86), "rundll32.exe");
        using (var p = Process.Start(new ProcessStartInfo(rundll, $"\"{Path.Combine(dir, dll)}\",{export} {file}")
            { UseShellExecute = false, CreateNoWindow = true })!)
            Assert.True(p.WaitForExit(30000), "rundll32 hung");
        Assert.True(File.Exists(file), export + " wrote nothing");
        return File.ReadAllText(file, System.Text.Encoding.UTF8);
    }

    public static bool IsX86(string dll)
    {
        using var pe = new PEReader(File.OpenRead(dll));
        return pe.PEHeaders.CoffHeader.Machine == Machine.I386;
    }

    public record RowInfo(string Id, int Kind, string Tab, string Label);

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate int RowsFn(byte[] buf, int n);

    // The row table from <name>.Test.dll's se_test_rows ("id\tkind\ttab\tlabel" lines): a copy with its files
    // (texts beside the module) is loaded into this process; it builds the rows only, no game code runs.
    public static List<RowInfo> Rows(string outDir, string testDll, params string[] siblings)
    {
        var dir = Scratch.Dir("rows-");
        foreach (var f in siblings.Append(testDll)) File.Copy(Path.Combine(outDir, f), Path.Combine(dir, f));
        string text;
        if (IsX86(Path.Combine(dir, testDll)))
        {
            text = RunDll32(dir, testDll, "se_test_rows_file"); // a 32-bit DLL can't load here
        }
        else
        {
            var fn = Marshal.GetDelegateForFunctionPointer<RowsFn>(NativeLibrary.GetExport(NativeLibrary.Load(Path.Combine(dir, testDll)), "se_test_rows"));
            var buf = new byte[1 << 20];
            int len = fn(buf, buf.Length);
            Assert.True(len > 0 && len < buf.Length, "se_test_rows returned " + len);
            text = System.Text.Encoding.UTF8.GetString(buf, 0, len);
        }
        Assert.True(text.Length > 0, "no rows");
        // the wiki's cheat lists (tools\wiki-cheat-lists.py): the row table as the module builds it
        if (Environment.GetEnvironmentVariable("K78_ROWS_DUMP") is { Length: > 0 } dump)
            File.WriteAllText(Path.Combine(dump, Path.GetFileNameWithoutExtension(testDll) + ".tsv"), text);
        return text.Split('\n', StringSplitOptions.RemoveEmptyEntries)
            .Select(l => l.Split('\t')).Select(p => new RowInfo(p[0], int.Parse(p[1]), p[2], p[3])).ToList();
    }

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate int GameRowsFn(int game, byte[] buf, int n);

    // The hello's Cheats as the module sends them: <name>.Test.dll's se_test_cheats (x86: se_test_cheats_file through
    // rundll32), SeHost's own serialiser, decoded with the app's Protocol. With K78_CHEAT_TEXTS=1 their English texts go
    // to the hub's list for <game> (its GameEntry.Name). kcdGame: KCD's export takes the game (1 or 2).
    public static CheatInfo[] Cheats(string game, string outDir, string testDll, params string[] siblings) => CheatsOf(game, outDir, testDll, 0, siblings);
    public static CheatInfo[] KcdCheats(string game, int kcdGame, string outDir, string testDll) => CheatsOf(game, outDir, testDll, kcdGame);

    static CheatInfo[] CheatsOf(string game, string outDir, string testDll, int kcdGame, params string[] siblings)
    {
        var dir = Scratch.Dir("cheats-");
        foreach (var f in siblings.Append(testDll)) File.Copy(Path.Combine(outDir, f), Path.Combine(dir, f));
        string json;
        if (IsX86(Path.Combine(dir, testDll))) json = RunDll32(dir, testDll, "se_test_cheats_file");
        else
        {
            var export = NativeLibrary.GetExport(NativeLibrary.Load(Path.Combine(dir, testDll)), "se_test_cheats");
            var buf = new byte[1 << 22];
            int len = kcdGame != 0 ? Marshal.GetDelegateForFunctionPointer<GameRowsFn>(export)(kcdGame, buf, buf.Length)
                : Marshal.GetDelegateForFunctionPointer<RowsFn>(export)(buf, buf.Length);
            Assert.True(len > 0 && len < buf.Length, "se_test_cheats returned " + len);
            json = System.Text.Encoding.UTF8.GetString(buf, 0, len);
        }
        var cheats = Protocol.Decode("{\"Type\":\"hello\",\"Cheats\":" + json + "}").Cheats;
        Assert.NotNull(cheats);
        Assert.NotEmpty(cheats);
        CheatTexts.Dump(game, cheats);
        return cheats;
    }

    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate int IntFn();

    // An `int fn()` self-check export of <name>.Test.dll (a copy loaded into this process, as Rows).
    public static int CallTest(string outDir, string testDll, string export, params string[] siblings)
    {
        var dir = Scratch.Dir("call-");
        foreach (var f in siblings.Append(testDll)) File.Copy(Path.Combine(outDir, f), Path.Combine(dir, f));
        return Marshal.GetDelegateForFunctionPointer<IntFn>(NativeLibrary.GetExport(NativeLibrary.Load(Path.Combine(dir, testDll)), export))();
    }

    public sealed class Target : IDisposable
    {
        public Process Process = null!;
        public string BootstrapLog = "", ModuleLogPath = "";
        readonly List<string> stdout = new();
        public string ModuleLog => Read(ModuleLogPath);
        public static string Read(string f) { try { return File.Exists(f) ? File.ReadAllText(f) : ""; } catch (IOException) { return ""; } }
        public void OnLine(string s) { lock (stdout) stdout.Add(s); }
        public string[] Lines() { lock (stdout) return stdout.ToArray(); }

        // SeTarget's "info" line as numbers (byte is hex).
        public Dictionary<string, long> Info()
        {
            int before = Lines().Length;
            Process.StandardInput.WriteLine("info");
            string? line = null;
            Assert.True(WaitUntil(() => (line = Lines().Skip(before).FirstOrDefault(l => l.StartsWith("info "))) != null, 3000), "no info line");
            return line!.Substring(5).Split(' ').Select(p => p.Split('='))
                .ToDictionary(p => p[0], p => p[0] == "byte" ? Convert.ToInt64(p[1], 16) : long.Parse(p[1]));
        }

        public void Dispose() { try { if (!Process.HasExited) Process.Kill(); Process.WaitForExit(); } catch (InvalidOperationException) { } }
    }

    // Starts SeTarget x64, injects <moduleDir>\<dll> (copied with its siblings) and waits for the bootstrap's result line.
    public static Target StartOnStandIn(string outDir, string dll, string expect, params string[] siblings) =>
        StartOnStandInAs("x64", outDir, dll, expect, siblings);

    // The same for "x86" (SeTarget Win32, Injector.exe, the x86 bootstrap) or "x64".
    public static Target StartOnStandInAs(string arch, string outDir, string dll, string expect, params string[] siblings)
    {
        var app = Scratch.Dir("se-");
        var (_, bootstrap) = Inject.Paths(app, arch == "x64" ? Inject.Arch.X64 : Inject.Arch.X86);
        Directory.CreateDirectory(Path.GetDirectoryName(bootstrap)!);
        File.Copy(Find(@"src\Bootstrap\out\" + arch, "Bootstrap.dll"), bootstrap);
        var moduleDir = Directory.CreateDirectory(Path.Combine(app, "module")).FullName;
        foreach (var f in siblings.Append(dll)) File.Copy(Path.Combine(outDir, f), Path.Combine(moduleDir, f));

        var t = new Target { ModuleLogPath = Path.Combine(moduleDir, Path.ChangeExtension(dll, ".log")) };
        var psi = new ProcessStartInfo(Find(@"tests\SeTarget\out\" + arch, "SeTarget.exe"))
            { RedirectStandardOutput = true, RedirectStandardInput = true, CreateNoWindow = true, UseShellExecute = false };
        t.Process = Process.Start(psi)!;
        // own thread: BeginOutputReadLine blocks one pool thread per process, and the parallel tests ran the pool dry (10 s without a line)
        new Thread(() => { try { while (t.Process.StandardOutput.ReadLine() is { } l) t.OnLine(l); } catch (Exception e) when (e is IOException or ObjectDisposedException or InvalidOperationException) { } }) { IsBackground = true }.Start();
        try
        {
            Assert.True(WaitUntil(() => t.Lines().Contains("ready")), "SeTarget: " + string.Join(" | ", t.Lines()));
            Inject.WriteConfig(bootstrap, Path.Combine(moduleDir, dll), "native", "trainer_start", Protocol.PipeName(t.Process.Id));
            var injector = arch == "x64" ? Find(@"src\Injector\bin64", "Injector64.exe") : Find(@"src\Injector\bin", "Injector.exe");
            using (var p = Process.Start(new ProcessStartInfo(injector, $"{t.Process.Id} \"{bootstrap}\"")
                { RedirectStandardOutput = true, UseShellExecute = false })!)
            {
                var output = p.StandardOutput.ReadToEnd();
                Assert.True(p.WaitForExit(15000), "injector hung");
                Assert.True(p.ExitCode == 0, "injector: " + output);
            }
            var log = Path.Combine(Path.GetDirectoryName(bootstrap)!, "bootstrap.log");
            Assert.True(WaitUntil(() => Target.Read(log).Contains(expect)), "bootstrap.log: " + Target.Read(log) + " module log: " + t.ModuleLog);
            t.BootstrapLog = Target.Read(log);
            return t;
        }
        catch { t.Dispose(); throw; }
    }

    public static void CopyDir(string from, string to)
    {
        Directory.CreateDirectory(to);
        foreach (var f in Directory.GetFiles(from)) File.Copy(f, Path.Combine(to, Path.GetFileName(f)));
        foreach (var d in Directory.GetDirectories(from)) CopyDir(d, Path.Combine(to, Path.GetFileName(d)));
    }

    // A mod's own release build (Release|Win32, v143, no TRAINER) from a fresh copy of its project and working-tree src in
    // <work>\CheatMenu (deleted first, so every run is a full build: copies keep the sources' old times); returns that folder.
    public static string ReleaseBuild(string work, string modDir, string vcxproj, string props)
    {
        var proj = Path.Combine(work, "CheatMenu");
        if (Directory.Exists(proj)) Directory.Delete(proj, true);
        Directory.CreateDirectory(proj);
        File.Copy(Path.Combine(modDir, vcxproj), Path.Combine(proj, vcxproj), true);
        CopyDir(Path.Combine(modDir, "src"), Path.Combine(proj, "src"));
        var (code, output) = Cmd(@"D:\VS2022BuildTools\MSBuild\Current\Bin\MSBuild.exe"
            + $" \"{Path.Combine(proj, vcxproj)}\" /p:Configuration=Release /p:Platform=Win32 /p:PlatformToolset=v143 {props} /nologo /v:m", proj, 1_200_000);
        Assert.True(code == 0, output.Length > 4000 ? output[^4000..] : output);
        return proj;
    }

    // Runs a command line through cmd; returns (exit code, output).
    public static (int code, string output) Cmd(string commandLine, string workDir, int timeoutMs)
    {
        var psi = new ProcessStartInfo("cmd.exe", "/c \"" + commandLine + " 2>&1\"")
            { WorkingDirectory = workDir, RedirectStandardOutput = true, UseShellExecute = false, CreateNoWindow = true };
        using var p = Process.Start(psi)!;
        var output = p.StandardOutput.ReadToEndAsync();
        if (!p.WaitForExit(timeoutMs)) { p.Kill(true); return (-1, "timed out: " + output.Result); }
        return (p.ExitCode, output.Result);
    }
}
