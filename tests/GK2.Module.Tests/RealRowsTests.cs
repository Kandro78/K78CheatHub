using System;
using System.IO;
using System.Linq;
using System.Reflection;
using GK2CheatMenu;
using TrainerModule;
using Xunit;

public class RealRowsTests
{
    static bool NoGameText(ref bool __result) { __result = false; return false; }

    [Fact]
    public void RealPages_DumpCheatTexts()
    {
        // The game's DLLs are compile-time only; load them from the game folder (types only, Unity never starts).
        string managed = new[] { @"G:\", @"F:\" }.Select(d => d + @"SteamLibrary\steamapps\common\Graveyard Keeper 2\GraveyardKeeper2_Data\Managed").First(Directory.Exists);
        ResolveEventHandler h = (s, e) =>
        {
            var p = Path.Combine(managed, new AssemblyName(e.Name).Name + ".dll");
            return File.Exists(p) ? Assembly.LoadFrom(p) : null;
        };
        AppDomain.CurrentDomain.AssemblyResolve += h;
        var harmony = new HarmonyLib.Harmony("test.gk2.realrows");
        try
        {
            // Stand-in for the game's localisation (it needs the Unity engine): no vanilla term, so Loc.Get gives the mod's own English text.
            harmony.Patch(Assembly.LoadFrom(Path.Combine(managed, "LazyBearTechnology.dll")).GetType("LazyBearTechnology.LLBase").GetMethod("HasL"),
                prefix: new HarmonyLib.HarmonyMethod(typeof(RealRowsTests), nameof(NoGameText)));
            // as Entry.Build, with its own Label (the mod's Loc.Get)
            var label = (Func<string, string>)Delegate.CreateDelegate(typeof(Func<string, string>),
                typeof(Entry).GetMethod("Label", BindingFlags.NonPublic | BindingFlags.Static));
            var rec = new Recorder(label);
            new Menu(rec).BuildPages(label, () => rec.Add(Entry.ItemRow()));
            Assert.True(rec.Rows.Count > 50, rec.Rows.Count + " rows");
            Assert.Equal(0, Balance.ChangedCount); // connecting must not change the game
            CheatTexts.Dump("Graveyard Keeper 2", rec.Rows.Select(r => r.Info));
        }
        finally { harmony.UnpatchAll(harmony.Id); AppDomain.CurrentDomain.AssemblyResolve -= h; }
    }
}
