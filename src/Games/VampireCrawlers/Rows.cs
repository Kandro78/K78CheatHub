using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using HarmonyLib;
using Il2CppInterop.Runtime.InteropTypes;
using Nosebleed.Pancake.GameConfig.Accessors;
using Trainer.Core;
using VampireCrawlersCheatMenu;
using Kind = Trainer.Core.CheatKind;

namespace TrainerModule
{
    // The mod's Menu.cs (tabs Player, Cards, Arcanas, Gems, Stats, Combat, Run, Dungeon, Unlocks, Profile) as app rows, with
    // the mod's labels, hints and steps. Ids are vc.<Cheats field or action>. Dropped: Turn all off (the app's Reset and
    // Disconnect switch rows off), the menu's own settings (F1, UI scale, pause while open, game font, console) and hotkeys
    // (the app has its own), the search boxes (the app's filter box), the icons. Sub-tabs (card kinds, Give gems / Gem slots,
    // Unlock / Relics / Power-ups) are rows in their tab's group. Built in the first main-thread tick; building calls no game code.
    internal static class Rows
    {
        // Seams for the tests: every press checks these first, before any game call; lists show only when theirs is true.
        internal static Func<bool> InRun = () => Cheats.InRun;
        internal static Func<bool> InFight = () => Cheats.InFight;
        internal static Func<bool> CanMove = () => Cheats.CanMove;
        internal static Func<bool> ProfileReady = () => Cheats.ProfileReady;
        internal static Func<bool> CatalogReady = LoadCatalog;

        // The mod's texts where its menu greys a button out or shows a tab's warning.
        internal const string NeedRun = "Start a run to use this.";
        internal const string NeedSave = "Your save isn't loaded yet.";
        internal const string NeedCatalog = "The card list isn't loaded yet.";
        internal const string NeedFight = "Only during a fight";
        internal const string NeedMove = "Only while exploring, outside fights and events.";

        static readonly float[] DamageSteps = { 1f, 2f, 5f, 10f, 100f };
        static readonly float[] XpSteps = { 1f, 2f, 5f, 10f, 50f };
        static readonly float[] SpeedSteps = { 0.5f, 1f, 1.5f, 2f, 3f };
        static readonly float[] OverkillSteps = { 1f, 2f, 5f, 10f };

