using Xunit;
using static SeModule;

// Enderal.Module.dll: the Enderal Cheat Menu's F8-menu cheats (Main.cpp, Items.cpp, Lang.cpp with TRAINER) on SeHost,
// without the mod's SKSE plugin. Enderal ships SKSE, so only the mod's own DLL is refused, not skse64_*.dll.
public class EnderalTests
{
    static string Out => Path.Combine(Root, @"src\Games\Enderal\out\x64");
    static string ModDir => Path.GetFullPath(Path.Combine(Root, @"..\Enderal Mod Sources\EnderalCheatMenu"));
    const string Texts = "EnderalCheatMenu_english.txt";

    // The F8 menu's tabs (ItemMenu.cpp: PlayerPage, ItemsPage, EnchantPage, SettingsPage) as app rows.
    // Kinds: 0 Toggle, 1 Number, 2 Action, 3 List.
    static readonly (string id, int kind, string tab)[] Expected =
    {
        // Player (headers Player, Arcane Fever, Combat, Quick actions)
        ("unlimitedHealth", 0, "Player"), ("unlimitedMagicka", 0, "Player"), ("unlimitedStamina", 0, "Player"),
        ("unlimitedCarry", 0, "Player"), ("waterBreathing", 0, "Player"), ("noFallDamage", 0, "Player"),
        ("speed", 1, "Player"), ("jump", 1, "Player"), ("noArcaneFever", 0, "Player"), ("arcaneFever", 1, "Player"),
        ("noCooldowns", 0, "Player"), ("damageDealt", 1, "Player"), ("damageTaken", 1, "Player"), ("enemiesIgnore", 0, "Player"),
        ("gameSpeed", 1, "Player"), ("stopCombat", 2, "Player"), ("killEnemies", 2, "Player"),
        ("restoreAll", 2, "Player"), ("clearBounty", 2, "Player"), ("savepos", 2, "Player"), ("saved", 3, "Player"),
        // Items (Quick, then All items as one list)
        ("addGold", 2, "Items"), ("addLockpicks", 2, "Items"), ("smithingPack", 2, "Items"), ("soulGemPack", 2, "Items"),
        ("learnIngredients", 2, "Items"), ("items", 3, "Items"),
        // Enchanting (a carried item, then its enchantment)
        ("enchantItem", 3, "Enchanting"), ("enchantments", 3, "Enchanting"),
    };

    // Left out: the menu's own UI, or what the app does itself. Also the MCM page, the Papyrus natives and the ESP (task scope).
    static readonly string[] Dropped =
    {
        "Player > Turn off all cheats (the app's Reset / Disconnect)",
        "Player > Kill nearby enemies' second-press confirm (one press in the app)",
        "Player > Clear bounty's value cell (the bounty is in the done text)",
        "Items > Quantity (Give 1/5/10/50/100 verbs instead)", "Items > All items' 17 category pages (one list, the category in each label, the app's filter box)",
        "Settings > Hotkey (the app's hotkeys)", "Settings > Version",
        "the headers and text rows, the item cards, the 3D preview, the status line, tooltips that name the menu's keys",
    };

    [Fact]
    public void Enderal_RowsCoverMenu()
    {
        var rows = Rows(Out, "Enderal.Module.Test.dll", Texts);
        Assert.Equal(rows.Select(r => r.Id), Cheats("Enderal Special Edition", Out, "Enderal.Module.Test.dll", Texts).Select(c => c.Id)); // the hello's full rows, the same table
        Assert.Equal(Expected.Select(e => ("enderal." + e.id, e.kind, e.tab)), rows.Select(r => (r.Id, r.Kind, r.Tab)));
        Assert.NotEmpty(Dropped);
        // labels are the mod's own English texts
        Assert.Equal("Unlimited Health", rows.Single(r => r.Id == "enderal.unlimitedHealth").Label);
        Assert.Equal("Kill nearby enemies", rows.Single(r => r.Id == "enderal.killEnemies").Label);
        Assert.DoesNotContain(rows, r => r.Label.StartsWith("$") || r.Label == "");
    }

