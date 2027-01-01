# ![K78 Cheat Hub](docs/screenshots/k78-banner.png)

A trainer for Windows. Pick a game, hit Play, and toggle cheats from the window or with hotkeys you set yourself.

It uses the same cheat code as my cheat menu mods, but you don't have to install the mods. For most games it only touches the running game's memory, so your game files stay vanilla. The few exceptions are under "Good to know".

## Requirements

- Windows 10 or 11, 64-bit
- The game. Steam games start from the Play button; The Settlers 4 (Ubisoft Connect) you start yourself.

## Install

Open the [latest GitHub release](https://github.com/Kandro78/K78CheatHub/releases/latest) and choose one file under **Assets**. Both versions include the same games and cheats.

### Windows installer

Run the file ending in `-Setup.exe`. Setup installs the Hub for your Windows account and adds a Start menu shortcut. You can also create a desktop shortcut.

Automatic updates are on by default. Launch the Hub from either shortcut so the launcher can check GitHub for updates. It verifies the signed update information, downloads a newer installer if available and checks its SHA-256. Installation starts after you close the Hub. Your settings and save backups stay in place.

Run Setup again to turn automatic updates on or off. Opening `K78CheatHub.exe` directly skips the automatic updater. The launcher handles `K78CheatHub.update` for you.

### Portable ZIP

Download the ZIP with a name like `K78CheatHub-1.12.0.zip`, extract it to a folder you can write to and run `K78CheatHub.exe`. Nexus Mods also offers this version.

The portable Hub shows a link when an update is available. To update, close the Hub, extract the new ZIP to a fresh folder and copy `settings.json` and the `backups` folder from your old copy if you want to keep them. Keep the old folder until you've checked the new copy.

The installer keeps its own settings and backups. It won't import them from a portable copy.

### Antivirus

K78 Cheat Hub uses `Injector.exe` and `Injector64.exe` to load game modules into running games. Some antivirus programs flag these files.

If your antivirus blocks a file, leave it blocked and keep protection enabled. Check the release notes for updates. A matching SHA-256 checksum confirms you have the published file. It doesn't establish that the file is safe to run.

## Use

1. Pick a game on the left (installed games sit at the top with a green dot, and you can browse cheats, pin favorites, and set hotkeys before launching) and press **Play**, or start the game yourself.
2. Once the game has loaded the hub connects by itself (or press **Connect**).
3. Toggle cheats, type in values or pick from the lists. Click the hotkey box next to a cheat and press a key (`Backspace` clears, `Esc` cancels; hotkeys fire only while the game window is in front). Click the star on any row to pin it to the top. Games with an **Interactive map** tab (Skyrim Special Edition) let you browse relief maps and collectibles offline, and track your live position with one-click pin or right-click terrain teleport once connected.
4. Playing on one monitor? Tick **Sound** for short audio cues on toggles and hotkeys, press **Alt+K** in borderless or windowed games to bring the hub over the game and send it back, or click **Phone remote** to scan a QR code and control cheats from a phone or tablet on the same Wi-Fi.
5. **Disconnect** turns everything off. Next time you connect to that game, the cheats you had on come back on.

The hub backs up the game's save folder to `backups\<game>\<time>` next to the exe when you press **Play** (before the game locks any files) or once on connect, keeping the last 10 (**Open backups** opens the folder). Some games have big save folders (Kingdom Come II), so keep an eye on the space. Files the game already has open get skipped and listed in `skipped.txt`.

<a href="docs/screenshots/hub-kingdom-come-ii.png"><img src="docs/screenshots/hub-kingdom-come-ii.png" width="49%" alt="Kingdom Come Deliverance II player controls in R'lyeh"></a>
<a href="docs/screenshots/hub-skyrim.png"><img src="docs/screenshots/hub-skyrim.png" width="49%" alt="Skyrim Special Edition interactive map in Frost"></a>

<a href="docs/screenshots/hub-themes.png"><img src="docs/screenshots/hub-themes.png" width="49%" alt="Theme picker with Sakura selected"></a>
<a href="docs/screenshots/hub-elden-ring.png"><img src="docs/screenshots/hub-elden-ring.png" width="49%" alt="Elden Ring damage search in Midas"></a>

<a href="docs/screenshots/hub-cyberpunk.png"><img src="docs/screenshots/hub-cyberpunk.png" width="49%" alt="Cyberpunk 2077 world controls in Ember"></a>
<a href="docs/screenshots/hub-vampire-survivors.png"><img src="docs/screenshots/hub-vampire-survivors.png" width="49%" alt="Vampire Survivors items and builds in Violet"></a>

## Games

| Game | Before you connect |
|---|---|
| Terraria | - |
| Underrail | Start the game itself, not the Cheat Menu's launcher. |
| Mount & Blade II: Bannerlord | Untick the Bannerlord Cheat Menu in the launcher. |
| Graveyard Keeper 2 | BepInEx (which loads the Cheat Menu mod) must be off. |
| Magicraft | BepInEx (which loads the Cheat Menu mod) must be off. |
| Hades | Vanilla game files (no ModImporter changes). |
| Hades II | Hell2Modding off. |
| Total War: WARHAMMER III | The Cheat Menu pack off in the launcher. |
| The Binding of Isaac: Repentance+ | All mods off, no REPENTOGON. Cheats show up in the first room of a run. |
| Slay the Spire 2 | No mods in the game's mods folder. |
| Vampire Survivors, Vampire Crawlers | Needs BepInEx 6 (be.790), installed and started once. The hub copies its plugin into `BepInEx\plugins` (**Remove plugin** takes it out again). Restart the game after the first connect. |
| Project Zomboid | Single player only. |
| Skyrim Special Edition | Start through Steam, without SKSE (game version 1.7.104). Needs `Data\SKSE\Plugins\versionlib-1-7-104-0.bin` from the Address Library for SKSE Plugins mod; SKSE itself isn't needed. Includes an **Interactive map** tab (Skyrim, Solstheim, Blackreach, the Soul Cairn, the Forgotten Vale, Sovngarde) with collectible tracking and one-click teleport. |
| Enderal Special Edition | Move `EnderalCheatMenu.dll` out of `Data\SKSE\Plugins`. Needs `versionlib-1-7-104-0.bin` (Address Library for SKSE Plugins) in the same folder. |
| Fallout: New Vegas | xNVSE must not load (move `nvse_steam_loader.dll` out while you use the hub). |
| Fallout 3 | Version 1.7.0.3, started without FOSE. |
| Fallout 4 | Start through Steam, without F4SE (game version 1.11.240). |
| Kenshi | Steam version 1.0.68, without RE_Kenshi. |
| The Settlers 4: History Edition | Needs Settlers United's S4ModApi 2.3.2, with the Cheat Menu .asi off. Single player only. |
| The Witcher 3 | Current Steam version (26 November 2026 update). No launch options needed. |
| Cyberpunk 2077 | Patch 2.5 or 2.51. No RED4ext or other mods needed. Load a save before you use the cheats. |
| Kingdom Come: Deliverance I and II | - |
| Dragon Age: Origins - Ultimate Edition | Current Steam version. Take the DAO Cheat Menu mod (`bin_ship\dinput8.dll`) out while you use the hub. Giving items works after one game restart once the hub has connected. |
| Europa Universalis IV | Version 1.37.5. Works in Ironman, not in multiplayer. |
| Gothic 1 Remake | Works without a mod, with 66 cheats that cover the Cheat Menu mod's pages: player switches (god mode, invisible, fly with hyper speed, one-hit kills, hero light and more), stats, skills with reset, faction, quests, time, weather, full bright, chapter, items by kind with the game's own item names, teleports (places, people, map markers, coordinates, your saved positions), NPCs (spawn, heal, kill, bring, dismiss, control, remove, camp attitude) and achievements. Switch "Unbreakable lockpicks", "Sure pickpocketing" and the camp attitude switches off before you save, or their changes end up in the save. Achievement unlocks are permanent on your Steam account. With the G1R Cheat Menu mod (2.8.0 or newer) enabled in the game's Mods menu, the hub shows the mod's whole menu instead. Without the mod the hub loads its own code into the game, which THQ Nordic's modding policy does not cover. |
| The Elder Scrolls IV: Oblivion Remastered | Works without a mod (version 1.512.105.0; load a save before you use the cheats). With UE4SS and the Oblivion Remastered Cheat Menu mod enabled, the hub drives the mod instead. |
| Lords of the Fallen (2023) | Needs UE4SS v4.0.0 and the Lords of the Fallen Cheat Menu mod (0.2.0 or newer) enabled; the hub drives the mod. Start the game with Easy Anti-Cheat off (the mod page says how); Steam's Play button starts the anti-cheat exe, so the hub has no Play button for it. Offline only. |
| Baldur's Gate 3 | Needs Norbyte's Script Extender (v33) and the BG3 Cheat Menu mod (1.1.0 or newer) in the load order; the hub drives the mod. Works with both exes (Vulkan and DX11). Most cheats go to the character selected in the game, and the hub follows your selection. You can connect at the main menu; the rows work once a save is loaded. |
| Tainted Grail: The Fall of Avalon | Needs BepInEx 6 (be.791, IL2CPP), installed and started once. Take the Tainted Grail Cheat Menu plugin out of `BepInEx\plugins` while you use the hub. The hub copies its plugin into `BepInEx\plugins` (**Remove plugin** takes it out again). Restart the game after the first connect. |
| Elden Ring | Version 1.17.2. Use the hub's Play button: it starts the game offline, without Easy Anti-Cheat (Steam has to be running). Confirm the game's two notices about offline mode. Steam's own Play starts Easy Anti-Cheat, and the hub does not connect then. Take the Elden Ring Cheat Menu (`Game\dinput8.dll`) out while you use the hub. |
| Dark Souls II: Scholar of the First Sin | Version 1.0.3.0. Take the DS2 Cheat Menu mod (`Game\dinput8.dll`) out while you use the hub. Connect before the game goes online: the hub then keeps it offline. If it was online already, every cheat stays off until you restart the game. |
| Dark Souls III | Version 1.15.2 or 1.15.0. Remove the standalone DS3 Cheat Menu (`Game\dinput8.dll`) before using the hub. Play starts DS3 offline even with auto-connect off. Steam can stay online. Check for Offline on the title screen. Connecting to a game you already started leaves its login settings alone. |
| Sekiro: Shadows Die Twice | Version 1.06. Take the Sekiro Cheat Menu (`dinput8.dll` beside `sekiro.exe`) out while you use the hub. Play starts the game offline even with auto-connect off; Steam can stay online. Check for Offline on the title screen. Cheats only work while the game is offline. Connecting to a game you already started leaves its login settings alone. |
| Dark Souls: Remastered | The current Steam version (exe 1.3.1.0). Take the DS1 Cheat Menu (`dinput8.dll` beside `DarkSoulsRemastered.exe`) out while you use the hub. Play starts the game offline even with auto-connect off; Steam can stay online. Check for Offline on the title screen. If you start the game yourself, connect before it goes online: the hub then keeps it offline. If it was online already, every cheat stays off until you restart the game. |

If a game gets patched past the version listed here, the hub may refuse to connect (it tells you why) until I update it.

## Good to know

- Single player only. Cheats pause in multiplayer.
- Rows marked "(saved)" change your save on purpose. Everything else goes away when you disconnect or quit, except:
  - Vampire Survivors, Vampire Crawlers and Tainted Grail: the plugin stays in `BepInEx\plugins` until you press **Remove plugin**.
  - Gothic 1 Remake with the Cheat Menu mod: the hub talks to the mod through two save slots and deletes them when it disconnects.
  - Oblivion Remastered and Lords of the Fallen with their Cheat Menu mods: two small text files in the mod's folder carry the commands. They get deleted on disconnect.
  - Baldur's Gate 3: the same two text files, in `%LOCALAPPDATA%\Larian Studios\Baldur's Gate 3\Script Extender\K78CheatMenu`. A save made while cheats are on keeps them, like the mod does; disconnecting switches off the ones the hub switched on.
  - Project Zomboid: worlds you play while connected get the Cheat Menu's small data table in their save.
  - Dragon Age: Origins: the hub puts the Cheat Menu's script and item table (`cm_cmd.ncs`, `cm_items.gda`, `m2da_base_cm.gda`) into `Documents\BioWare\Dragon Age\packages\core\override` and leaves them there, like the mod does.
  - The Witcher 3: script logging stays on (as with `-debugscripts`) until you restart the game.
  - Dark Souls: Remastered and Dark Souls II: the game stays offline until you restart it, also after you disconnect.
  - If you start Dark Souls III or Sekiro with Play, the game stays offline after you disconnect. To go online again, close it and launch it outside the hub without the standalone Cheat Menu.
- Elden Ring, Dark Souls: Remastered, Dark Souls II, III and Sekiro: don't take a cheated character online later. FromSoftware can flag characters with items or stats they could not have, and the hub's online check only covers the session it runs in.
- Achievements: the hub doesn't touch them, so it depends on the game. Two exceptions. In Fallout: New Vegas almost every cheat runs a console command, and console use would block Steam achievements, so the hub turns that check off until you restart. In Europa Universalis IV the commands work in Ironman, and the hub clears the "console used" flag afterwards.
- Languages: the hub's own window comes in English, German, Spanish, French, Italian, Polish, Brazilian Portuguese, Russian, Turkish, Japanese, Korean and Simplified Chinese. It starts in your Windows language; change it in the list above **Collect logs** and restart the hub. The cheats themselves (names, groups, tooltips, buttons) follow the same language for every game; item and list names come from the game, and games that already send their own language (Graveyard Keeper 2, Magicraft, Gothic 1 Remake with its Cheat Menu mod) keep it. The translations are AI-written, so corrections are welcome.
- Found a bug? Pick the game, click **Collect logs** at the bottom of the game list and attach the zip it shows to your report. It helps a lot. (The logs hold folder paths from your PC.)

## Building

The game modules compile code from my cheat menu mods, which aren't public, and some link against the games' own files. So this repo builds the app and the core, not every game module. The zip on the Releases page has everything.

## License

Copyright (c) 2026 Kandro78. All rights reserved, see [LICENSE.txt](LICENSE.txt). Third-party parts keep their own licenses: [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

<img src="docs/screenshots/k78-logo.png" width="144" alt="K78 logo">

If you'd like to support my work: [ko-fi.com/kandro78](https://ko-fi.com/kandro78)
