using System;
using System.Reflection;
using Awaken.TG.Main.Scenes.SceneConstructors;
using Awaken.TG.MVC;
using BepInEx;
using BepInEx.Unity.IL2CPP;
using HarmonyLib;

namespace TrainerModule
{
    // Loaded by the player's own BepInEx 6 IL2CPP from BepInEx\plugins\K78CheatHub.
    // Skipped automatically if the Tainted Grail Cheat Menu mod is already installed in BepInEx\plugins.
    [BepInPlugin("kandro78.cheathub.taintedgrail", "K78 Cheat Hub (Tainted Grail)", "1.0.0")]
    [BepInIncompatibility("kandro78.taintedgrail.cheatmenu")]
    public sealed class HubPlugin : BasePlugin
    {
        public override void Load()
        {
            try
            {
                Il2CppStart.StartInLoader(
                    Trainer.Core.Protocol.PipeName(Environment.ProcessId),
                    new Entry(),
                    new ReadyMainThread(Native.PerFrame));
            }
            catch (Exception e) { Il2CppStart.Log("start failed: " + e); }
        }
    }

    // Waits until CommonReferences.Get is registered before firing Il2CppStart's first tick, because
    // HeroItems..cctor() reads CommonReferences.Get.AudioConfig during InteropCheck.FirstMissing().
    sealed class ReadyMainThread : IMainThread
    {
        static Action? tick;
        static bool ready;
        readonly Func<MethodBase> target;

        public ReadyMainThread(Func<MethodBase> target) { this.target = target; }

        public void Hook(Action t)
        {
            tick = t;
            new Harmony("kandro78.cheathub.frame").Patch(
                target(),
                postfix: new HarmonyMethod(typeof(ReadyMainThread).GetMethod(nameof(Postfix), BindingFlags.NonPublic | BindingFlags.Static)));
        }

        static void Postfix()
        {
            try
            {
                if (!ready)
                {
                    if (World.Services == null || CommonReferences.Get == null) return;
                    ready = true;
                }
                tick?.Invoke();
            }
            catch (Exception e) { Il2CppStart.LogOnce("frame hook error: " + e.Message); }
        }
    }
}
