using System.Diagnostics;
using Xunit;
using static BridgeTests;

// The PZ Java module (trainer.pz.Module) and JavaBridge.dll, injected through the bootstrap's jni route into JavaTarget
// on the JDK's own java.exe. The test jar's trainer.FakeGame stands in for the game: its game thread is Target's
// "MainThread" loop (a queue drained once per frame, like zombie.MainThread) and its Lua answers over the real pipe.
[Trait("Category", "Integration")]
public class JavaBridgeTests
{
    static readonly string Java = Environment.ExpandEnvironmentVariables(@"%USERPROFILE%\Tools\jdk-21.0.13+9\bin\java.exe");

    sealed class JavaRun : IDisposable
    {
        public Process Target = null!;
        public string Dir = "", ModuleDir = "", Pipe = "";
        public string BootstrapLog(string dir) => Read(Path.Combine(dir, "bootstrap.log"));
        public string BridgeLog => Read(Path.Combine(ModuleDir, "bridge.log"));
        static string Read(string f) { try { return File.Exists(f) ? File.ReadAllText(f) : ""; } catch (IOException) { return ""; } }
        public void Dispose() { try { if (!Target.HasExited) Target.Kill(); Target.WaitForExit(); } catch (InvalidOperationException) { } }
    }

    static string Find(string relDir, string file) =>
        Directory.GetFiles(Path.Combine(Root, relDir), file, SearchOption.AllDirectories)
            .Where(p => !p.Contains($"{Path.DirectorySeparatorChar}obj{Path.DirectorySeparatorChar}"))
            .OrderByDescending(File.GetLastWriteTimeUtc).First();

    static JavaRun Start()
    {
        var dir = Directory.CreateDirectory(Path.Combine(AppContext.BaseDirectory, "runs", "java-" + Guid.NewGuid().ToString("N")[..8])).FullName;
        var run = new JavaRun { Dir = dir, ModuleDir = Directory.CreateDirectory(Path.Combine(dir, "module")).FullName };
        File.Copy(Find(@"src\Bootstrap\out\x64", "Bootstrap.dll"), Path.Combine(dir, "Bootstrap.dll"));
        File.Copy(Path.Combine(Root, @"tests\JavaTarget.PZ\out\PZTest.jar"), Path.Combine(run.ModuleDir, "PZTest.jar"));
        File.Copy(Path.Combine(Root, @"src\JavaBridge\out\x64\JavaBridge.dll"), Path.Combine(run.ModuleDir, "JavaBridge.dll"));
        var psi = new ProcessStartInfo(Java, $"-cp \"{Path.Combine(Root, @"tests\JavaTarget\out")}\" Target")
            { RedirectStandardInput = true, RedirectStandardOutput = true, CreateNoWindow = true, UseShellExecute = false };
        run.Target = Process.Start(psi)!;
        Assert.Equal(run.Target.Id.ToString(), run.Target.StandardOutput.ReadLine()); // JVM is up
        run.Pipe = "TrainerApp-" + run.Target.Id;
        Assert.Equal(0, InjectJava(run, Path.Combine(dir, "Bootstrap.dll")));
        Assert.True(WaitUntil(() => run.BootstrapLog(dir).Contains("-> ")), "bootstrap.log: " + run.BootstrapLog(dir));
        Assert.True(run.BootstrapLog(dir).Contains("-> 0"), "bootstrap.log: " + run.BootstrapLog(dir) + " bridge.log: " + run.BridgeLog);
        return run;
    }

    static int InjectJava(JavaRun run, string bootstrap)
    {
        Trainer.Core.Inject.WriteConfig(bootstrap, Path.Combine(run.ModuleDir, "PZTest.jar"), "jni|trainer.FakeGame", "start", run.Pipe);
        using var p = Process.Start(new ProcessStartInfo(Find(@"src\Injector\bin64", "Injector64.exe"), $"{run.Target.Id} \"{bootstrap}\"")
            { RedirectStandardOutput = true, UseShellExecute = false })!;
        p.StandardOutput.ReadToEnd();
        p.WaitForExit(15000);
        return p.ExitCode;
    }

