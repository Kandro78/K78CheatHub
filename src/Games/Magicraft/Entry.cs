using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using HarmonyLib;
using MagicraftCheatMenu;
using Trainer.Core;
using UnityEngine;
using Kind = Trainer.Core.CheatKind;

namespace TrainerModule
{
    // Called by the bootstrap's Mono route (static int M(string)) on its own thread, not Unity's main thread: nothing
    // here touches Unity or ECS. Runs the Magicraft Cheat Menu's own code in a game without BepInEx: its Harmony
    // patches, its per-frame upkeep (Cheats.Tick, ECS writes on the main thread) and its menu rows, without its IMGUI
    // window or config file.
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
                    var harmony = new Harmony("trainerapp.magicraft");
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
            // The mod loaded by BepInEx would patch every cheat twice.
            if (AppDomain.CurrentDomain.GetAssemblies().Any(a => a.GetName().Name == "MagicraftCheatMenu")
                || Harmony.GetAllPatchedMethods().Any(m => Harmony.GetPatchInfo(m)?.Owners.Contains(Plugin.Guid) == true))
                throw new InvalidOperationException("the Magicraft Cheat Menu mod is loaded in this game (BepInEx); turn BepInEx off");

            // At build time the tabs only call L.T and read the Cheats fields (plain statics), no Unity API.
            var rec = new Recorder(L.T, TakeMessage);
            new Menu(rec).BuildPages(L.T, () => { foreach (var r in ItemRows()) rec.Add(r); });
            var rows = rec.Rows;

