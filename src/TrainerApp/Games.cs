using System.IO;
using Microsoft.Win32;
using Trainer.Core;

namespace TrainerApp;

static class Games
{
    // injectAfterSeconds: the earliest process age auto-connect injects at (it always waits for the window too). Measured
    // 2026-11-29 by injecting at the window (testing\hub-smoke.ps1 -Settle 0): every game set to 3-10 s started cleanly
    // and served all its rows; 30 s stays where it could not be measured (Kenshi: rows only after its launcher; Witcher 3
    // updated past the module; EU4 and Settlers 4 need a launcher click).
    public static readonly GameEntry[] All =
    {
        new("Terraria", "Terraria", 105600, "Terraria.Module.dll", "TrainerModule.Entry", TerrariaSaves),
        // The game itself (underrail.exe), not the Cheat Menu's launcher: the module runs the mod's code in its place.
        new("Underrail", "underrail", 250520, "Underrail.Module.dll", "TrainerModule.Entry",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "My Games", "Underrail") }),
        // x64 game; the module runs the Bannerlord Cheat Menu's code, so the mod itself must stay unticked in the launcher.
        new("Bannerlord", "Bannerlord", 261550, "Bannerlord.Module.dll", "TrainerModule.Entry",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Mount and Blade II Bannerlord", "Game Saves") }, injectAfterSeconds: 10, title: "Mount & Blade II: Bannerlord"),
        // x64 Unity Mono game; the module runs the GK2 Cheat Menu's code, so BepInEx (which loads the mod) must be off.
        new("Graveyard Keeper 2", "GraveyardKeeper2", 4358690, "GK2.Module.dll", "TrainerModule.Entry",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "AppData", "LocalLow", "Lazy Bear Games", "Graveyard Keeper 2") }, injectAfterSeconds: 5),
        // x64 Unity Mono game (DOTS/ECS); the module runs the Magicraft Cheat Menu's code, so BepInEx (which loads the mod) must be off.
        new("Magicraft", "Magicraft", 2103140, "Magicraft.Module.dll", "TrainerModule.Entry",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "AppData", "LocalLow", "bolang", "Magicraft") }, injectAfterSeconds: 5),
        // x64 game with Lua linked into EngineWin64s.dll: LuaBridge finds Lua through the shipped PDB and runs the Hades
        // Cheat Menu's main.lua; the game files must be vanilla (no ModImporter), or the mod runs twice.
        new("Hades", "Hades", 1145360, "LuaBridge.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Saved Games", "Hades") }, injectAfterSeconds: 3),
        // x64 game with Lua linked into Hades2.exe: LuaBridge finds Lua through the shipped Hades2.pdb and runs the Hades II
        // Cheat Menu's main.lua; Hell2Modding (Ship\d3d12.dll) must be off, or the adapter refuses (the mod would run twice).
        new("Hades II", "Hades2", 1145350, "LuaBridge.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Saved Games", "Hades II") }, injectAfterSeconds: 3),
        // x64 game exporting Lua 5.1 from Warhammer3.exe: LuaBridge hooks lua_pcall and runs the TWW3 Cheat Menu's scripts
        // in each mode's script environment; the mod's pack must be off in the launcher, or the adapter refuses.
        new("Total War WARHAMMER III", "Warhammer3", 1142710, "LuaBridge.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "The Creative Assembly", "Warhammer3", "save_games") }, injectAfterSeconds: 3, title: "Total War: WARHAMMER III"),
        // x86 game importing Lua 5.3 from Lua5.3.3r.dll: LuaBridge hooks lua_pcallk and lua_gc (without mods the game calls
        // only lua_gc, on room loads) and runs the Isaac Cheat Menu's main.lua; the mod must be off in the Mods menu and the
        // game started without REPENTOGON, or the adapter refuses. Rows come at the first room load of a run.
        new("The Binding of Isaac Rebirth", "isaac-ng", 250900, "LuaBridge.dll", "native",
            () => SteamCloud(250900).Append(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "My Games", "Binding of Isaac Repentance+")).ToArray(),
            injectAfterSeconds: 3, title: "The Binding of Isaac: Rebirth"),
        // Godot .NET 9 game (self-contained host): the bootstrap's coreclr route loads STS2.Module into the game's own runtime
        // (hostfxr in the game folder); the module runs the STS2 Cheat Menu's code. The mod loader must stay off (no mods in
        // the game's mods folder, or the "Load Mods?" prompt appears and play moves to the modded profile).
        new("Slay the Spire 2", "SlayTheSpire2", 2868840, "STS2.Module.dll", "coreclr|TrainerModule.Native, STS2.Module",
            Sts2Saves, injectAfterSeconds: 5, method: "StartNative"),
        // x64 Unity 6 IL2CPP games, route "bepinex" (BepInExPlugin): the player's own BepInEx 6 loads the module as a plugin at
        // game start, on BepInEx's runtime and interop assemblies; the app copies the plugin in and connects to its pipe. No
        // injection; the module and method fields are unused. BepInEx skips the plugin beside the game's Cheat Menu mod.
        new("Vampire Survivors", "VampireSurvivors", 1794680, "VampireSurvivors.Module.dll", "bepinex",
            () => SteamCloud(1794680).ToArray(), injectAfterSeconds: 10),
        new("Vampire Crawlers", "Vampire Crawlers", 3265700, "VampireCrawlers.Module.dll", "bepinex",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "AppData", "LocalLow", "Nosebleed Interactive", "Vampire Crawlers", "Save") }, injectAfterSeconds: 10),
        new("Tainted Grail", "Fall of Avalon", 1466060, "TaintedGrail.Module.dll", "bepinex",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "AppData", "LocalLow", "Questline", "Fall of Avalon") }, injectAfterSeconds: 10, title: "Tainted Grail: The Fall of Avalon"),
        // x64 Java game: the bootstrap's jni route attaches to the JVM the game already runs (JNI Invocation API), loads
        // TrainerPZ.jar and calls trainer.pz.Module.start(String); the module runs the PZ Cheat Menu's Lua in the game's
        // Kahlua state. Single player only (rows refuse on a multiplayer client).
        new("Project Zomboid", "ProjectZomboid64", 108600, "TrainerPZ.jar", "jni|trainer.pz.Module", PZSaves, injectAfterSeconds: 5, method: "start"),
        // Script-extender family (SeHost native modules, export trainer_start): each runs its Cheat Menu's cheats without
        // SKSE/NVSE/FOSE/F4SE and refuses beside the extender (Enderal: beside the mod's DLL only) or another exe version.
        // Skyrim SE and Enderal SE run the identical SkyrimSE.exe 1.7.104: the game folder tells them apart.
        new("Skyrim Special Edition", "SkyrimSE", 489830, "Skyrim.Module.dll", "native", MyGames("Skyrim Special Edition", "Saves"),
            injectAfterSeconds: 3, method: "trainer_start", exeFilter: p => !IsEnderal(p), title: "The Elder Scrolls V: Skyrim Special Edition"),
        new("Enderal Special Edition", "SkyrimSE", 976620, "Enderal.Module.dll", "native", MyGames("Skyrim Special Edition", "EnderalSaves"),
            injectAfterSeconds: 3, method: "trainer_start", exeFilter: IsEnderal, title: "Enderal: Forgotten Stories (Special Edition)"),
        // x86; the 4GB-patched exe loads nvse_steam_loader.dll on every start, so the module refuses until it is moved out.
        new("Fallout New Vegas", "FalloutNV", 22380, "FNV.Module.dll", "native", MyGames("FalloutNV", "Saves"), injectAfterSeconds: 3, method: "trainer_start", title: "Fallout: New Vegas"),
        // x86 1.7.0.3 (Anniversary Patcher): the exe loads fose_1_7.dll itself; Steam's launcher runs Fallout3ng.exe (1.7.0.4, refused).
        new("Fallout 3", "Fallout3", 22370, "FO3.Module.dll", "native", MyGames("Fallout3", "Saves"), injectAfterSeconds: 3, method: "trainer_start", title: "Fallout 3: Game of the Year Edition"),
        new("Fallout 4", "Fallout4", 377160, "FO4.Module.dll", "native", MyGames("Fallout4", "Saves"), injectAfterSeconds: 3, method: "trainer_start"),
        // Native family (SeHost modules, no loader). Kenshi 1.0.68 Steam exe (RE_Kenshi starts are refused); the module loads Kenshi.Cheats.dll
        // (v100 build, same folder) by full path. Saves in %LOCALAPPDATA%\kenshi\save.
        new("Kenshi", "kenshi_x64", 233860, "Kenshi.Module.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "kenshi", "save") }, injectAfterSeconds: 30, method: "trainer_start"),
        // 5.0.0.1145604 (DX12 exe, Steam update of 2026-11-26). The module runs vanilla exec functions through the engine's console runner on the
        // frame thread; no launch options (it switches script logging on itself and recompiles the scripts once, ~3 s).
        new("The Witcher 3", "witcher3", 292030, "Witcher3.Module.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "The Witcher 3", "gamesaves") },
            injectAfterSeconds: 30, method: "trainer_start", title: "The Witcher 3: Wild Hunt"),
        // Patch 2.5 and 2.51: the game's script functions through its RTTI, addresses from the game's own bin\x64\cyberpunk2077_addresses.json
        // (refused when its stamp differs from the exe); no RED4ext, redscript or mod needed. Rows wait for a loaded save.
        new("Cyberpunk 2077", "Cyberpunk2077", 1091500, "Cyberpunk.Module.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Saved Games", "CD Projekt Red", "Cyberpunk 2077") },
            injectAfterSeconds: 30, method: "trainer_start"),
        // One module for both (KCD.Module.dll picks the table by WHGame.dll's bytes): Lua through the engine's script system,
        // no mod, no -devmode. Both exes are KingdomCome.exe: KCD2's sits in Bin\Win64MasterMasterSteamPGO, KCD1's in Bin\Win64.
        new("Kingdom Come Deliverance", "KingdomCome", 379430, "KCD.Module.dll", "native", SavedGames("kingdomcome"),
            injectAfterSeconds: 3, method: "trainer_start", exeFilter: p => !IsKcd2(p), title: "Kingdom Come: Deliverance"),
        new("Kingdom Come Deliverance II", "KingdomCome", 1771300, "KCD.Module.dll", "native", SavedGames("kingdomcome2"),
            injectAfterSeconds: 3, method: "trainer_start", exeFilter: IsKcd2, title: "Kingdom Come: Deliverance II"),
        // eu4.exe 1.37.5: vanilla console commands through the game's own console executor, no mod, no debug_mode; works in
        // Ironman, refused in multiplayer. The Steam start opens the Paradox Launcher (the user clicks Play).
        new("Europa Universalis IV", "eu4", 236850, "EU4.Module.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Paradox Interactive", "Europa Universalis IV", "save games") },
            injectAfterSeconds: 30, method: "trainer_start"),
        // DAOrigins.exe build 21245176 (x86): the DAO Cheat Menu's game script and item database through the engine's runscript,
        // no mod (refused while the mod's bin_ship\\dinput8.dll is installed). Items need the game restarted once after the first connect.
        new("Dragon Age Origins", "DAOrigins", 47810, "DAO.Module.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "BioWare", "Dragon Age", "Characters") },
            injectAfterSeconds: 10, method: "trainer_start", title: "Dragon Age: Origins"),
        // eldenring.exe 2.7.2.0 (Japanese edition: 2.7.2.1) = App Ver. 1.17.2 (x64): the Elden Ring Cheat Menu's own cheats (pages.h with TRAINER) on the main menu's
        // tick; refused while the mod or Easy Anti-Cheat is loaded. Steam's Play starts start_protected_game.exe (Easy Anti-Cheat), so
        // Play starts the game's exe itself; the game then says so and stays offline.
        new("Elden Ring", "eldenring", 1245620, "ER.Module.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "EldenRing") },
            injectAfterSeconds: 10, method: "trainer_start", launchExe: @"Game\eldenring.exe"),
        // Play starts the 1.15.2/1.15.0 module at the first window for offline login. This delay is for the regular
        // connection only. A standalone Cheat Menu is refused. DS3's own online flag disables cheats for the session.
        new("Dark Souls III", "DarkSoulsIII", 374320, "DS3.Module.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "DarkSoulsIII") },
            injectAfterSeconds: 10, method: "trainer_start"),
        // DarkSoulsII.exe 1.0.3.0 (x64, Scholar of the First Sin): the DS2 Cheat Menu's own cheats (dllmain.cpp with TRAINER) on its
        // FeManager::Update tick; refused while the mod is loaded. The module keeps the game offline (the mod's Force Offline), unless it
        // was online already: then every cheat stays off until the game restarts.
        new("Dark Souls II", "DarkSoulsII", 335300, "DS2.Module.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "DarkSoulsII") },
            injectAfterSeconds: 10, method: "trainer_start", title: "Dark Souls II: Scholar of the First Sin"),
        // sekiro.exe 1.06 (x64): the Sekiro Cheat Menu's own cheats (CheatMenu.cpp with TRAINER) on the game's input step. Play starts
        // the game offline as for Dark Souls III; cheats only run while it is offline. Refused while the mod is loaded.
        new("Sekiro", "sekiro", 814380, "Sekiro.Module.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "Sekiro") },
            injectAfterSeconds: 10, method: "trainer_start", title: "Sekiro: Shadows Die Twice"),
        // DarkSoulsRemastered.exe 1.3.1.0 = Steam build 10943698 (x64): the DS1 Cheat Menu's own cheats (its src with TRAINER) on the main
        // loop's SteamAPI_RunCallbacks. The game goes online by itself: Play keeps it offline from the start, Connect if it is not online yet.
        new("Dark Souls Remastered", "DarkSoulsRemastered", 570940, "DS1.Module.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "NBGI", "DARK SOULS REMASTERED") },
            injectAfterSeconds: 10, method: "trainer_start", title: "Dark Souls: Remastered"),
        // No injection (update 1.1 quits on injected code, and THQ's policy bans it): the app drives the G1R Cheat Menu mod
        // (2.8.0+) through two save slots it polls (G1RSlotSession). Route "g1rslot". Without the mod enabled (Mods.ini) the
        // app injects G1R.Module.dll instead (native, the game's own Marvin commands; outside THQ's modding policy).
        // The game folder's exe is a stub that starts the real one under the same name: only that one is the game.
        new("Gothic 1 Remake", "G1R-Win64-Shipping", 1297900, "G1R.Module.dll", "g1rslot",
            new[] { G1RSlotSession.DefaultDir }, injectAfterSeconds: 20, method: "trainer_start",
            exeFilter: p => p.Contains(@"\Binaries\Win64\", StringComparison.OrdinalIgnoreCase)),
        // With UE4SS + ORCheatMenu enabled (ORFileSession.ModEnabled), the app drives the mod through two text files in its
        // mod folder (route "orfile", no injection); without the mod enabled, it injects OR.Module.dll (native, SeHost).
        new("Oblivion Remastered", "OblivionRemastered-Win64-Shipping", 2623190, "OR.Module.dll", "orfile",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "My Games", "Oblivion Remastered", "Saved", "SaveGames") },
            injectAfterSeconds: 20, method: "trainer_start", title: "The Elder Scrolls IV: Oblivion Remastered"),
        // Lords of the Fallen (2023): only through its Cheat Menu (UE4SS Lua, 0.2.0+) and the same two text files (route
        // "orfile", no module). Steam's Play starts LOTF2.exe with Easy Anti-Cheat, which stops a game with UE4SS: the
        // player starts it without EAC (Nexus "Disable EAC"), so Play only says so.
        new("Lords of the Fallen", "LOTF2-Win64-Shipping", 1501750, "", "orfile",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "LOTF2", "Saved", "SaveGames") },
            injectAfterSeconds: 20, launchNote: "Start Lords of the Fallen without Easy Anti-Cheat (the Disable EAC mod's launcher) with UE4SS and the Cheat Menu installed; the app connects when it runs"),
        // Only through its Cheat Menu (Script Extender Lua, 1.1.0+): two text files in the Script Extender's folder
        // (BG3FileSession, no module). bg3 is the Vulkan exe, bg3_dx11 the DX11 one; Steam's Play opens Larian's launcher.
        new("Baldurs Gate 3", "bg3|bg3_dx11", 1086940, "", "orfile", new[] { BG3FileSession.SaveDir },
            injectAfterSeconds: 20, title: "Baldur's Gate 3"),
        // x86, Ubisoft Connect (no Steam id: attach-only). Needs Settlers United's S4ModApi 2.3.2 loaded; refuses with the CheatMenu .asi or in a network game.
        new("The Settlers 4", "S4_Main", 0, "Settlers4.Module.dll", "native",
            new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "TheSettlers4", "Save") }, injectAfterSeconds: 30, method: "trainer_start", title: "The Settlers IV: History Edition"),
    };

    // Enderal SE: Data\Enderal - Forgotten Stories.esm beside the exe (Skyrim SE has none; the Enderal module refuses without it).
    public static bool IsEnderal(string exePath) =>
        File.Exists(Path.Combine(Path.GetDirectoryName(exePath) ?? "", "Data", "Enderal - Forgotten Stories.esm"));

    public static bool IsKcd2(string exePath) =>
        string.Equals(Path.GetFileName(Path.GetDirectoryName(exePath)), "Win64MasterMasterSteamPGO", StringComparison.OrdinalIgnoreCase);

    static string[] SavedGames(string game) =>
        new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Saved Games", game, "saves") };

    static string[] MyGames(string game, string saves) =>
        new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "My Games", game, saves) };

    // Saves\<mode>\<world>: one backup folder per world (named after the world).
    static string[] PZSaves()
    {
        var saves = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Zomboid", "Saves");
        if (!Directory.Exists(saves)) return Array.Empty<string>();
        return Directory.GetDirectories(saves).SelectMany(Directory.GetDirectories).ToArray();
    }

    // The real profile only (steam\<id>\profile1); the modded one is not touched.
    static string[] Sts2Saves()
    {
        var steam = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "SlayTheSpire2", "steam");
        if (!Directory.Exists(steam)) return Array.Empty<string>();
        return Directory.GetDirectories(steam).Select(u => Path.Combine(u, "profile1")).Where(Directory.Exists).ToArray();
    }

    static string[] TerrariaSaves()
    {
        var docs = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "My Games", "Terraria");
        return new[] { Path.Combine(docs, "Players"), Path.Combine(docs, "Worlds") }.Concat(SteamCloud(105600)).ToArray();
    }

    public static string? SteamPath => Registry.GetValue(@"HKEY_CURRENT_USER\Software\Valve\Steam", "SteamPath", null) as string;

    // Steam Cloud's own copies under userdata\<id>\<app>\remote (Isaac keeps its saves only there).
    static IEnumerable<string> SteamCloud(int appId)
    {
        if (SteamPath is not string steam) return Array.Empty<string>();
        var userdata = Path.Combine(steam, "userdata");
        if (!Directory.Exists(userdata)) return Array.Empty<string>();
        return Directory.GetDirectories(userdata).Select(u => Path.Combine(u, appId.ToString(), "remote")).Where(Directory.Exists).ToArray();
    }
}
