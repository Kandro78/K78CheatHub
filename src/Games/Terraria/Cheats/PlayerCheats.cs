using System.Collections.Generic;
using HarmonyLib;
using Terraria;

namespace TrainerModule
{
    public static partial class Cheats
    {
        static ToggleCheat? infAmmo, noConsume;
        static double runSpeed = 1;

        static void SpeedPrefix(Player __instance)
        {
            if (runSpeed == 1 || __instance.whoAmI != Main.myPlayer || Main.netMode != 0) return;
            var m = (float)runSpeed;
            __instance.maxRunSpeed *= m;
            __instance.runAcceleration *= m;
            __instance.accRunSpeed *= m;
        }

        static partial void AddPlayerCheats(List<ICheat> list)
        {
            list.Add(new ToggleCheat("god", "God mode", "Player", afterReset: p => p.creativeGodMode = true));
            list.Add(new ToggleCheat("inf-life", "Infinite health", "Player", perFrame: p => p.statLife = p.statLifeMax2));
            list.Add(new ToggleCheat("inf-mana", "Infinite mana", "Player", perFrame: p => p.statMana = p.statManaMax2));
            list.Add(new ToggleCheat("no-fall", "No fall damage", "Player", afterReset: p => p.noFallDmg = true));
            list.Add(new ToggleCheat("inf-flight", "Infinite flight", "Player", perFrame: p => p.wingTime = p.wingTimeMax));
            list.Add(new ToggleCheat("inf-breath", "Infinite breath", "Player", perFrame: p => p.breath = p.breathMax));
            list.Add(new ToggleCheat("no-knockback", "No knockback", "Player", afterReset: p => p.noKnockback = true));
            // The game clamps pickSpeed to 0.3 (lower = faster) after the equips.
            list.Add(new ToggleCheat("fast-mine", "Fast mining and building", "Player",
                afterReset: p => { p.pickSpeed = 0.3f; p.tileSpeed = 3f; p.wallSpeed = 3f; }));
            list.Add(new ToggleCheat("instant-respawn", "Instant respawn", "Player",
                perFrame: p => { if (p.dead && p.respawnTimer > 1) p.respawnTimer = 1; }));
            // Main.debuff marks every harmful buff, Potion Sickness and Mana Sickness included, but also
            // furniture auras (banner bonus, Peace Candle) that the game renews every frame with 1-2 ticks left.
            // shortcut: those are told apart by their tiny timer (seen in-game 2026-11-17); use BuffID.Sets.NurseCannotRemoveDebuff if one slips through.
            list.Add(new ToggleCheat("no-debuffs", "No debuffs", "Player", perFrame: p =>
            {
                for (int i = p.buffType.Length - 1; i >= 0; i--) // DelBuff shifts the later buffs down
                    if (p.buffTime[i] > 2 && p.buffType[i] > 0 && Main.debuff[p.buffType[i]]) p.DelBuff(i);
            }));
            // ResetEffects sets the static ranges back to 5/4 tiles each frame (only for the local player).
            list.Add(new ToggleCheat("far-reach", "Far reach (50 tiles)", "Player",
                afterReset: _ => { Player.tileRangeX = 50; Player.tileRangeY = 50; }));
            // UpdateJumpHeight runs once per frame right after the game applies moveSpeed to the run speeds,
            // so scaling there multiplies the final values, equipment bonuses and boots included.
            list.Add(new NumberCheat("run-speed", "Run speed", "Player", 1, 5, 1, (_, v) => runSpeed = v,
                h => h.Patch(AccessTools.Method(typeof(Player), nameof(Player.UpdateJumpHeight)),
                    prefix: new HarmonyMethod(typeof(Cheats), nameof(SpeedPrefix))),
                reset: () => runSpeed = 1));

            list.Add(infAmmo = new ToggleCheat("inf-ammo", "Infinite ammo", "Items",
                patch: h => h.Patch(AccessTools.Method(typeof(Player), nameof(Player.PickAmmo)),
                    prefix: new HarmonyMethod(typeof(Cheats), nameof(PickAmmoPrefix)))));
            list.Add(noConsume = new ToggleCheat("no-consume", "Items never used up", "Items",
                patch: h =>
                {
                    h.Patch(AccessTools.Method(typeof(Player), nameof(Player.ItemCheck)),
                        prefix: new HarmonyMethod(typeof(Cheats), nameof(ItemCheckPrefix)),
                        postfix: new HarmonyMethod(typeof(Cheats), nameof(ItemCheckPostfix)));
                    // The quick keys (H, J, B) take potions from any slot, outside ItemCheck.
                    foreach (var m in new[] { nameof(Player.QuickHeal), nameof(Player.QuickMana), nameof(Player.QuickBuff) })
                        h.Patch(AccessTools.Method(typeof(Player), m),
                            prefix: new HarmonyMethod(typeof(Cheats), nameof(QuickUsePrefix)),
                            postfix: new HarmonyMethod(typeof(Cheats), nameof(QuickUsePostfix)));
                }));

            // Saved values: vanilla limits (500 life from crystals and fruit, 200 mana).
            list.Add(new NumberCheat("max-life", "Max health (saved to character)", "Player", 100, 500, 100, (p, v) => p.statLifeMax = (int)v, read: p => p.statLifeMax));
            list.Add(new NumberCheat("max-mana", "Max mana (saved to character)", "Player", 20, 200, 20, (p, v) => p.statManaMax = (int)v, read: p => p.statManaMax));
            list.Add(new ActionCheat("heal", "Heal fully", "Player", (p, _) => { p.statLife = p.statLifeMax2; p.statMana = p.statManaMax2; return "Healed"; }));
        }

        static bool Mine(Player p) => p.whoAmI == Main.myPlayer && Main.netMode == 0;

        static void PickAmmoPrefix(Player __instance, ref bool dontConsume)
        {
            if (infAmmo!.On && Mine(__instance)) dontConsume = true;
        }

        // Item use takes stacks in many places (potions, blocks, throwables), all inside ItemCheck:
        // remember the held stack before, put it back after if only the count went down.
        static void ItemCheckPrefix(Player __instance, out (int slot, int type, int stack) __state)
        {
            var item = __instance.inventory[__instance.selectedItem];
            __state = (__instance.selectedItem, item.type, item.stack);
        }

        static void ItemCheckPostfix(Player __instance, (int slot, int type, int stack) __state)
        {
            if (!noConsume!.On || !Mine(__instance) || __state.type == 0 || __instance.selectedItem != __state.slot) return;
            Restore(__instance.inventory[__state.slot], __state.type, __state.stack);
        }

        static void Restore(Item item, int type, int stack)
        {
            if (!CheatMath.ShouldRestoreStack(type, stack, item.type, item.stack)) return;
            if (item.type == 0 || item.stack <= 0) item.SetDefaults(type);
            item.stack = stack;
        }

        static void QuickUsePrefix(Player __instance, out (int type, int stack)[] __state)
        {
            var inv = __instance.inventory;
            __state = new (int, int)[inv.Length];
            for (int i = 0; i < inv.Length; i++) __state[i] = (inv[i].type, inv[i].stack);
        }

        static void QuickUsePostfix(Player __instance, (int type, int stack)[] __state)
        {
            if (!noConsume!.On || !Mine(__instance)) return;
            for (int i = 0; i < __state.Length; i++) Restore(__instance.inventory[i], __state[i].type, __state[i].stack);
        }
    }
}
