using Xunit;
using static SeModule;

// Skyrim.Module.dll: the Skyrim Cheat Menu's cheats (Cheats.cpp, Lang.cpp with TRAINER) on SeHost, no SKSE.
public class SkyrimTests
{
    static string Out => Path.Combine(Root, @"src\Games\Skyrim\out\x64");
    static string ModDir => Path.GetFullPath(Path.Combine(Root, @"..\Skyrim Mod Sources\CheatMenu"));
    const string Texts = "SkyrimCheatMenu_ENGLISH.txt";

    // The mod's tabs (Menu.cpp: PlayerPage, CombatPage, ItemsPage, MagicPage, WorldPage, QuestsPage, SettingsPage)
    // as app rows. Kinds: 0 Toggle, 1 Number, 2 Action, 3 List.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        // Player (Regen 1.15.0; Perks 1.20.0; Skill XP 1.23.0; Survival Mode, Set Level, Legendary & Player Scale 2.0.0)
        ("godMode", 0, "Player"), ("unlimitedHealth", 0, "Player"), ("unlimitedMagicka", 0, "Player"), ("unlimitedStamina", 0, "Player"),
        ("healthRegen", 1, "Player"), ("magickaRegen", 1, "Player"), ("staminaRegen", 1, "Player"),
        ("unlimitedCarry", 0, "Player"), ("carryBonus", 1, "Player"),
        ("waterBreathing", 0, "Player"), ("waterWalking", 0, "Player"), ("noFallDamage", 0, "Player"), ("restore", 2, "Player"),
        ("cureDiseases", 2, "Player"), ("survivalMode", 1, "Player"), ("satisfySurvival", 2, "Player"), ("freezeSurvival", 0, "Player"),
        ("skillXp", 1, "Player"),
        ("addPerks", 2, "Player"), ("addVampirePerks", 2, "Player"), ("addWerewolfPerks", 2, "Player"),
        ("addSouls", 2, "Player"), ("levelUp", 2, "Player"), ("setLevel", 1, "Player"), ("perkSkill", 3, "Player"), ("perks", 3, "Player"),
        ("maxSkills", 2, "Player"), ("skills", 3, "Player"), ("attributes", 3, "Player"),
        ("raceMenu", 2, "Player"), ("playerScale", 1, "Player"), ("speed", 1, "Player"), ("jump", 1, "Player"), ("noClip", 0, "Player"),
        ("magicResist", 1, "Player"), ("fireResist", 1, "Player"), ("frostResist", 1, "Player"), ("shockResist", 1, "Player"),
        ("poisonResist", 1, "Player"), ("diseaseResist", 1, "Player"), ("spellAbsorb", 1, "Player"), ("armorBonus", 1, "Player"),
        ("weaponSpeed", 1, "Player"), ("shoutCooldownScale", 1, "Player"), ("moveNoise", 1, "Player"),
        ("attrPerLevel", 1, "Player"), ("carryPerStamina", 1, "Player"), ("levelSpeed", 1, "Player"),
        ("trainLimit", 1, "Player"), ("trainCost", 1, "Player"), ("sprintSpeed", 1, "Player"), ("sprintDrain", 1, "Player"),
        ("swimSpeed", 1, "Player"), ("fallDamageScale", 1, "Player"),
        ("survHungerRate", 1, "Player"), ("survFatigueRate", 1, "Player"), ("survColdRate", 1, "Player"),
        // Combat (Unarmed Damage 1.17.0; Unlimited Charge 1.19.0; Freeze Combat AI, Fast-Forward Speed & Combat Rules 2.0.0)
        ("damageDealt", 1, "Combat"), ("damageTaken", 1, "Combat"), ("unarmedDamage", 1, "Combat"),
        ("noShoutCooldown", 0, "Combat"), ("unlimitedArrows", 0, "Combat"), ("unlimitedCharge", 0, "Combat"),
        ("enemiesIgnore", 0, "Combat"), ("freezeCombatAi", 0, "Combat"), ("gameSpeed", 1, "Combat"), ("stopCombat", 2, "Combat"), ("killHostiles", 2, "Combat"),
        ("armorCap", 1, "Combat"), ("powerAttackCost", 1, "Combat"), ("combatMagRegen", 1, "Combat"), ("combatStamRegen", 1, "Combat"),
        ("bowDrawSpeed", 1, "Combat"), ("arrowGravity", 1, "Combat"), ("arrowRecovery", 1, "Combat"), ("stealthDetect", 1, "Combat"), ("killcamChance", 1, "Combat"),
        // Items (Merchants & Skill Books 1.20.0; Recharge & Temper 1.19.0; Unbreakable Picks, Hearthfire, Restock, Duplicate & Economy Rules 2.0.0)
        ("addGold", 2, "Items"), ("addLockpicks", 2, "Items"), ("unbreakablePicks", 0, "Items"),
        ("smithingPack", 2, "Items"), ("hearthfirePack", 2, "Items"), ("soulGemPack", 2, "Items"),
        ("learnIngredients", 2, "Items"), ("refillMerchants", 2, "Items"), ("freeCrafting", 0, "Items"), ("weightlessWeapons", 0, "Items"), ("weightlessApparel", 0, "Items"), ("weightlessArrows", 0, "Items"), ("weightlessPotions", 0, "Items"), ("weightlessFood", 0, "Items"), ("weightlessIngredients", 0, "Items"), ("weightlessBooks", 0, "Items"), ("weightlessScrolls", 0, "Items"), ("weightlessSoulGems", 0, "Items"), ("weightlessMisc", 0, "Items"), ("restockMerchants", 2, "Items"), ("readSkillBooks", 2, "Items"), ("rechargeWeapons", 2, "Items"),
        ("duplicateItem", 3, "Items"),
        ("enchantItem", 3, "Items"), ("enchantments", 3, "Items"), ("disenchant", 3, "Items"),
        ("temperItem", 3, "Items"), ("temperTiers", 3, "Items"),
        ("artifacts", 3, "Items"), ("masks", 3, "Items"), ("uniques", 3, "Items"), ("items", 3, "Items"),
        ("sellAnyType", 0, "Items"), ("sellStolen", 0, "Items"), ("barterSpread", 1, "Items"), ("vendorRestockDays", 1, "Items"),
        ("smithBonus", 1, "Items"), ("alchemyBonus", 1, "Items"), ("enchantScale", 1, "Items"), ("pickpocketMax", 1, "Items"), ("lockpickSweetSpot", 1, "Items"),
        // Magic & Shouts (Forget Spells 1.22.0; Magic Scaling 2.0.0)
        ("learnAllSpells", 2, "Magic & Shouts"), ("spells.alteration", 3, "Magic & Shouts"), ("spells.conjuration", 3, "Magic & Shouts"),
        ("spells.destruction", 3, "Magic & Shouts"), ("spells.illusion", 3, "Magic & Shouts"), ("spells.restoration", 3, "Magic & Shouts"),
        ("forgetSpells", 3, "Magic & Shouts"),
        ("shouts", 3, "Magic & Shouts"), ("stones", 3, "Magic & Shouts"), ("noStone", 2, "Magic & Shouts"), ("rechargePowers", 2, "Magic & Shouts"), ("blackBook", 3, "Magic & Shouts"), ("refillKarstaag", 2, "Magic & Shouts"),
        ("becomeVampire", 2, "Magic & Shouts"), ("cureVampirism", 2, "Magic & Shouts"),
        ("becomeWerewolf", 2, "Magic & Shouts"), ("cureLycanthropy", 2, "Magic & Shouts"),
        ("dualCastPower", 1, "Magic & Shouts"), ("dualCastCost", 1, "Magic & Shouts"), ("maxSummons", 1, "Magic & Shouts"), ("telekinesisReach", 1, "Magic & Shouts"),
        // World (Collectibles, Unique NPCs, Spawn NPCs, Free Camera 1.20.0; Essential 1.22.0; Hide HUD, Time Scale, FOV & World Rules 2.0.0)
        ("teleport", 3, "World"), ("tpMarker", 2, "World"), ("tpQuest", 2, "World"), ("savepos", 2, "World"), ("saved", 3, "World"),
        ("collectibles", 3, "World"), ("findNpc", 3, "World"),
        ("followers", 2, "World"), ("followTarget", 2, "World"), ("essentialTarget", 2, "World"),
        ("spawnAllies", 0, "World"), ("spawnEssential", 0, "World"), ("spawnNpc", 3, "World"), ("removeSpawned", 2, "World"),
        ("revealMap", 2, "World"), ("freeCamera", 2, "World"), ("hideHud", 0, "World"), ("hour", 1, "World"), ("timeScale", 1, "World"),
        ("weather", 1, "World"), ("clearBounty", 2, "World"), ("clearStolen", 2, "World"), ("noCrimes", 0, "World"), ("autoUnlock", 0, "World"),
        ("unlockKeyLocks", 0, "World"), ("openClawDoors", 0, "World"), ("unlockMessages", 0, "World"), ("unlockTarget", 2, "World"),
        ("fov", 1, "World"), ("pauseRandomDragons", 0, "World"), ("dragonIntervalDays", 1, "World"),
        ("cellRespawnDays", 1, "World"), ("clearedRespawnDays", 1, "World"),
        ("crimeWitnessDist", 1, "World"), ("crimeBountyScale", 1, "World"), ("followerSpacing", 1, "World"),
        // Quests (running quests + browse all quests 2.0.0)
        ("tgCityJobs", 2, "Quests"), ("quests", 3, "Quests"), ("questStages", 3, "Quests"), ("browseQuests", 3, "Quests"), ("browseQuestStages", 3, "Quests"),
    };

    // Left out: the menu's own UI, or the same cheat twice.
    static readonly string[] Dropped =
    {
        "Player > Skill Step +/-1 vs +/-5 (skills and attributes use +/-5 and +/-10 buttons)",
        "Magic & Shouts > No Shout Cooldown (same toggle as Combat's)", "Magic & Shouts > Cure Diseases (same action as Player's)",
        "Items > Quantity (Give 1/5/10/50/100 verbs instead)", "Items > Browse Items: Favorites, Recent, item types, Plugin filter, Sort By, Search (one list, the app's filter box)",
        "Items > Custom Strength / Custom Damage-Armor typed overrides & Custom Potion/Poison Brewer (multi-step in-game subpages)",
        "World > Interactive Map (shown in the hub's dedicated 6-world Map view)",
        "World > Target Inspector (depends on capturing the crosshair ref when pausing the in-game menu)",
        "Settings > Menu Key, Gamepad Open (L3 + R3), God Mode Key, Unlimited Health Key, Map Marker Key, Spawn Last NPC Key, Map Click-Teleport (T) (the app's hotkeys and Map view)",
        "Settings > Pause Game, Unpause Gameplay Menus (SKSE menu-flag hooks)",
        "Settings > Same Cheats for Every Save (the app remembers toggles)", "Settings > Turn All Cheats Off (the app's Reset / Disconnect)",
        "Settings > Game Tuning Presets & Live 1,642-GMST Engine Browser (in-game INI slots and raw engine browser subpages)",
        "Settings > Version", "the item cards, the 3D preview, the quest objective cards, the status line",
    };

    [Fact]
    public void Skyrim_RowsCoverMenu()
    {
        var rows = Rows(Out, "Skyrim.Module.Test.dll", Texts);
        Assert.Equal(rows.Select(r => r.Id), Cheats("Skyrim Special Edition", Out, "Skyrim.Module.Test.dll", Texts).Select(c => c.Id)); // the hello's full rows, the same table
        Assert.Equal(Expected.Select(e => ("skyrim." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.NotEmpty(Dropped);
        // labels are the mod's own English texts
        Assert.Equal("God Mode", rows.Single(r => r.Id == "skyrim.godMode").Label);
        Assert.Equal("Teleport to Quest Target", rows.Single(r => r.Id == "skyrim.tpQuest").Label);
        Assert.DoesNotContain(rows, r => r.Label.StartsWith("$") || r.Label == "");
    }

    [Fact]
    public void Skyrim_ModuleExportsStart()
    {
        var exports = Exports(Path.Combine(Out, "Skyrim.Module.dll"));
        Assert.Contains("trainer_start", exports);
        Assert.DoesNotContain("se_test_rows", exports); // the row-table export is in the test DLL only
        Assert.True(File.Exists(Path.Combine(Out, Texts)), "the English texts are packaged beside the module");
    }

    [Fact]
    public void Skyrim_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "Skyrim.Module.dll", "-> 2", Texts);
        Assert.Contains("refused: exe version 1.2.3.4 is not supported", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]); // SeTarget's Frame untouched
        var frames = t.Info()["frames"];
        Assert.True(WaitUntil(() => t.Info()["frames"] > frames + 10), "SeTarget stopped");
        Assert.False(t.Process.HasExited);
    }

    // No save holds the trainer's permanent bonuses: saved, loaded again three times, still one stack; off gives back the base.
    [Fact]
    public void Skyrim_BonusesNeverInSaves()
    {
        Assert.Equal(0, CallTest(Out, "Skyrim.Module.Test.dll", "se_test_bonus", Texts));
        Assert.DoesNotContain("se_test_bonus", Exports(Path.Combine(Out, "Skyrim.Module.dll")));
    }

    [System.Runtime.InteropServices.UnmanagedFunctionPointer(System.Runtime.InteropServices.CallingConvention.Cdecl)]
    delegate int DirFn([System.Runtime.InteropServices.MarshalAs(System.Runtime.InteropServices.UnmanagedType.LPWStr)] string dir);

    // Enderal SE runs the identical SkyrimSE.exe: ResolveFrame refuses when Enderal's .esm is in Data next to the exe.
    [Fact]
    public void Skyrim_RefusesInEnderalFolder()
    {
        var dir = Scratch.Dir("isenderal-");
        foreach (var f in new[] { "Skyrim.Module.Test.dll", Texts }) File.Copy(Path.Combine(Out, f), Path.Combine(dir, f));
        var check = System.Runtime.InteropServices.Marshal.GetDelegateForFunctionPointer<DirFn>(
            System.Runtime.InteropServices.NativeLibrary.GetExport(System.Runtime.InteropServices.NativeLibrary.Load(Path.Combine(dir, "Skyrim.Module.Test.dll")), "se_test_is_enderal"));
        var skyrim = Scratch.Dir("skyrim-");
        var enderal = Scratch.Dir("enderal-");
        Directory.CreateDirectory(Path.Combine(enderal, "Data"));
        File.WriteAllText(Path.Combine(enderal, "Data", "Enderal - Forgotten Stories.esm"), "");
        Assert.Equal(0, check(skyrim));
        Assert.Equal(1, check(enderal));
        Assert.DoesNotContain("se_test_is_enderal", Exports(Path.Combine(Out, "Skyrim.Module.dll")));
    }

    // The mod's own release build (CM_SELFTEST off, no TRAINER) still builds and has no trainer export. It builds a copy
    // of the mod's sources in this test's obj folder against the mod's already fetched dependencies (nothing is
    // downloaded, nothing in the mod's tree is written), with DEPLOY_DIR empty so it can never copy into the game.
    [Fact]
    public void Skyrim_ReleaseBuildUnchanged()
    {
        var work = Path.Combine(Root, @"tests\SeModules.Tests\obj\skyrim-release");
        var src = Path.Combine(work, "src-copy");
        var bin = Path.Combine(src, @"build\release-msvc"); // inside the source tree, as the mod's own (its source_group needs that)
        Directory.CreateDirectory(src);
        foreach (var f in new[] { "CMakeLists.txt", "CMakePresets.json", "SkyrimCheatMenu.ini" }) File.Copy(Path.Combine(ModDir, f), Path.Combine(src, f), true);
        foreach (var d in new[] { "cmake", "src" })
        {
            if (Directory.Exists(Path.Combine(src, d))) Directory.Delete(Path.Combine(src, d), true); // the build dir stays: incremental
            CopyDir(Path.Combine(ModDir, d), Path.Combine(src, d));
        }
        var deps = Path.Combine(ModDir, @"build\release-msvc\_deps");
        var fetch = string.Concat(new[] { "directxmath", "directxtk", "simpleini", "rapidcsv", "spdlog", "xbyak", "commonlibsse" }
            .Select(d => $" -DFETCHCONTENT_SOURCE_DIR_{d.ToUpperInvariant()}=\"{Path.Combine(deps, d + "-src")}\""));
        var (code, output) = Cmd(@"call D:\VS2022BuildTools\VC\Auxiliary\Build\vcvars64.bat >nul"
            + $" && cmake -S \"{src}\" -B \"{bin}\" --preset build-release-msvc -DCM_SELFTEST=OFF -DDEPLOY_DIR= -DFETCHCONTENT_FULLY_DISCONNECTED=ON{fetch}"
            + $" && cmake --build \"{bin}\"", src, 2_700_000);
        Assert.True(code == 0, output.Length > 4000 ? output[^4000..] : output);
        var exports = Exports(Path.Combine(bin, "SkyrimCheatMenu.dll"));
        Assert.Contains("SKSEPlugin_Version", exports);
        Assert.DoesNotContain("trainer_start", exports);
    }
}
