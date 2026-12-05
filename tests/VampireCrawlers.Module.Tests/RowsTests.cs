using System;
using System.Linq;
using System.Reflection;
using System.Reflection.Emit;
using TrainerModule;
using Trainer.Core;
using VampireCrawlersCheatMenu;
using Xunit;

// Rows and the interop check list, offline. Nothing here runs a cheat or calls into the interop assemblies: the run, fight,
// save and catalog checks are seams set to false, so every press stops before the mod's code.
public class RowsTests
{
    // The mod's Menu.cs tabs in order (Player, Cards, Arcanas, Gems, Stats, Combat, Run, Dungeon, Unlocks, Profile) plus its
    // status line. Dropped (see the task 4 report): Turn all off, the menu's own settings and hotkeys, search boxes, icons.
    static readonly string[] Expected =
    {
        // Player
        "vc.status", "vc.godMode", "vc.unlimitedMana", "vc.fullHeal", "vc.levelUp", "vc.setLevel", "vc.xpMult",
        // Cards
        "vc.maxAllCards", "vc.evolveAll", "vc.forcedCard", "vc.weapons", "vc.evolved", "vc.characters", "vc.wild", "vc.other",
        // Arcanas
        "vc.clearArcanas", "vc.arcanas",
        // Gems
        "vc.gems", "vc.addGemSlotAll", "vc.gemSlots",
        // Stats
        "vc.stats",
        // Combat
        "vc.damageMult", "vc.oneHitKills", "vc.keepCombo", "vc.freeCards", "vc.addCombo", "vc.killAllEnemies", "vc.freezeAllEnemies",
        "vc.drawCards", "vc.addArmor", "vc.overkillMult",
        // Run
        "vc.unlimitedCoins", "vc.runCoins", "vc.bestTreasure", "vc.spawnChest", "vc.gameSpeed", "vc.hurry", "vc.mute",
        // Dungeon
        "vc.skipFloor", "vc.clearFloorFights", "vc.teleport", "vc.spawn",
        // Unlocks
        "vc.unlockEverything", "vc.unlockRelics", "vc.unlockBuildings", "vc.unlockDungeons", "vc.unlockCrawlers", "vc.unlockArcanas",
        "vc.unlockPowerUps", "vc.unlockGems", "vc.unlockCards", "vc.relics", "vc.maxAllPowerUps", "vc.powerUps",
        // Profile
        "vc.profileCoins", "vc.buyAllCharacters",
    };

    static readonly string[] Groups = { "Player", "Cards", "Arcanas", "Gems", "Stats", "Combat", "Run", "Dungeon", "Unlocks", "Profile" };

    [Fact]
    public void VC_RowsCoverMenu()
    {
        var rows = Rows.All();
        Assert.Equal(Expected, rows.Select(r => r.Info.Id).ToArray());
        Assert.Equal(Groups, rows.Select(r => r.Info.Group).Distinct().ToArray());
        CheatTexts.Dump("Vampire Crawlers", rows.Select(r => r.Info));
    }

    [Fact]
    public void VC_IdsUnique()
    {
        var ids = Rows.All().Select(r => r.Info.Id).ToList();
        Assert.Equal(ids.Count, ids.Distinct().Count());
        Assert.All(ids, id => Assert.StartsWith("vc.", id));
    }

    [Fact]
    public void VC_NoAchievementGuard()
    {
        const BindingFlags all = BindingFlags.Static | BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;
        // Under TRAINER the Steam guard's state, file and checks are compiled out of Unlocks, and its hooks out of Patches.
        var unlocks = typeof(Rows).Assembly.GetType("VampireCrawlersCheatMenu.Unlocks")!;
        foreach (var name in new[] { "Unlocking", "cheated", "FilePath", "Load", "KeepFromSteam", "IsCheated", "Remember" })
            Assert.Empty(unlocks.GetMember(name, all));
        foreach (var name in new[] { "HideTrophy", "RestoreTrophy", "BlockSteamAchievement", "hiddenTrophy" })
            Assert.Empty(typeof(Patches).GetMember(name, all));
        Assert.DoesNotContain(Strings(typeof(Patches).GetMethod("Apply")!), s => s.Contains("Achievement"));
        // No module code (rows, unlocks, patches) touches the achievement setters (BepInEx is referenced only by HubPlugin).
        foreach (var m in ModuleMethods())
            Assert.DoesNotContain(InteropCheck.Refs(m), r => r.member.Name.Contains("SetAchievement"));
    }

