using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using CheatMenu;
using Godot;
using HarmonyLib;
using MegaCrit.Sts2.Core.Debug;

namespace TrainerModule
{
    // The bootstrap's coreclr route calls this on its own thread, with this assembly loaded into the Default ALC. It
    // only hands over (AlcStart, base library types only) to Entry.Start in the ALC that holds the game's sts2.dll.
    public static class Native
    {
        // 0 started, 1 already running, else failed.
        [UnmanagedCallersOnly]
        public static int StartNative(IntPtr utf8Arg) =>
            AlcStart.Run(utf8Arg, "sts2", "TrainerModule.Entry", "Trainer.Core.dll", "STS2.Module.dll");
    }

    // Runs in the game's ALC (its sts2.dll and 0Harmony.dll): the STS2 Cheat Menu's own code in a game without the mod,
    // its Harmony patches and its per-frame upkeep (Cheats.Tick), with the app's rows instead of its F8 menu.
    public static class Entry
    {
        static Host? host;
        static PipeServer? pipe;

        // Called by AlcStart through reflection, which catches what escapes.
        public static int Start(string? pipeName) => Start(pipeName, Build, HookTick);

        static bool tickHooked;

        // StartNative's managed body (build and hook are seams for the tests). Tick is hooked once per process, before
        // Build: a retry after a failed Build never subscribes it twice, and Tick does nothing while host is null.
        internal static int Start(string? pipeName, Func<Harmony, string, Host> build, Action hook)
        {
            try
            {
                if (pipeName == null) throw new ArgumentException("no pipe name");
                return ModuleStart.Run(() =>
                {
                    if (!tickHooked) { hook(); tickHooked = true; }
                    var harmony = new Harmony("trainerapp.sts2");
                    try { return build(harmony, pipeName); }
                    catch
                    {
                        host = null;
                        harmony.UnpatchAll(harmony.Id); // a later retry starts clean instead of patching twice
                        throw;
                    }
                });
            }
            catch (Exception e)
            {
                try { Log("start failed: " + e); } catch (Exception) { } // e.ToString() runs outside Log's own catch
                return 2;
            }
        }

        // Signals are connected on the main thread: the deferred call runs there at the end of the current frame.
        static void HookTick()
        {
            var tree = (SceneTree)Engine.GetMainLoop();
            Callable.From(() => tree.ProcessFrame += Tick).CallDeferred();
        }

        static Host Build(Harmony harmony, string pipeName)
        {
            // The mod loaded by the game's own mod loader would patch every cheat twice.
            if (AppDomain.CurrentDomain.GetAssemblies().Any(a => a.GetName().Name == "CheatMenu"))
                throw new InvalidOperationException("the STS2 Cheat Menu mod is loaded in this game; turn it off in the game's mod settings");

            var rows = Rows.All();
            pipe = new PipeServer(pipeName, m => host?.Enqueue(m));
            host = new Host(rows, new STS2GameState(), harmony, m => pipe.Send(m), "Slay the Spire 2", GameVersion)
            {
                NotRunningHint = Loc.T("status_no_run"),
            };
            host.Init();

            // As ModEntry.Initialize: class by class, so one failing patch only disables its cheat.
            foreach (Type type in AccessTools.GetTypesFromAssembly(typeof(Cheats).Assembly))
            {
                if (type.GetCustomAttributes(typeof(HarmonyPatch), false).Length == 0) continue;
                try { harmony.CreateClassProcessor(type).Patch(); }
                catch (Exception e) { Log("patch " + type.Name + " failed: " + e); }
            }
            Log("patched: " + string.Join(", ", harmony.GetPatchedMethods().Select(m => m.DeclaringType?.Name + "." + m.Name)));

            pipe.Start();
            Log("started, pipe " + pipeName + ", " + rows.Count + " rows");
            return host;
        }

        // Every frame on the main thread, as the mod's OnProcessFrame (its menu's Process has no counterpart).
        static void Tick()
        {
            if (host == null) return; // not started (yet), or the last Build failed
            try { host?.Tick(); }
            catch (Exception e) { LogOnce("host tick failed: " + e.Message); }
            try { Cheats.Tick(); }
            catch (Exception e) { LogOnce("tick failed: " + e.Message); } // as OnProcessFrame: logged, the game keeps running
        }

        // Read in each hello, inside Tick on the main thread (the game's release_info.json, shown in its main menu).
        static string GameVersion()
        {
            try { return ReleaseInfoManager.Instance.ReleaseInfo?.Version ?? "?"; }
            catch (Exception e) { LogOnce("version not read: " + e.Message); return "?"; }
        }

        static readonly HashSet<string> logged = new HashSet<string>();
        static void LogOnce(string line) { lock (logged) if (!logged.Add(line)) return; Log(line); }

        // Next to the module in the app's folder, never in the game folder.
        internal static void Log(string line, string? dir = null)
        {
            try
            {
                dir ??= Path.GetDirectoryName(typeof(Entry).Assembly.Location)!;
                File.AppendAllText(Path.Combine(dir, "module.log"), DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss ") + line + System.Environment.NewLine);
            }
            catch (Exception) { } // never throws: Log runs inside StartNative's catch, and nothing may escape [UnmanagedCallersOnly]
        }
    }
}
