using System;
using System.Collections.Generic;
using HarmonyLib;
using Terraria;
using Trainer.Core;

namespace TrainerModule
{
    static class Game
    {
        public static Player Me => Main.player[Main.myPlayer];
    }

    // Toggle. perFrame runs at the end of each frame (host tick); afterReset runs right after
    // Player.ResetEffects, for fields the game clears every frame (noFallDmg, creativeGodMode, ...).
    class ToggleCheat : ICheat
    {
        public CheatInfo Info { get; }
        public bool On { get; private set; }
        readonly Action<Player>? perFrame, off;
        internal readonly Action<Player>? afterReset;
        readonly Action<Harmony>? patch;

        public ToggleCheat(string id, string name, string group, Action<Player>? perFrame = null,
            Action<Player>? afterReset = null, Action<Player>? off = null, Action<Harmony>? patch = null)
        {
            Info = new CheatInfo { Id = id, Name = name, Group = group, Kind = CheatKind.Toggle, Min = 0, Max = 1 };
            this.perFrame = perFrame; this.afterReset = afterReset; this.off = off; this.patch = patch;
        }

        public void Patch(Harmony h)
        {
            if (afterReset != null) ResetHook.Register(this, h);
            patch?.Invoke(h);
        }

        public string? Apply(double value, string? args, string? key = null) { On = true; perFrame?.Invoke(Game.Me); return null; }
        public void Off() { On = false; off?.Invoke(Game.Me); }
        public double? Read() => null;
    }

    class NumberCheat : ICheat
    {
        public CheatInfo Info { get; }
        readonly Action<Player, double> set;
        readonly Action<Harmony>? patch;
        readonly Action? reset;
        readonly double initial;
        readonly Func<Player, double>? read;

        // reset: for numbers that act every frame (damage, spawns); runs when the app disconnects, and
        // makes `initial` the default the app can reset to. options: a pick list ("Label=value").
        public NumberCheat(string id, string name, string group, double min, double max, double initial,
            Action<Player, double> set, Action<Harmony>? patch = null, Action? reset = null, string[]? options = null, Func<Player, double>? read = null)
        {
            Info = new CheatInfo { Id = id, Name = name, Group = group, Kind = CheatKind.Number, Min = min, Max = max, Value = initial,
                Options = options, Default = reset != null ? initial : (double?)null };
            this.set = set; this.patch = patch; this.reset = reset; this.initial = initial; this.read = read;
        }

        public void Patch(Harmony h) => patch?.Invoke(h);
        public string? Apply(double value, string? args, string? key = null) { set(Game.Me, value); return null; }
        public void Off() { if (reset == null) return; reset(); Info.Value = initial; }
        public double? Read() => read?.Invoke(Game.Me);
    }

    class ActionCheat : ICheat
    {
        public CheatInfo Info { get; }
        readonly Func<Player, string?, string> run;

        // run returns what it did ("Rain started"); argsHint: input fields, see ArgFields.
        public ActionCheat(string id, string name, string group, Func<Player, string?, string> run,
            string[]? options = null, string? argsHint = null)
        {
            Info = new CheatInfo { Id = id, Name = name, Group = group, Kind = CheatKind.Action, Options = options, ArgsHint = argsHint };
            this.run = run;
        }

        public void Patch(Harmony h) { }
        public string? Apply(double value, string? args, string? key = null) => run(Game.Me, args);
        public void Off() { }
        public double? Read() => null;
    }

    // One postfix on Player.ResetEffects for every toggle that needs it.
    static class ResetHook
    {
        static readonly List<ToggleCheat> cheats = new List<ToggleCheat>();
        static bool patched;

        public static void Clear() { cheats.Clear(); patched = false; }

        public static void Register(ToggleCheat c, Harmony h)
        {
            if (!patched)
            {
                h.Patch(AccessTools.Method(typeof(Player), nameof(Player.ResetEffects)),
                    postfix: new HarmonyMethod(typeof(ResetHook), nameof(Postfix)));
                patched = true;
            }
            cheats.Add(c);
        }

        static void Postfix(Player __instance)
        {
            if (__instance.whoAmI != Main.myPlayer || Main.netMode != 0) return;
            foreach (var c in cheats)
                if (c.On) c.afterReset!(__instance);
        }
    }
}