    [Fact]
    public void VC_RunRows_AnswerOutsideRun()
    {
        var (run, fight, move, save, catalog) = (Rows.InRun, Rows.InFight, Rows.CanMove, Rows.ProfileReady, Rows.CatalogReady);
        Rows.InRun = Rows.InFight = Rows.CanMove = Rows.ProfileReady = Rows.CatalogReady = () => false;
        try
        {
            foreach (var row in Rows.All().Where(r => r.Info.Kind == CheatKind.Action || r.Info.Kind == CheatKind.List))
            {
                if (row is IListSource src) Assert.Empty(src.Entries(null));
                for (int v = 0; v < (row.Info.Verbs?.Length ?? 1); v++)
                {
                    var answer = row.Apply(v, "v=5", "0");
                    Assert.True(answer == Rows.NeedSave || answer == Rows.NeedCatalog || answer!.StartsWith("Start a run")
                                || (row.Info.Id == "vc.forcedCard" && answer == "Level-up card: none"), row.Info.Id + " " + v + ": " + answer);
                }
            }
            // The status line reads no game state either.
            Assert.Equal(new[] { "Waiting for the game to load your save..." }, ((IListSource)Rows.All().First()).Entries(null));
        }
        finally
        {
            (Rows.InRun, Rows.InFight, Rows.CanMove, Rows.ProfileReady, Rows.CatalogReady) = (run, fight, move, save, catalog);
        }
    }

    // The members CheckInterop verifies in the game: every interop method the module's code calls, plus the patch targets.
    [Fact]
    public void VC_CheckInterop_CoversCheatsAndPatches()
    {
        var members = InteropCheck.Members(out var unresolved);
        Assert.Empty(unresolved);
        string[] names = members.Select(m => m.DeclaringType!.Name + "." + m.Name).ToArray();
        foreach (var n in new[] { "GameModel.get_PlayerModel", "PlayerModel.LevelUp", "PlayerModel.ResolveDamage", "MapTile.get_ValidExits",
                                  "Dungeon3DMapModel.NukeDungeonEncounters", "UnlockType.DEBUG_ForceUnlock", "TimeManager.LateUpdate", "EventSystem.Update" })
            Assert.Contains(n, names);
        // Reading MapTile.Connections crashes the interop (mod notes): nothing in the module may touch it.
        Assert.DoesNotContain(members, m => m.DeclaringType!.Name == "MapTile" && m.Name.Contains("Connections"));

        // Every method name the mod's Patches.Apply patches by string is in the list.
        var hooks = typeof(Patches).GetMethods(BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public).Select(m => m.Name).ToHashSet();
        foreach (var s in Strings(typeof(Patches).GetMethod("Apply")!).Where(s => !hooks.Contains(s)))
            Assert.Contains(InteropCheck.PatchTargets(), t => t.Name == s);
        // The per-frame hook is never also Harmony-patched (the mod patches TimeManager.LateUpdate, the probe's fallback).
        Assert.DoesNotContain(Native.PerFrame(), InteropCheck.PatchTargets());

        Assert.Equal(new[] { "Pancake.dll", "Nosebleed.Pancake.Models", "PlayerModel" }, InteropCheck.NativeName(members.First(m => m.DeclaringType!.Name == "PlayerModel").DeclaringType!));
        Assert.All(members.Select(m => m.DeclaringType!).Distinct(), t => Assert.NotNull(InteropCheck.NativeName(t)));
        Assert.StartsWith("NativeMethodInfoPtr_", InteropCheck.PointerField(members.First(m => m.DeclaringType!.Name == "PlayerModel" && m.Name == "LevelUp"))!.Name);
    }

    static MethodBase[] ModuleMethods() =>
        typeof(Rows).Assembly.GetTypes().SelectMany(t => t.GetMethods(BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly)
            .Cast<MethodBase>().Concat(t.GetConstructors(BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic))).ToArray();

    static string[] Strings(MethodBase m) =>
        InteropCheck.Decode(m.GetMethodBody()!.GetILAsByteArray()!).Where(x => x.op == OpCodes.Ldstr).Select(x => m.Module.ResolveString(x.token)).ToArray();
}
