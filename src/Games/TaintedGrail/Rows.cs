using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Awaken.TG.Main.Fights.Factions;
using Awaken.TG.Main.General.StatTypes;
using Awaken.TG.Main.Heroes.Stats;
using Awaken.TG.Main.Saving;
using Cysharp.Threading.Tasks;
using TaintedGrailCheatMenu;
using Trainer.Core;
using Kind = Trainer.Core.CheatKind;

namespace TrainerModule
{
    // Tainted Grail Cheat Menu's 7 gameplay tabs exposed as K78 Cheat Hub rows (ids tg.<id>).
    // Building Rows.All() calls no game or interop code so offline tests run without GameAssembly.dll.
    internal static class Rows
    {
        internal static Func<bool> InGame = () => Cheats.HeroNow != null;
        internal const string NeedHero = "Load a save first.";

        static readonly float[] CarrySteps = { 0f, 100f, 500f, 1000f, 5000f, 10000f };
        static readonly float[] MoveSteps = { 0.5f, 1f, 1.5f, 2f, 3f, 5f };
        static readonly float[] XpSteps = { 1f, 2f, 3f, 5f, 10f, 20f };
        static readonly float[] DmgDealtSteps = { 0.5f, 1f, 2f, 5f, 10f, 25f, 50f };
        static readonly float[] DmgTakenSteps = { 0f, 0.25f, 0.5f, 1f, 1.5f, 2f, 3f };
        static readonly float[] CritDmgSteps = { 1f, 1.5f, 2f, 3f, 5f, 10f };
        static readonly float[] AtkSpdSteps = { 0.75f, 1f, 1.25f, 1.5f, 2f, 3f, 5f };
        static readonly float[] WealthMultSteps = { 1f, 2f, 3f, 5f, 10f };
        static readonly float[] ClockSpeedSteps = { 0.05f, 0.1f, 0.25f, 0.5f, 1f, 1.5f, 2f, 3f, 4f };
        static readonly float[] GameSpeedSteps = { 0.25f, 0.5f, 1f, 1.5f, 2f, 3f, 4f };