        public static IReadOnlyList<ICheat> All()
        {
            var rows = new List<ICheat>();
            string group = "";

            Row Add(string id, Kind kind, string name, string tip = null)
            {
                var r = new Row(kind, "vc." + id, name, group, tip);
                rows.Add(r);
                return r;
            }

            void Toggle(string id, string name, string tip, Func<bool> get, Action<bool> set)
            {
                var r = Add(id, Kind.Toggle, name, tip);
                r.Run = (v, a, k) => { if (!get()) set(true); return null; };
                r.Stop = () => set(false);
            }

            // The mod's step buttons: a pick list of its steps ("x2"); Reset and disconnect go back to x1.
            void Steps(string id, string name, string tip, float[] steps, Func<float> get, Action<float> set)
            {
                var r = Add(id, Kind.Number, name, tip);
                r.Info.Options = steps.Select(s => "x" + s.ToString("0.##", CultureInfo.InvariantCulture) + "=" + s.ToString(CultureInfo.InvariantCulture)).ToArray();
                r.Info.Min = steps.Min();
                r.Info.Max = steps.Max();
                r.Info.Default = r.Info.Value = 1;
                r.ReadValue = () => get();
                r.Run = (v, a, k) => { set(steps.OrderBy(s => Math.Abs(s - v)).First()); return null; };
                r.Stop = () => set(1f);
            }

            // The mod's buttons (Cheats.Run with its "what" text): one verb each, checked first.
            void Buttons(string id, string name, string tip, Func<string> check, params (string verb, string what, Action act)[] buttons)
            {
                var r = Add(id, Kind.Action, name, tip);
                r.Info.Verbs = buttons.Select(b => b.verb).ToArray();
                r.Run = (v, a, k) => check() ?? Do(buttons[Verb(v, buttons.Length)].what, buttons[Verb(v, buttons.Length)].act);
            }

            // A text field plus Set (and extra buttons), as the mod's level and coin fields.
            void Field(string id, string name, string tip, string field, Func<string> check, string[] verbs, Func<int, string, string> press)
            {
                var r = Add(id, Kind.Action, name, tip);
                r.Info.Verbs = verbs;
                r.Info.ArgsHint = field + "=v";
                r.Run = (v, a, k) => check() ?? press(Verb(v, verbs.Length), a);
            }

            // A list read again on each request (shown while `show` says so); a broken entry is left out, not the whole list
            // (the mod's list rows catch their own errors). press gets the verb, the entry's key and the typed args.
            Row List<T>(string id, string name, string tip, string[] verbs, Func<bool> show, Func<string> check, Func<IEnumerable<T>> items,
                        Func<T, string> line, Func<int, string, string, string> press)
            {
                var r = Add(id, Kind.List, name, tip);
                r.Info.Verbs = verbs;
                r.Source = parent => show() ? Lines(items(), line) : new string[0];
                r.Run = (v, a, k) => check() ?? press(Verb(v, verbs.Length), k ?? throw new ArgumentException("pick an entry first"), a);
                return r;
            }

            Func<string> run = () => InRun() ? null : NeedRun;
            Func<string> fight = () => run() ?? (InFight() ? null : NeedFight);
            Func<string> save = () => ProfileReady() ? null : NeedSave;
            Func<string> catalog = () => CatalogReady() ? null : NeedCatalog;
            Func<string> unlocks = () => save() ?? (CatalogReady() ? null : NeedSave);

            group = "Player";
            var status = Add("status", Kind.Info, "Status");
            status.Source = parent => new[] { Status() };
            Toggle("godMode", "Unlimited health", "No damage, can't die. HP stays full.", () => Cheats.GodMode, v => Cheats.GodMode = v);
            Toggle("unlimitedMana", "Unlimited mana", "Mana stays at " + Cheats.ManaFloor + ", so you can play every card.", () => Cheats.UnlimitedMana, v => Cheats.UnlimitedMana = v);
            Buttons("fullHeal", "Full heal", null, run, ("Full heal", "Healing", Cheats.FullHeal));
            Buttons("levelUp", "Level up", "Level up shows the normal card reward.", run, ("Level up", "Level up", Cheats.LevelUp));
            Field("setLevel", "Set level", "Set level jumps straight there, without the rewards in between.", "Level", run, new[] { "Set" },
                (i, a) => Do("Setting the level", () => Cheats.SetLevel(Whole(a))));
            Steps("xpMult", "XP gain", null, XpSteps, () => Cheats.XpMult, v => Cheats.XpMult = v);

            group = "Cards";
            Buttons("maxAllCards", "Max level all", "Every card in your deck to its max level.", run, ("Max level all", "Leveling cards", Cheats.MaxAllCards));
            Buttons("evolveAll", "Evolve all", "Every card in your deck that has an evolution evolves.", run, ("Evolve all", "Evolving cards", Cheats.EvolveAll));
            var forced = Add("forcedCard", Kind.Action, "Level-up card", "Force on a card below: offered in every level-up. Clear stops it.");
            forced.Info.Verbs = new[] { "Clear" };
            forced.Run = (v, a, k) => { Cheats.ForcedCard = null; return "Level-up card: none"; };
            const string cardTip = "Deck / Hand: add a copy.  +Lv / Max: level it up (adds it if you don't have it).  Remove: one copy.  Force: offered in every level-up.";
            const string evoTip = "Evo: evolves a card of yours into this one (no requirements).  Deck / Hand: add a copy.  Max: max level.  Remove: one copy.  Force: offered in every level-up.";
            foreach (var (id, name, category) in new[] { ("weapons", "Weapons", Catalog.Category.Weapons), ("evolved", "Evolved", Catalog.Category.Evolved),
                         ("characters", "Characters", Catalog.Category.Characters), ("wild", "Wild", Catalog.Category.Wild), ("other", "Other", Catalog.Category.Other) })
            {
                bool evolved = category == Catalog.Category.Evolved;
                List(id, name, evolved ? evoTip : cardTip, new[] { "Deck", "Hand", evolved ? "Evo" : "+Lv", "Max", "Remove", "Force" }, CatalogReady, catalog,
                    () => Catalog.Cards(category), CardLine,
                    (verb, key, args) =>
                    {
                        var e = ByKey(Catalog.Cards(category), x => x.Config, key);
                        if (verb == 5)
                        {
                            bool isForced = Cheats.ForcedCard != null && Cheats.ForcedCard.Pointer == e.Config.Pointer;
                            Cheats.ForcedCard = isForced ? null : e.Config;
                            return "Level-up card: " + (isForced ? "none" : e.Name);
                        }
                        if (verb == 1) return fight() ?? Do("Adding " + e.Name, () => Cheats.AddToHand(e));
                        return run() ?? (verb == 0 ? Do("Adding " + e.Name, () => Cheats.AddToDeck(e))
                            : verb == 2 && evolved ? Do("Evolving into " + e.Name, () => Cheats.Evolve(e))
                            : verb == 2 ? Do("Leveling " + e.Name, () => Cheats.LevelUpCard(e))
                            : verb == 3 ? Do("Leveling " + e.Name, () => Cheats.MaxCard(e))
                            : Do("Removing " + e.Name, () => Cheats.RemoveCard(e)));
                    });
            }

            group = "Arcanas";
            Buttons("clearArcanas", "Remove all my arcanas", null, run, ("Remove all", "Removing arcanas", Cheats.ClearArcanas));
            List("arcanas", "Arcanas", null, new[] { "Add", "Remove" }, CatalogReady, () => InRun() ? null : "Start a run to add arcanas.",
                () => Catalog.Arcanas,
                e => Key(e.Config) + "\t" + e.Name + (Cheats.HasArcana(e.Config) ? "  (equipped)" : "") + (e.Darkana ? "  Darkana" : "") + "  " + e.Description,
                (verb, key, args) =>
                {
                    var e = ByKey(Catalog.Arcanas, x => x.Config, key);
                    if (verb == 0) return Do("Adding " + e.Name, () => Cheats.AddArcana(e));
                    return Cheats.HasArcana(e.Config) ? Do("Removing " + e.Name, () => Cheats.RemoveArcana(e)) : "You don't have " + e.Name;
                });

            group = "Gems";
            List("gems", "Give gems", "Give: the game's gem screen opens, where you pick the card for it.  Seal: the gem is no longer offered (free; saved).",
                new[] { "Give", "Seal / unseal" }, CatalogReady, catalog, () => Catalog.Gems,
                e => Key(e.Config) + "\t" + e.Name + (Cheats.IsSealed(e.Config) ? "  (sealed)" : "") + "  " + e.Description,
                (verb, key, args) =>
                {
                    var e = ByKey(Catalog.Gems, x => x.Config, key);
                    if (verb == 1) return save() ?? Do("Sealing " + e.Name, () => Cheats.ToggleSeal(e));
                    if (!InRun()) return "Start a run to give gems.";
                    return InFight() ? "Gems can be given outside of fights." : Do("Giving " + e.Name, () => Cheats.GiveGem(e));
                });
            Func<string> slots = () => InRun() ? null : "Start a run to add gem slots to your cards.";
            Buttons("addGemSlotAll", "+1 gem slot on all my cards", null, slots, ("+1 on all", "Adding gem slots", Cheats.AddGemSlotAllCards));
            List("gemSlots", "Gem slots", "This run: one more slot on that copy of the card.  Forever: the town's slot upgrade for the card, for free (saved, from the next run on).",
                new[] { "+1 this run", "+1 forever" }, InRun, slots, Cheats.DeckCards,
                card => Key(card) + "\t" + CardName(card) + "  " + (card.CardGemsModel.GemSlotCount - card.CardGemsModel.GetEmptySlotCount()) + " / " + card.CardGemsModel.GemSlotCount + " slots used",
                (verb, key, args) =>
                {
                    var card = ByKey(Cheats.DeckCards(), x => x, key);
                    string name = CardName(card);
                    return verb == 0 ? Do("Adding a gem slot", () => Cheats.AddGemSlot(card, name)) : Do("Adding a gem slot", () => Cheats.AddGemSlotForever(card.CardConfig, name));
                });

            group = "Stats";
            List("stats", "This run", "Your stats this run. What you change stays for the rest of the run; cards and level-ups add on top.",
                new[] { "-", "+", "Set" }, InRun, () => InRun() ? null : "Start a run to edit your stats.",
                () => Enumerable.Range(0, Cheats.AllStats.Length),
                i => i + "\t" + Cheats.AllStats[i].Name + "  " + Cheats.GetStat(Cheats.AllStats[i]).ToString("0.##", CultureInfo.InvariantCulture) + "  (" + Cheats.AllStats[i].Hint + ")",
                (verb, key, args) =>
                {
                    var stat = Pick(Cheats.AllStats, key);
                    float now = Cheats.GetStat(stat);
                    float value = verb == 0 ? now - stat.Step : verb == 1 ? now + stat.Step : Number(args);
                    return Do("Changing " + stat.Name, () => Cheats.SetStat(stat, value));
                }).Info.ArgsHint = "Value=v";

            group = "Combat";
            Steps("damageMult", "Damage", null, DamageSteps, () => Cheats.DamageMult, v => Cheats.DamageMult = v);
            Toggle("oneHitKills", "One-hit kills", "Any enemy you hit dies, bosses too.", () => Cheats.OneHitKills, v => Cheats.OneHitKills = v);
            Toggle("keepCombo", "Keep combo", "Your combo carries over to the next turn.", () => Cheats.KeepCombo, v => Cheats.KeepCombo = v);
            Toggle("freeCards", "Free cards", "Every card costs 0 mana to play.", () => Cheats.FreeCards, v => Cheats.FreeCards = v);
            Buttons("addCombo", "Combo", null, fight, ("+5 combo", "Adding combo", () => Cheats.AddCombo(5)), ("+20 combo", "Adding combo", () => Cheats.AddCombo(20)));
            Buttons("killAllEnemies", "Kill all enemies", "Every enemy dies at once (you still get their XP and coins); the fight ends with your next card or End Turn.",
                fight, ("Kill", "Killing enemies", () => Cheats.Message(Cheats.KillAllEnemies())));
            Buttons("freezeAllEnemies", "Freeze all enemies", "They skip their next action.", fight, ("Freeze", "Freezing enemies", Cheats.FreezeAllEnemies));
            Buttons("drawCards", "Draw cards", null, fight, ("Draw 1 card", "Drawing", () => Cheats.DrawCards(1)), ("Draw 3 cards", "Drawing", () => Cheats.DrawCards(3)));
            Buttons("addArmor", "Armor", null, fight, ("+50 armor", "Adding armor", () => Cheats.AddArmor(50)));
            Steps("overkillMult", "Overkill coins", "The coins you get for hitting a defeated boss (Overkill relic).", OverkillSteps, () => Cheats.OverkillMult, v => Cheats.OverkillMult = v);

            group = "Run";
            Toggle("unlimitedCoins", "Unlimited coins", "Buying things no longer costs coins.", () => Cheats.UnlimitedCoins, v => Cheats.UnlimitedCoins = v);
            Field("runCoins", "Coins (this run)", null, "Set to", run, new[] { "+100", "+1,000", "Set" }, (i, a) =>
                i == 0 ? Do("Adding coins", () => Cheats.AddRunCoins(100))
                : i == 1 ? Do("Adding coins", () => Cheats.AddRunCoins(1000))
                : Do("Setting coins", () => Cheats.SetRunCoins(Whole(a))));
            Toggle("bestTreasure", "Always the best chest", "Every treasure chest is the best kind.", () => Cheats.BestTreasure, v => Cheats.BestTreasure = v);
            Buttons("spawnChest", "Spawn a treasure chest", "The chest appears where you stand while you explore. Headbutt it to open it.", run,
                ("Spawn", "Spawning a chest", Cheats.SpawnChest));
            Steps("gameSpeed", "Game speed", null, SpeedSteps, () => Cheats.GameSpeed, v => Cheats.GameSpeed = v);
            // The game's own setting (kept after disconnect, like switching it in the game), so On / Off buttons, not a toggle.
            Buttons("hurry", "Hurry mode", "The game's fast mode, no relic needed.",
                () => save() ?? (Globals.PlayerRunSettings == null ? "Hurry mode isn't available right now." : null),
                ("On", "Hurry mode", () => Cheats.SetHurry(true)), ("Off", "Hurry mode", () => Cheats.SetHurry(false)));
            Toggle("mute", "Mute the game", "All sound off. Your volume settings stay as they are.", () => Plugin.StartMuted.Value, v => Plugin.StartMuted.Value = v);

            group = "Dungeon";
            Func<string> move = () => InRun() ? (CanMove() ? null : NeedMove) : "Start a run to use these.";
            Buttons("skipFloor", "Skip floor", "Straight down to the next floor (in Endless mode too).", move, ("Skip floor", "Skipping the floor", Cheats.SkipFloor));
            Buttons("clearFloorFights", "Win every fight on this floor", "What the Bomba Infernale relic does, bosses included.", move,
                ("Win", "Clearing the floor", Cheats.ClearFloorFights));
            Buttons("teleport", "Teleport", "Puts you on the tile in front of it, facing it. Step forward to start it.", move,
                ("To the boss", "Teleporting", () => Cheats.TeleportTo(true)), ("To the nearest fight / event", "Teleporting", () => Cheats.TeleportTo(false)));
            List("spawn", "Spawn in front of you", "Face an open tile while you explore, then step into what appears to pick it up. Treasure chests are in the Run tab.",
                new[] { "Spawn" }, () => InRun() && CatalogReady(), move, () => Enumerable.Range(0, Catalog.Spawns.Count),
                i => i + "\t" + Catalog.Spawns[i].Name + "  (" + Catalog.Spawns[i].Hint + ")",
                (verb, key, args) => { var e = Pick(Catalog.Spawns, key); return Do("Spawning " + e.Name, () => Cheats.Spawn(e)); });

            group = "Unlocks";
            const string savedTip = "Saved. Most unlocks are the game's achievements: the trainer has no achievement guard, so they unlock on Steam too.";
            Buttons("unlockEverything", "Unlock everything", "All of the unlocks below at once. " + savedTip, unlocks, ("Unlock", "Unlocking everything", Unlocks.UnlockEverything));
            foreach (var (id, name, hint, act) in new (string, string, string, Action)[]
            {
                ("unlockRelics", "Relics", "Every relic, turned on", Unlocks.UnlockRelics),
                ("unlockBuildings", "Town buildings", "Inn, Shop, Relic Museum", Unlocks.UnlockBuildings),
                ("unlockDungeons", "Dungeons", "Every stage on the world map", Unlocks.UnlockDungeons),
                ("unlockCrawlers", "Crawlers", "Every character, bought for free", Unlocks.UnlockCrawlers),
                ("unlockArcanas", "Arcanas", "Every arcana at the Fortune Teller", Unlocks.UnlockArcanas),
                ("unlockPowerUps", "Power-ups", "Every power-up in the shop", Unlocks.UnlockPowerUps),
                ("unlockGems", "Gems", "Every gem", Unlocks.UnlockGems),
                ("unlockCards", "Cards", "Every card, also marked as found (Grimoire)", Unlocks.UnlockCards),
            })
                Buttons(id, "Unlock " + name.ToLowerInvariant(), hint + ". " + savedTip, unlocks, ("Unlock", "Unlocking " + name.ToLowerInvariant(), act));
            List("relics", "Relics", "On / off is the game's own relic switch, saved for every run.", new[] { "Unlock", "On / off" },
                () => ProfileReady() && CatalogReady(), unlocks, () => Catalog.Relics,
                e => Key(e.Config) + "\t" + e.Name + (!Unlocks.IsRelicUnlocked(e.Config) ? "  (locked)" : Unlocks.IsRelicOn(e.Config) ? "  (on)" : "  (off)") + "  " + e.Description,
                (verb, key, args) =>
                {
                    var e = ByKey(Catalog.Relics, x => x.Config, key);
                    bool unlocked = Unlocks.IsRelicUnlocked(e.Config);
                    if (verb == 0) return unlocked ? e.Name + " is unlocked already" : Do("Unlocking " + e.Name, () => Unlocks.UnlockRelic(e));
                    return unlocked ? Do("Switching " + e.Name, () => Unlocks.ToggleRelic(e)) : "Unlock " + e.Name + " first";
                });
            Buttons("maxAllPowerUps", "Max all power-ups", "The power-up shop's levels, for free (saved). They count from your next run.", unlocks,
                ("Max all", "Maxing power-ups", Unlocks.MaxAllPowerUps));
            List("powerUps", "Power-ups", "The power-up shop's levels, for free (saved). They count from your next run.", new[] { "-", "+", "Max", "0" },
                () => ProfileReady() && CatalogReady(), unlocks, () => Catalog.PowerUps,
                e => Key(e.Config) + "\t" + e.Name + "  " + Unlocks.PowerUpLevel(e.Config) + " / " + e.MaxLevel,
                (verb, key, args) =>
                {
                    var e = ByKey(Catalog.PowerUps, x => x.Config, key);
                    int change = verb == 0 ? -1 : verb == 1 ? 1 : verb == 2 ? e.MaxLevel : -e.MaxLevel;
                    return Do("Changing " + e.Name, () => Unlocks.ChangePowerUp(e, change));
                });

            group = "Profile";
            Field("profileCoins", "Coins (saved)", "Spend them in town on power-ups, characters and gem slots.", "Coins", save, new[] { "Set", "+10,000", "+100,000" }, (i, a) =>
                i == 0 ? Do("Setting coins", () => Cheats.SetProfileCoins(Long(a)))
                       : Do("Adding coins", () => Cheats.AddProfileCoins(i == 1 ? 10000L : 100000L)));
            Buttons("buyAllCharacters", "Buy all characters", "Buys every unlocked character in the character shop for free. The Unlocks tab has the rest.", save,
                ("Buy all", "Buying characters", Cheats.BuyAllCharacters));

            return rows;
        }

