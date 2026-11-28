using System;
using System.Collections.Generic;
using System.Reflection;
using HarmonyLib;
using UnityEngine.EventSystems;
using VampireCrawlersCheatMenu;

namespace TrainerModule
{
    // The per-frame method HubPlugin hooks (Il2CppPlugin.Start).
    public static class Native
    {
        // EventSystem.Update, not the probe's fallback TimeManager.LateUpdate:
        // the mod Harmony-patches that one (game speed), and the hooked method must never be patched as well. The game's
        // whole UI (InputManager's EventSystem, the cards' drag and drop handlers) runs through EventSystem.Update.
        internal static MethodBase PerFrame() => AccessTools.Method(typeof(EventSystem), "Update");
    }

    // The Vampire Crawlers Cheat Menu's cheats inside the game's BepInEx (HubPlugin), without the mod: its Patches and Cheats.Tick (its MenuBehaviour.Update
    // minus the menu and hotkeys), with the app's rows instead of its F1 menu. The constructor touches no interop type.
    sealed class Entry : IGameModule
    {
        const string ModHarmonyId = "kandro78.vampirecrawlers.cheatmenu";

        public string Name => "Vampire Crawlers";

        public string Version()
        {
            try { return UnityEngine.Application.version; }
            catch (Exception e) { Il2CppStart.LogOnce("version not read: " + e.Message); return "?"; }
        }

        public IEnumerable<ICheat> Rows() => TrainerModule.Rows.All();

        // As the mod's Plugin.Load; each patch is applied on its own and a failing one is logged (Patches.Patch).
        public void ApplyPatches() => VampireCrawlersCheatMenu.Patches.Apply(new Harmony("kandro78.vampirecrawlers.trainer"));

        public void Tick() => Cheats.Tick();

        public string CheckInterop()
        {
            // The mod would patch every cheat twice (HubPlugin's BepInIncompatibility normally keeps the plugin from loading at all).
            if (Harmony.HasAnyPatches(ModHarmonyId))
                throw new InvalidOperationException("the Vampire Crawlers Cheat Menu mod is running in this game; remove it from BepInEx\\plugins first");
            return InteropCheck.FirstMissing();
        }
    }
}
