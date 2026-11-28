using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using HarmonyLib;
using Trainer.Core;
using VampireSurvivors.Data;
using VampireSurvivorsCheatMenu;
using Kind = Trainer.Core.CheatKind;

namespace TrainerModule
{
    // The mod's Menu.cs (tabs Player, Stats, Combat, Items, Spawn, Run, Profile) as app rows, with the mod's labels, hints and
    // steps. Ids are vs.<Cheats field or action>. Dropped: the Controls tab (the app has its own hotkeys), Turn all off (the
    // app's Reset and Disconnect switch rows off), Block achievements in cheated runs (no achievement guard), the menu's
    // info labels and search boxes (the app's filter box). Built in the first main-thread tick; building calls no game code.
    internal static class Rows
    {
        // Seams for the tests: every press that needs a run or the save checks these first, before any game call.
        internal static Func<bool> InRun = () => Cheats.InRun;
        internal static Func<bool> ProfileReady = () => Cheats.ProfileReady;

        // The mod's own texts for a disabled button (its menu greys them out; its status line says this).
        internal const string NeedRun = "Start a run for in-game cheats.";
        internal const string NeedSave = "Your save isn't loaded yet.";

        static readonly float[] DamageSteps = { 1f, 2f, 5f, 10f, 100f };
        static readonly float[] XpSteps = { 1f, 2f, 5f, 10f, 50f };
        static readonly float[] GameSpeedSteps = { 0.5f, 1f, 1.5f, 2f, 3f };
        static readonly float[] TimerSteps = { 1f, 2f, 5f, 10f, 30f };
        static readonly float[] EnemySpeedSteps = { 0.5f, 1f, 1.5f, 2f, 3f };
        static readonly float[] EnemyAmountSteps = { 0.25f, 0.5f, 1f, 2f, 3f, 5f };
        static readonly float[] GoldSteps = { 1f, 2f, 5f, 10f, 50f };
        static readonly float[] OpacitySteps = { 1f, 0.75f, 0.5f, 0.25f, 0.1f };

