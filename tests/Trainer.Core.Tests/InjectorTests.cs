using System.Diagnostics;
using Trainer.Core;
using Xunit;

[Trait("Category", "Integration")]
public class InjectorTests
{
    static string Root => Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", ".."));

    static string Find(string relDir, string file) =>
        Directory.GetFiles(Path.Combine(Root, relDir), file, SearchOption.AllDirectories)
            .Where(p => !p.Contains($"{Path.DirectorySeparatorChar}obj{Path.DirectorySeparatorChar}"))
            .OrderByDescending(File.GetLastWriteTimeUtc).First();

    static bool X64(string a) => a == "x64";

    static (string dir, string marker) Prepare(string arch, string method = "Start")
    {
        var dir = Scratch.Dir("inject-");
        File.Copy(Find(@"src\Bootstrap\out\" + arch, "Bootstrap.dll"), Path.Combine(dir, "Bootstrap.dll"));
        var marker = Path.Combine(dir, "ran.txt");
        File.WriteAllLines(Path.Combine(dir, "inject.txt"), new[]
        {
            Find(@"tests\InjectTarget.Module\bin", "InjectTarget.Module.dll"), "InjectTarget.Module.Entry", method, marker,
        });
        return (dir, marker);
    }

    static (int code, string output) RunInjector(string arch, int pid, string bootstrap)
    {
        var psi = new ProcessStartInfo(X64(arch) ? Find(@"src\Injector\bin64", "Injector64.exe") : Find(@"src\Injector\bin", "Injector.exe"), $"{pid} \"{bootstrap}\"")
            { RedirectStandardOutput = true, UseShellExecute = false };
        using var p = Process.Start(psi)!;
        var output = p.StandardOutput.ReadToEnd();
        p.WaitForExit(15000);
        return (p.ExitCode, output);
    }

    static Process StartTarget(string arch)
    {
        var p = Process.Start(new ProcessStartInfo(X64(arch) ? Find(@"tests\InjectTarget64\bin", "InjectTarget64.exe") : Find(@"tests\InjectTarget\bin", "InjectTarget.exe")) { CreateNoWindow = true, UseShellExecute = false })!;
        Thread.Sleep(1000); // let its CLR come up
        return p;
    }

    static bool WaitFor(string file)
    {
        for (int i = 0; i < 50 && !File.Exists(file); i++) Thread.Sleep(100);
        return File.Exists(file);
    }

    [Theory, InlineData("x86"), InlineData("x64")]
    public void Inject_TestProcess_RunsModule(string arch)
    {
        var (dir, marker) = Prepare(arch);
        using var target = StartTarget(arch);
        try
        {
            var (code, output) = RunInjector(arch, target.Id, Path.Combine(dir, "Bootstrap.dll"));
            Assert.True(code == 0, output);
            Assert.True(WaitFor(marker), File.Exists(Path.Combine(dir, "bootstrap.log")) ? File.ReadAllText(Path.Combine(dir, "bootstrap.log")) : "no bootstrap.log");
        }
        finally { target.Kill(); target.WaitForExit(); }
    }

    [Theory, InlineData("x86"), InlineData("x64")]
    public void Inject_AlreadyLoaded_ReturnsAlreadyLoaded(string arch)
    {
        var (dir, marker) = Prepare(arch);
        using var target = StartTarget(arch);
        try
        {
            var dll = Path.Combine(dir, "Bootstrap.dll");
            Assert.Equal(0, RunInjector(arch, target.Id, dll).code);
            Assert.True(WaitFor(marker));
            var (code, output) = RunInjector(arch, target.Id, dll);
            Assert.True(code == 2, output);
            Thread.Sleep(500);
            Assert.Single(File.ReadAllLines(marker));
        }
        finally { target.Kill(); target.WaitForExit(); }
    }

    [Theory, InlineData("x86"), InlineData("x64")]
    public void Inject_FailedStart_UnloadsSoRetryWorks(string arch)
    {
        var (dir, marker) = Prepare(arch, "Fail");
        using var target = StartTarget(arch);
        try
        {
            var dll = Path.Combine(dir, "Bootstrap.dll");
            Assert.Equal(0, RunInjector(arch, target.Id, dll).code);
            Assert.True(WaitFor(marker));
            Thread.Sleep(1000); // bootstrap unloads itself after the failed start
            var (code, output) = RunInjector(arch, target.Id, dll);
            Assert.True(code == 0, output);
            for (int i = 0; i < 50 && File.ReadAllLines(marker).Length < 2; i++) Thread.Sleep(100);
            Assert.Equal(2, File.ReadAllLines(marker).Length);
        }
        finally { target.Kill(); target.WaitForExit(); }
    }

    static readonly string Gk2 = (Directory.Exists(@"G:\SteamLibrary\steamapps\common\Graveyard Keeper 2") ? "G" : "F") + @":\SteamLibrary\steamapps\common\Graveyard Keeper 2";
    static readonly string Gk2Mono = Gk2 + @"\MonoBleedingEdge\EmbedRuntime\mono-2.0-bdwgc.dll";

    // Skipped with a message when the game isn't installed.
    sealed class Gk2FactAttribute : FactAttribute
    {
        public Gk2FactAttribute() { if (!File.Exists(Gk2Mono)) Skip = "Graveyard Keeper 2 is not installed: " + Gk2; }
    }

    // Unity's own Mono runtime, started by a small native host on the game's managed DLLs (read only).
    [Gk2Fact]
    public void Inject_MonoProcess_RunsModule()
    {
        var monoDll = Gk2Mono;
        var (dir, marker) = Prepare("x64");
        File.WriteAllLines(Path.Combine(dir, "inject.txt"), new[]
        {
            Find(@"tests\MonoTarget.Module\bin", "MonoTarget.Module.dll"), "MonoTarget.Module.Entry", "Start", marker,
        });
        var psi = new ProcessStartInfo(Find(@"tests\MonoTarget\out", "MonoTarget.exe"), $"\"{monoDll}\" \"{Path.Combine(Gk2, @"GraveyardKeeper2_Data\Managed")}\"")
            { RedirectStandardOutput = true, CreateNoWindow = true, UseShellExecute = false };
        using var target = Process.Start(psi)!;
        try
        {
            var first = target.StandardOutput.ReadLine();
            Assert.True(first == "ready", "MonoTarget: " + first);
            var (code, output) = RunInjector("x64", target.Id, Path.Combine(dir, "Bootstrap.dll"));
            Assert.True(code == 0, output);
            Assert.True(WaitFor(marker), File.Exists(Path.Combine(dir, "bootstrap.log")) ? File.ReadAllText(Path.Combine(dir, "bootstrap.log")) : "no bootstrap.log");
            Thread.Sleep(2000);
            Assert.False(target.HasExited, "MonoTarget died after the module start");
        }
        finally { if (!target.HasExited) target.Kill(); target.WaitForExit(); }
    }

    // A real module (GK2.Module) needs 0Harmony.dll and Trainer.Core.dll beside it in games\<game>\; the bootstrap
    // installs no resolver, so this checks that Unity's Mono finds a module's sibling DLL by itself.
    [Gk2Fact]
    public void Inject_MonoProcess_ModuleFindsSiblingDll()
    {
        var (dir, marker) = Prepare("x64");
        var moduleDir = Directory.CreateDirectory(Path.Combine(dir, "games", "Mono")).FullName;
        var module = Find(@"tests\MonoTarget.Module\bin", "MonoTarget.Module.dll");
        File.Copy(module, Path.Combine(moduleDir, "MonoTarget.Module.dll"));
        File.Copy(Path.Combine(Path.GetDirectoryName(module)!, "0Harmony.dll"), Path.Combine(moduleDir, "0Harmony.dll"));
        File.Copy(Path.Combine(Path.GetDirectoryName(module)!, "Trainer.Core.dll"), Path.Combine(moduleDir, "Trainer.Core.dll")); // netstandard2.0: needs the game's netstandard.dll facade
        File.WriteAllLines(Path.Combine(dir, "inject.txt"), new[]
        {
            Path.Combine(moduleDir, "MonoTarget.Module.dll"), "MonoTarget.Module.Entry", "StartWithHarmony", marker,
        });
        var psi = new ProcessStartInfo(Find(@"tests\MonoTarget\out", "MonoTarget.exe"), $"\"{Gk2Mono}\" \"{Path.Combine(Gk2, @"GraveyardKeeper2_Data\Managed")}\"")
            { RedirectStandardOutput = true, CreateNoWindow = true, UseShellExecute = false };
        using var target = Process.Start(psi)!;
        try
        {
            Assert.Equal("ready", target.StandardOutput.ReadLine());
            Assert.Equal(0, RunInjector("x64", target.Id, Path.Combine(dir, "Bootstrap.dll")).code);
            Assert.True(WaitFor(marker), File.Exists(Path.Combine(dir, "bootstrap.log")) ? File.ReadAllText(Path.Combine(dir, "bootstrap.log")) : "no bootstrap.log");
            Thread.Sleep(500);
            // Harmony detoured the module's own method on Unity's Mono, and a Trainer.Core type loaded.
            Assert.Equal("harmony x postfix ran core Mono", File.ReadAllText(marker).Trim());
            var log = File.ReadAllText(Path.Combine(dir, "bootstrap.log"));
            Assert.Contains("StartWithHarmony -> 0", log);
        }
        finally { if (!target.HasExited) target.Kill(); target.WaitForExit(); }
    }

    // Native route: the bootstrap LoadLibrary's the module and calls its exported int Start(const char*).
    [Theory, InlineData("x86"), InlineData("x64")]
    public void Native_StartsModule(string arch)
    {
        var (dir, _) = Prepare(arch);
        File.Copy(Find(@"tests\NativeTarget.Module\out\" + arch, "NativeTarget.Module.dll"), Path.Combine(dir, "NativeTarget.Module.dll"));
        File.WriteAllLines(Path.Combine(dir, "inject.txt"), new[] { Path.Combine(dir, "NativeTarget.Module.dll"), "native", "Start", "hello" });
        var nativeLog = Path.Combine(dir, "native.log");
        using var target = StartTarget(arch);
        try
        {
            var (code, output) = RunInjector(arch, target.Id, Path.Combine(dir, "Bootstrap.dll"));
            Assert.True(code == 0, output);
            Assert.True(WaitFor(nativeLog), File.Exists(Path.Combine(dir, "bootstrap.log")) ? File.ReadAllText(Path.Combine(dir, "bootstrap.log")) : "no bootstrap.log");
            Assert.Contains("started hello", File.ReadAllText(nativeLog));
            Thread.Sleep(300);
            Assert.Contains("-> 0", File.ReadAllText(Path.Combine(dir, "bootstrap.log")));
        }
        finally { target.Kill(); target.WaitForExit(); }
    }

    [Fact]
    public void Inject_NoSuchProcess_Returns3() => Assert.Equal(3, RunInjector("x86", 999999, "x.dll").code);

    [Theory, InlineData("x86", "x64"), InlineData("x64", "x86")]
    public void Inject_WrongBitness_Returns4(string injector, string target)
    {
        var (dir, _) = Prepare(injector);
        using var t = StartTarget(target);
        try { Assert.Equal(4, RunInjector(injector, t.Id, Path.Combine(dir, "Bootstrap.dll")).code); }
        finally { t.Kill(); t.WaitForExit(); }
    }
}
