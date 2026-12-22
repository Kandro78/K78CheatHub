using System;
using System.Linq;
using System.Reflection;
using System.Reflection.Emit;
using TrainerModule;
using Trainer.Core;
using VampireSurvivorsCheatMenu;
using Xunit;

// Rows and the interop check list, offline. Nothing here runs a cheat or calls into the interop assemblies: the run and
// save checks are seams set to false, so every press stops before the mod's code.
public class RowsTests
{
    // The mod's Menu.cs tabs in order (Player, Stats, Combat, Items, Spawn, Run, Profile) plus its status line.
    // Dropped (see the task 3 report): Controls tab, Turn all off, Block achievements in cheated runs, the info labels.
    static readonly string[] Expected =
    {
        // Player
        "vs.status", "vs.godMode", "vs.fullHeal", "vs.levelUp", "vs.unlimitedRerolls", "vs.setLevel", "vs.xpMult", "vs.magnetAll", "vs.addSlot", "vs.addPassiveSlot",
        // Stats
        "vs.stats", "vs.saveStats", "vs.applySavedStats",
        // Stats > Characters (the editor)
        "vs.characters", "vs.characterWeapon", "vs.characterAdept", "vs.characterArcanas", "vs.characterSurvarots", "vs.characterStats", "vs.characterLevelUp",
        // Combat
        "vs.damageMult", "vs.weaponOpacity", "vs.oneHitKills", "vs.freezeEnemies", "vs.enemySpeedMult", "vs.enemyAmountMult", "vs.spawnBoss",
        "vs.killAllEnemies", "vs.orologion", "vs.vacuum", "vs.floorChicken", "vs.madGroove",
        // Items
        "vs.weapons", "vs.evolved", "vs.passives", "vs.builds", "vs.saveBuild",
        // Spawn
        "vs.spawnPickup", "vs.spawnEnemy",
        // Run
        "vs.gameSpeed", "vs.timerSpeed", "vs.freezeTimer", "vs.skipMinute", "vs.bestChests", "vs.instantChests", "vs.spawnChest", "vs.pickArcana", "vs.survarotDraft",
        "vs.addRunGold", "vs.goldMult", "vs.goldenEggs", "vs.completeAdventure",
        // Profile
        "vs.profileGold", "vs.lifetimeGold", "vs.unlockAllCharacters", "vs.unlockAllArcanas", "vs.unlockAllStages", "vs.unlockCollection", "vs.relics", "vs.clearAllStages", "vs.bestiary", "vs.completeAllAdventures",
    };

    [Fact]
    public void VS_RowsCoverMenu()
    {
        var rows = Rows.All().ToArray();
        Assert.Equal(Expected, rows.Select(r => r.Info.Id).ToArray());
        CheatTexts.Dump("Vampire Survivors", rows.Select(r => r.Info));
    }

    [Fact]
    public void VS_IdsUnique()
    {
        var ids = Rows.All().Select(r => r.Info.Id).ToList();
        Assert.Equal(ids.Count, ids.Distinct().Count());
        Assert.All(ids, id => Assert.StartsWith("vs.", id));
    }

    [Fact]
    public void VS_NoAchievementGuard()
    {
        Assert.False(Plugin.BlockAchievements.Value);
        Assert.DoesNotContain(Rows.All(), r => (r.Info.Id + r.Info.Name + r.Info.Tip).Contains("chievement", StringComparison.OrdinalIgnoreCase));
        // No module code (rows, entry, stubs) reads or writes the setting after the stub's own initializer; only the mod's
        // unused Patches hook mentions it.
        var setting = typeof(Plugin).GetField(nameof(Plugin.BlockAchievements), BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public)!;
        foreach (var m in ModuleMethods().Where(m => (m.DeclaringType!.Namespace != "VampireSurvivorsCheatMenu" || m.DeclaringType == typeof(Plugin)) && m != typeof(Plugin).TypeInitializer))
            Assert.DoesNotContain(setting, InteropCheck.Refs(m).Select(r => r.member));
        // Under TRAINER the mod patches no achievement method.
        Assert.DoesNotContain(Strings(typeof(Patches).GetMethod("Apply")!), s => s.Contains("Achievement"));
    }

