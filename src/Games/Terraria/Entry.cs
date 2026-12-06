using System;
using System.IO;
using System.Linq;
using HarmonyLib;
using Microsoft.Xna.Framework.Input;
using Terraria;
using Trainer.Core;

namespace TrainerModule
{
    // Called by the bootstrap through ExecuteInDefaultAppDomain (static int M(string)).
    public static class Entry
    {
        static Host? host;
        static PipeServer? pipe;

        public static int Start(string pipeName) =>
            ModuleCommon.Start("trainerapp.terraria", pipeName, Build, ResetHook.Clear);

        static Host Build(Harmony harmony, string pipeName)
        {
            pipe = new PipeServer(pipeName, m => host?.Enqueue(m));
            host = new Host(Cheats.All(), new TerrariaGameState(), harmony, m => pipe.Send(m), "Terraria", Main.versionNumber);
            host.NotRunningHint = "load a single-player world first";
            host.Init();
            string[]? names = null;
            host.ItemNames = () => names ??= Enumerable.Range(0, Terraria.ID.ItemID.Count)
                .Select(i => i == 0 ? "" : Lang.GetItemNameValue(i)).ToArray();
#if DEBUG
            host.Extra = DebugProbe.Handle;
#endif
            harmony.Patch(AccessTools.Method(typeof(Main), "DoUpdate"),
                postfix: new HarmonyMethod(typeof(Entry), nameof(AfterUpdate)));
            pipe.Start();
            Log("started, pipe " + pipeName);
            return host;
        }

        static void AfterUpdate()
        {
            try { host?.Tick(); }
            catch (Exception e) { Log("tick: " + e); }
        }

        public static void Log(string line) => ModuleCommon.Log(line);
    }

    class TerrariaGameState : IGameState
    {
        public int NetMode => Main.netMode;
        public bool GameMenu => Main.gameMenu;
        // Focused and not typing (chat, sign, chest name, text fields), so hotkeys don't fire while writing.
        public bool Foreground => Main.instance != null && Main.instance.IsActive && !Main.drawingPlayerChat && !Main.editSign
            && !Main.editChest && !Main.blockInput && Main.CurrentInputTextTakerOverride == null;
        public bool KeyDown(string key) => Enum.TryParse<Keys>(key, true, out var k) && Main.keyState.IsKeyDown(k);
    }
}