        // The mod's status line above its tabs, plus its Combat tab's combo and the forced level-up card.
        static string Status()
        {
            string text;
            if (InRun())
            {
                var p = Cheats.Player;
                var stats = Cheats.Stats;
                text = "Level " + p.PlayerLevel
                       + "     HP " + (int)Math.Ceiling(stats.Health.Value) + " / " + (int)Math.Ceiling(stats.Health.GetMaxValue())
                       + "     Mana " + (int)Math.Floor(stats.Mana.Value)
                       + "     Coins " + p.CurrentCoinCount.ToString("N0");
                if (InFight()) text += "     Combo " + Cheats.Combo;
            }
            else if (ProfileReady()) text = "Not in a dungeon     Saved coins " + Cheats.ProfileCoins.ToString("N0");
            else text = "Waiting for the game to load your save...";
            var forced = Cheats.ForcedCard;
            if (forced is not null) text +="     Level-up card: " + (Catalog.Find(forced)?.Name ?? forced.name);
            return text;
        }

        // As the mod's menu on opening: the lists once the game's databases are loaded (again when the language changes).
        static bool LoadCatalog()
        {
            try { Catalog.Rebuild(); }
            catch (Exception e) { Cheats.ReportError(e); }
            return Catalog.Ready;
        }

        static string CardLine(Catalog.CardEntry e)
        {
            int owned = Cheats.OwnedCount(e.Config);
            string info = "  " + e.Cost + " mana";
            // Evolutions (and some other cards) have no levels; they'd always read "Lv 0"
            if (owned > 0) info += "  " + (e.MaxLevel > 0 ? "Lv " + Cheats.GetLevel(e.Config) : "in deck") + (owned > 1 ? "  x" + owned : "");
            if (Cheats.ForcedCard != null && Cheats.ForcedCard.Pointer == e.Config.Pointer) info += "  (forced)";
            return Key(e.Config) + "\t" + e.Name + info;
        }

