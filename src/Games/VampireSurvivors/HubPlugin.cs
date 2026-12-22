using System;
using BepInEx;
using BepInEx.Unity.IL2CPP;
using HarmonyLib;
using VampireSurvivors.Objects;

namespace TrainerModule
{
    // The hub's route: BepInEx (the player's own install) loads this from BepInEx\plugins\K78CheatHub; the module then
    // runs on BepInEx's runtime and interop assemblies, and the app connects to its pipe. BepInEx skips it beside the
    // Vampire Survivors Cheat Menu mod, which would patch every cheat twice.
    [BepInPlugin("kandro78.cheathub.vampiresurvivors", "K78 Cheat Hub (Vampire Survivors)", "1.0.0")]
    [BepInIncompatibility("kandro78.vampiresurvivors.cheatmenu")]
    public sealed class HubPlugin : BasePlugin
    {
        public override void Load()
        {
            // The game initializes its save before the first frame, when the shared start applies the mod's patches: without
            // this early hook the hub sees no save in the main menu (every Profile row was dead there, found 2026-12-22).
            try
            {
                new Harmony("kandro78.vampiresurvivors.trainer.save").Patch(AccessTools.Method(typeof(PlayerOptions), "Initialize"),
                    postfix: new HarmonyMethod(typeof(HubPlugin), nameof(SaveReady)));
            }
            catch (Exception e) { Il2CppStart.Log("save hook failed, Profile rows only work in a run: " + e); }
            Il2CppPlugin.Start(() => new Entry(), Native.PerFrame);
        }

        static void SaveReady(PlayerOptions __instance) => VampireSurvivorsCheatMenu.Cheats.Options = __instance;
    }
}
