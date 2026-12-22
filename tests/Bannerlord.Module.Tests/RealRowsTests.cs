using System;
using System.IO;
using System.Linq;
using System.Reflection;
using BannerlordCheatMenu;
using TrainerModule;
using Xunit;

public class RealRowsTests
{
    [Fact]
    public void RealCatalog_DumpsCheatTexts()
    {
        // The TaleWorlds DLLs are compile-time only; load them from the game folder (types only, the engine never starts).
        const string game = @"SteamLibrary\steamapps\common\Mount & Blade II Bannerlord";
        string root = Environment.GetEnvironmentVariable("GameDir")
            ?? new[] { @"G:\" + game, @"F:\" + game }.First(dir => File.Exists(Path.Combine(dir, @"bin\Win64_Shipping_Client\Bannerlord.exe")));
        string bin = Path.Combine(root, @"bin\Win64_Shipping_Client");
        ResolveEventHandler h = (s, e) =>
        {
            var p = Path.Combine(bin, new AssemblyName(e.Name).Name + ".dll");
            return File.Exists(p) ? Assembly.LoadFrom(p) : null;
        };
        AppDomain.CurrentDomain.AssemblyResolve += h;
        try
        {
            var tabs = CheatCatalog.Build();
            tabs.RemoveAll(t => t.Name == Loc.T("{=bcm_tab_settings}Settings")); // as Entry.Build
            var rows = Recorder.Rows(tabs);
            Assert.True(rows.Count > 50, rows.Count + " rows");
            CheatTexts.Dump("Bannerlord", rows.Select(r => r.Info));
        }
        finally { AppDomain.CurrentDomain.AssemblyResolve -= h; }
    }
}