    static (System.IO.Pipes.NamedPipeClientStream, StreamReader, StreamWriter) ConnectJava(JavaRun run) =>
        Connect(new Run { Target = run.Target });

    // "inits=1 ticks=40 frames=41 offThread=0" -> values by name
    static Dictionary<string, int> Stats(StreamReader r, StreamWriter w)
    {
        w.WriteLine("stats");
        var line = ReadLine(r) ?? "";
        Assert.StartsWith("inits=", line);
        return line.Split(' ').Select(p => p.Split('=')).ToDictionary(p => p[0], p => int.Parse(p[1]));
    }

    // A class file's interface flag and its declared members as "static? name descriptor" (JVMS 4.1, 4.4-4.6).
    static (bool iface, HashSet<string> members) ReadClass(string path)
    {
        using var r = new BinaryReader(File.OpenRead(path));
        ushort U2() { var b = r.ReadBytes(2); return (ushort)(b[0] << 8 | b[1]); }
        int U4() { var b = r.ReadBytes(4); return b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]; }
        r.ReadBytes(8);
        int n = U2();
        var utf8 = new string?[n];
        for (int i = 1; i < n; i++)
        {
            byte tag = r.ReadByte();
            switch (tag)
            {
                case 1: utf8[i] = System.Text.Encoding.UTF8.GetString(r.ReadBytes(U2())); break;
                case 3: case 4: case 9: case 10: case 11: case 12: case 17: case 18: r.ReadBytes(4); break;
                case 5: case 6: r.ReadBytes(8); i++; break;
                case 7: case 8: case 16: case 19: case 20: r.ReadBytes(2); break;
                case 15: r.ReadBytes(3); break;
                default: throw new InvalidDataException($"tag {tag} in {path}");
            }
        }
        int access = U2();
        r.ReadBytes(4);
        r.ReadBytes(2 * U2()); // interfaces
        var members = new HashSet<string>();
        for (int kind = 0; kind < 2; kind++)
            for (int c = U2(); c > 0; c--)
            {
                int acc = U2(); string name = utf8[U2()]!, desc = utf8[U2()]!;
                for (int a = U2(); a > 0; a--) { U2(); r.ReadBytes(U4()); }
                if ((acc & 1) != 0) members.Add(((acc & 8) != 0 ? "static " : "") + name + " " + desc);
            }
        return ((access & 0x200) != 0, members);
    }

    // The module compiles against stubs (the game's classes are Java 25, beyond JDK 21's javac): every public member of
    // every stub must exist in the decompiled game class with the same descriptor and static-ness, and the class must be
    // an interface exactly when the stub is, or the module would fail with a linkage error in the game.
    [Fact]
    public void Stubs_MatchGameClasses()
    {
        const string Game = @"D:\pz-decomp\classes";
        if (!Directory.Exists(Game)) return; // decompiled classes not on this machine
        var stubs = Path.Combine(Root, @"tests\JavaTarget.PZ\out\stubs");
        var files = Directory.GetFiles(stubs, "*.class", SearchOption.AllDirectories)
            .Where(f => !Path.GetRelativePath(stubs, f).StartsWith("trainer")).ToArray();
        Assert.Equal(13, files.Length);
        foreach (var f in files)
        {
            var rel = Path.GetRelativePath(stubs, f);
            var (stubIface, stubMembers) = ReadClass(f);
            var (gameIface, gameMembers) = ReadClass(Path.Combine(Game, rel));
            Assert.True(stubIface == gameIface, rel + " interface flag differs");
            foreach (var m in stubMembers.Where(m => !m.StartsWith("<init>")))
                Assert.True(gameMembers.Contains(m), $"{rel}: {m} not in the game class");
        }
    }

    [Fact]
    public void Bridge_PipeRoundTrip()
    {
        using var run = Start();
        var (pipe, reader, writer) = ConnectJava(run);
        using (pipe)
        {
            Assert.Equal("echo {\"Type\":\"connected\"}", ReadLine(reader)); // pipe.cpp's synthetic line, through poll()
            writer.WriteLine("{\"Type\":\"ping\",\"Text\":\"äö €\"}");
            Assert.Equal("echo {\"Type\":\"ping\",\"Text\":\"äö €\"}", ReadLine(reader)); // UTF-8 both ways
        }
    }

    [Fact]
    public void Module_TicksOnGameThread()
    {
        using var run = Start();
        var (pipe, reader, writer) = ConnectJava(run);
        using (pipe)
        {
            Assert.Equal("echo {\"Type\":\"connected\"}", ReadLine(reader));
            Thread.Sleep(500);
            var s = Stats(reader, writer);
            Assert.Equal(1, s["inits"]);
            Assert.True(s["ticks"] > 10, "ticks " + s["ticks"]);
            Assert.Equal(0, s["offThread"]); // init, recv and tick all ran on "MainThread"
        }
    }

    [Fact]
    public void Module_SecondStart_ReturnsOne_OnePipe_OneTick()
    {
        using var run = Start();
        var dir2 = Directory.CreateDirectory(Path.Combine(run.Dir, "again")).FullName;
        var second = Path.Combine(dir2, "Bootstrap2.dll"); // the injector skips a Bootstrap.dll that is already loaded
        File.Copy(Path.Combine(run.Dir, "Bootstrap.dll"), second);
        Assert.Equal(0, InjectJava(run, second));
        Assert.True(WaitUntil(() => run.BootstrapLog(dir2).Contains("-> ")), "bootstrap.log: " + run.BootstrapLog(dir2));
        Assert.Contains("-> 1", run.BootstrapLog(dir2));
        var (pipe, reader, writer) = ConnectJava(run);
        using (pipe)
        {
            Assert.Equal("echo {\"Type\":\"connected\"}", ReadLine(reader));
            var a = Stats(reader, writer);
            Thread.Sleep(1000);
            var b = Stats(reader, writer);
            Assert.Equal(1, b["inits"]);
            // One pump: at most one tick per frame (a second pump would double it).
            int ticks = b["ticks"] - a["ticks"], frames = b["frames"] - a["frames"];
            Assert.True(frames > 20 && ticks <= frames + 1, $"ticks {ticks} frames {frames}");
        }
    }

    [Fact]
    public void Module_NewLuaState_InitsAgain_AndSaysHello()
    {
        using var run = Start();
        var (pipe, reader, writer) = ConnectJava(run);
        using (pipe)
        {
            Assert.Equal("echo {\"Type\":\"connected\"}", ReadLine(reader));
            writer.WriteLine("newstate");
            // The new state's host never saw the client's connect: it gets a synthetic one.
            Assert.Equal("echo {\"Type\":\"connected\"}", ReadLine(reader));
            Assert.Equal(2, Stats(reader, writer)["inits"]);
        }
        Assert.Contains("new Lua state", run.BridgeLog);
    }

    // An error is logged once until it changes, but again in a new Lua state (the same init.lua or adapter error after a
    // new game start is the line the tester needs).
    [Fact]
    public void Module_SameErrorInNewState_LoggedAgain()
    {
        using var run = Start();
        var (pipe, reader, writer) = ConnectJava(run);
        using (pipe)
        {
            Assert.Equal("echo {\"Type\":\"connected\"}", ReadLine(reader));
            writer.WriteLine("fail");
            writer.WriteLine("fail");
            Stats(reader, writer);
            writer.WriteLine("newstate");
            Assert.Equal("echo {\"Type\":\"connected\"}", ReadLine(reader));
            writer.WriteLine("fail");
            Stats(reader, writer);
        }
        int Count() => run.BridgeLog.Split('\n').Count(l => l.Contains("trainer_recv: boom"));
        Assert.True(WaitUntil(() => Count() == 2), "bridge.log: " + run.BridgeLog);
    }
}
