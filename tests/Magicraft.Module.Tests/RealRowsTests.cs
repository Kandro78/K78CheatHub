using System;
using System.IO;
using System.Linq;
using System.Reflection;
using MagicraftCheatMenu;
using TrainerModule;
using Xunit;

public class RealRowsTests
{
    [Fact]
    public void RealPages_DumpCheatTexts()
    {
        // The game's DLLs are compile-time only; load them from the game folder (types only, Unity never starts).
        // Offline the game's language setting can't be read, so L.T answers its English key.
        var managed = Environment.GetEnvironmentVariable("GameManaged")
            ?? @"G:\SteamLibrary\steamapps\common\Magicraft\Magicraft_Data\Managed";
        ResolveEventHandler h = (s, e) =>
        {
            var p = Path.Combine(managed, new AssemblyName(e.Name).Name + ".dll");
            return File.Exists(p) ? Assembly.LoadFrom(p) : null;
        };
        AppDomain.CurrentDomain.AssemblyResolve += h;
        try
        {
            var rec = new Recorder(L.T); // as Entry.Build
            new Menu(rec).BuildPages(L.T, () => { foreach (var r in Entry.ItemRows()) rec.Add(r); });
            Assert.True(rec.Rows.Count > 40, rec.Rows.Count + " rows");
            CheatTexts.Dump("Magicraft", rec.Rows.Select(r => r.Info));
        }
        finally { AppDomain.CurrentDomain.AssemblyResolve -= h; }
    }
}
