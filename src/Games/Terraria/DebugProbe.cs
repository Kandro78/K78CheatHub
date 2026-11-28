#if DEBUG
using System.Linq;
using Terraria;
using Terraria.DataStructures;
using Trainer.Core;

namespace TrainerModule
{
    // Debug builds only: lets the in-game test read values and cause damage over the pipe.
    // probe -> "key=value;..."; debug-hurt (Value = damage); debug-kill; debug-buff; debug-spawn (Value = count).
    static class DebugProbe
    {
        public static Message? Handle(Message m)
        {
            var p = Main.player[Main.myPlayer];
            switch (m.Type)
            {
                case "debug-hurt":
                    p.Hurt(PlayerDeathReason.LegacyDefault(), (int)m.Value, 0);
                    return Probe();
                case "debug-kill":
                    p.KillMe(PlayerDeathReason.LegacyDefault(), 9999, 0);
                    return Probe();
                case "probe":
                    return Probe();
                case "debug-buff": // Poisoned for 10 s
                    p.AddBuff(Terraria.ID.BuffID.Poisoned, 600);
                    return Probe();
                case "debug-spawn": // Value blue slimes 15 tiles to the right
                    for (int i = 0; i < (int)m.Value; i++)
                        NPC.NewNPC(new EntitySource_DebugCommand(), (int)p.Center.X + 240 + i * 30, (int)p.Center.Y, Terraria.ID.NPCID.BlueSlime);
                    return Probe();
                case "debug-load":
                    return new Message { Type = "probe", Text = Load() };
                default:
                    return null;
            }
        }

        // Loads the first non-hardcore character with a world of a matching mode (Journey with Journey),
        // the way UIWorldListItem.PlayGame does. Hardcore is skipped: a test death would delete it.
        static string Load()
        {
            if (!Main.gameMenu) return "load: already in a world";
            Main.LoadPlayers();
            Main.LoadWorlds();
            foreach (var pd in Main.PlayerList)
            {
                if (pd.Player.loadStatus != 0 || pd.Player.difficulty == 2) continue;
                bool journey = pd.Player.difficulty == 3;
                var wd = Main.WorldList.FirstOrDefault(w => w.IsValid && (w.GameMode == 3) == journey);
                if (wd == null) continue;
                Main.menuMultiplayer = false;
                Main.SelectPlayer(pd);
                wd.SetAsActive();
                Main.menuMode = 10;
                WorldGen.playWorld();
                return $"load: player '{pd.Name}' (difficulty {pd.Player.difficulty}), world '{wd.Name}' (mode {wd.GameMode})";
            }
            return "load: no matching non-hardcore player and world";
        }

        static Message Probe()
        {
            var p = Main.player[Main.myPlayer];
            var held = p.inventory[p.selectedItem];
            var bosses = string.Join(",", Main.npc.Where(n => n.active && n.boss).Select(n => n.type));
            var screen = new Microsoft.Xna.Framework.Rectangle((int)Main.screenPosition.X, (int)Main.screenPosition.Y, Main.screenWidth, Main.screenHeight);
            var hostiles = Main.npc.Count(n => n.active && !n.friendly && !n.townNPC && n.Hitbox.Intersects(screen));
            var debuffs = Enumerable.Range(0, p.buffType.Length).Count(i => p.buffTime[i] > 0 && Main.debuff[p.buffType[i]]);
            var text = string.Join(";",
                $"gameMenu={Main.gameMenu}", $"netMode={Main.netMode}",
                $"life={p.statLife}", $"lifeMax={p.statLifeMax}", $"lifeMax2={p.statLifeMax2}",
                $"mana={p.statMana}", $"manaMax={p.statManaMax}",
                $"god={p.creativeGodMode}", $"noFall={p.noFallDmg}", $"noKB={p.noKnockback}",
                $"pickSpeed={p.pickSpeed}", $"tileSpeed={p.tileSpeed}", $"wingTime={p.wingTime}", $"breath={p.breath}",
                $"dead={p.dead}", $"respawnTimer={p.respawnTimer}",
                $"dayTime={Main.dayTime}", $"time={Main.time:0}", $"raining={Main.raining}", $"bloodMoon={Main.bloodMoon}",
                $"invasion={Main.invasionType}", $"npcs={Main.npc.Count(n => n.active)}", $"bosses={bosses}",
                $"coins50={p.inventory[50].type}x{p.inventory[50].stack}", $"coins51={p.inventory[51].type}x{p.inventory[51].stack}",
                $"held={held.type}x{held.stack}", $"pos={p.position.X:0},{p.position.Y:0}",
                $"moveSpeed={p.moveSpeed}", $"maxRunSpeed={p.maxRunSpeed}", $"tileRangeX={Player.tileRangeX}", $"debuffs={debuffs}", $"buffs={string.Join(",", Enumerable.Range(0, p.buffType.Length).Where(i => p.buffTime[i] > 0).Select(i => p.buffType[i] + (Main.debuff[p.buffType[i]] ? "d" : "") + ":" + p.buffTime[i]))}", $"hostiles={hostiles}",
                $"mapOrigin={Main.Map.IsRevealed(0, 0)}", $"mapMid={Main.Map.IsRevealed(Main.maxTilesX / 2, Main.maxTilesY / 2)}");
            return new Message { Type = "probe", Text = text };
        }
    }
}
#endif
