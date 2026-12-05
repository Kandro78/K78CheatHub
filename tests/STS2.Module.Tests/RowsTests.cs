using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using CheatMenu;
using HarmonyLib;
using Trainer.Core;
using TrainerModule;
using Xunit;

// Rows.All() and the host, offline: nothing here reaches Godot (no run, no LocManager instance, labels in English).
public class RowsTests
{
    // Every cheat of the mod's F8 menu (CheatMenuUi.ShowTab, tabs Player..Game) plus its status line;
    // Reset all is left out (the app's Reset and Disconnect do that).
    static readonly string[] Expected =
    {
        "sts2.status",
        // Player
        "sts2.unlimitedHp", "sts2.unlimitedBlock", "sts2.unlimitedEnergy", "sts2.unlimitedStars",
        "sts2.damageTakenMultiplier", "sts2.addMaxHp", "sts2.addMaxEnergy", "sts2.fullHeal",
        // Combat
        "sts2.extraDraw", "sts2.addStrength", "sts2.addDexterity", "sts2.cleanse", "sts2.addOrbSlots", "sts2.unlimitedOstyHp",
        // Deck
        "sts2.addCardToDeck", "sts2.removeCardFromDeck", "sts2.upgradeCardInDeck", "sts2.upgradeWholeDeck", "sts2.enchantCard",
        // Inventory
        "sts2.addGold", "sts2.goldMultiplier", "sts2.freeShopping", "sts2.addPotionSlots", "sts2.fillPotions", "sts2.addPotion", "sts2.addRelic",
        // Rewards
        "sts2.alwaysPotionReward", "sts2.upgradedCardRewards", "sts2.rareCardRewards", "sts2.cardRewardChoices",
        "sts2.unknownIsTreasure", "sts2.unlimitedCardRemoval", "sts2.allRestSiteOptions",
        // Enemies
        "sts2.freezeEnemies", "sts2.oneHitKills", "sts2.damageDealtMultiplier", "sts2.killAllEnemies",
        // Game
        "sts2.gameSpeed", "sts2.scoreMultiplier", "sts2.travelAnywhere", "sts2.nextAct", "sts2.goToBoss",
        "sts2.openAncient", "sts2.openAncientBlessing", "sts2.unlockEverything",
    };

    static ICheat Row(string id) => Rows.All().Single(r => r.Info.Id == id);

    [Fact]
    public void Rows_CoverEveryMenuCheat()
    {
        var rows = Rows.All().ToArray();
        Assert.Equal(Expected, rows.Select(r => r.Info.Id).ToArray());
        CheatTexts.Dump("Slay the Spire 2", rows.Select(r => r.Info));
    }

    [Fact]
    public void Rows_IdsUniqueAndPrefixed()
    {
        var ids = Rows.All().Select(r => r.Info.Id).ToList();
        Assert.Equal(ids.Count, ids.Distinct().Count());
        Assert.All(ids, id => Assert.StartsWith("sts2.", id));
    }

    [Fact]
    public void Toggle_ApplyAndOff_SetsModField()
    {
        Cheats.UnlimitedHp = false;
        Cheats.UsedThisSession = false;
        var r = Row("sts2.unlimitedHp");
        Assert.Equal(CheatKind.Toggle, r.Info.Kind);
        r.Apply(1, null);
        Assert.True(Cheats.UnlimitedHp);
        Assert.True(Cheats.UsedThisSession);
        r.Off();
        Assert.False(Cheats.UnlimitedHp);
    }

    [Fact]
    public void Number_Apply_SetsMultiplier()
    {
        var r = Row("sts2.goldMultiplier");
        Assert.Equal(CheatKind.Number, r.Info.Kind);
        Assert.Equal(1, r.Info.Default); // the vanilla value
        r.Apply(3, null);
        Assert.Equal(3f, Cheats.GoldMultiplier);
        r.Off();
        Assert.Equal(1f, Cheats.GoldMultiplier);
    }

