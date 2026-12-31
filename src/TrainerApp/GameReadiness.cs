using System.Globalization;
using System.IO;
using Microsoft.Win32;
using Trainer.Core;

namespace TrainerApp;

// Detects installed games on disk and builds the idle pre-connect check lines shown before connecting.
internal static class GameReadiness
{
    public static Dictionary<string, string> FindInstalled(string? steamPath, GameEntry[] games)
    {
        var found = new Dictionary<string, string>(StringComparer.Ordinal);
        var libs = steamPath != null ? BepInExPlugin.SteamLibraries(steamPath) : Array.Empty<string>();
        foreach (var g in games)
        {
            string? dir = g.SteamAppId > 0 ? BepInExPlugin.SteamGameDir(libs, g.SteamAppId) : Settlers4Dir();
            if (dir != null) found[g.Name] = dir;
        }
        return found;
    }

    static string? Settlers4Dir()
    {
        if (Registry.GetValue(@"HKEY_LOCAL_MACHINE\SOFTWARE\WOW6432Node\Ubisoft\Launcher\Installs\11785", "InstallDir", null) is string d
            && Directory.Exists(d)) return d;
        var saves = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "TheSettlers4");
        return Directory.Exists(saves) ? saves : null;
    }

    // Tone is one of App.xaml's brush keys: "Good", "Wait", or "Dim".
    public static List<(string Tone, string Text)> Inspect(GameEntry g, string? gameDir, string backupsRoot)
    {
        var lines = new List<(string, string)>();
        if (gameDir != null)
            lines.Add(("Good", L.F("Installed: {0}", gameDir)));
        else if (g.SteamAppId == 0)
            lines.Add(("Dim", L.T("Start through Ubisoft Connect; the hub connects once it runs.")));
        else
            lines.Add(("Dim", L.T("Not installed on Steam on this PC.")));

        if (gameDir != null)
        {
            switch (g.Name)
            {
                case "Vampire Survivors":
                case "Vampire Crawlers":
                case "Tainted Grail":
                    lines.Add(File.Exists(Path.Combine(gameDir, "BepInEx", "core", "BepInEx.Unity.IL2CPP.dll")) && File.Exists(Path.Combine(gameDir, "winhttp.dll"))
                        ? ("Good", L.T("BepInEx 6 found in the game folder."))
                        : ("Wait", L.T("Needs BepInEx 6.0.0-be.790 (Unity IL2CPP x64) in the game folder before connecting.")));
                    break;
                case "Skyrim Special Edition":
                case "Enderal Special Edition":
                    lines.Add(File.Exists(Path.Combine(gameDir, "Data", "SKSE", "Plugins", "versionlib-1-7-104-0.bin"))
                        ? ("Good", L.T("Address Library (versionlib-1-7-104-0.bin) found."))
                        : ("Wait", L.T("Needs Data\\SKSE\\Plugins\\versionlib-1-7-104-0.bin from Address Library for SKSE Plugins.")));
                    if (g.Name == "Enderal Special Edition" && File.Exists(Path.Combine(gameDir, "Data", "SKSE", "Plugins", "EnderalCheatMenu.dll")))
                        lines.Add(("Wait", L.T("Move Data\\SKSE\\Plugins\\EnderalCheatMenu.dll out while using the hub.")));
                    if (g.Name == "Skyrim Special Edition")
                        lines.Add(("Dim", L.T("Start through Steam without SKSE.")));
                    break;
                case "Fallout New Vegas":
                    if (File.Exists(Path.Combine(gameDir, "nvse_steam_loader.dll")))
                        lines.Add(("Wait", L.T("Move nvse_steam_loader.dll out of the game folder while using the hub.")));
                    break;
                case "Dragon Age Origins":
                    if (File.Exists(Path.Combine(gameDir, "bin_ship", "dinput8.dll")))
                        lines.Add(("Wait", L.T("Move bin_ship\\dinput8.dll (DAO Cheat Menu) out while using the hub.")));
                    break;
                case "Elden Ring":
                    if (File.Exists(Path.Combine(gameDir, "Game", "dinput8.dll")) && File.Exists(Path.Combine(gameDir, "Game", "ERCheatMenu.log")))
                        lines.Add(("Wait", L.T("Game\\dinput8.dll is a mod: the hub does not start while the Elden Ring Cheat Menu is loaded.")));
                    lines.Add(("Dim", L.T("Use this Play button: it starts the game offline, without Easy Anti-Cheat. Steam's Play does not.")));
                    break;
                case "Dark Souls III":
                    if (File.Exists(Path.Combine(gameDir, "Game", "dinput8.dll")) && File.Exists(Path.Combine(gameDir, "Game", "DS3CheatMenu.log")))
                        lines.Add(("Wait", L.T("Game\\dinput8.dll is a mod: the hub does not start while the DS3 Cheat Menu is loaded.")));
                    lines.Add(("Dim", L.T("Play starts the game offline. Check for Offline on the title screen.")));
                    break;
                case "Sekiro":
                    if (File.Exists(Path.Combine(gameDir, "dinput8.dll")) && File.Exists(Path.Combine(gameDir, "SekiroCheatMenu.log")))
                        lines.Add(("Wait", L.T("dinput8.dll is a mod: the hub does not start while the Sekiro Cheat Menu is loaded.")));
                    lines.Add(("Dim", L.T("Play starts the game offline. Check for Offline on the title screen.")));
                    break;
                case "Dark Souls Remastered":
                    if (File.Exists(Path.Combine(gameDir, "dinput8.dll")) && File.Exists(Path.Combine(gameDir, "DS1CheatMenu.log")))
                        lines.Add(("Wait", L.T("dinput8.dll is a mod: the hub does not start while the DS1 Cheat Menu is loaded.")));
                    lines.Add(("Dim", L.T("Play starts the game offline. Check for Offline on the title screen.")));
                    break;
                case "Dark Souls II":
                    if (File.Exists(Path.Combine(gameDir, "Game", "dinput8.dll")) && File.Exists(Path.Combine(gameDir, "Game", "DS2CheatMenu.ini")))
                        lines.Add(("Wait", L.T("Game\\dinput8.dll is a mod: the hub does not start while the DS2 Cheat Menu is loaded.")));
                    lines.Add(("Dim", L.T("Connect before the game goes online: the hub then keeps it offline. Online, every cheat stays off until it restarts.")));
                    break;
                case "Hades II":
                    if (File.Exists(Path.Combine(gameDir, "Ship", "d3d12.dll")))
                        lines.Add(("Wait", L.T("Hell2Modding (Ship\\d3d12.dll) is in the game folder; disable it before connecting.")));
                    break;
                case "Graveyard Keeper 2":
                case "Magicraft":
                    if (File.Exists(Path.Combine(gameDir, "winhttp.dll")))
                        lines.Add(("Wait", L.T("BepInEx (winhttp.dll) is in the game folder; disable it so the mod does not run twice.")));
                    break;
                case "Gothic 1 Remake":
                    lines.Add(G1RSlotSession.ModEnabled()
                        ? ("Good", L.T("G1R Cheat Menu mod is enabled: the hub will drive the mod."))
                        : ("Good", L.T("Ready without a mod (switch lockpick, pickpocket and camp switches off before saving).")));
                    break;
                case "Oblivion Remastered":
                    var binDir = Path.Combine(gameDir, "OblivionRemastered", "Binaries", "Win64");
                    lines.Add(ORFileSession.ModEnabled(binDir)
                        ? ("Good", L.T("UE4SS + ORCheatMenu enabled: the hub will drive the mod."))
                        : ("Good", L.T("Ready without UE4SS or a mod (load a save before using cheats).")));
                    break;
                case BG3FileSession.BG3Game:
                    lines.Add(BG3FileSession.ModInstalled(gameDir)
                        ? ("Good", L.T("Script Extender and BG3 Cheat Menu found: the hub will drive the mod (1.1.0 or newer)."))
                        : ("Wait", L.T("Install Norbyte's Script Extender and the BG3 Cheat Menu 1.1.0 or newer; the hub drives that mod.")));
                    break;
                case "Lords of the Fallen":
                    lines.Add(ORFileSession.ModEnabled(Path.Combine(gameDir, "LOTF2", "Binaries", "Win64"), folder: ORFileSession.LotFFolder)
                        ? ("Good", L.T("UE4SS + LOTFCheatMenu enabled: the hub will drive the mod."))
                        : ("Wait", L.T("Install UE4SS and the Lords of the Fallen Cheat Menu 0.2.0 or newer; the hub drives that mod.")));
                    break;
            }
        }

        if (Backup.Latest(g, backupsRoot) is { } b)
        {
            var stamp = b.Created.ToString("yyyy-MM-dd HH:mm", CultureInfo.InvariantCulture);
            lines.Add(b.Skipped > 0
                ? ("Wait", L.F("Last save backup: {0} ({1} open files skipped).", stamp, b.Skipped))
                : ("Good", L.F("Last save backup: {0}.", stamp)));
        }
        else
        {
            lines.Add(("Dim", L.T("Saves are backed up automatically when you press Play or Connect.")));
        }
        lines.Add(("Dim", L.T("Tip: press Alt+K in a borderless game to summon or hide this window.")));
        return lines;
    }
}
