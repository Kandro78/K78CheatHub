using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using GK2CheatMenu;
using HarmonyLib;
using Trainer.Core;
using UnityEngine;
using Kind = Trainer.Core.CheatKind;

namespace TrainerModule
{
    // Called by the bootstrap's Mono route (static int M(string)) on its own thread, not Unity's main thread: nothing
    // here touches Unity. Runs the GK2 Cheat Menu's own code in a game without BepInEx: its Harmony patches, its
    // per-frame upkeep (Cheats.Tick) and its menu rows, without its uGUI window or config file.
    public static class Entry
    {
        static Host? host;
        static PipeServer? pipe;

        public static int Start(string pipeName) =>
            ModuleCommon.Start("trainerapp.gk2", pipeName, Build);

        static Host Build(Harmony harmony, string pipeName)
        {
            // The mod loaded by BepInEx would patch every cheat twice.
            if (AppDomain.CurrentDomain.GetAssemblies().Any(a => a.GetName().Name == "GK2CheatMenu")
                || Harmony.GetAllPatchedMethods().Any(m => Harmony.GetPatchInfo(m)?.Owners.Contains(Plugin.Guid) == true))
                throw new InvalidOperationException("the GK2 Cheat Menu mod is loaded in this game (BepInEx); turn BepInEx off");

            var rec = new Recorder(Label);
            new Menu(rec).BuildPages(Label, () => rec.Add(ItemRow()));
            var rows = rec.Rows;

            pipe = new PipeServer(pipeName, m => host?.Enqueue(m));
            host = new Host(rows, new GK2GameState(), harmony, m => pipe.Send(m), "Graveyard Keeper 2", GameVersion); // read in each hello, on the main thread
            host.Init();
            GK2CheatMenu.Patches.Apply(harmony); // as Plugin.Awake: one class at a time, a failing one only disables its cheat
            // MainGame.Update (Assembly-CSharp 1.011: calls ModsBootstrap.Tick, SteamWorkshopCreatorConfig.Tick) runs every
            // frame from the main menu on (MainGame.Awake sets gameState MainMenu): the mod's Plugin.Update stand-in.
            var update = AccessTools.DeclaredMethod(typeof(MainGame), "Update")
                ?? throw new MissingMethodException("MainGame.Update not found (game update?)");
            harmony.Patch(update, postfix: new HarmonyMethod(typeof(Entry), nameof(AfterUpdate)));
            pipe.Start();
            Log("started, pipe " + pipeName + ", " + rows.Count + " rows");
            return host;
        }

        static void AfterUpdate()
        {
            try { Cheats.Tick(); }
            catch (Exception e) { LogOnce("tick failed: " + e.Message); } // as Plugin.Update: logged, the game keeps running
            host?.Tick();
#if HUBTEST
            // Test build only (-p:HubTest=1, never packaged): Continue in the main menu, as the mod's self-test presses it.
            if (continued) return;
            UIMainMenuWindow? menu = null;
            try { menu = LazyBearTechnology.LazyUI.GetWindow<UIMainMenuWindow>(); } catch { } // not built yet
            if (menu == null || !menu.IsShown) return;
            continued = true;
            Log("hubtest: Continue");
            menu.OnContinueButtonClicked();
#endif
        }
#if HUBTEST
        static bool continued;
#endif

        // The mod's Loc.Get; an id coming back means the mod has no text for it (logged once).
        static string Label(string id)
        {
            try
            {
                string s = Loc.Get(id);
                if (s == id) LogOnce("no text for " + id);
                return s;
            }
            catch (Exception e)
            {
                LogOnce("Loc.Get(" + id + ") failed: " + e.Message);
                return id;
            }
        }

        // The Items tab: every item the mod's grid shows, searched with the app's filter box.
        static readonly int[] Amounts = { 1, 10, 100 };

        internal static Row ItemRow()
        {
            var r = new Row(Kind.List, "Item");
            r.Info.Verbs = Amounts.Select(n => "Give " + n).Concat(Amounts.Select(n => "Drop " + n)).ToArray();
            r.Info.Tip = "Puts the item in your inventory; what does not fit drops at your feet.";
            var items = new Dictionary<string, Cheats.ItemEntry>();
            r.Source = _ =>
            {
                items.Clear();
                foreach (var e in Cheats.Items)
                    if (Ui.Sprite(e.Def.iconId) != null) items[e.Def.id] = e; // as the mod's grid: no icon, not a real item
                return items.Values.Select(e => e.Def.id + "\t" + Recorder.Clean(e.Info)).ToArray();
            };
            r.Run = (v, a, k) =>
            {
                int verb = Recorder.Verb(v, 2 * Amounts.Length), n = Amounts[verb % Amounts.Length];
                if (k == null) throw new ArgumentException("pick an item first");
                if (!items.TryGetValue(k, out var e)) throw new InvalidOperationException("the list changed, pick the item again");
                return Recorder.Said(r.Info.Name, () => Loc.Get(Cheats.GiveItem(e.Def.id, n, verb >= Amounts.Length) > 0 ? "added" : "dropped", e.Name, n));
            };
            return r;
        }

        // Called by the host for each hello, inside Tick on Unity's main thread (Unity API, never on the bootstrap thread).
        static string GameVersion()
        {
            try { return Application.version; }
            catch (Exception e) { LogOnce("version not read: " + e.Message); return "?"; }
        }

        public static void LogOnce(string line) => ModuleCommon.LogOnce(line);
        public static void Log(string line) => ModuleCommon.Log(line);
    }

    class GK2GameState : IGameState
    {
        public int NetMode => 0; // no multiplayer state found in Assembly-CSharp
        public bool GameMenu => !Cheats.InGame; // main menu or loading: actions answer "load a save first"
        public bool Foreground => Application.isFocused;
        // The app's key names as Unity KeyCodes (UnityKey: D1 -> Alpha1, NumPad1 -> Keypad1)
        public bool KeyDown(string key) => UnityKey.Name(key) is string n && Enum.TryParse<KeyCode>(n, true, out var k) && Input.GetKey(k);
    }
}
