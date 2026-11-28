using System.Diagnostics;
using System.Text;
using Trainer.Core;
using Xunit;

public class InjectTests
{
    static string Root => Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", ".."));

    static string Find(string relDir, string file) =>
        Directory.GetFiles(Path.Combine(Root, relDir), file, SearchOption.AllDirectories)
            .Where(p => !p.Contains($"{Path.DirectorySeparatorChar}obj{Path.DirectorySeparatorChar}"))
            .OrderByDescending(File.GetLastWriteTimeUtc).First();

    [Trait("Category", "Integration")]
    [Theory]
    [InlineData(Inject.Arch.X86, @"tests\InjectTarget\bin", "InjectTarget.exe", "Injector.exe")]
    [InlineData(Inject.Arch.X64, @"tests\InjectTarget64\bin", "InjectTarget64.exe", "Injector64.exe")]
    public void ArchOf_Target_PicksInjector(Inject.Arch expected, string dir, string exe, string injector)
    {
        using var target = Process.Start(new ProcessStartInfo(Find(dir, exe)) { CreateNoWindow = true, UseShellExecute = false })!;
        try
        {
            Thread.Sleep(500);
            Assert.Equal(expected, Inject.ArchOf(target.Id));
            Assert.EndsWith(injector, Inject.Paths(@"C:\app", expected).injector);
        }
        finally { target.Kill(); target.WaitForExit(); }
    }

    [Fact]
    public void ArchOf_GoneProcess_Throws() => Assert.Throws<ArgumentException>(() => Inject.ArchOf(999999));

    [Fact]
    public void Paths_PerArch()
    {
        Assert.Equal((@"C:\app\Injector.exe", @"C:\app\x86\Bootstrap.dll"), Inject.Paths(@"C:\app", Inject.Arch.X86));
        Assert.Equal((@"C:\app\Injector64.exe", @"C:\app\x64\Bootstrap.dll"), Inject.Paths(@"C:\app", Inject.Arch.X64));
    }

    [Fact]
    public void Prepare_WritesConfigBesideChosenBootstrap()
    {
        var tmp = Scratch.Dir("cfg-");
        Directory.CreateDirectory(Path.Combine(tmp, "x64"));
        var boot = Path.Combine(tmp, "x64", "Bootstrap.dll");
        Inject.WriteConfig(boot, "m.dll", "T", "Start", "p");
        var file = Path.Combine(tmp, "x64", "inject.txt");
        Assert.Equal(new[] { "m.dll", "T", "Start", "p" }, File.ReadAllLines(file));
        Assert.NotEqual(0xEF, File.ReadAllBytes(file)[0]); // no BOM
    }
}
