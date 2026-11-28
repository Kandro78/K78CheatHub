using System.Diagnostics;
using Xunit;

// Bootstrap "jni" route: a Java program on the JDK's own java.exe (jvm.dll loaded); the module jar is loaded through a new
// URLClassLoader over the system class loader and reaches the target's classes through it.
[Trait("Category", "Integration")]
public class JniInjectTests
{
    static readonly string Java = Environment.ExpandEnvironmentVariables(@"%USERPROFILE%\Tools\jdk-21.0.13+9\bin\java.exe");

    static string Root => Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", ".."));

    static string Find(string relDir, string file) =>
        Directory.GetFiles(Path.Combine(Root, relDir), file, SearchOption.AllDirectories)
            .Where(p => !p.Contains($"{Path.DirectorySeparatorChar}obj{Path.DirectorySeparatorChar}"))
            .OrderByDescending(File.GetLastWriteTimeUtc).First();

    static string Prepare(string cls = "trainer.TestModule")
    {
        var dir = Scratch.Dir("jni-");
        File.Copy(Find(@"src\Bootstrap\out\x64", "Bootstrap.dll"), Path.Combine(dir, "Bootstrap.dll"));
        var moduleDir = Directory.CreateDirectory(Path.Combine(dir, "module")).FullName;
        File.Copy(Path.Combine(Root, @"tests\JavaTarget.Module\out\TestModule.jar"), Path.Combine(moduleDir, "TestModule.jar"));
        File.WriteAllLines(Path.Combine(dir, "inject.txt"), new[] { Path.Combine(moduleDir, "TestModule.jar"), "jni|" + cls, "start", "pipe-name" });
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
        var psi = new ProcessStartInfo(Java, $"-cp \"{Path.Combine(Root, @"tests\JavaTarget\out")}\" Target")
            { RedirectStandardInput = true, RedirectStandardOutput = true, CreateNoWindow = true, UseShellExecute = false };
        var p = Process.Start(psi)!;
        Assert.Equal(p.Id.ToString(), p.StandardOutput.ReadLine()); // JVM is up
        return p;
    }

    static string Ask(Process p, string q) { p.StandardInput.WriteLine(q); return p.StandardOutput.ReadLine()!; }

    static string Read(string file) => File.Exists(file) ? File.ReadAllText(file) : "";

    static string WaitLog(string dir, string text)
    {
        var log = Path.Combine(dir, "bootstrap.log");
        for (int i = 0; i < 100 && !Read(log).Contains(text); i++) Thread.Sleep(100);
        return Read(log);
    }

    static void Stop(Process p) { if (!p.HasExited) p.Kill(); p.WaitForExit(); }

    [Fact]
    public void Jni_StartsModule()
    {
        var dir = Prepare();
        using var target = StartTarget();
        try
        {
            Assert.Equal("0", Ask(target, "calls"));
            Assert.Equal(0, Inject(target.Id, dir));
            Assert.Contains("-> 0", WaitLog(dir, "-> "));
            Assert.Equal("started trainer-jni pipe-name\n", Read(Path.Combine(dir, "module", "module.log")));
            Assert.Equal("1", Ask(target, "calls")); // the target's own Target class, set through the system class loader
            Assert.Equal("1", Ask(target, "value"));
        }
        finally { Stop(target); }
    }

    [Fact]
    public void Jni_SecondInject_ReturnsAlreadyRunning()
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
            Assert.Equal("1", Ask(target, "calls"));
        }
        finally { Stop(target); }
    }

    [Fact]
    public void Jni_BadClass_FailsAndUnloads()
    {
        var dir = Prepare("trainer.Missing");
        using var target = StartTarget();
        try
        {
            Assert.Equal(0, Inject(target.Id, dir));
            var log = WaitLog(dir, "start failed, unloading");
            Assert.Contains("java.lang.ClassNotFoundException: trainer.Missing", log);
            Assert.Contains("start failed, unloading", log);
            Assert.Equal("0", Ask(target, "calls")); // still running, untouched
            Assert.False(File.Exists(Path.Combine(dir, "module", "module.log")));
        }
        finally { Stop(target); }
    }

    [Fact]
    public void Jni_NoJvm_Fails()
    {
        var dir = Prepare();
        using var target = Process.Start(new ProcessStartInfo(Find(@"tests\InjectTarget64\bin", "InjectTarget64.exe")) { CreateNoWindow = true, UseShellExecute = false })!;
        try
        {
            Thread.Sleep(1000); // let its CLR come up
            Assert.Equal(0, Inject(target.Id, dir));
            var log = WaitLog(dir, "start failed, unloading");
            Assert.Contains("no jvm in this process", log);
            Assert.Contains("start failed, unloading", log);
            Assert.False(target.HasExited);
        }
        finally { Stop(target); }
    }
}
