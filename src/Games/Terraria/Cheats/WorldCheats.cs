using System.Collections.Generic;
using System.Linq;
using Trainer.Core;
using HarmonyLib;
using Terraria;
using Terraria.DataStructures;
using Terraria.ID;

namespace TrainerModule
{
    public static partial class Cheats
    {
        static ToggleCheat? freezeTime, oneHit;
        static (bool day, double time)? frozen;
        static double damageMult = 1;
        static int spawnMode = 1; // 0 none, 1 normal, 2 many
        static System.Reflection.FieldInfo? spawnRate, spawnMax;

        static readonly int[] Bosses =
        {
            NPCID.KingSlime, NPCID.EyeofCthulhu, NPCID.EaterofWorldsHead, NPCID.BrainofCthulhu, NPCID.QueenBee,
            NPCID.SkeletronHead, NPCID.Deerclops, NPCID.QueenSlimeBoss, NPCID.Retinazer, NPCID.TheDestroyer,
            NPCID.SkeletronPrime, NPCID.Plantera, NPCID.Golem, NPCID.DukeFishron, NPCID.HallowBoss,
            NPCID.CultistBoss, NPCID.MoonLordCore,
        };

        static readonly string[] Invasions = { "Goblin Army", "Frost Legion", "Pirates", "Martian Madness" };