    [Fact]
    public void VS_RunRows_AnswerOutsideRun()
    {
        Rows.InRun = () => false;
        Rows.ProfileReady = () => false;
        try
        {
            foreach (var row in Rows.All().Where(r => r.Info.Kind == CheatKind.Action || r.Info.Kind == CheatKind.List))
            {
                if (row is IListSource src) Assert.Empty(src.Entries(null));
                for (int v = 0; v < (row.Info.Verbs?.Length ?? 1); v++)
                {
                    var answer = row.Apply(v, "v=5", "0");
                    Assert.True(answer == Rows.NeedRun || answer == Rows.NeedSave || answer!.StartsWith("Start a run"), row.Info.Id + ": " + answer);
                }
            }
        }
        finally
        {
            Rows.InRun = () => Cheats.InRun;
            Rows.ProfileReady = () => Cheats.ProfileReady;
        }
    }

    // The members CheckInterop verifies in the game: every interop method the module's code calls, plus the patch targets.
    [Fact]
    public void VS_CheckInterop_CoversCheatsAndPatches()
    {
        var members = InteropCheck.Members(out var unresolved);
        // shortcut: the test host needs its own plain Newtonsoft.Json, so JObject here is not the game's interop type that the app
        // ships beside the module; only the mod's character-editor JSON code hits that. Revisit if more code uses JObject.
        var real = unresolved.Where(u => !u.Contains("'Newtonsoft.Json.Linq.JObject' violates the constraint")).ToList();
        Assert.True(real.Count == 0, string.Join("; ", real));
        string[] names = members.Select(m => m.DeclaringType!.Name + "." + m.Name).ToArray();
        foreach (var n in new[] { "GM.get_Core", "GameManager.LevelWeaponUp", "CharacterController.LevelUp", "PlayerOptions.Save",
                                  "PlayerOptions.AddCoins", "TreasureFactory.GenerateNewPrizes", "EnemyController.GetDamaged", "EventSystem.Update" })
            Assert.Contains(n, names);
        Assert.DoesNotContain(members, m => m.DeclaringType!.Name == "AchievementManager" && m.Name.StartsWith("Unlock"));

        // Every method name the mod's Patches.Apply patches by string is in the list.
        var hooks = typeof(Patches).GetMethods(BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public).Select(m => m.Name).ToHashSet();
        foreach (var s in Strings(typeof(Patches).GetMethod("Apply")!).Where(s => !hooks.Contains(s) && !s.Contains(' '))) // spaces: log text
            Assert.Contains(InteropCheck.PatchTargets(), t => t.Name == s);

        // Each one has what the in-game check reads: the native class name and a pointer field (icalls have none).
        Assert.Equal(new[] { "VampireSurvivors.Runtime.dll", "VampireSurvivors.Framework", "GM" }, InteropCheck.NativeName(members.First(m => m.DeclaringType!.Name == "GM").DeclaringType!));
        Assert.All(members.Select(m => m.DeclaringType!).Distinct(), t => Assert.NotNull(InteropCheck.NativeName(t)));
        Assert.StartsWith("NativeMethodInfoPtr_", InteropCheck.PointerField(members.First(m => m.Name == "LevelWeaponUp"))!.Name);
        Assert.StartsWith("NativeFieldInfoPtr_", InteropCheck.PointerField(members.First(m => m.DeclaringType!.Name == "GM" && m.Name == "get_Core"))!.Name);
    }

    static MethodBase[] ModuleMethods() =>
        typeof(Rows).Assembly.GetTypes().SelectMany(t => t.GetMethods(BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly)
            .Cast<MethodBase>().Concat(t.GetConstructors(BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic))).ToArray();

    static string[] Strings(MethodBase m) =>
        InteropCheck.Decode(m.GetMethodBody()!.GetILAsByteArray()!).Where(x => x.op == OpCodes.Ldstr).Select(x => m.Module.ResolveString(x.token)).ToArray();
}
