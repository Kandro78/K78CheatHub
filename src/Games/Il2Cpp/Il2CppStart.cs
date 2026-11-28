using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;
using HarmonyLib;

namespace TrainerModule
{
    // One IL2CPP game (Vampire Survivors, Vampire Crawlers): the mod's cheats as rows, its patches, its per-frame upkeep.
    public interface IGameModule
    {
        string Name { get; }
        string Version();                // read on the main thread, in each hello
        IEnumerable<ICheat> Rows();
        void ApplyPatches();
        void Tick();                     // the mod's per-frame upkeep (its MenuBehaviour.Update minus the menu)
        string? CheckInterop();          // null when every game type the module needs resolves, else the first missing name
    }

    // Runs tick once per frame on the game's main thread (real: Il2CppRuntime.cs, a Harmony postfix on a per-frame method).
    public interface IMainThread
    {
        void Hook(Action tick);
    }

    // The shared start for IL2CPP modules, called from each game's HubPlugin.Load (BepInEx, on the main thread): it only
    // hooks the per-frame method; CheckInterop, ApplyPatches, Host.Init and the pipe run in the first tick (ruling R5).
    public static class Il2CppStart
    {
        sealed class Attempt
        {
            public readonly string PipeName;
            public readonly IGameModule Game;
            public Attempt(string pipeName, IGameModule game) { PipeName = pipeName; Game = game; }
        }

        static readonly object Gate = new object();
        static bool hooked;
        static Attempt? pending;
        static volatile Host? host;
        static volatile IGameModule? running;

        // Next to the module (BepInEx\plugins\Kandro78CheatHub); the game modules log through it too.
        public static Action<string> Log = DefaultLog;

        // Hooks once per process; the first tick does the rest and logs its result. The app finds the pipe up or not.
        public static void StartInLoader(string pipeName, IGameModule game, IMainThread mainThread)
        {
            lock (Gate)
            {
                if (hooked) return;
                Volatile.Write(ref pending, new Attempt(pipeName, game));
                mainThread.Hook(Tick);
                hooked = true;
            }
        }

        // Main thread only.
        static void Tick()
        {
            var a = Interlocked.Exchange(ref pending, null);
            if (a != null) FirstTick(a);

            var h = host;
            var g = running;
            if (h == null || g == null) return;
            try { h.Tick(); }
            catch (Exception e) { LogOnce("host tick failed: " + e.Message); }
            try { g.Tick(); }
            catch (Exception e) { LogOnce("tick failed: " + e.Message); }
        }

        static void FirstTick(Attempt a)
        {
            try
            {
                var missing = a.Game.CheckInterop();
                if (missing != null)
                {
                    Log("interop assemblies out of date for this game build: " + missing);
                    return;
                }
            }
            catch (Exception e) { Log("start failed: " + e); return; }

            try
            {
                a.Game.ApplyPatches();
                var p = new PipeServer(a.PipeName, m => host?.Enqueue(m));
                var h = new Host(a.Game.Rows(), new Win32GameState(), new Harmony("trainerapp.il2cpp"), m => p.Send(m), a.Game.Name, a.Game.Version);
                h.Init();
                host = h;
                running = a.Game;
                p.Start();
                Log("started, pipe " + a.PipeName);
            }
            catch (Exception e)
            {
                host = null;
                running = null;
                Log("start failed after patching; restart the game: " + e);
            }
        }

        static readonly HashSet<string> logged = new HashSet<string>();
        public static void LogOnce(string line) { lock (logged) if (!logged.Add(line)) return; Log(line); }

        static void DefaultLog(string line)
        {
            try
            {
                var dir = Path.GetDirectoryName(typeof(Il2CppStart).Assembly.Location)!;
                File.AppendAllText(Path.Combine(dir, "module.log"), DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss ") + line + Environment.NewLine);
            }
            catch (Exception) { } // never throws: Log runs inside catch blocks and the game's frame
        }

        internal static void ResetForTests()
        {
            lock (Gate) { hooked = false; pending = null; host = null; running = null; }
            lock (logged) logged.Clear();
            Log = DefaultLog;
        }
    }

    // No UnityEngine.Input (it throws in Vampire Crawlers): keys from Win32, which works on any thread.
    // NetMode 0 and GameMenu false: both games are single player, and run rows check for a run themselves (the mod's messages).
    class Win32GameState : IGameState
    {
        static readonly uint Pid = (uint)Process.GetCurrentProcess().Id;
        public int NetMode => 0;
        public bool GameMenu => false;
        public bool Foreground => GetWindowThreadProcessId(GetForegroundWindow(), out uint pid) != 0 && pid == Pid;
        public bool KeyDown(string key) => Vk(key) is int vk && (GetAsyncKeyState(vk) & 0x8000) != 0;

        // The app's key names, as LuaBridge's keys.cpp: A-Z, D0-D9, NumPad0-9, F1-F24, Insert, Home, End, Delete, PageUp, PageDown.
        internal static int? Vk(string n)
        {
            if (n.Length == 1 && n[0] >= 'A' && n[0] <= 'Z') return n[0];
            if (n.Length == 2 && n[0] == 'D' && char.IsDigit(n[1])) return n[1];
            if (n.Length == 7 && n.StartsWith("NumPad", StringComparison.Ordinal) && char.IsDigit(n[6])) return 0x60 + (n[6] - '0');
            if (n.Length >= 2 && n.Length <= 3 && n[0] == 'F' && int.TryParse(n.Substring(1), out int f) && f >= 1 && f <= 24) return 0x70 + f - 1;
            switch (n)
            {
                case "Insert": return 0x2D;
                case "Home": return 0x24;
                case "End": return 0x23;
                case "Delete": return 0x2E;
                case "PageUp": return 0x21;
                case "PageDown": return 0x22;
                default: return null;
            }
        }

        [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
        [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint processId);
        [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vKey);
    }
}