        static partial void AddWorldCheats(List<ICheat> list)
        {
            // World
            list.Add(freezeTime = new ToggleCheat("freeze-time", "Freeze time of day", "World",
                perFrame: _ => { frozen ??= CheatMath.FreezePoint(Main.dayTime, Main.time); (Main.dayTime, Main.time) = frozen.Value; },
                off: _ => frozen = null));
            list.Add(new NumberCheat("time", "Time of day", "World", 0, 24, 12, (_, h) =>
            {
                var t = CheatMath.ClockToGame(h);
                (Main.dayTime, Main.time) = t;
                if (frozen != null) frozen = CheatMath.FreezePoint(t.day, t.time);
            }, options: new[] { "Dawn (4:30)=4.5", "Morning (8:00)=8", "Noon (12:00)=12", "Afternoon (15:00)=15", "Dusk (19:30)=19.5", "Night (22:00)=22", "Midnight (0:00)=0" }));
            list.Add(new NumberCheat("spawn-rate", "Enemy spawns", "World", 0, 2, 1,
                (_, v) => spawnMode = (int)v,
                h =>
                {
                    spawnRate = AccessTools.Field(typeof(NPC), "defaultSpawnRate") ?? throw new System.MissingFieldException("NPC", "defaultSpawnRate");
                    spawnMax = AccessTools.Field(typeof(NPC), "defaultMaxSpawns") ?? throw new System.MissingFieldException("NPC", "defaultMaxSpawns");
                    h.Patch(AccessTools.Method(typeof(NPC), nameof(NPC.SpawnNPC)),
                    prefix: new HarmonyMethod(typeof(Cheats), nameof(SpawnPrefix)),
                    postfix: new HarmonyMethod(typeof(Cheats), nameof(SpawnPostfix)));
                },
                reset: () => spawnMode = 1, options: new[] { "None=0", "Normal=1", "Many=2" }));
            list.Add(new ActionCheat("teleport-cursor", "Teleport to cursor", "World", (p, _) =>
            {
                var to = Main.MouseWorld - new Microsoft.Xna.Framework.Vector2(p.width / 2f, p.height);
                if (Collision.SolidCollision(to, p.width, p.height)) throw new System.InvalidOperationException("the cursor is inside blocks");
                p.Teleport(to);
                return "Teleported";
            }));
            list.Add(new ActionCheat("save-spot", "Save spot", "World", (p, args) =>
            {
                var name = CheatMath.TextArg(args, "name") ?? throw new System.ArgumentException("enter a name for the spot");
                var spots = Spots();
                spots.Save(Main.worldID, name, p.position.X, p.position.Y);
                var path = SpotsPath();
                var tmp = path + ".tmp";
                System.IO.File.WriteAllText(tmp, spots.Format());
                if (System.IO.File.Exists(path)) System.IO.File.Replace(tmp, path, null);
                else System.IO.File.Move(tmp, path);
                return $"Saved spot {name}";
            }, argsHint: "Name=name"));
            var go = new Row(CheatKind.List, "go-spot", "Go to spot", "World", "The spots saved in this world with Save spot.");
            go.Info.Verbs = new[] { "Go" };
            go.Source = _ => Spots().Names(Main.worldID).Select(n => n + "\t" + n).ToArray();
            go.Run = (v, a, name) =>
            {
                if (name == null) throw new System.ArgumentException("pick a spot first (Save spot adds one)");
                var at = Spots().Find(Main.worldID, name) ?? throw new System.ArgumentException($"no spot {name} in this world");
                Game.Me.Teleport(new Microsoft.Xna.Framework.Vector2(at.x, at.y));
                return $"Went to {name}";
            };
            list.Add(go);
            list.Add(new ActionCheat("reveal-map", "Reveal map (saved)", "World", (_, __) =>
            {
                // The game's own unlock, per 200x150 section; it keeps clear of the 40-tile black edge,
                // where lighting a tile reads past the world bounds.
                for (int sx = 0; sx * 200 < Main.maxTilesX; sx++)
                    for (int sy = 0; sy * 150 < Main.maxTilesY; sy++)
                        Main.Map.UnlockMapSection(sx, sy);
                Main.refreshMap = true;
                return "Map revealed";
            }));

            // Combat
            list.Add(oneHit = new ToggleCheat("one-hit", "One-hit kill", "Combat",
                patch: h => h.Patch(AccessTools.Method(typeof(NPC), nameof(NPC.StrikeNPC)),
                    prefix: new HarmonyMethod(typeof(Cheats), nameof(StrikePrefix)))));
            list.Add(new NumberCheat("damage-mult", "Damage multiplier", "Combat", 1, 10, 1, (_, v) => damageMult = v,
                reset: () => damageMult = 1));
            list.Add(new ActionCheat("kill-nearby", "Kill enemies on screen", "Combat", (_, __) =>
            {
                var screen = new Microsoft.Xna.Framework.Rectangle((int)Main.screenPosition.X, (int)Main.screenPosition.Y, Main.screenWidth, Main.screenHeight);
                int killed = 0;
                foreach (var n in Main.npc)
                {
                    if (n == null || !CheatMath.ShouldKill(n.active, n.friendly, n.townNPC, n.boss, n.immortal, n.dontTakeDamage, n.CountsAsACritter, n.realLife, n.Hitbox.Intersects(screen))) continue;
                    n.StrikeNPC((int)System.Math.Min(int.MaxValue / 4, n.life * 2L + n.defense * 2L + 10), 0f, 0);
                    killed++;
                }
                if (killed == 0) throw new System.InvalidOperationException("no enemies on screen (bosses are left out)");
                return $"Killed {killed} enemies";
            }));

            // Items
            list.Add(new ActionCheat("add-money", "Add gold coins", "Items", (p, args) =>
            {
                var a = CheatMath.ParseArgs(args);
                if (!a.TryGetValue("gold", out var gold) || gold <= 0) throw new System.ArgumentException("enter how many gold coins to add");
                AddMoney(p, gold);
                return $"Added {gold} gold";
            }, argsHint: "Gold=gold"));
            // stack clamped to the item's max stack
            list.Add(new ActionCheat("spawn-item", "Spawn item", "Items", (p, args) =>
            {
                var a = CheatMath.ParseArgs(args);
                if (!a.TryGetValue("itemId", out var id) || id <= 0 || id >= ItemID.Count) throw new System.ArgumentException("item ID out of range");
                var item = new Item();
                item.SetDefaults(id);
                var stack = System.Math.Max(1, System.Math.Min(a.TryGetValue("stack", out var s) ? s : 1, item.maxStack));
                p.QuickSpawnItem(new EntitySource_DebugCommand(), id, stack);
                return $"Spawned {stack} x {item.Name}";
            }, argsHint: "Item ID=itemId;Amount=stack"));
            list.Add(new ActionCheat("fill-stack", "Fill held stack", "Items", (p, _) =>
            {
                var item = p.HeldItem;
                if (item == null || item.type == 0 || item.stack <= 0) throw new System.InvalidOperationException("hold an item first");
                // 1.4.5 gives weapons and tools a 9999 max stack too; fill only what gets used up.
                if (item.maxStack <= 1 || !(item.consumable || item.ammo > 0 || item.material))
                    throw new System.InvalidOperationException($"{item.Name} isn't used up; fill works on potions, ammo, blocks and materials");
                item.stack = item.maxStack;
                return $"Filled {item.Name} to {item.maxStack}";
            }));

            // Events, last: they change the world
            list.Add(new ActionCheat("rain", "Rain on/off", "Events", (_, __) =>
            {
                if (Main.raining) { Main.StopRain(); return "Rain stopped"; }
                Main.StartRain();
                return "Rain started";
            }));
            list.Add(new ActionCheat("blood-moon", "Blood Moon on/off", "Events", (_, __) =>
            {
                if (Main.dayTime && !Main.bloodMoon) throw new System.InvalidOperationException("Blood Moon only starts at night");
                Main.bloodMoon = !Main.bloodMoon;
                return Main.bloodMoon ? "Blood Moon started" : "Blood Moon ended";
            }));
            // args "type=N": 1 goblins, 2 frost legion, 3 pirates, 4 martians
            list.Add(new ActionCheat("invasion", "Invasion on/off", "Events", (_, args) =>
            {
                if (Main.invasionType != 0) { Main.invasionType = 0; Main.invasionSize = 0; return "Invasion stopped"; }
                var a = CheatMath.ParseArgs(args);
                var type = a.TryGetValue("type", out var t) && t >= 1 && t <= 4 ? t : 1;
                Main.StartInvasion(type);
                if (Main.invasionType == 0) throw new System.InvalidOperationException("invasions need a player with at least 200 max life");
                return Invasions[type - 1] + " started";
            }, options: new[] { "Goblin Army=type=1", "Frost Legion=type=2", "Pirates=type=3", "Martian Madness=type=4" }));
            // args "npc=N", one of Bosses
            list.Add(new ActionCheat("summon-boss", "Summon boss", "Events", (p, args) =>
            {
                var a = CheatMath.ParseArgs(args);
                if (!a.TryGetValue("npc", out var id) || System.Array.IndexOf(Bosses, id) < 0) throw new System.ArgumentException("pick a boss from the list");
                NPC.SpawnOnPlayer(p.whoAmI, id);
                if (id == NPCID.Retinazer) NPC.SpawnOnPlayer(p.whoAmI, NPCID.Spazmatism);
                return BossName(id) + " summoned";
            }, options: System.Linq.Enumerable.ToArray(System.Linq.Enumerable.Select(Bosses, id => BossName(id) + "=npc=" + id))));
        }

