using System;
using System.Reflection;

// The real seams behind Il2CppStart, compiled into the game modules only (the tests replace them). Nothing here is run offline.
namespace TrainerModule
{
    // The BepInEx plugin route (each module's HubPlugin.Load): BepInEx has set up Il2CppInterop and Harmony support, so this
    // only names the pipe after this process (as the app's Protocol.PipeName) and patches the per-frame method.
    public static class Il2CppPlugin
    {
        public static void Start(Func<IGameModule> game, Func<MethodBase> perFrame)
        {
            try { Il2CppStart.StartInLoader(Trainer.Core.Protocol.PipeName(Environment.ProcessId), game(), new HarmonyMainThread(perFrame)); }
            catch (Exception e) { Il2CppStart.Log("start failed: " + e); }
        }
    }

    // A Harmony postfix on the module's per-frame method (EventSystem.Update; neither mod patches it), through BepInEx's
    // Il2CppInterop Harmony support.
    sealed class HarmonyMainThread : IMainThread
    {
        static Action? tick;
        readonly Func<MethodBase> target;

        public HarmonyMainThread(Func<MethodBase> target) { this.target = target; }

        public void Hook(Action t)
        {
            tick = t;
            new HarmonyLib.Harmony("kandro78.cheathub.frame").Patch(target(), postfix: new HarmonyLib.HarmonyMethod(typeof(HarmonyMainThread).GetMethod(nameof(Postfix), BindingFlags.NonPublic | BindingFlags.Static)));
        }

        static void Postfix()
        {
            try { tick?.Invoke(); }
            catch (Exception) { } // Il2CppStart's tick logs its own errors; nothing may escape into the game's frame
        }
    }
}
