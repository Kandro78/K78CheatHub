using System;
using System.Collections.Generic;

namespace TrainerModule
{
    // Game-free helpers, unit-tested without Terraria.
    public static class CheatMath
    {
        // "itemId=29;stack=1" -> {itemId: 29, stack: 1}
        // A text value from "key=value;..." (spot names); null when missing or empty.
        public static string? TextArg(string? args, string key)
        {
            if (string.IsNullOrWhiteSpace(args)) return null;
            foreach (var pair in args!.Split(';'))
            {
                var at = pair.IndexOf('=');
                if (at < 0 || !string.Equals(pair.Substring(0, at).Trim(), key, StringComparison.OrdinalIgnoreCase)) continue;
                var v = pair.Substring(at + 1).Trim();
                return v.Length == 0 ? null : v;
            }
            return null;
        }

        // "Kill enemies on screen": hostile, mortal, not a boss, critter or extra worm segment.
        public static bool ShouldKill(bool active, bool friendly, bool townNPC, bool boss, bool immortal, bool dontTakeDamage, bool critter, int realLife, bool onScreen) =>
            active && onScreen && !friendly && !townNPC && !boss && !immortal && !dontTakeDamage && !critter && realLife < 0;

        // Buff timer to set each frame for a kept buff (0 = missing): short, so it fades soon after the
        // toggle goes off, and never cuts a longer timer from a potion the player drank.
        public static int KeepBuff(int timeLeft) => timeLeft < 60 ? 120 : timeLeft;

        // A potion-style buff: from a consumable item, not a debuff, pet or food (Well Fed replaces itself).
        public static bool IsPotionBuff(bool consumable, int buffType, bool debuff, bool pet, bool fed) =>
            consumable && buffType > 0 && !debuff && !pet && !fed;

        public static Dictionary<string, int> ParseArgs(string? args)
        {
            var d = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
            if (string.IsNullOrWhiteSpace(args)) return d;
            foreach (var pair in args!.Split(new[] { ';' }, StringSplitOptions.RemoveEmptyEntries))
            {
                var kv = pair.Split('=');
                if (kv.Length != 2 || !int.TryParse(kv[1].Trim(), out var v)) throw new FormatException("bad argument: " + pair);
                d[kv[0].Trim()] = v;
            }
            return d;
        }

        // Terraria: day 4:30-19:30 (54000 ticks), night 19:30-4:30 (32400); one tick = one game second.
        public static (bool day, double time) ClockToGame(double hours)
        {
            hours = ((hours % 24) + 24) % 24;
            return hours >= 4.5 && hours < 19.5
                ? (true, (hours - 4.5) * 3600)
                : (false, ((hours - 19.5 + 24) % 24) * 3600);
        }

        // Coin item types 71-74 (copper, silver, gold, platinum); 100 of one make one of the next.
        public static long CoinValue(int type, int stack) =>
            type >= 71 && type <= 74 ? stack * (long)System.Math.Pow(100, type - 71) : 0;

        public static (int platinum, int gold, int silver, int copper) SplitCoins(long copper) =>
            ((int)(copper / 1000000), (int)(copper / 10000 % 100), (int)(copper / 100 % 100), (int)(copper % 100));

        // Main.dayLength / nightLength. Frozen time sits 600 ticks before the switch: right at it,
        // every frame would cross into the next day or night (and roll its events) before the reset.
        public static (bool day, double time) FreezePoint(bool day, double time) =>
            (day, System.Math.Min(time, (day ? 54000.0 : 32400.0) - 600));

        // No-consume: put a stack back only if the same item lost count or the slot ran empty.
        // A changed item (empty bucket -> water bucket) is a real use and stays.
        public static bool ShouldRestoreStack(int beforeType, int beforeStack, int afterType, int afterStack) =>
            beforeType != 0 && (afterType == 0 || afterStack <= 0 || (afterType == beforeType && afterStack < beforeStack));
    }
}