        static SpotList? spots;
        static string SpotsPath() => System.IO.Path.Combine(System.IO.Path.GetDirectoryName(typeof(Cheats).Assembly.Location)!, "spots.txt");
        static SpotList Spots() => spots ??= System.IO.File.Exists(SpotsPath()) ? SpotList.Parse(System.IO.File.ReadAllText(SpotsPath())) : new SpotList();

        static string BossName(int id) => id == NPCID.Retinazer ? "The Twins" : Terraria.Lang.GetNPCNameValue(id);

        // Adds to the coins already carried: counts every coin in the inventory, then puts the sum back
        // into the four coin slots as platinum, gold, silver and copper.
        static void AddMoney(Player p, int gold)
        {
            int end = Main.InventoryCoinSlotsStart + Main.InventoryCoinSlotsCount;
            long total = gold * 10000L;
            for (int i = 0; i < end; i++) total += CheatMath.CoinValue(p.inventory[i].type, p.inventory[i].stack);
            var (plat, g, silver, copper) = CheatMath.SplitCoins(total);
            var platinum = new Item();
            platinum.SetDefaults(ItemID.PlatinumCoin);
            if (plat > platinum.maxStack) throw new System.InvalidOperationException($"that would be more than {platinum.maxStack} platinum");
            for (int i = 0; i < end; i++)
                if (CheatMath.CoinValue(p.inventory[i].type, 1) > 0) p.inventory[i].TurnToAir();
            int slot = Main.InventoryCoinSlotsStart;
            Put(p.inventory[slot], ItemID.PlatinumCoin, plat);
            Put(p.inventory[slot + 1], ItemID.GoldCoin, g);
            Put(p.inventory[slot + 2], ItemID.SilverCoin, silver);
            Put(p.inventory[slot + 3], ItemID.CopperCoin, copper);
        }

        static void Put(Item slot, int type, int stack)
        {
            if (stack <= 0) return;
            slot.SetDefaults(type);
            slot.stack = stack;
        }

        static bool SpawnPrefix(ref (int rate, int max) __state)
        {
            if (Main.netMode != 0) return true;
            __state = ((int)spawnRate!.GetValue(null), (int)spawnMax!.GetValue(null));
            if (spawnMode == 0) return false;
            if (spawnMode == 2)
            {
                // The game clamps to 10% rate and 3x max of the defaults, so scale the defaults.
                spawnRate!.SetValue(null, __state.rate / 10);
                spawnMax!.SetValue(null, __state.max * 5);
            }
            return true;
        }

        static void SpawnPostfix((int rate, int max) __state)
        {
            if (__state.rate == 0) return;
            spawnRate!.SetValue(null, __state.rate);
            spawnMax!.SetValue(null, __state.max);
        }

        static void StrikePrefix(NPC __instance, ref int Damage, int owner)
        {
            if (Main.netMode != 0 || __instance.friendly || __instance.townNPC) return;
            if (owner >= 0 && owner != Main.myPlayer) return;
            if (damageMult != 1) Damage = (int)System.Math.Min(int.MaxValue / 2, Damage * damageMult);
            if (oneHit!.On) Damage = System.Math.Max(Damage, (int)System.Math.Min(int.MaxValue / 2, __instance.life * 2L + __instance.defense * 2L + 10));
        }
    }
}