        static string CardName(Nosebleed.Pancake.Models.CardModel card) => Catalog.Find(card.CardConfig)?.Name ?? card.CardConfig.name;

        // As the mod's Cheats.Run: errors are caught and logged, the mod's message line is the answer.
        static string Do(string what, Action act)
        {
            Cheats.LastMessage = "";
            Cheats.Run(what, act);
            return Cheats.LastMessage.Length > 0 ? Cheats.LastMessage : what + ": done";
        }

        static string[] Lines<T>(IEnumerable<T> items, Func<T, string> line)
        {
            var list = new List<string>();
            foreach (var item in items)
            {
                try { list.Add(line(item)); }
                catch (Exception e) { Cheats.ReportError(e); }
            }
            return list.ToArray();
        }

        // Game objects are keyed by their native pointer: game configs live as long as the game, deck cards as long as the run.
        static string Key(Il2CppObjectBase o) => o.Pointer.ToString("x");

        static T ByKey<T>(IEnumerable<T> list, Func<T, Il2CppObjectBase> obj, string key) =>
            list.FirstOrDefault(x => Key(obj(x)) == key) ?? throw new InvalidOperationException("the list changed, pick the entry again");

        static T Pick<T>(IList<T> list, string key)
        {
            if (!int.TryParse(key, NumberStyles.Integer, CultureInfo.InvariantCulture, out int i) || i < 0 || i >= list.Count)
                throw new InvalidOperationException("the list changed, pick the entry again");
            return list[i];
        }