        public static IReadOnlyList<ICheat> All()
        {
            var rows = new List<ICheat>();
            string group = "";

            Row Add(string id, Kind kind, string name, string tip = null)
            {
                var r = new Row(kind, "tg." + id, name, group, tip);
                rows.Add(r);
                return r;
            }

            void Toggle(string id, string name, string tip, Func<bool> get, Action<bool> set)
            {
                var r = Add(id, Kind.Toggle, name, tip);
                r.Run = (v, a, k) => { if (!get()) { set(true); if (InGame()) Cheats.SyncAll(); } return null; };
                r.Stop = () => { if (get()) { set(false); if (InGame()) Cheats.SyncAll(); } };
            }

            void Steps(string id, string name, string tip, float[] steps, float def, string prefix, string suffix, Func<float> get, Action<float> set)
            {
                var r = Add(id, Kind.Number, name, tip);
                r.Info.Options = steps.Select(s => prefix + s.ToString("0.##", CultureInfo.InvariantCulture) + suffix + "=" + s.ToString(CultureInfo.InvariantCulture)).ToArray();
                r.Info.Min = steps.Min();
                r.Info.Max = steps.Max();
                r.Info.Default = r.Info.Value = def;
                r.ReadValue = () => get();
                r.Run = (v, a, k) =>
                {
                    float snap = steps.OrderBy(s => Math.Abs(s - (float)v)).First();
                    set(snap);
                    if (InGame()) Cheats.SyncAll();
                    return null;
                };
                r.Stop = () =>
                {
                    set(def);
                    if (InGame()) Cheats.SyncAll();
                };
            }

            void Buttons(string id, string name, string tip, params (string verb, Func<string> act)[] buttons)
            {
                var r = Add(id, Kind.Action, name, tip);
                r.Info.Verbs = buttons.Select(b => b.verb).ToArray();
                r.Run = (v, a, k) => CheckHero() ?? SafeRun(name, buttons[Verb(v, buttons.Length)].act);
            }

            Row List(string id, string name, string tip, string[] verbs, Func<IEnumerable<string>> entries, Func<int, string, string, string> press, string argsHint = null)
            {
                var r = Add(id, Kind.List, name, tip);
                r.Info.Verbs = verbs;
                if (argsHint != null) r.Info.ArgsHint = argsHint;
                r.Source = parent => InGame() ? entries().ToArray() : Array.Empty<string>();
                r.Run = (v, a, k) => CheckHero() ?? SafeRun(name, () => press(Verb(v, verbs.Length), k ?? throw new ArgumentException("pick an entry first"), a));
                return r;
            }

            // ---- 1. Player ----
            group = "Player";
            var status = Add("status", Kind.Info, "Status");
            status.Source = parent => new[] { StatusLine() };

            Toggle("godMode", "God Mode (Immortality)", "Blocks all incoming health damage without marking your save file.", () => Cheats.GodMode, v => Cheats.GodMode = v);
            Toggle("infStamina", "Infinite Stamina", "Attacks, sprinting, dashing, and blocking cost zero stamina.", () => Cheats.InfiniteStamina, v => Cheats.InfiniteStamina = v);
            Toggle("infMana", "Infinite Mana", "Spells cost zero mana and summon mana reservation is zero.", () => Cheats.InfiniteMana, v => Cheats.InfiniteMana = v);
            Toggle("infWyrdPower", "Infinite Wyrd Power", "Keeps your active Arthur / Wyrd skill duration gauge full.", () => Cheats.InfiniteWyrdPower, v => Cheats.InfiniteWyrdPower = v);
            Toggle("wyrdSafe", "Immune to Wyrdness", "Protects you as if standing inside a Wyrdness repeller and clears Corruption buildup.", () => Cheats.SafeFromWyrdness, v => Cheats.SafeFromWyrdness = v);
            Toggle("noFall", "No Fall Damage", "Disables fall damage from any height.", () => Cheats.NoFallDamage, v => Cheats.NoFallDamage = v);
            Toggle("infOxygen", "Infinite Oxygen", "Breathe underwater indefinitely.", () => Cheats.InfiniteOxygen, v => Cheats.InfiniteOxygen = v);
            Buttons("fullRestore", "Full Restore", "Instantly refills Health, Stamina, Mana, Oxygen, and Wyrd Power.",
                ("Restore Now", () => { Cheats.FullRestore(); return "Restored Health, Stamina, Mana, and Wyrd Power."; }));
            Buttons("cleanse", "Clear Negative Statuses", "Removes active debuffs, curses, poison, bleed, burn, drunk, and corruption buildups.",
                ("Cleanse", () => $"Cleared {Cheats.ClearNegativeStatuses()} negative statuses/buildups."));
            Toggle("zeroWeight", "No Encumbrance", "Removes the penalties for carrying too much. Armor keeps its normal weight class.", () => Cheats.ZeroWeight, v => Cheats.ZeroWeight = v);
            Steps("armorClass", "Armor Counts As", "Weight class of everything you wear. Sets its bonuses, penalties and the armor skill you train.", new[] { 0f, 1f, 2f, 3f }, 0f, "", "", () => Cheats.ArmorClass, v => Cheats.ArmorClass = v);
            rows[^1].Info.Options = new[] { "Normal=0", "Light=1", "Medium=2", "Heavy=3" };
            Steps("extraCarry", "Extra Carry Capacity", "Adds extra carry weight limit on top of your normal capacity.", CarrySteps, 0f, "+", "", () => Cheats.ExtraCarryWeight, v => Cheats.ExtraCarryWeight = v);
            Steps("moveSpeed", "Movement Speed Multiplier", "Multiplies walking and running speed.", MoveSteps, 1f, "x", "", () => Cheats.MoveSpeedMult, v => Cheats.MoveSpeedMult = v);
            Steps("sprintSpeed", "Sprint Speed Multiplier", "Multiplies sprint speed.", MoveSteps, 1f, "x", "", () => Cheats.SprintSpeedMult, v => Cheats.SprintSpeedMult = v);
            Steps("jumpHeight", "Jump Height Multiplier", "Multiplies jump height (enable No Fall Damage for high jumps).", MoveSteps, 1f, "x", "", () => Cheats.JumpHeightMult, v => Cheats.JumpHeightMult = v);
            Toggle("noClip", "No-Clip / Fly Mode", "Fly freely through terrain and walls (exits automatically before saving so saves stay clean).", () => Cheats.NoClip, v => Cheats.NoClip = v);

            // ---- 2. Character ----
            group = "Character";
            Buttons("levelUp", "Level Up", "Levels up through the game's progression routine, awarding normal Attribute and Skill Points.",
                ("+1 Level", () => { Cheats.LevelUp(1); return $"Level is now {Cheats.HeroNow?.Development?.Level?.BaseInt ?? 1}."; }),
                ("+5 Levels", () => { Cheats.LevelUp(5); return $"Level is now {Cheats.HeroNow?.Development?.Level?.BaseInt ?? 1}."; }),
                ("+10 Levels", () => { Cheats.LevelUp(10); return $"Level is now {Cheats.HeroNow?.Development?.Level?.BaseInt ?? 1}."; }));
            Buttons("addXp", "Add Experience", "Grants hero experience points.",
                ("+500 XP", () => { Cheats.AddXp(500f); return "+500 XP"; }),
                ("+2,500 XP", () => { Cheats.AddXp(2500f); return "+2,500 XP"; }),
                ("+10,000 XP", () => { Cheats.AddXp(10000f); return "+10,000 XP"; }));
            Steps("xpMult", "Experience Gain Multiplier", "Multiplies combat and quest XP earned.", XpSteps, 1f, "x", "", () => Cheats.XpMult, v => Cheats.XpMult = v);
            Steps("profMult", "Proficiency XP Gain Multiplier", "Multiplies how fast weapon, armor, magic, and crafting proficiencies level up.", XpSteps, 1f, "x", "", () => Cheats.ProfXpMult, v => Cheats.ProfXpMult = v);

            List("points", "Progression Points", "Adjust unspent Attribute, Skill, Origin, Wyrd, and Sarras points.",
                new[] { "+1", "+5", "+25", "-1" },
                PointPoolEntries,
                (verb, key, args) =>
                {
                    var pools = PointPools();
                    var p = ModuleCommon.Pick(pools, key);
                    int delta = verb switch { 0 => 1, 1 => 5, 2 => 25, _ => -1 };
                    Cheats.AddStatPoints(p.stat, delta);
                    return $"{p.name}: {Cheats.HeroNow?.Stat(p.stat)?.BaseInt ?? 0}";
                });

            List("attributes", "Attributes (6)", "Edit any of the 6 core RPG attributes (1 to 100).",
                new[] { "+1", "+5", "-1", "Set" },
                AttributeEntries,
                (verb, key, args) =>
                {
                    var attr = ModuleCommon.Pick(Cheats.AllAttributes, key);
                    int cur = Cheats.HeroNow?.Stat(attr)?.BaseInt ?? 1;
                    int next = verb switch { 0 => cur + 1, 1 => cur + 5, 2 => cur - 1, _ => Whole(args) };
                    Cheats.SetAttribute(attr, next);
                    string nm = SafeStatName(attr);
                    return $"{nm}: {Cheats.HeroNow?.Stat(attr)?.BaseInt ?? next}";
                }, argsHint: "Value=v");

            Buttons("refundAttr", "Reset & Refund All Attributes", "Resets all 6 attributes to 1 and refunds every invested point to Attribute Points.",
                ("Refund", () => $"Refunded {Cheats.RefundAllAttributes()} Attribute Points."));

            List("proficiencies", "Proficiencies (17)", "Edit any weapon, armor, magic, stealth, or crafting proficiency (1 to 100).",
                new[] { "+5", "+25", "Max (100)", "Set" },
                ProficiencyEntries,
                (verb, key, args) =>
                {
                    var prof = ModuleCommon.Pick(Cheats.AllProficiencies, key);
                    int cur = Cheats.HeroNow?.Stat(prof)?.BaseInt ?? 10;
                    int next = verb switch { 0 => cur + 5, 1 => cur + 25, 2 => 100, _ => Whole(args) };
                    Cheats.SetProficiency(prof, next);
                    string nm = SafeStatName(prof);
                    return $"{nm}: {Cheats.HeroNow?.Stat(prof)?.BaseInt ?? next}";
                }, argsHint: "Value=v");

            Buttons("maxProfs", "Set All 17 Proficiencies to 100", "Sets every weapon, armor, magic, stealth, and crafting proficiency to 100.",
                ("Max All", () => { Cheats.MaxAllProficiencies(); return "All 17 proficiencies set to 100."; }));

            Toggle("upgradeAnywhere", "Upgrade Talent Trees Anywhere", "Spend Skill and Attribute points directly in the Character Sheet without resting at a bonfire.", () => Cheats.UpgradeTalentsAnywhere, v => Cheats.UpgradeTalentsAnywhere = v);
            Buttons("unlockGameplayTalents", "Unlock Core Gameplay Talents", "Unlocks core movement and combat ability talents (Dash, Parry, Slide).",
                ("Unlock", () => { Cheats.UnlockGameplayTalents(); return "Unlocked core gameplay talents."; }));
            Buttons("unlockWyrdFragments", "Unlock All Wyrd Soul Fragments", "Unlocks all Arthurian Wyrd Soul Fragment powers.",
                ("Unlock", () => { Cheats.UnlockAllWyrdFragments(); return "Unlocked Wyrd Soul Fragments."; }));
            Buttons("unlockAllSkills", "Max Every Talent in All Skill Trees", "Acquires the maximum level of every talent across all trees without consuming your points.",
                ("Unlock All", () => $"Unlocked {Cheats.UnlockAllSkills()} talent ranks."));
            Buttons("resetTalents", "Reset & Refund All Talent Trees", "Resets all invested talents and refunds your Skill Points.",
                ("Respec", () => { Cheats.ResetAllTalents(); return "Reset all talent trees with full refund."; }));

            // ---- 3. Combat ----
            group = "Combat";
            Toggle("oneHitKill", "One-Hit Kills", "Defeats enemies in a single hit through the normal damage pipeline so XP, loot, and quests work.", () => Cheats.OneHitKill, v => Cheats.OneHitKill = v);
            Steps("damageDealt", "Damage Dealt Multiplier", "Multiplies melee, ranged, and magic damage dealt by your hero.", DmgDealtSteps, 1f, "x", "", () => Cheats.DamageDealtMult, v => Cheats.DamageDealtMult = v);
            Steps("damageTaken", "Damage Taken Multiplier", "Scales incoming damage received by your hero.", DmgTakenSteps, 1f, "x", "", () => Cheats.DamageTakenMult, v => Cheats.DamageTakenMult = v);
            Toggle("alwaysCrit", "100% Critical Hit Chance", "Adds guaranteed critical hits to melee, ranged, and magic attacks.", () => Cheats.AlwaysCrit, v => Cheats.AlwaysCrit = v);
            Steps("critDamage", "Critical Damage Multiplier", "Multiplies critical hit bonus damage.", CritDmgSteps, 1f, "x", "", () => Cheats.CritDamageMult, v => Cheats.CritDamageMult = v);
            Steps("attackSpeed", "Attack, Bow Draw & Cast Speed", "Multiplies melee swing speed, bow draw speed, and spell charge speed.", AtkSpdSteps, 1f, "x", "", () => Cheats.AttackSpeedMult, v => Cheats.AttackSpeedMult = v);
            Toggle("infAmmo", "Infinite Arrows & Throwables", "Firing bows or throwing weapons never consumes ammo.", () => Cheats.InfiniteAmmo, v => Cheats.InfiniteAmmo = v);
            Toggle("infConsumables", "Infinite Potions, Food & Coatings", "Drinking potions, eating food, or applying coatings never consumes the stack.", () => Cheats.InfiniteConsumables, v => Cheats.InfiniteConsumables = v);
            Toggle("extraSummons", "Extra Summons (+10 & Zero Drain)", "Raises summon cap by 10 and removes summon mana drain.", () => Cheats.ExtraSummons, v => Cheats.ExtraSummons = v);
            Toggle("invisibility", "Invisible to Enemies (Ghost Mode)", "Enemies ignore your presence.", () => Cheats.GhostInvisibility, v => Cheats.GhostInvisibility = v);
            Toggle("silentStealth", "Silent Movement & Zero Visibility", "Reduces footsteps noise and stealth visibility multipliers to zero.", () => Cheats.SilentStealth, v => Cheats.SilentStealth = v);
            Buttons("calmEnemies", "Calm Nearby Enemies", "Makes nearby hostile NPCs within 50m drop aggro and return to idle.",
                ("Calm Enemies", () => $"Calmed {Cheats.CalmNearbyEnemies(50f)} enemies."));
            Buttons("killHostiles", "Kill Nearby Hostiles", "Eliminates up to 40 hostile NPCs within 35m (non-hostile NPCs are untouched).",
                ("Kill Hostiles", () => $"Eliminated {Cheats.KillNearbyHostiles(35f)} hostile enemies."));

            // ---- 4. Items ----
            group = "Items";
            Buttons("addWealth", "Add Wealth (Gold)", "Adds gold coins (safely capped at 99,999,999).",
                ("+1,000", () => { Cheats.AddWealth(1000); return $"Wealth: {(Cheats.HeroNow?.Wealth?.ModifiedInt ?? 0).ToString("N0", CultureInfo.InvariantCulture)}"; }),
                ("+10,000", () => { Cheats.AddWealth(10000); return $"Wealth: {(Cheats.HeroNow?.Wealth?.ModifiedInt ?? 0).ToString("N0", CultureInfo.InvariantCulture)}"; }),
                ("+100,000", () => { Cheats.AddWealth(100000); return $"Wealth: {(Cheats.HeroNow?.Wealth?.ModifiedInt ?? 0).ToString("N0", CultureInfo.InvariantCulture)}"; }));
            Steps("wealthMult", "Wealth Gain Multiplier", "Multiplies gold looted or rewarded outside trading.", WealthMultSteps, 1f, "x", "", () => Cheats.WealthMult, v => Cheats.WealthMult = v);
            Buttons("addCobweb", "Add Ethereal Cobwebs", "Adds Ethereal Cobwebs used for bonfire Wyrdness protection and features.",
                ("+50", () => { Cheats.AddCobweb(50); return $"Ethereal Cobweb: {(Cheats.HeroNow?.Cobweb?.ModifiedInt ?? 0).ToString("N0", CultureInfo.InvariantCulture)}"; }),
                ("+250", () => { Cheats.AddCobweb(250); return $"Ethereal Cobweb: {(Cheats.HeroNow?.Cobweb?.ModifiedInt ?? 0).ToString("N0", CultureInfo.InvariantCulture)}"; }),
                ("+1,000", () => { Cheats.AddCobweb(1000); return $"Ethereal Cobweb: {(Cheats.HeroNow?.Cobweb?.ModifiedInt ?? 0).ToString("N0", CultureInfo.InvariantCulture)}"; }));
            Buttons("quickSupplies", "Quick Supplies", "Adds lockpicks or Origin respec potions directly to your inventory.",
                ("+25 Lockpicks", () =>
                {
                    int n = ItemCatalog.GiveFirstMatching(e => e.CodeName.Contains("Lockpick", StringComparison.OrdinalIgnoreCase) || e.CodeName.Contains("Picklock", StringComparison.OrdinalIgnoreCase), 25, out string nm);
                    return n > 0 ? $"+{n} {nm}" : "Lockpick template not found.";
                }),
                ("+5 Origin Potions", () =>
                {
                    int n = ItemCatalog.GiveFirstMatching(e => e.CodeName.Contains("RespecPotion", StringComparison.OrdinalIgnoreCase) || e.NameLower.Contains("origin potion"), 5, out string nm);
                    return n > 0 ? $"+{n} {nm}" : "Origin Potion template not found.";
                }));
            Buttons("collectLoot", "Collect Nearby Ground Pickups", "Gathers up to 40 loose world item pickups within 25m of your hero.",
                ("Collect", () => $"Collected {Cheats.CollectNearbyLoot(25f)} nearby pickups."));
            Buttons("openStash", "Open Hero Stash Anywhere", "Opens your personal storage chest anywhere in the world.",
                ("Open Stash", () => { Cheats.OpenHeroStorage(); return "Opened Hero Stash."; }));
            Toggle("freeCrafting", "Free Crafting", "Craft any learned recipe at workbenches, alchemy stations, and cooking pots without consuming ingredients.", () => Cheats.FreeCrafting, v => Cheats.FreeCrafting = v);
            Buttons("learnRecipes", "Learn All Recipes", "Unlocks every handcrafting, alchemy, and cooking recipe in the game.",
                ("Learn All", () => $"Learned {Cheats.LearnAllRecipes()} new recipes."));
            Buttons("upgradeGear", "Upgrade Equipped Weapons & Armor", "Increases upgrade level or weight reduction on all currently equipped items.",
                ("+1 Lv", () => $"Upgraded {Cheats.UpgradeEquippedGear(1)} equipped items."),
                ("+5 Lv", () => $"Upgraded {Cheats.UpgradeEquippedGear(5)} equipped items."),
                ("Lighten +1", () => $"Reduced weight on {Cheats.ReduceEquippedGearWeight(1)} equipped items."));
            Toggle("useGearEdits", "Use Gear Edits", "Switches all gear edits on or off. The values stay saved.", () => Cheats.UseGearEdits, v => Cheats.UseGearEdits = v);
            List("editGear", "Edit Gear", "Change the stats of the gear you wear. Applies to every copy you carry, in all saves.",
                new[] { "Set", "Original", "Reset Item" },
                GearEntries,
                (verb, key, args) =>
                {
                    int bar = key.IndexOf('|');
                    var item = GearEdits.Editable().FirstOrDefault(i => bar > 0 && i.Template.GUID == key.Substring(0, bar)) ?? throw new ArgumentException("equip this item first");
                    if (verb == 2) { GearEdits.ResetItem(item); return $"{item.DisplayName}: all values back to the original."; }
                    var stat = GearEdits.StatsFor(item).First(s => s.Id == key.Substring(bar + 1));
                    GearEdits.Set(item, stat, verb == 0 ? Number(args) : GearEdits.OriginalShown(item, stat));
                    return $"{item.DisplayName}, {stat.Label()}: {GearValue(stat, GearEdits.Shown(item, stat))}" + (Cheats.UseGearEdits ? "" : ". Switch on Use Gear Edits to apply it.");
                }, argsHint: "Value=v");
            Buttons("resetGearEdits", "Reset All Gear Edits", "Also covers edited items you are not wearing right now.",
                ("Reset All", () => { int n = GearEdits.ItemCount; GearEdits.ResetAll(); return $"Reset {n} edited items."; }));
            Toggle("autoLockpick", "Instant Auto-Lockpick & Dig", "Skips the lockpicking minigame and opens locks immediately.", () => Cheats.AutoLockpick, v => Cheats.AutoLockpick = v);
            Toggle("unbreakPicks", "Unbreakable Lockpicks", "Lockpicks never take damage. Lockpicking difficulty stays the same.", () => Cheats.UnbreakableLockpicks, v => Cheats.UnbreakableLockpicks = v);
            Toggle("wideSweetSpot", "3x Lockpick Sweet-Spot", "Triples the tolerance in the lockpicking minigame, so locks are easier to open.", () => Cheats.WideSweetSpot, v => Cheats.WideSweetSpot = v);

            // ---- 5. Item Browser ----
            group = "Item Browser";
            bool showQuestItems = false;
            Toggle("showQuestItems", "Include Quest & Key Items", "Shows story quest items and keys in the catalog below (off by default to protect quest scripts).", () => showQuestItems, v => showQuestItems = v);
            List("catalog", "All Items", "Search and spawn any item in the game (filter with the search box above).",
                new[] { "Give 1", "Give 5", "Give 25", "Remove 1" },
                () =>
                {
                    var items = ItemCatalog.Query(BrowserCat.All, "", BrowserSort.Name, showQuestItems);
                    var carried = ItemCatalog.GetCarriedCounts();
                    return items.Select(e =>
                    {
                        int have = e.Template != null && carried.TryGetValue(e.Template.Pointer, out int c) ? c : 0;
                        string haveTag = have > 0 ? $"  [x{have}]" : "";
                        return $"{e.Guid}\t{e.Name}  ({e.PrimaryCat}){haveTag}";
                    });
                },
                (verb, key, args) =>
                {
                    var items = ItemCatalog.Query(BrowserCat.All, "", BrowserSort.Name, true);
                    var entry = items.FirstOrDefault(e => e.Guid == key) ?? throw new InvalidOperationException("item not found, refresh the list");
                    int qty = verb switch { 0 => 1, 1 => 5, 2 => 25, _ => -1 };
                    if (qty < 0 && ItemCatalog.GetCarriedCount(entry.Template) <= 0)
                        return $"You carry 0 x {entry.Name}.";
                    ItemCatalog.Give(entry, qty);
                    return qty > 0 ? $"Added {qty} x {entry.Name}." : $"Removed 1 x {entry.Name}.";
                });

            // ---- 6. World ----
            group = "World";
            Buttons("timePresets", "Set Time of Day", "Jump directly to Morning, Midday, Evening, or Midnight.",
                ("06:00", () => { Cheats.SetTimeOfDay(6); return "Time set to 06:00."; }),
                ("12:00", () => { Cheats.SetTimeOfDay(12); return "Time set to 12:00."; }),
                ("18:00", () => { Cheats.SetTimeOfDay(18); return "Time set to 18:00."; }),
                ("00:00", () => { Cheats.SetTimeOfDay(0); return "Time set to 00:00."; }));
            Buttons("skipTime", "Advance Time", "Advances the world clock forward.",
                ("+1h", () => { Cheats.SkipHours(1); return $"Time: {Cheats.GetCurrentTimeString()}"; }),
                ("+3h", () => { Cheats.SkipHours(3); return $"Time: {Cheats.GetCurrentTimeString()}"; }),
                ("+6h", () => { Cheats.SkipHours(6); return $"Time: {Cheats.GetCurrentTimeString()}"; }));
            Toggle("freezeTime", "Freeze Time of Day", "Pauses the day-night cycle at the current hour.", () => Cheats.FreezeTimeOfDay, v => Cheats.FreezeTimeOfDay = v);
            Steps("daySpeed", "Day Speed", "How fast the clock runs during the day (x0.5 = days last twice as long).", ClockSpeedSteps, 1f, "x", "", () => Cheats.DaySpeed, v => Cheats.DaySpeed = v);
            Steps("nightSpeed", "Night Speed", "How fast the clock runs at night (x2 = nights are over in half the time).", ClockSpeedSteps, 1f, "x", "", () => Cheats.NightSpeed, v => Cheats.NightSpeed = v);
            Buttons("weather", "Weather & Precipitation", "Cycle to the next weather preset or toggle rain and snow.",
                ("Next Preset", () => { Cheats.NextWeatherPreset(); return "Switched weather preset."; }),
                ("Toggle Rain/Clear", () => Cheats.TogglePrecipitation() ? "Precipitation resumed." : "Precipitation stopped."));
            Steps("gameSpeed", "Game Speed (Time Scale)", "Speeds up or slows down the game world.", GameSpeedSteps, 1f, "x", "", () => Cheats.GameSpeed, v => Cheats.GameSpeed = v);
            Toggle("fastTravelAnywhere", "Fast Travel Anywhere from Map", "Open your Map (M) anywhere and click any fast-travel shrine without needing a bonfire.", () => Cheats.FastTravelAnywhere, v => Cheats.FastTravelAnywhere = v);
            Toggle("revealFog", "Reveal Map Fog of War", "Hides the fog overlay on the world map.", () => Cheats.RevealFogOfWar, v => Cheats.RevealFogOfWar = v);
            Buttons("discoverLocations", "Discover Region Locations", "Marks every point of interest and fast-travel shrine in the current region as discovered.",
                ("Discover All", () => $"Discovered {Cheats.DiscoverAllLoadedLocations()} locations."));
            Toggle("saveAnywhere", "Save Anywhere", "Allows manual and quick saves during combat and on Survival difficulty.", () => Cheats.SaveAnywhere, v => Cheats.SaveAnywhere = v);
            Buttons("quickSave", "Quick Save Now", "Triggers an immediate Quick Save.",
                ("Quick Save", () => { LoadSave.Get?.QuickSave().Forget(); return "Quick Save triggered."; }));
            Buttons("blinkForward", "Blink Forward (+5m)", "Teleports 5 meters forward in the direction your hero is facing.",
                ("Blink +5m", () => Cheats.TeleportForward(5f) ? "Teleported 5m forward." : "Could not teleport."));
            Buttons("callMount", "Call or Spawn Horse Mount", "Brings your owned horse in front of you (or spawns one if you have none yet).",
                ("Call Mount", () => Cheats.SpawnOrCallMount() ? "Mount summoned." : "Could not summon mount here."));
            List("waypoints", "Saved Waypoints (8 Slots)", "Save your current coordinates to a slot or teleport back when in the same region.",
                new[] { "Teleport", "Save Here", "Clear" },
                WaypointEntries,
                (verb, key, args) =>
                {
                    if (!int.TryParse(key, NumberStyles.Integer, CultureInfo.InvariantCulture, out int slot) || slot < 0 || slot >= 8)
                        throw new ArgumentException("pick a waypoint slot first");
                    if (verb == 1)
                    {
                        Cheats.SaveWaypoint(slot);
                        Plugin.PersistWaypoints();
                        return $"Saved Waypoint {slot + 1}.";
                    }
                    if (verb == 2)
                    {
                        Cheats.ClearWaypoint(slot);
                        Plugin.PersistWaypoints();
                        return $"Cleared Waypoint {slot + 1}.";
                    }
                    var wp = Cheats.LoadWaypoints()[slot];
                    if (string.IsNullOrEmpty(wp.Scene)) return $"Waypoint {slot + 1} is empty.";
                    if (wp.Scene != Cheats.CurrentSceneName()) return $"Travel to region '{wp.Scene}' first.";
                    return Cheats.TeleportToWaypoint(slot) ? $"Teleported to Waypoint {slot + 1}." : "Teleport failed.";
                });

            // ---- 7. Quests ----
            group = "Quests";
            Toggle("disableCrime", "Disable Crime & Bounty Detection", "Guards and witnesses ignore theft, trespassing, pickpocketing, and assault.", () => Cheats.DisableCrime, v => Cheats.DisableCrime = v);
            Toggle("instantTheft", "Instant Pickpocket & Recovery", "Removes theft/pickpocket hold timers and adds +100% pickpocket recovery chance.", () => Cheats.InstantTheft, v => Cheats.InstantTheft = v);
            Buttons("clearBounties", "Clear All Faction Bounties", "Wipes active bounties and unforgivable-crime flags across every faction.",
                ("Clear All", () => $"Cleared bounties across {Cheats.ClearAllBounties()} factions."));
            List("factions", "Faction Fame & Infamy", "Add Fame or reduce Infamy with any reputation faction.",
                new[] { "+100 Fame", "-100 Infamy" },
                FactionEntries,
                (verb, key, args) =>
                {
                    var facs = Cheats.GetReputationFactions();
                    var f = facs.FirstOrDefault(x => x.GUID == key) ?? throw new InvalidOperationException("faction list changed, pick again");
                    string fName = !string.IsNullOrWhiteSpace(f.DisplayName) ? f.DisplayName : f.name;
                    if (verb == 0) { Cheats.AddFactionReputation(f, 100, ReputationType.Fame); return $"+100 Fame ({fName})"; }
                    Cheats.AddFactionReputation(f, -100, ReputationType.Infamy);
                    return $"-100 Infamy ({fName})";
                });
            List("activeQuests", "Active Quests (Experimental)", "Complete active objectives or force-complete an active quest (back up saves first).",
                new[] { "Finish Step", "Complete Quest" },
                QuestEntries,
                (verb, key, args) =>
                {
                    var qs = Cheats.GetActiveQuests();
                    var q = qs.FirstOrDefault(x => x.ID == key) ?? throw new InvalidOperationException("quest list changed, pick again");
                    string qName = !string.IsNullOrWhiteSpace(q.DisplayName) ? q.DisplayName : (q.Template?.name ?? q.ID);
                    if (verb == 0) return $"Completed {Cheats.CompleteActiveObjectives(q)} objective(s) in {qName}.";
                    return Cheats.CompleteQuest(q) ? $"Completed quest: {qName}." : "Could not complete quest.";
                });

            return rows;
        }

