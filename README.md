# MSFleet

[![Buy me a Redbull](https://img.buymeacoffee.com/button-api/?text=Buy%20me%20a%20Redbull&emoji=%E2%98%95&slug=SFidelisFPV&button_colour=5F7FFF&font_colour=ffffff&font_family=Bree&outline_colour=000000&coffee_colour=5F7FFF)](https://www.buymeacoffee.com/SFidelisFPV)

> **BETA.** Ships can be lost. Back up your saves before you use it.

Fleet manager for **Main Sequence** (Steam). Press **F5** in the game to open the **Fleet** window and give your ships a role: Miner, Hauler, Cleaner, Escort, Defender or Attacker. Version **0.10.1**, see [CHANGELOG.md](CHANGELOG.md).

![First start: F5, Miners tab, + Add, Start all, Emergency stop](docs/img/first-start.svg)

The picture is a diagram of the Fleet window, not a screenshot.

Interactive version: https://xxalex3xx97.github.io/MSFleet/ (click the tabs). The same diagram also reacts to clicks when `docs/img/first-start.svg` is opened directly in a browser.

Interactive guide (click the tabs): **https://xxalex3xx97.github.io/MSFleet/**

## Requirements

- Main Sequence (Steam) with UE4SS v4.
- MSCore 0.10.1 or newer and ShipControl 0.7.1 or newer.

The MSCore manager installs all of these for you.

## Install

**With the MSCore manager (recommended).**
1. Close the game.
2. Get `MSCoreManager.exe` from the [MSCore releases](https://github.com/xxalex3xx97/MSCore/releases/latest), run it and click **Install/Repair MSCore**.
3. Click **Add mod...** and enter `xxalex3xx97/MSFleet`.
4. Start the game and press **F5**.

**Manually.** Close the game, copy the `Mods` and `Paks` folders of the release zip into the game folders (`Binaries\Win64\ue4ss\Mods\MSFleet`, `...\Mods\FleetUI`, `Content\Paks\pakchunk103-FleetUI_P.*`). In `Binaries\Win64\ue4ss\Mods\mods.txt` add `MSFleet : 1` and `FleetUI : 1`. Install MSCore and ShipControl too.

## Quick start

1. Press **F5**. The Fleet tab lists all your ships with role, what they are doing now, hull, cargo, Log and Details.
2. Open the **Miners** tab. Under "Add to miners - free ships" click **+ Add** on a ship.
3. Tag your docks (see below), then click **Start all** in the bottom bar.
4. On game or save load every ship starts once by itself (`auto_start_on_load=1` in the `ini` section of `userConfig.json`; `0` turns it off).
5. **Log** next to a ship opens its log. **EMERGENCY STOP**, **Recall to me**, **Stop all** and **Start all** are in the bottom bar.



## Roles

![Roles](docs/img/roles.svg)

- **Miners** mine rocks, unload at the dock tagged for the ore, refuel when needed. Miners tab: Mining jobs (Nickel, Silica, Titanium, with **Rebalance**), Operation (Radius, Mining distance), Warp management (Sector Selector, Warp range). The Sector Selector shows the rocks of the ship's ore in each sector. A miner with no rock in its sector goes to a sector that has rocks; when no sector has its ore it searches again after 60 s.
- **Haulers** follow a route built from Load item, Unload item, Wait, Refuel and Park steps.
- **Cleaners** collect floating ore (ships with a tractor).
- **Escort** ships follow the escorted ship.
- **Defenders** guard a station or an area (ships with a weapon).
- **Attackers** hunt enemies in their hunting area and retreat when their hull falls below the flee hull %.

![Ship lifecycle](docs/img/lifecycle.svg)

If the standalone mining mod (MiningBenchMod) is loaded in the same game, Fleet's Miner role stays off.

## Dock tags

Type tags into the dock name in the game, for example `Station A [TITANIUM]`, or set them on the **Docks** tab.

![Dock tags](docs/img/dock-tags.svg)

Ore tags: `[NICKEL]`, `[TITANIUM]`, `[WATERICE]` and the other ores listed on the Docks tab. `[MISC]`, `[AUTO-FILTER]` (with an ore tag), `[PARKING]`, `[REFUEL]` with `[HYDROGEN]`, `[DEUTERIUM]`, `[WARP]`.

**Ships never hold a dock that is not a `[PARKING]` dock.** Idle ships undock, then park at a parking dock or float. Tag at least one dock `[PARKING]` if you want them to park.

## Settings file

All settings you change in the Fleet window are kept in one file, `Mods\MSFleet\userConfig.json` (next to `config.json`): a global layer plus, per save, only the values you changed for that save. A change in the window applies to the save you are playing; a save without its own value uses the global one. The text size is global. On the first start the old settings files are imported, backed up to `Mods\MSFleet\backup\<date>\` and removed (done by the C++ side). Not verified in the game yet.

## Troubleshooting

- The log is `Binaries\Win64\ue4ss\UE4SS.log`. The Log button next to each ship shows what it is doing and why it stopped.
- To switch the mod off without removing it, set `kill_switch=1` in the `ini` section of `Binaries\Win64\ue4ss\Mods\MSFleet\userConfig.json` (`0` turns it back on).
- A miner that cannot find rocks writes `SEARCH` lines to `UE4SS.log`: one per sector it checks, with `reg=` (rocks in the rock registry) and `loaded=` (rocks loaded around the ship, current sector only). `DISAGREE` marks a mismatch between the two.
- Only for bug reports: set `"debug_probes": true` in `Binaries\Win64\ue4ss\Mods\MSFleet\config.json` to turn on extra logging; set it back to `false` afterwards.
- Compatibility report after a game update: search `COMPAT` in `UE4SS.log`, or open `MiningCompat.txt` in the mod's `logs` folder.

## Removing

Select the mod in the MSCore manager and click **Remove mod**. It removes `Mods\MSFleet`, `Mods\FleetUI` and `Paks\pakchunk103-FleetUI_P.*`; the settings in `dlls` go with it. Manual removal: delete the same three items and the `mods.txt` lines.

## Building (developers)

Needs VS2022 BuildTools and a RE-UE4SS v4 tree (not in this repo). Set `MS_UE4SS_ROOT` to it and `MS_GAME_DIR` (the game's `Windows\MainSequence` folder) for `-Install`.

```powershell
.\build.ps1 -Mod MSFleet
.\tests\run.ps1
.\scripts\package.ps1
```

## License and ownership

PolyForm Noncommercial 1.0.0, see `LICENSE`. No commercial use. It covers our own code only.

**Ownership notice.** All game assets, textures, names, code, binaries and data belong to the game's developer and publisher. This is an unofficial fan mod; no ownership is claimed. Game-derived files in this repo are included only to build the mod (see `docs/ASSETS.md`). They are not covered by the PolyForm Noncommercial license.

## Status

Beta. This mod may become unmaintained: if a game update breaks it, pull requests are welcome.

- All your choices now live in `Mods\MSFleet\userConfig.json` (beside `config.json`), with optional per-save overrides. The old files (`FleetSettings.ini`, `FleetDanger.txt`, `FleetShips.json`, ...) are imported once at the first start, copied to `Mods\MSFleet\backup\<date>\` and removed. The Fleet window is switched over in a later update. New documented keys are no longer appended to your settings: the file only holds what you set, defaults come from the code. If `userConfig.json` cannot be read (locked) or is corrupt and its `.bad` copy fails, nothing is written until it can be read.
- The role tabs show how many ships have their own "avoid dangerous sectors" value, with a Clear button (only on press); the ship window marks the field "(own setting)". The per-ship value still wins over the Danger toggle. Not tested in game.