        static int Verb(double v, int count)
        {
            int i = (int)v;
            if (i < 0 || i >= count) throw new ArgumentException("unknown button");
            return i;
        }

        static string Arg(string args) =>
            (args ?? "").Split(';').Select(p => p.Split('=')).Where(p => p.Length == 2 && p[0].Trim() == "v").Select(p => p[1].Trim()).FirstOrDefault()
            ?? throw new ArgumentException("type a value first");

        // As the mod's Menu.TryParse (a comma counts as the decimal point)
        static float Number(string args) =>
            float.TryParse(Arg(args).Replace(',', '.'), NumberStyles.Float, CultureInfo.InvariantCulture, out float f) ? f : throw new FormatException("not a number");

        static int Whole(string args) =>
            int.TryParse(Arg(args), NumberStyles.Integer, CultureInfo.InvariantCulture, out int n) ? n : throw new FormatException("not a whole number");

        static long Long(string args) =>
            long.TryParse(Arg(args), NumberStyles.Integer, CultureInfo.InvariantCulture, out long n) ? n : throw new FormatException("not a whole number");
    }

    internal sealed class Row : ICheat, IListSource
    {
        public CheatInfo Info { get; }
        public Func<double, string, string, string> Run;
        public Action Stop;
        public Func<double?> ReadValue;
        public Func<string, string[]> Source;

        public Row(Kind kind, string id, string name, string group, string tip)
        {
            Info = new CheatInfo { Id = id, Kind = kind, Name = name, Group = group, Tip = tip };
        }

        public void Patch(Harmony h) { } // the mod's patches are applied once, by Entry.ApplyPatches
        public string Apply(double value, string args, string key = null) => Run?.Invoke(value, args, key);
        public void Off() => Stop?.Invoke();
        public double? Read() => ReadValue?.Invoke();
        public string[] Entries(string parentKey) => Source?.Invoke(parentKey) ?? new string[0];
    }
}