        static string CheckHero() => InGame() ? null : NeedHero;

        static string SafeRun(string what, Func<string> act)
        {
            try { return act() ?? (what + ": done"); }
            catch (Exception e) when (e is ArgumentException || e is FormatException || e is InvalidOperationException) { throw; }
            // the host shows InvalidOperationException as an error without breaking the row (a game call can fail once)
            catch (Exception e) { Il2CppStart.LogOnce(what + " failed: " + e.Message); throw new InvalidOperationException(what + " failed: " + e.Message, e); }
        }

        static string StatusLine()
        {
            if (!InGame()) return "Main Menu (load a save for in-game cheats)";
            var h = Cheats.HeroNow;
            if (h == null) return "Main Menu (load a save for in-game cheats)";
            int lv = h.Development?.Level?.BaseInt ?? 1;
            int hp = h.Health?.ModifiedInt ?? 0;
            int mhp = h.MaxHealth?.ModifiedInt ?? 0;
            int gold = h.Wealth?.ModifiedInt ?? 0;
            return $"Level {lv}   |   Health {hp}/{mhp}   |   Wealth {gold.ToString("N0", CultureInfo.InvariantCulture)}   |   Time {Cheats.GetCurrentTimeString()}";
        }

        static List<(string name, StatType stat)> PointPools() => new List<(string, StatType)>
        {
            ("Attribute Points", HeroStatType.BaseStatPoints),
            ("Skill Points", HeroStatType.TalentPoints),
            ("Origin Points", HeroStatType.CatalystTalentPoints),
            ("Wyrd Whispers", HeroStatType.WyrdWhispers),
            ("Wyrd Memory Shards", HeroStatType.WyrdMemoryShards),
            ("Sarras Mage Points", HeroStatType.SarrasMageTalentPoints),
            ("Sarras Rogue Points", HeroStatType.SarrasRogueTalentPoints),
            ("Sarras Warrior Points", HeroStatType.SarrasWarriorTalentPoints),
        };

