using System;
using System.Collections.Generic;
using System.Reflection;
using HarmonyLib;
using UnityEngine.EventSystems;
using VampireSurvivorsCheatMenu;

namespace TrainerModule
{
    // The per-frame method HubPlugin hooks (Il2CppPlugin.Start).
    public static class Native
    {
        // EventSystem.Update runs every frame from the main menu on (task 2 probe).
        internal static MethodBase PerFrame() => AccessTools.Method(typeof(EventSystem), "Update");
    }

    // The Vampire Survivors Cheat Menu's cheats inside the game's BepInEx (HubPlugin), without the mod: its Patches and Cheats.Tick (its MenuBehaviour.Update
    // minus the menu, pad and hotkeys), with the app's rows instead of its F1 menu. The constructor touches no interop type.
    sealed class Entry : IGameModule
    {
        const string ModHarmonyId = "kandro78.vampiresurvivors.cheatmenu";

        public string Name => "Vampire Survivors";

        public string Version()
        {
            try { return UnityEngine.Application.version; }
            catch (Exception e) { Il2CppStart.LogOnce("version not read: " + e.Message); return "?"; }
        }

        public IEnumerable<ICheat> Rows() => TrainerModule.Rows.All();

        // As the mod's Plugin.Load; each patch is applied on its own and a failing one is logged (Patches.Patch).
        public void ApplyPatches() => VampireSurvivorsCheatMenu.Patches.Apply(new Harmony("kandro78.vampiresurvivors.trainer"));

        // As the mod's Plugin update: its cheats, then the weapon opacity pass.
        public void Tick() { Cheats.Tick(); WeaponOpacity.Tick(Cheats.Game, Cheats.InRun); }

        public string CheckInterop()
        {
            // The mod would patch every cheat twice (HubPlugin's BepInIncompatibility normally keeps the plugin from loading at all).
            if (Harmony.HasAnyPatches(ModHarmonyId))
                throw new InvalidOperationException("the Vampire Survivors Cheat Menu mod is running in this game; remove it from BepInEx\\plugins first");
            return InteropCheck.FirstMissing();
        }
    }
}
