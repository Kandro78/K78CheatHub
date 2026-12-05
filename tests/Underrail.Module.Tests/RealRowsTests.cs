using System;
using System.IO;
using System.Linq;
using System.Reflection;
using Xunit;

public class RealRowsTests
{
    static bool EmptyCatalog(ref System.Collections.Generic.SortedDictionary<string, System.Collections.Generic.List<System.Collections.Generic.KeyValuePair<string, string>>> __result)
    {
        __result = new System.Collections.Generic.SortedDictionary<string, System.Collections.Generic.List<System.Collections.Generic.KeyValuePair<string, string>>>();
        return false;
    }

    [Fact]
    public void RealMenu_DumpsCheatTexts()
    {
        // underrail.exe is compile-time only; load it from the game folder (types only, the game never starts).
        ResolveEventHandler h = (s, e) =>
        {
            var p = Path.Combine(@"G:\SteamLibrary\steamapps\common\Underrail", new AssemblyName(e.Name).Name + ".exe");
            return File.Exists(p) ? Assembly.LoadFrom(p) : null;
        };
        AppDomain.CurrentDomain.AssemblyResolve += h;
        var harmony = new HarmonyLib.Harmony("test.underrail.realrows");
        try
        {
            // The creature catalog reads the game's blueprint folder through its service locator: empty offline (only list entries, no texts).
            harmony.Patch(HarmonyLib.AccessTools.Method(typeof(UnderrailCheats.Game), "CreatureCatalog"),
                prefix: new HarmonyLib.HarmonyMethod(typeof(RealRowsTests), nameof(EmptyCatalog)));
            var w = new UnderrailCheats.CheatWindow();
            UnderrailCheats.MenuContent.Build(w);
            w.GroupPrefix = "Sandbox: ";
            UnderrailCheats.MenuContent.BuildSandbox(w);
            Assert.True(w.Rows.Count > 200, w.Rows.Count + " rows");
            CheatTexts.Dump("Underrail", w.Rows.Select(r => r.Info));
        }
        finally { harmony.UnpatchAll(harmony.Id); AppDomain.CurrentDomain.AssemblyResolve -= h; }
    }
}