        static IEnumerable<string> PointPoolEntries()
        {
            var h = Cheats.HeroNow;
            return PointPools().Select((p, i) => $"{i}\t{p.name}: {h?.Stat(p.stat)?.BaseInt ?? 0}");
        }

        static string GearValue(GearStat stat, float v) => string.Format(CultureInfo.InvariantCulture, stat.Fmt, v);

        static IEnumerable<string> GearEntries() =>
            GearEdits.Editable().SelectMany(i => GearEdits.StatsFor(i).Select(s =>
                $"{i.Template.GUID}|{s.Id}\t{i.DisplayName}, {s.Label()}: {GearValue(s, GearEdits.Shown(i, s))}"
                + (GearEdits.Has(i, s) ? $" (original {GearValue(s, GearEdits.OriginalShown(i, s))})" : "")));

        static IEnumerable<string> AttributeEntries()
        {
            var h = Cheats.HeroNow;
            return Cheats.AllAttributes.Select((a, i) => $"{i}\t{SafeStatName(a)}: {h?.Stat(a)?.BaseInt ?? 1}");
        }

        static IEnumerable<string> ProficiencyEntries()
        {
            var h = Cheats.HeroNow;
            return Cheats.AllProficiencies.Select((p, i) => $"{i}\t{SafeStatName(p)}: {h?.Stat(p)?.BaseInt ?? 1}");
        }

