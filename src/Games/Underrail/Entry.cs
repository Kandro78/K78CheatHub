using System;
using System.IO;
using System.Linq;
using HarmonyLib;
using Microsoft.Xna.Framework;
using Microsoft.Xna.Framework.Input;
using Trainer.Core;

namespace TrainerModule
{
    // Called by the bootstrap through ExecuteInDefaultAppDomain (static int M(string)).
    // Runs the Underrail Cheat Menu's own code: its patches, its per-frame upkeep and its menu rows, without its F8 window.
    public static class Entry
    {
        const string ModHarmonyId = "kandro78.underrail.cheatmenu";
        static Host? host;
        static PipeServer? pipe;
        internal static tb? GameInstance;
        static bool wasConnected;
#if HUBTEST
        static bool resumed;
        static int menuFrames;
#endif

        public static int Start(string pipeName)
        {
            try
            {
                return ModuleStart.Run(() =>
                {
                    var harmony = new Harmony("trainerapp.underrail");
                    try { return Build(harmony, pipeName); }
                    catch
                    {
                        harmony.UnpatchAll(harmony.Id); // a later retry starts clean instead of patching twice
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
            // The mod started through its own launcher or BepInEx would run every patch twice.
            if (Harmony.GetAllPatchedMethods().Any(m => Harmony.GetPatchInfo(m)?.Owners.Contains(ModHarmonyId) == true))
                throw new InvalidOperationException("the Underrail Cheat Menu mod is already running in this game");

            var dir = Path.GetDirectoryName(typeof(Entry).Assembly.Location)!;
            UnderrailCheats.Log.Init(Path.Combine(dir, "mod.log")); // the mod's own log, next to the module
            UnderrailCheats.Patches.MenuKey = false; // no F8 window, no mod hotkeys: the app is the menu
            UnderrailCheats.Patches.Apply(harmony); // settings stay in memory (Settings.Load is never called, Save does nothing)

            var window = new UnderrailCheats.CheatWindow();
            UnderrailCheats.MenuContent.Build(window);
            window.GroupPrefix = "Sandbox: ";
            UnderrailCheats.MenuContent.BuildSandbox(window); // the mod's second tab set

            pipe = new PipeServer(pipeName, m => host?.Enqueue(m));
            // The assembly says 0.1.0.0; dm9.d is the version the main menu shows (obfuscated name, may move in an update).
            host = new Host(window.Rows, new UnderrailGameState(), harmony, m => pipe.Send(m), "Underrail", dm9.d?.ToString() ?? "?");
            host.Init();
            harmony.Patch(AccessTools.Method(typeof(tb), "Update", new[] { typeof(GameTime) }),
                postfix: new HarmonyMethod(typeof(Entry), nameof(AfterUpdate)));
            pipe.Start();
            Log("started, pipe " + pipeName + ", " + window.Rows.Count + " rows");
            return host;
        }

        static void AfterUpdate(tb __instance)
        {
            GameInstance = __instance;
            try
            {
                host?.Tick();
                bool connected = host?.Connected == true;
                if (connected && __instance.IsActive) UnderrailCheats.Sandbox.HoverKeep();
                // The sandbox's drop-down settings (damage rolls, screen tint, music) and an armed tile click have no off of their own.
                if (wasConnected && !connected) { UnderrailCheats.Sandbox.Reset(); UnderrailCheats.Patches.TileClick = null; }
                wasConnected = connected;
#if HUBTEST
                // Test build only (-p:HubTest=1, testing\ur-hub-sandbox.ps1, never packaged): Resume Last Saved from the
                // main menu without the mouse, as the mod's self-test does (the click handler of the menu's button, a8k.d).
                if (!resumed && UnderrailCheats.Game.Player == null && ++menuFrames > 300 && bpo.GetService<bcm>()?.aau() is a8k menu)
                {
                    resumed = true;
                    AccessTools.Method(typeof(a8k), "d", new[] { typeof(object), typeof(b25) }).Invoke(menu, new object[] { null, null });
                    Log("hubtest: resume last saved");
                }
#endif
            }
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

    class UnderrailGameState : IGameState
    {
        public int NetMode => 0; // single-player only
        public bool GameMenu => UnderrailCheats.Game.Player == null;
        public bool Foreground => Entry.GameInstance?.IsActive == true;
        public bool KeyDown(string key) => Enum.TryParse<Keys>(key, true, out var k) && Keyboard.GetState().IsKeyDown(k);
    }
}