    [Fact]
    public void Module_HasNoInGameMenu()
    {
        Type[] types;
        try { types = typeof(Rows).Assembly.GetTypes(); }
        catch (ReflectionTypeLoadException e) { types = e.Types.Where(t => t != null).ToArray()!; }
        foreach (var name in new[] { "CheatMenuUi", "MenuKeyPatch", "HotkeyInputPatch", "InputManagerPatch" })
            Assert.DoesNotContain(types, t => t.Name == name);
    }

    // A hotkey on an action row runs verb 0 (Host.PollHotkeys): on the +/- rows that must be a "+".
    [Theory]
    [InlineData("sts2.addMaxHp")]
    [InlineData("sts2.addMaxEnergy")]
    [InlineData("sts2.addStrength")]
    [InlineData("sts2.addDexterity")]
    [InlineData("sts2.addOrbSlots")]
    [InlineData("sts2.addPotionSlots")]
    public void PlusMinusRow_HotkeyVerbIncreases(string id)
    {
        var verbs = Row(id).Info.Verbs!;
        Assert.Contains(verbs, v => v.StartsWith("-"));
        Assert.StartsWith("+", verbs[0]);
    }

    class MainMenu : IGameState
    {
        public int NetMode => 0;
        public bool GameMenu => true;
        public bool Foreground => true;
        public bool KeyDown(string key) => false;
    }

    [Fact]
    public void Host_OnMainMenu_ActionGivesNotRunningError()
    {
        var sent = new List<Message>();
        var host = new Host(Rows.All(), new MainMenu(), new Harmony("test.sts2"), sent.Add, "Slay the Spire 2", "test");
        host.Init();
        host.Enqueue(new Message { Type = "connected" });
        host.Enqueue(new Message { Type = "action", CheatId = "sts2.addGold" });
        host.Tick();
        Assert.Contains(sent, m => m.Type == "hello");
        var err = Assert.Single(sent, m => m.Type == "error");
        Assert.Equal("sts2.addGold", err.CheatId);
    }

    [Fact]
    public void GodotKey_MapsAppKeyNames()
    {
        Assert.Equal(Godot.Key.F5, STS2GameState.GodotKey("F5"));
        Assert.Equal(Godot.Key.A, STS2GameState.GodotKey("A"));
        Assert.Equal(Godot.Key.Key1, STS2GameState.GodotKey("D1"));
        Assert.Equal(Godot.Key.Kp1, STS2GameState.GodotKey("NumPad1"));
        Assert.Null(STS2GameState.GodotKey("1"));
        Assert.Null(STS2GameState.GodotKey("NoSuchKey"));
    }

    // Log runs inside StartNative's catch: anything escaping [UnmanagedCallersOnly] ends the game.
    [Fact]
    public void Log_BadFolder_DoesNotThrow()
    {
        Entry.Log("x", "C:\\no\0such"); // ArgumentException (NUL in the path), not IOException
    }

    // One method: ModuleStart's started flag is per process.
    [Fact]
    public void Start_FailedBuild_ReturnsErrorAndHooksTickOnce()
    {
        int hooks = 0;
        Host Fail(Harmony h, string p) => throw new InvalidOperationException("build failed");
        Host Ok(Harmony h, string p) => new Host(new ICheat[0], new MainMenu(), h, m => { }, "test", "test");

        Assert.Equal(2, Entry.Start(null, Ok, () => hooks++));          // no pipe name
        Assert.Equal(2, Entry.Start("p", Fail, () => hooks++));
        Assert.Equal(2, Entry.Start("p", Fail, () => hooks++));         // a retry
        Assert.Equal(1, hooks);
        Assert.Equal(0, Entry.Start("p", Ok, () => hooks++));
        Assert.Equal(1, Entry.Start("p", Ok, () => hooks++));           // already running
        Assert.Equal(1, hooks);
    }
}
