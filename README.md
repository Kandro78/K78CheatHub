# Kandro78 Cheat Hub (K78)

A trainer for Windows: pick a game, start it through Steam, connect, and switch cheats on and off from the app window or with your own hotkeys.

The hub reuses the cheat code of my cheat-menu mods, but you don't install those mods. For most games it only changes the running game's memory: no game files are changed, so the game still counts as unmodded. The exceptions are listed under "Good to know".

![The hub connected to Vampire Survivors](docs/screenshots/hub-vampire-survivors.png)

![The hub connected to Skyrim Special Edition: item and spell lists](docs/screenshots/hub-skyrim.png)

## Requirements

- Windows 10 or 11, 64-bit.
- [.NET 8 Desktop Runtime (x64)](https://dotnet.microsoft.com/download/dotnet/8.0).
- A legal copy of the game. Steam games start from the hub's Play button; The Settlers 4 (Ubisoft Connect) you start yourself.

## Install

1. Download the zip from [Releases](../../releases) and unpack it to any folder you can write to (not `Program Files`).
2. Start `Kandro78CheatHub.exe`.

Your antivirus may flag `Injector.exe` / `Injector64.exe`. They load the cheat module into the game, which is what trainers do. Add an exception for the folder if needed.

## Use

1. Pick the game on the left and press **Play**, or start the game yourself.
2. The hub connects on its own once the game has loaded (or press **Connect**).
3. Switch cheats on, type values, or pick from the lists. Set a hotkey in the box next to a cheat; hotkeys work only while the game window is in front.
4. **Disconnect** switches every cheat off again. The hub remembers which switches you had on and turns them on again the next time it connects to that game.

Once per game session the hub copies the game's save folder to `backups\<game>\<time>` next to the exe (the newest 10 are kept; large save folders, like Kingdom Come II's, take disk space). Save files the game holds open are skipped and listed in `skipped.txt`.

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
| The Binding of Isaac: Repentance+ | All mods off, no REPENTOGON. Cheats appear at the first room of a run. |
| Slay the Spire 2 | No mods in the game's mods folder. |
| Vampire Survivors, Vampire Crawlers | Needs BepInEx 6 (be.790) installed and started once. The hub copies its plugin into `BepInEx\plugins` (the **Remove plugin** button takes it out). Restart the game after the first connect. |
| Project Zomboid | Single player only. |
| Skyrim Special Edition | Start through Steam, without SKSE (game version 1.7.104). |
| Enderal Special Edition | `EnderalCheatMenu.dll` out of `Data\SKSE\Plugins`. |
| Fallout: New Vegas | xNVSE must not load (`nvse_steam_loader.dll` moved out while you use the hub). |
| Fallout 3 | Version 1.7.0.3 started without FOSE. |
| Fallout 4 | Start through Steam, without F4SE (game version 1.11.240). |
| Kenshi | Steam version 1.0.68, without RE_Kenshi. |
| The Settlers 4: History Edition | Needs Settlers United's S4ModApi 2.3.2; the Cheat Menu .asi off. Single player only. |
| The Witcher 3 | The current Steam version (update of 26 November 2026). No launch options needed. |
| Kingdom Come: Deliverance I and II | - |
| Dragon Age: Origins - Ultimate Edition | The current Steam version. The DAO Cheat Menu mod (`bin_ship\dinput8.dll`) must be out while you use the hub. Items can be given after the first game restart once the hub has connected. |
| Europa Universalis IV | Version 1.37.5. Works in Ironman, not in multiplayer. |
| Gothic 1 Remake | Needs the G1R Cheat Menu mod (2.8.0 or newer) enabled in the game's Mods menu. |
| The Elder Scrolls IV: Oblivion Remastered | Needs the Oblivion Remastered Cheat Menu mod (UE4SS) installed. |

A game updated past the version listed may refuse to connect (it says why) until the hub is updated.

## Good to know

- Cheats are single player only and pause in multiplayer.
- Rows marked "(saved)" change your save on purpose. Everything else is gone when you disconnect or quit, with these exceptions:
  - Vampire Survivors and Vampire Crawlers: the hub's plugin stays in `BepInEx\plugins` until you press **Remove plugin**.
  - Gothic 1 Remake: the hub talks to the Cheat Menu mod through two save slots, which it deletes when it disconnects.
  - Oblivion Remastered: two small text files in the Cheat Menu mod's folder carry the commands; they are deleted when the hub disconnects.
  - Project Zomboid: worlds you play while the hub is connected get the Cheat Menu's small data table in their save.
  - Dragon Age: Origins: the hub writes the Cheat Menu's game script and item table (`cm_cmd.ncs`, `cm_items.gda`, `m2da_base_cm.gda`) into `Documents\BioWare\Dragon Age\packages\core\override` and leaves them there, like the mod does.
  - The Witcher 3: the game keeps its script logging on (as with `-debugscripts`) until you restart it.
- Achievements: most games block them when you cheat, some don't, and the hub leaves that alone, with two exceptions. Fallout: New Vegas would block Steam achievements after console use, and nearly every cheat there runs a console line, so the hub switches that check off (until you restart the game). Europa Universalis IV: the hub's commands also work in Ironman, and it clears the game's "console used" flag after them.
- Problems: each game's folder under `games\` holds a log file, and `x86\` / `x64\bootstrap.log` show whether the module started. Please attach them to a bug report.

## Building

The game modules compile code from my cheat-menu mods, whose sources are not public, and some link against the games' own files. So this repository builds the app and core, not every game module. The ready-made zip on the Releases page has everything.

## License

Copyright (c) 2026 Kandro78. All rights reserved; see [LICENSE.txt](LICENSE.txt). Third-party parts keep their own licenses: [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

If you'd like to support my work: [ko-fi.com/kandro78](https://ko-fi.com/kandro78)
