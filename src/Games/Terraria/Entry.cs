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

        public static int Start(string pipeName)
        {
            try
            {
                return ModuleStart.Run(() =>
                {
                    var harmony = new Harmony("trainerapp.terraria");
                    try { return Build(harmony, pipeName); }
                    catch
                    {
                        harmony.UnpatchAll(harmony.Id); // a later retry starts clean instead of patching twice
                        ResetHook.Clear();
                        throw;
                    }
                });
            }
            catch (Exception e)
            {
                Log("start failed: " + e);
                return 2;
            }
        }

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

        // Next to the module in the app's folder, never in the game folder.
        public static void Log(string line)
        {
            try
            {
                var dir = Path.GetDirectoryName(typeof(Entry).Assembly.Location)!;
                File.AppendAllText(Path.Combine(dir, "module.log"), DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss ") + line + Environment.NewLine);
            }
            catch (IOException) { }
        }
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
