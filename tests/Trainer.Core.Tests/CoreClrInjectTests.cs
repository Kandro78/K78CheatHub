using System.Diagnostics;
using Xunit;

// Bootstrap "coreclr" route: a .NET 9 target (apphost, so hostfxr.dll is loaded) whose game code runs in its own ALC "Game",
// as Godot runs sts2.dll; the module must patch that copy, not the one the Default ALC would bind from the TPA.
[Trait("Category", "Integration")]
public class CoreClrInjectTests
{
    static string Root => Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", ".."));

    static string Find(string relDir, string file) =>
        Directory.GetFiles(Path.Combine(Root, relDir), file, SearchOption.AllDirectories)
            .Where(p => !p.Contains($"{Path.DirectorySeparatorChar}obj{Path.DirectorySeparatorChar}"))
            .OrderByDescending(File.GetLastWriteTimeUtc).First();

    static string Prepare(string type = "CoreClrTarget.Module.Native, CoreClrTarget.Module")
    {
        var dir = Scratch.Dir("coreclr-");
        File.Copy(Find(@"src\Bootstrap\out\x64", "Bootstrap.dll"), Path.Combine(dir, "Bootstrap.dll"));
        var moduleDir = Directory.CreateDirectory(Path.Combine(dir, "module")).FullName;
        foreach (var f in Directory.GetFiles(Path.GetDirectoryName(Find(@"tests\CoreClrTarget.Module\bin", "CoreClrTarget.Module.dll"))!))
            File.Copy(f, Path.Combine(moduleDir, Path.GetFileName(f)));
        File.WriteAllLines(Path.Combine(dir, "inject.txt"), new[] { Path.Combine(moduleDir, "CoreClrTarget.Module.dll"), "coreclr|" + type, "StartNative", "pipe-name" });
        return dir;
    }

    static int Inject(int pid, string dir, string dll = "Bootstrap.dll")
    {
        var psi = new ProcessStartInfo(Find(@"src\Injector\bin64", "Injector64.exe"), $"{pid} \"{Path.Combine(dir, dll)}\"")
            { RedirectStandardOutput = true, UseShellExecute = false };
        using var p = Process.Start(psi)!;
        p.StandardOutput.ReadToEnd();
        p.WaitForExit(15000);
        return p.ExitCode;
    }

    static Process StartTarget()
    {
        var psi = new ProcessStartInfo(Find(@"tests\CoreClrTarget\bin", "CoreClrTarget.exe"))
            { RedirectStandardInput = true, RedirectStandardOutput = true, CreateNoWindow = true, UseShellExecute = false };
        // The test host's DOTNET_ROOT points at the SDK that runs it (maybe without .NET 9); find the runtime like a game does.
        foreach (var k in psi.Environment.Keys.Where(k => k.StartsWith("DOTNET_ROOT", StringComparison.OrdinalIgnoreCase)).ToList()) psi.Environment.Remove(k);
        var p = Process.Start(psi)!;
        Assert.Equal(p.Id.ToString(), p.StandardOutput.ReadLine()); // runtime is up
        return p;
    }

    static string Value(Process p) { p.StandardInput.WriteLine("value"); return p.StandardOutput.ReadLine()!; }

    static string Read(string file) => File.Exists(file) ? File.ReadAllText(file) : "";

    static string WaitLog(string dir, string text)
    {
        var log = Path.Combine(dir, "bootstrap.log");
        for (int i = 0; i < 100 && !Read(log).Contains(text); i++) Thread.Sleep(100);
        return Read(log);
    }

    static void Stop(Process p) { if (!p.HasExited) p.Kill(); p.WaitForExit(); }

    [Fact]
    public void CoreClr_StartsModule_InGameAlc()
    {
        var dir = Prepare();
        using var target = StartTarget();
        try
        {
            Assert.Equal("1", Value(target));
            Assert.Equal(0, Inject(target.Id, dir));
            var log = WaitLog(dir, "-> ");
            Assert.Contains("-> 0", log);
            Assert.Equal("2", Value(target)); // the Game ALC's Target, the one the game calls
            var mlog = Read(Path.Combine(dir, "module", "module.log"));
            Assert.Contains("context Game (holds CoreClrGame)", mlog);
            Assert.Contains("started Game pipe-name", mlog);
        }
        finally { Stop(target); }
    }

    [Fact]
    public void CoreClr_SecondInject_ReturnsAlreadyRunning()
    {
        var dir = Prepare();
        using var target = StartTarget();
        try
        {
            Assert.Equal(0, Inject(target.Id, dir));
            Assert.Contains("-> 0", WaitLog(dir, "-> "));
            // The first bootstrap stays loaded (the injector would answer "already loaded"), so a renamed copy runs the route again.
            var dir2 = Path.Combine(dir, "again");
            Directory.CreateDirectory(dir2);
            File.Copy(Path.Combine(dir, "Bootstrap.dll"), Path.Combine(dir2, "Bootstrap2.dll"));
            File.Copy(Path.Combine(dir, "inject.txt"), Path.Combine(dir2, "inject.txt"));
            Assert.Equal(0, Inject(target.Id, dir2, "Bootstrap2.dll"));
            Assert.Contains("-> 1", WaitLog(dir2, "-> "));
            Assert.Single(File.ReadAllLines(Path.Combine(dir, "module", "module.log")), l => l.StartsWith("started"));
        }
        finally { Stop(target); }
    }

    [Fact]
    public void CoreClr_BadType_FailsAndUnloads()
    {
        var dir = Prepare("CoreClrTarget.Module.Missing, CoreClrTarget.Module");
        using var target = StartTarget();
        try
        {
            Assert.Equal(0, Inject(target.Id, dir));
            var log = WaitLog(dir, "start failed, unloading");
            Assert.Contains("get_function_pointer 0x", log);
            Assert.Contains("start failed, unloading", log);
            Assert.Equal("1", Value(target)); // still running, unpatched
        }
        finally { Stop(target); }
    }
}