    [Fact]
    public void Enderal_ModuleExportsStart()
    {
        var exports = Exports(Path.Combine(Out, "Enderal.Module.dll"));
        Assert.Contains("trainer_start", exports);
        Assert.DoesNotContain("se_test_rows", exports);        // the row-table export is in the test DLL only
        Assert.DoesNotContain("SKSEPlugin_Load", exports);     // the mod's SKSE entry stays out (TRAINER)
        Assert.DoesNotContain("SKSEPlugin_Version", exports);
        Assert.True(File.Exists(Path.Combine(Out, Texts)), "the English texts are packaged beside the module");
    }

    [Fact]
    public void Enderal_StartRefusesOnStandIn()
    {
        using var t = StartOnStandIn(Out, "Enderal.Module.dll", "-> 2", Texts);
        Assert.Contains("refused: exe version 1.2.3.4 is not supported", t.ModuleLog);
        Assert.DoesNotContain("hooked", t.ModuleLog);
        Assert.NotEqual(0xE9, t.Info()["byte"]); // SeTarget's Frame untouched
        var frames = t.Info()["frames"];
        Assert.True(WaitUntil(() => t.Info()["frames"] > frames + 10), "SeTarget stopped");
        Assert.False(t.Process.HasExited);
    }

    // The mod's own release build (CHEATMENU_SELFTEST off, no TRAINER) still builds and has no trainer export. It builds a
    // copy of the mod's sources in this test's obj folder against the mod's already fetched dependencies (nothing is
    // downloaded, nothing in the mod's tree is written), with DEPLOY_DIR empty so it can never copy into the game.
    [Fact]
    public void Enderal_ReleaseBuildUnchanged()
    {
        var work = Path.Combine(Root, @"tests\SeModules.Tests\obj\enderal-release");
        var src = Path.Combine(work, "src-copy");
        var bin = Path.Combine(src, @"build\release-msvc"); // inside the source tree, as the mod's own (its source_group needs that)
        Directory.CreateDirectory(src);
        foreach (var f in new[] { "CMakeLists.txt", "CMakePresets.json", "EnderalCheatMenu.default.ini" }) File.Copy(Path.Combine(ModDir, f), Path.Combine(src, f), true);
        foreach (var d in new[] { "cmake", "src" })
        {
            if (Directory.Exists(Path.Combine(src, d))) Directory.Delete(Path.Combine(src, d), true); // the build dir stays: incremental
            CopyDir(Path.Combine(ModDir, d), Path.Combine(src, d));
        }
        var deps = Path.Combine(ModDir, @"build\release-msvc\_deps");
        var fetch = string.Concat(new[] { "directxmath", "directxtk", "simpleini", "rapidcsv", "spdlog", "xbyak", "commonlibsse" }
            .Select(d => $" -DFETCHCONTENT_SOURCE_DIR_{d.ToUpperInvariant()}=\"{Path.Combine(deps, d + "-src")}\""));
        var (code, output) = Cmd(@"call D:\VS2022BuildTools\VC\Auxiliary\Build\vcvars64.bat >nul"
            + $" && cmake -S \"{src}\" -B \"{bin}\" --preset build-release-msvc -DCHEATMENU_SELFTEST=OFF -DDEPLOY_DIR= -DFETCHCONTENT_FULLY_DISCONNECTED=ON{fetch}"
            + $" && cmake --build \"{bin}\"", src, 2_700_000);
        Assert.True(code == 0, output.Length > 4000 ? output[^4000..] : output);
        var exports = Exports(Path.Combine(bin, "EnderalCheatMenu.dll"));
        Assert.Contains("SKSEPlugin_Version", exports);
        Assert.Contains("SKSEPlugin_Load", exports);
        Assert.DoesNotContain("trainer_start", exports);
    }
}