        public static IReadOnlyList<ICheat> All()
        {
            var rows = new List<ICheat>();
            string group = "";

            Row Add(string id, Kind kind, string name, string tip = null)
            {
                var r = new Row(kind, "vs." + id, name, group, tip);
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
            void Steps(string id, string name, float[] steps, Func<float> get, Action<float> set)
            {
                var r = Add(id, Kind.Number, name);
                r.Info.Options = steps.Select(s => "x" + s.ToString("0.##", CultureInfo.InvariantCulture) + "=" + s.ToString(CultureInfo.InvariantCulture)).ToArray();
                r.Info.Min = steps.Min();
                r.Info.Max = steps.Max();
                r.Info.Default = r.Info.Value = 1;
                r.ReadValue = () => get();
                r.Run = (v, a, k) => { set(steps.OrderBy(s => Math.Abs(s - v)).First()); return null; };
                r.Stop = () => set(1f);
            }

            // The mod's buttons (Cheats.Run with its "what" text): one verb each, checked for a run or the save first.
            void Buttons(string id, string name, Func<string> check, params (string verb, string what, Action act)[] buttons)
            {
                var r = Add(id, Kind.Action, name);
                r.Info.Verbs = buttons.Select(b => b.verb).ToArray();
                r.Run = (v, a, k) => check() ?? Do(buttons[Verb(v, buttons.Length)].what, buttons[Verb(v, buttons.Length)].act);
            }

            // A text field plus Set (and extra buttons), as the mod's Set level and gold fields.
            Row Field(string id, string name, string field, Func<string> check, string[] verbs, Func<int, string, string> press)
            {
                var r = Add(id, Kind.Action, name);
                r.Info.Verbs = verbs;
                r.Info.ArgsHint = field + "=v";
                r.Run = (v, a, k) => check() ?? press(Verb(v, verbs.Length), a);
                return r;
            }

            // A list read again on each request, keyed by the game's enum name; out of a run it is empty.
            Row List(string id, string name, string tip, string[] verbs, Func<string> check, Func<IEnumerable<string>> entries, Func<int, string, string, string> press)
            {
                var r = Add(id, Kind.List, name, tip);
                r.Info.Verbs = verbs;
                r.Source = parent => check() == null ? entries().ToArray() : new string[0];
                r.Run = (v, a, k) => check() ?? press(Verb(v, verbs.Length), k ?? throw new ArgumentException("pick an entry first"), a);
                return r;
            }

            Func<string> run = () => InRun() ? null : NeedRun;
            Func<string> save = () => ProfileReady() ? null : NeedSave;
            Func<string> items = () => InRun() ? null : "Start a run to add weapons and passives.";
            Func<string> spawn = () => InRun() ? null : "Start a run to spawn pickups and enemies.";
            Func<string> stats = () => InRun() ? null : "Start a run to edit your stats.";

            group = "Player";
            var status = Add("status", Kind.Info, "Status");
            status.Source = parent => new[] { Status() };
            Toggle("godMode", "Unlimited health", "No damage, can't die. HP stays full.", () => Cheats.GodMode, v => Cheats.GodMode = v);
            Buttons("fullHeal", "Full heal", run, ("Full heal", "Healing", Cheats.FullHeal));
            Buttons("levelUp", "Level up", run, ("Level up", "Level up", Cheats.LevelUp));
            Toggle("unlimitedRerolls", "Unlimited rerolls etc.", "Level-up rerolls, skips, banishes and revivals never run out.", () => Cheats.UnlimitedRerolls, v => Cheats.UnlimitedRerolls = v);
            Field("setLevel", "Set level", "Level", run, new[] { "Set" }, (i, a) => Do("Setting the level", () => Cheats.SetLevel(Whole(a)))).Info.Tip = "Straight to that level, no reward screens.";
            Steps("xpMult", "XP gain", XpSteps, () => Cheats.XpMult, v => Cheats.XpMult = v);
            Toggle("magnetAll", "Pull pickups from anywhere", "XP gems (and other pickups your magnet grabs) fly to you from the whole map.", () => Cheats.MagnetAll, v => Cheats.MagnetAll = v);
            Buttons("addSlot", "Slots", run, ("+1 weapon slot", "Adding a slot", () => Cheats.AddSlot(false)), ("+1 passive slot", "Adding a slot", () => Cheats.AddSlot(true)));

            group = "Stats";
            List("stats", "This run", "Your current stats. Level-ups and items keep adding on top of what you set.", new[] { "-", "+", "Set" }, stats,
                () => Cheats.AllStats.Select((s, i) => i + "\t" + s.Name + "  " + Cheats.GetStat(s).ToString("0.##", CultureInfo.InvariantCulture) + "  (" + s.Hint + ")"),
                (verb, key, args) =>
                {
                    // The mod's -, + and Set per stat: a step from the current value, or the typed value
                    var stat = Pick(Cheats.AllStats, key);
                    float now = Cheats.GetStat(stat);
                    float value = verb == 0 ? now - stat.Step : verb == 1 ? now + stat.Step : Number(args);
                    return Do("Changing " + stat.Name, () => Cheats.SetStat(stat, value));
                }).Info.ArgsHint = "Value=v";
            Buttons("saveStats", "Save my stats", stats, ("Save my stats", "Saving the stats", Cheats.SaveStats));
            Buttons("applySavedStats", "Apply my saved stats", stats, ("Apply", "Applying your stats", Cheats.ApplySavedStats));

            group = "Combat";
            Steps("damageMult", "Damage", DamageSteps, () => Cheats.DamageMult, v => Cheats.DamageMult = v);
            Steps("weaponOpacity", "Weapon opacity", OpacitySteps, () => Plugin.WeaponOpacity.Value, v => Plugin.WeaponOpacity.Value = v);
            rows[rows.Count - 1].Info.Tip = "Makes your weapon effects more see-through. Looks only, not a cheat. Some effects can't be faded.";
            Toggle("oneHitKills", "One-hit kills", "Any enemy you hit dies (most bosses too).", () => Cheats.OneHitKills, v => Cheats.OneHitKills = v);
            Toggle("freezeEnemies", "Freeze enemies", "Enemies stay frozen (a never-ending Orologion).", () => Cheats.FreezeEnemies, v => Cheats.FreezeEnemies = v);
            Steps("enemySpeedMult", "Enemy speed", EnemySpeedSteps, () => Cheats.EnemySpeedMult, v => Cheats.EnemySpeedMult = v);
            Steps("enemyAmountMult", "Enemy amount", EnemyAmountSteps, () => Cheats.EnemyAmountMult, v => Cheats.EnemyAmountMult = v);
            Buttons("spawnBoss", "Spawn the next boss", run, ("Spawn", "Spawning a boss", Cheats.SpawnBoss));
            Buttons("killAllEnemies", "Kill all on screen", run, ("Kill", "Rosary", Cheats.KillAllEnemies));
            Buttons("orologion", "Orologion", run, ("Use", "Orologion", () => Cheats.Pickup(ItemType.OROLOGION, "Orologion")));
            Buttons("vacuum", "Collect all gems", run, ("Use", "Vacuum", () => Cheats.Pickup(ItemType.VACUUM, "Vacuum")));
            Buttons("floorChicken", "Floor chicken", run, ("Use", "Floor chicken", () => Cheats.Pickup(ItemType.ROAST, "Floor chicken")));
            Buttons("madGroove", "Mad Groove (pull all stage items)", run, ("Use", "Mad Groove", Cheats.MadGroove));

            group = "Items";
            const string itemTip = "Add or level up once, Max for max level, Remove. Needs a free slot, like a normal pick. Offer puts it in every level-up choice until it's maxed.";
            foreach (var (id, name, category) in new[] { ("weapons", "Weapons", ItemCatalog.Category.Weapons), ("evolved", "Evolved", ItemCatalog.Category.Evolved), ("passives", "Passives", ItemCatalog.Category.Passives) })
                List(id, name, itemTip, new[] { "Add", "Max", "Offer", "Remove" }, items,
                    () => { ItemCatalog.Rebuild(); return ItemCatalog.Get(category).Select(e => e.Type + "\t" + ItemLabel(e)); },
                    (verb, key, args) =>
                    {
                        var e = Item(key);
                        if (verb == 0) return Do("Adding " + e.Name, () => Cheats.Give(e, false));
                        if (verb == 1) return Do("Adding " + e.Name, () => Cheats.Give(e, true));
                        if (verb == 2) return Do("Offering " + e.Name, () => Cheats.SetOffer(e));
                        if (Cheats.GetLevel(e) == 0) throw new InvalidOperationException(e.Name + " isn't in your build.");
                        return Do("Removing " + e.Name, () => Cheats.Remove(e));
                    });
            List("builds", "Builds", "A build replaces your current weapons and passives, everything at max level.", new[] { "Use this build" }, items,
                () => Cheats.Builds.Select((b, i) => i + "\t" + b.Name + "  (" + b.Hint + ")").Append("saved\tYour build (" + Cheats.SavedBuildItems().Count + " items)"),
                (verb, key, args) =>
                {
                    if (!ItemCatalog.Ready) ItemCatalog.Rebuild();
                    if (key == "saved") return Do("Applying your build", Cheats.LoadSavedBuild);
                    var b = Pick(Cheats.Builds, key);
                    return Do("Applying " + b.Name, () => Cheats.ApplyBuild(b.Name, b.Items));
                });
            Buttons("saveBuild", "Save my current build", items, ("Save", "Saving the build", () => { if (!ItemCatalog.Ready) ItemCatalog.Rebuild(); Cheats.SaveBuild(); }));

            group = "Spawn";
            List("spawnPickup", "Pickups", "Use a pickup right now, like picking it up.", new[] { "Use" }, spawn,
                () => { SpawnCatalog.Rebuild(); return SpawnCatalog.Pickups.Select(e => e.Pickup + "\t" + e.Name); },
                (verb, key, args) => { var e = Spawn(SpawnCatalog.Pickups, x => x.Pickup.ToString(), key); return Do("Using " + e.Name, () => Cheats.Pickup(e.Pickup, e.Name)); });
            List("spawnEnemy", "Enemies", "Spawn it next to you (bosses too).", new[] { "Spawn" }, spawn,
                () => { SpawnCatalog.Rebuild(); return SpawnCatalog.Enemies.Select(e => e.Enemy + "\t" + e.Name); },
                (verb, key, args) => { var e = Spawn(SpawnCatalog.Enemies, x => x.Enemy.ToString(), key); return Do("Spawning " + e.Name, () => Cheats.SpawnEnemy(e)); });

            group = "Run";
            Steps("gameSpeed", "Game speed", GameSpeedSteps, () => Cheats.GameSpeed, v => Cheats.GameSpeed = v);
            Steps("timerSpeed", "Stage timer", TimerSteps, () => Cheats.TimerSpeed, v => Cheats.TimerSpeed = v);
            Toggle("freezeTimer", "Freeze stage timer", "The clock stops; the minute's enemies keep coming.", () => Cheats.FreezeTimer, v => Cheats.FreezeTimer = v);
            Buttons("skipMinute", "Skip 1 minute", run, ("Skip", "Skipping a minute", Cheats.SkipMinute));
            Toggle("bestChests", "Best chests", "Every chest is a five-item chest.", () => Cheats.BestChests, v => Cheats.BestChests = v);
            Toggle("instantChests", "Instant chest opening", "Skips the chest opening animation.", () => Cheats.InstantChests, v => Cheats.InstantChests = v);
            Buttons("spawnChest", "Spawn a treasure chest", run, ("Spawn", "Spawning a chest", Cheats.SpawnChest));
            Buttons("pickArcana", "Pick an arcana", run, ("Open", "Opening the arcana picker", Cheats.PickArcana));
            Buttons("survarotDraft", "Open a Survarot draft", run, ("Open", "Opening a Survarot draft", Cheats.OpenSurvarotDraft));
            Buttons("addRunGold", "Gold (this run)", run, ("+1,000", "Adding gold", () => Cheats.AddRunGold(1000f)), ("+10,000", "Adding gold", () => Cheats.AddRunGold(10000f)));
            Steps("goldMult", "Gold gain", GoldSteps, () => Cheats.GoldMult, v => Cheats.GoldMult = v);
            Buttons("goldenEggs", "Golden eggs", run, ("+1", "Lighting a golden egg", () => Cheats.LightGoldenEgg(1)),
                ("+10", "Lighting golden eggs", () => Cheats.LightGoldenEgg(10)), ("+100", "Lighting golden eggs", () => Cheats.LightGoldenEgg(100)),
                ("Remove all", "Removing golden eggs", Cheats.RemoveAllGoldenEggs));
            rows[rows.Count - 1].Info.Tip = "Each golden egg gives the character you're playing a lasting random bonus that is saved. Remove all takes every egg and its bonus away from this character, like the game's Healer.";
            Buttons("completeAdventure", "Complete all objectives", run, ("Complete", "Completing objectives", Cheats.CompleteAdventureObjectives));

            group = "Profile";
            Field("profileGold", "Gold (saved)", "Gold", save, new[] { "Set", "+10,000", "+100,000" }, (i, a) =>
                i == 0 ? Do("Setting gold", () => Cheats.SetProfileGold(Gold(a)))
                       : Do("Adding gold", () => Cheats.AddProfileGold(i == 1 ? 10000f : 100000f))).Info.Tip = "Spend it in the PowerUp shop. Better do this in the main menu than during a run.";
            Field("lifetimeGold", "Lifetime gold", "Lifetime gold", save, new[] { "Set" }, (i, a) => Do("Setting lifetime gold", () => Cheats.SetLifetimeGold(Gold(a))));
            Buttons("unlockAllCharacters", "Unlock all characters", save, ("Unlock", "Unlocking characters", Cheats.UnlockAllCharacters));
            Buttons("unlockAllArcanas", "Unlock all arcanas", save, ("Unlock", "Unlocking arcanas", Cheats.UnlockAllArcanas));
            Buttons("unlockAllStages", "Unlock all stages and hyper modes", save, ("Unlock", "Unlocking stages", Cheats.UnlockAllStages));
            Buttons("unlockCollection", "Unlock the whole collection", save, ("Unlock", "Unlocking the collection", Cheats.UnlockCollection));
            // The mod's Relics (saved) > Pick (1.8.0): one relic, and with it the mode it gives (Seventh Trumpet = Endless).
            List("relics", "Relics (saved)", "Unlock a single relic, and with it the mode it gives (e.g. Seventh Trumpet = Endless, Gracia's Mirror = Inverse). Owned ones are marked; there's no re-lock.",
                new[] { "Unlock" }, save,
                () => Cheats.RelicList().Select(e => (int)e.Type + "\t" + e.Name + (Cheats.HasItem(e.Type) ? "  (owned)" : "") + "  -  " + e.Description),
                (verb, key, args) =>
                {
                    var relic = Cheats.RelicList().Find(e => ((int)e.Type).ToString(CultureInfo.InvariantCulture) == key);
                    if (relic == null) return "That relic isn't in the game's list any more; reopen the list.";
                    if (Cheats.HasItem(relic.Type)) return relic.Name + " is already unlocked.";
                    return Do("Unlocking a relic", () => Cheats.UnlockRelic(relic), false);
                });
            Buttons("clearAllStages", "Clear every stage with every character", save, ("Clear", "Clearing stages", Cheats.ClearAllStages));
            Field("bestiary", "Bestiary (saved)", "Defeated", save, new[] { "Unlock every entry", "Set for all" }, (i, a) =>
                i == 0 ? Do("Unlocking the bestiary", () => Cheats.SetBestiaryKills(-1))
                       : Do("Setting bestiary kills", () => Cheats.SetBestiaryKills(Kills(a)))).Info.Tip =
                "Unlock gives every enemy you haven't defeated yet 1 kill. Set for all writes the same defeated number into every entry (0 hides them again). Inside an adventure it's that adventure's bestiary.";

            return rows;
        }

        // The mod's status line above its tabs.
        static string Status()
        {
            if (InRun())
            {
                var p = Cheats.MainPlayer;
                int seconds = (int)Cheats.Game.SurvivedSeconds;
                return "Level " + p.Level + "   HP " + (int)Math.Ceiling(p.CurrentHp) + " / " + (int)Math.Ceiling(p.MaxHp())
                       + "   Time " + seconds / 60 + ":" + (seconds % 60).ToString("00") + "   Gold " + (int)Math.Floor(Cheats.ProfileGold)
                       + "   Golden eggs " + (int)Math.Floor(Cheats.GoldenEggs) + "   Bonus slots " + Cheats.ExtraWeaponSlots + " weapon, " + Cheats.ExtraPassiveSlots + " passive";
            }
            return ProfileReady() ? "Main menu   Gold " + (int)Math.Floor(Cheats.ProfileGold) + "   (start a run for in-game cheats)" : "Waiting for the game to load your save...";
        }

        // As the mod's Cheats.Run: errors are caught and logged, the mod's message line is the answer.
        static string Do(string what, Action act, bool isCheat = true)
        {
            Cheats.LastMessage = "";
            Cheats.Run(what, act, isCheat);
            return Cheats.LastMessage.Length > 0 ? Cheats.LastMessage : what + ": done";
        }

        static string ItemLabel(ItemCatalog.Entry e)
        {
            int level = Cheats.GetLevel(e);
            return e.Name + (level > 0 ? "  Lv " + level + "/" + e.MaxLevel : "") + (Cheats.IsOffered(e) ? "  (offered)" : "");
        }

        static ItemCatalog.Entry Item(string key)
        {
            if (!ItemCatalog.Ready) ItemCatalog.Rebuild();
            if (!Enum.TryParse(key, out WeaponType type) || ItemCatalog.Find(type) is not ItemCatalog.Entry e)
                throw new InvalidOperationException("the list changed, pick the entry again");
            return e;
        }

        static SpawnCatalog.Entry Spawn(List<SpawnCatalog.Entry> list, Func<SpawnCatalog.Entry, string> key, string wanted)
        {
            if (!SpawnCatalog.Ready) SpawnCatalog.Rebuild();
            return list.FirstOrDefault(e => key(e) == wanted) ?? throw new InvalidOperationException("the list changed, pick the entry again");
        }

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

        // As the mod's bestiary field: TryParseWhole, at most int.MaxValue
        static int Kills(string args) => Gold(args) is long n && n <= int.MaxValue ? (int)n : throw new FormatException("too large a number");

        // As the mod's Menu.TryParseWhole: "250,000" and "250.000" are thousands separators
        static long Gold(string args) =>
            long.TryParse(Arg(args).Replace(",", "").Replace(".", ""), NumberStyles.None, CultureInfo.InvariantCulture, out long n) ? n : throw new FormatException("not a whole number");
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