        static IEnumerable<string> WaypointEntries()
        {
            var wps = Cheats.LoadWaypoints();
            string cur = Cheats.CurrentSceneName();
            for (int i = 0; i < 8; i++)
            {
                if (string.IsNullOrEmpty(wps[i].Scene))
                    yield return $"{i}\tWaypoint {i + 1}: (empty)";
                else
                    yield return $"{i}\tWaypoint {i + 1}: {wps[i].Name}" + (wps[i].Scene == cur ? "" : $" [{wps[i].Scene}]");
            }
        }

        static IEnumerable<string> FactionEntries()
        {
            foreach (var f in Cheats.GetReputationFactions())
            {
                string fName = !string.IsNullOrWhiteSpace(f.DisplayName) ? f.DisplayName : f.name;
                int fame = 0, inf = 0;
                try
                {
                    fame = OwnerReputationUtil.CurrentFamePoints(f.GUID);
                    inf = OwnerReputationUtil.CurrentInfamyPoints(f.GUID);
                }
                catch { }
                yield return $"{f.GUID}\t{fName}  (Fame: {fame} | Infamy: {inf})";
            }
        }

        static IEnumerable<string> QuestEntries()
        {
            var tracked = Cheats.GetTrackedQuest();
            foreach (var q in Cheats.GetActiveQuests())
            {
                string qName = !string.IsNullOrWhiteSpace(q.DisplayName) ? q.DisplayName : (q.Template?.name ?? q.ID);
                string tag = q == tracked ? "[Tracked] " : "";
                yield return $"{q.ID}\t{tag}{qName}";
            }
        }

        static string SafeStatName(StatType st)
        {
            try
            {
                string n = st?.DisplayName;
                if (!string.IsNullOrWhiteSpace(n)) return n;
            }
            catch { }
            return st?.EnumName ?? "?";
        }

        static int Verb(double v, int count) => ModuleCommon.Verb(v, count);

        static string Arg(string args) =>
            (args ?? "").Split(';').Select(p => p.Split('=')).Where(p => p.Length == 2 && p[0].Trim() == "v").Select(p => p[1].Trim()).FirstOrDefault()
            ?? throw new ArgumentException("type a value first");

        internal static float Number(string args) =>
            float.TryParse(Arg(args).Replace(',', '.'), NumberStyles.Float, CultureInfo.InvariantCulture, out float n) && float.IsFinite(n) ? n : throw new FormatException("not a number");

        static int Whole(string args) =>
            int.TryParse(Arg(args), NumberStyles.Integer, CultureInfo.InvariantCulture, out int n) ? n : throw new FormatException("not a whole number");
    }
}
