using System;
using System.Collections.Generic;
using System.Reflection;
using HarmonyLib;
using TaintedGrailCheatMenu;
using UnityEngine.EventSystems;

namespace TrainerModule
{
    public static class Native
    {
        internal static MethodBase PerFrame() => AccessTools.Method(typeof(EventSystem), "Update");
    }

    sealed class Entry : IGameModule
    {
        const string ModHarmonyId = "kandro78.taintedgrail.cheatmenu";

        public string Name => "Tainted Grail";

        public string Version()
        {
            try { return UnityEngine.Application.version; }
            catch (Exception e) { Il2CppStart.LogOnce("version not read: " + e.Message); return "?"; }
        }

        public IEnumerable<ICheat> Rows() => TrainerModule.Rows.All();

        public void ApplyPatches()
        {
            Plugin.LoadSavedWaypoints();
            Plugin.LoadSavedGearEdits();
            TaintedGrailCheatMenu.Patches.Apply(new Harmony("kandro78.taintedgrail.trainer"));
        }

        public void Tick() => Cheats.Tick();

        public string CheckInterop()
        {
            if (Harmony.HasAnyPatches(ModHarmonyId))
                throw new InvalidOperationException("the Tainted Grail Cheat Menu mod is running in this game; remove it from BepInEx\\plugins first");
            return InteropCheck.FirstMissing();
        }
    }
}
