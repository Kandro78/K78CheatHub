using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.Loader;
using HarmonyLib;

namespace CoreClrTarget.Module;

// Bootstrap coreclr route, as STS2.Module: StartNative (loaded into Default) hands over to Entry.Start in the ALC that
// holds the game assembly CoreClrGame.
public static class Native
{
    [UnmanagedCallersOnly]
    public static int StartNative(IntPtr utf8Arg) =>
        TrainerModule.AlcStart.Run(utf8Arg, "CoreClrGame", "CoreClrTarget.Module.Entry", "CoreClrTarget.Module.dll");
}

public static class Entry
{
    static bool started;

    static void Log(string line) =>
        File.AppendAllText(Path.Combine(Path.GetDirectoryName(typeof(Entry).Assembly.Location)!, "module.log"), line + "\n");

    // 0 started, 1 already running, else failed.
    public static int Start(string pipeName)
    {
        if (started) return 1;
        started = true;
        var target = Type.GetType("Target, CoreClrGame", throwOnError: true)!; // resolved in this module's ALC
        new Harmony("trainer.coreclrtarget").Patch(AccessTools.Method(target, "Value"), postfix: new HarmonyMethod(typeof(Entry), nameof(Postfix)));
        Log($"started {AssemblyLoadContext.GetLoadContext(typeof(Entry).Assembly)!.Name} {pipeName}");
        return 0;
    }

    static void Postfix(ref int __result) => __result = 2;
}