            pipe = new PipeServer(pipeName, m => host?.Enqueue(m));
            host = new Host(rows, new MagicraftGameState(), harmony, m => pipe.Send(m), "Magicraft", GameVersion); // read in each hello, on the main thread
            host.Init();
            MagicraftCheatMenu.Patches.Apply(harmony); // as Plugin.Awake: one class at a time, a failing one only disables its cheat
            // TimeScaleMgr.LateUpdate (Assembly-CSharp, read with ILSpy: only calls UpdateTimeScaleDate) runs once a frame on
            // the main thread, also while the game is paused; GameMgr.Awake initialises it with the other managers, so
            // it runs from the main menu (the camp behind it) on. The mod's Plugin.Update stand-in.
            var late = AccessTools.DeclaredMethod(typeof(TimeScaleMgr), "LateUpdate")
                ?? throw new MissingMethodException("TimeScaleMgr.LateUpdate not found (game update?)");
            harmony.Patch(late, postfix: new HarmonyMethod(typeof(Entry), nameof(AfterLateUpdate)));
            pipe.Start();
            Log("started, pipe " + pipeName + ", " + rows.Count + " rows");
            return host;
        }

        static void AfterLateUpdate()
        {
            try { Cheats.Tick(); }
            catch (Exception e) { Cheats.ReportError(e); } // as Plugin.Update: logged once, the game keeps running
            host?.Tick();
            KeepRunningWhileConnected();
        }

        // GameMgr's start coroutine sets Application.runInBackground = false 0.5 s after start (decompiled GameMgr.cs:472),
        // so the game, and with it this tick, stops while the app has focus. Kept on while an app is connected (as the
        // mod's self-test does every frame); the game's value comes back on disconnect. Before the first tick with focus
        // the hello can't arrive.
        static bool? gameRunInBackground;

        static void KeepRunningWhileConnected()
        {
            try
            {
                if (host?.Connected == true)
                {
                    if (gameRunInBackground == null) gameRunInBackground = Application.runInBackground;
                    Application.runInBackground = true;
                }
                else if (gameRunInBackground is bool was)
                {
                    Application.runInBackground = was;
                    gameRunInBackground = null;
                }
            }
            catch (Exception e) { LogOnce("runInBackground: " + e.Message); }
        }

        // The mod's message line (Cheats.Message) as the app's result text; cleared so the next action starts empty.
        static string TakeMessage()
        {
            string m = Cheats.LastMessage;
            Cheats.LastMessage = "";
            return m;
        }

        // The Items tab: the mod's item browser (all five categories in one list, the app's filter box for its search),
        // its "Click puts it" slot picker for wands and its "All of stage" wand buttons.
        static int wandTarget; // 0: at my feet, n: wand slot n

        internal static Row[] ItemRows()
        {
            var entries = new Dictionary<string, ItemCatalog.Entry>();
            var items = new Row(Kind.List, L.T("Items"));
            items.Info.Verbs = new[] { "Give" };
            items.Info.Tip = L.T("Click to drop it at your feet.") + " " + L.T("Click to add the curse.");
            items.Source = () =>
            {
                entries.Clear();
                if (!ItemCatalog.Ready) return new string[0];
                ItemCatalog.Rebuild(); // as the mod on opening its menu: names follow a language change
                var lines = new List<string>();
                foreach (ItemCatalog.Category c in Enum.GetValues(typeof(ItemCatalog.Category)))
                    foreach (var e in ItemCatalog.Get(c))
                    {
                        string key = (int)e.Type + ":" + e.Id;
                        entries[key] = e;
                        lines.Add(key + "\t" + e.Name + "  #" + e.Id + "  (" + L.T(c.ToString()) + ")");
                    }
                return lines.ToArray();
            };
            items.Run = (v, a, k) =>
            {
                RequireRun();
                if (k == null) throw new ArgumentException("pick an item first");
                if (!entries.TryGetValue(k, out var e)) throw new InvalidOperationException("the list changed, pick the item again");
                return Recorder.Said(items.Info.Name, null, () =>
                {
                    if (e.Type == ItemType.Curse)
                        Cheats.AddCurse(e.Id, e.Name);
                    else if (e.Type == ItemType.Wand && wandTarget > 0)
                    {
                        int slots = PlayerMgr.Inst.Wands.Count;
                        if (wandTarget > slots) throw new InvalidOperationException(L.F("You have {0} wand slots.", slots));
                        Cheats.EquipWand(wandTarget - 1, e.Id, e.Name);
                    }
                    else
                        Cheats.Spawn(e.Type, e.Id, e.Name);
                }, TakeMessage);
            };

            var target = new Row(Kind.Number, L.T("Click puts it")) { ReadValue = () => wandTarget };
            target.Info.Options = new[] { L.T("At my feet") + "=0" }
                .Concat(Enumerable.Range(1, Cheats.MaxWandSlots).Select(i => L.F("Slot {0}", i) + "=" + i)).ToArray();
            target.Info.Max = Cheats.MaxWandSlots;
            target.Info.Default = 0;
            target.Info.Tip = L.T("A wand already in that slot drops to the ground. Its spells move into the new one.");
            target.Run = (v, a, k) => { wandTarget = Math.Max(0, Math.Min(Cheats.MaxWandSlots, (int)Math.Round(v))); return null; };
            target.Stop = () => wandTarget = 0;

            var stage = new Row(Kind.Action, L.T("All of stage"));
            stage.Info.ArgsHint = stage.Info.Name + "=n";
            stage.Run = (v, a, k) =>
            {
                RequireRun();
                if (ItemCatalog.WandStages.Count == 0) ItemCatalog.Rebuild();
                int n = Recorder.Int(a, "n");
                if (!ItemCatalog.WandStages.Contains(n)) throw new ArgumentException(string.Join(", ", ItemCatalog.WandStages));
                return Recorder.Said(stage.Info.Name, null, () => Cheats.SpawnWandsOfStage(n), TakeMessage);
            };
            return new[] { items, target, stage };
        }

        static void RequireRun()
        {
            if (!Cheats.InRun) throw new InvalidOperationException(L.T("Start a run to spawn items. They drop at your feet."));
            if (!ItemCatalog.Ready) throw new InvalidOperationException(L.T("Item data isn't loaded yet."));
        }

        // Called by the host for each hello, inside Tick on Unity's main thread (Unity API, never on the bootstrap thread).
        static string GameVersion()
        {
            try { return Application.version; }
            catch (Exception e) { LogOnce("version not read: " + e.Message); return "?"; }
        }

        static readonly HashSet<string> logged = new HashSet<string>();
        public static void LogOnce(string line) { lock (logged) if (!logged.Add(line)) return; Log(line); }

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

    class MagicraftGameState : IGameState
    {
        public int NetMode => 0; // no multiplayer state looked for; the mod's MarkCheatUsed still flags cheated runs for the leaderboard
        public bool GameMenu => !Cheats.InGame; // main menu or loading: actions answer "load a save first"
        public bool Foreground => Application.isFocused;
        // The app's key names as Unity KeyCodes (UnityKey: D1 -> Alpha1, NumPad1 -> Keypad1). The legacy Input
        // class works in this game: GameMgr.Update reads Input.GetKeyDown for its debug shortcuts.
        public bool KeyDown(string key) => UnityKey.Name(key) is string n && Enum.TryParse<KeyCode>(n, true, out var k) && Input.GetKey(k);
    }
}
