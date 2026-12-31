using System;
using System.Linq;
using System.Reflection;
using System.Reflection.Emit;
using TaintedGrailCheatMenu;
using Trainer.Core;
using TrainerModule;
using Xunit;

public class RowsTests
{
    static readonly string[] Expected =
    {
        // Player
        "tg.status", "tg.godMode", "tg.infStamina", "tg.infMana", "tg.infWyrdPower", "tg.wyrdSafe", "tg.noFall", "tg.infOxygen",
        "tg.fullRestore", "tg.cleanse", "tg.zeroWeight", "tg.armorClass", "tg.extraCarry", "tg.moveSpeed", "tg.sprintSpeed", "tg.jumpHeight", "tg.noClip",
        // Character
        "tg.levelUp", "tg.addXp", "tg.xpMult", "tg.profMult", "tg.points", "tg.attributes", "tg.refundAttr",
        "tg.proficiencies", "tg.maxProfs", "tg.upgradeAnywhere", "tg.unlockGameplayTalents", "tg.unlockWyrdFragments",
        "tg.unlockAllSkills", "tg.resetTalents",
        // Combat
        "tg.oneHitKill", "tg.damageDealt", "tg.damageTaken", "tg.alwaysCrit", "tg.critDamage", "tg.attackSpeed",
        "tg.infAmmo", "tg.infConsumables", "tg.extraSummons", "tg.invisibility", "tg.silentStealth", "tg.calmEnemies", "tg.killHostiles",
        // Items
        "tg.addWealth", "tg.wealthMult", "tg.addCobweb", "tg.quickSupplies", "tg.collectLoot", "tg.openStash",
        "tg.freeCrafting", "tg.learnRecipes", "tg.upgradeGear", "tg.useGearEdits", "tg.editGear", "tg.resetGearEdits", "tg.autoLockpick", "tg.unbreakPicks", "tg.wideSweetSpot",
        // Item Browser
        "tg.showQuestItems", "tg.catalog",
        // World
        "tg.timePresets", "tg.skipTime", "tg.freezeTime", "tg.daySpeed", "tg.nightSpeed", "tg.weather", "tg.gameSpeed", "tg.fastTravelAnywhere",
        "tg.revealFog", "tg.discoverLocations", "tg.saveAnywhere", "tg.quickSave", "tg.blinkForward", "tg.callMount", "tg.waypoints",
        // Quests
        "tg.disableCrime", "tg.instantTheft", "tg.clearBounties", "tg.factions", "tg.activeQuests",
    };

    [Fact]
    public void TG_RowsCoverMenu()
    {
        var rows = Rows.All().ToArray();
        Assert.Equal(Expected, rows.Select(r => r.Info.Id).ToArray());
        CheatTexts.Dump("Tainted Grail", rows.Select(r => r.Info));
    }

    [Fact]
    public void TG_Number_TakesDotAndComma()
    {
        Assert.Equal(1.5f, Rows.Number("v=1.5"));
        Assert.Equal(1.5f, Rows.Number("v=1,5"));
        Assert.Throws<FormatException>(() => Rows.Number("v=NaN"));
        Assert.Throws<FormatException>(() => Rows.Number("v=abc"));
    }

    [Fact]
    public void TG_IdsUnique()
    {
        var ids = Rows.All().Select(r => r.Info.Id).ToList();
        Assert.Equal(ids.Count, ids.Distinct().Count());
        Assert.All(ids, id => Assert.StartsWith("tg.", id));
    }

    [Fact]
    public void TG_RunRows_AnswerOutsideGame()
    {
        Rows.InGame = () => false;
        try
        {
            foreach (var row in Rows.All().Where(r => r.Info.Kind == CheatKind.Action || r.Info.Kind == CheatKind.List))
            {
                if (row is IListSource src) Assert.Empty(src.Entries(null));
                for (int v = 0; v < (row.Info.Verbs?.Length ?? 1); v++)
                {
                    var answer = row.Apply(v, "v=5", "0");
                    Assert.Equal(Rows.NeedHero, answer);
                }
            }
        }
        finally
        {
            Rows.InGame = () => Cheats.HeroNow != null;
        }
    }

    [Fact]
    public void TG_CheckInterop_CoversCheatsAndPatches()
    {
        var members = InteropCheck.Members(out var unresolved);
        Assert.True(unresolved.Count == 0, string.Join("; ", unresolved));

        string[] names = members.Select(m => m.DeclaringType!.Name + "." + m.Name).ToArray();
        foreach (var n in new[] { "Hero.get_Current", "HealthElement.OnDamage", "LoadSave.Save", "EventSystem.Update" })
            Assert.Contains(n, names);

        // Every method name Patches.Apply patches by string is in InteropCheck.PatchTargets
        var hooks = typeof(Patches).GetMethods(BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public).Select(m => m.Name).ToHashSet();
        var applyMethod = typeof(Patches).GetMethod("Apply", BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public)!;
        foreach (var s in Strings(applyMethod).Where(s => !hooks.Contains(s) && !s.Contains(' ') && !s.Contains('.')))
            Assert.Contains(InteropCheck.PatchTargets(), t => t.Name == s || t.Name == "get_" + s);

        Assert.All(members.Select(m => m.DeclaringType!).Distinct(), t => Assert.NotNull(InteropCheck.NativeName(t)));
    }

    static string[] Strings(MethodBase m) =>
        InteropCheck.Decode(m.GetMethodBody()!.GetILAsByteArray()!).Where(x => x.op == OpCodes.Ldstr).Select(x => m.Module.ResolveString(x.token)).ToArray();
}
