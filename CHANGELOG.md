# Changelog

## 0.10.3 (2026-12-16)

- **Fixed: the F5 window lagged badly in big worlds (not tested in the game yet).** With a ship selected, every repaint looked up the local player controller with `FindAllOf`, a scan of every game object (seconds in a save with ~300k rocks). The controller is now cached and only looked up again when it is gone.

## 0.10.2 (2026-12-08)

- **Fixed: FleetUI saved your per-save settings under `_default` instead of the loaded save, so the engine never saw them (not tested in the game yet).** FleetUI loads MSCore with `require`, not as a global, so the store never found the world key and fell back to `_default` for good (live: the Danger OFF flip was written under `worlds._default`). The store now also looks at the loaded MSCore module and keeps looking until it appears. Values already stored under `_default` are not moved automatically.

- **Fixed: the empty-box self-heal no longer rewrites an empty value onto an empty box (not tested in the game yet).** The live log named the box: `Edt_RlMRadius` is empty by default, and the heal "restored" that empty text on every poll, closing the read gate each time. The heal now skips boxes whose previous value is empty, so the Miners checkboxes (Danger "Avoid dangerous sectors", fuel boxes) are read again.

- **Fixed: the Miners page never read its checkboxes (Danger "Avoid dangerous sectors", fuel boxes) while a mining edit box read empty (not tested in the game yet).** The self-heal that puts the previous value back into an empty edit box ran on every poll, and each rewrite closes the window read gate for 0.6 s, so the gate never opened and no checkbox change was seen. The rewrite now runs at most once per 2 s per box and logs `edit box reads empty, restoring <name>` the first time, so the box that reads empty is named in the log.

- **Changed: the `danger poll starved` log line now also names who last closed the read gate (`lastHold=<file:line> <- <caller>` and `holds=<count>`; diagnostics only, no behaviour change; not tested in the game yet).** Used to find what keeps the Miners page from reading its checkboxes.
- **Changed: the Danger checkbox poll now logs what it sees (diagnostics only, no behaviour change; not tested in the game yet).** New FleetUI log lines: `poll <role> page=.. rlRole=.. reading=.. found=.. chk=.. cfg=..` (when the values change, else at most every 10 s), `danger flip <role> <old>-><new> write=<ok>`, `danger poll starved <role>` (once, when reads stay closed for more than 5 s) and `danger write refused: ...` (store refused the write).

- **Fixed: Danger checkbox changes were not seen when the Miner page tree exceeded the walk cap (not tested in the game yet).** The page widget index now walks breadth-first with a larger cap (24000 nodes), so the Danger box and its per-ship line / Clear button are always found. New log lines: `walk: <page> <n> nodes (CAP HIT) missing <names>` when the cap is still hit, `danger check unreadable <role>` (once per role) and `danger write failed`.

- **Per-ship danger overrides are shown (not tested in the game yet).** The Miners, Hauler, Cleaner and Escort tabs show "N ships have their own setting" (ships of that role with their own "avoid dangerous sectors" value) and a Clear button; both are hidden when there are none. Clear removes only that per-ship value, only when pressed, in the current save's override. The ship window labels the field "(own setting)". Precedence is unchanged (the per-ship value still beats the Danger toggle). The line needs the regenerated FleetUI pak.

- **FleetUI reads and writes `userConfig.json` (S3b; nothing tested in the game yet).** Every setting the Fleet window keeps now lives in `Mods\MSFleet\userConfig.json`, never in the old files: the settings (`FleetSettings.ini` keys and per-ship INI sections), Danger, per-ship overrides (`FleetShips.json`), roles, role groups, escort / attack / defend / clean setup, haul routes and groups, ship tags and role tags, ship names, pool pins and the text size. A change made in the Fleet window (Settings, Danger, per-ship windows, groups, routes) is saved as an override of the CURRENT save; a save without its own value uses the global one. Text size is always global. Pool assignment and pool statistics are unchanged (still engine files). If the file cannot be written yet (the old-file import has not finished, or the save is not known yet) the window shows "Could not write userConfig.json" and the box is repainted from the stored value. A change written by the engine side is picked up within 2 seconds and the window repaints. The Danger toggle writes the same store the engine re-reads every 2 seconds. One shared store object (`uc_store.lua`) with one choke point for the old file names (`read_text` / `write_text`); `default_ini.lua` is a copy of the C++ default settings text. Docs: README, guide, DevReference.
- **userConfig.json wired into the C++ engine.** The engine now reads every user choice from `Mods\MSFleet\userConfig.json` (settings, danger, per-ship overrides, escort / attack / defend / clean / haul lines, tags, pool pins, Fleet miner list) with per-save overrides keyed by the MSCore world key (MSCore API 35; without it the key is `_default`). At the first start the old files (`FleetSettings.ini`, `MiningBench.ini`, `FleetDanger.txt`, `FleetUiPrefs.txt`, `FleetShips.json`, `FleetRoles`/`RoleGroups`/`Escort`/`Attack`/`Defend`/`Clean`/`HaulGroups`/`HaulRoute*`/`RoleTags`/`Names` `.txt`, `FleetTags.json`, `FleetPoolPins.json`, `MiningShipsExtra.json`, with their `.bak`/`.tmp`; an old `FleetTags.txt` / `FleetPoolPins.txt` is converted with the old parsers when its `.json` is absent) are imported, copied to `Mods\MSFleet\backup\<date>\` and removed; the `imported` marker is always written. An unreadable old JSON, or an unreadable `userConfig.json` (locked, or corrupt with a failed `.bad` copy), aborts the import (originals kept, one log line names the blocking file at every start, retried each start); while `userConfig.json` is unreadable nothing is written and the last good values stay. Writes for a save are refused when the world key changed since the last poll. New documented settings keys are no longer appended to the user's ini section (the old add-missing-keys step is gone; defaults come from the code). The danger settings are re-read every 2 s and log `DANGER cfg ...` when a value changes. Learned pool data (`PoolAssign.json`, `PoolStats.json`), logs, exports and caches stay as files. The Fleet window (FleetUI) writes the same file, so engine and window always agree.
- **userConfig.json Lua store (internal, not wired yet).** New `user_config.lua` + `ucjson.lua` in FleetUI: the Lua side of the single settings file (same format and rules as the C++ core: per-save override, read-modify-write, atomic write, corrupt-file `.bad` copy, read-only for newer versions). Nothing uses it yet and no setting changes.

- **userConfig.json core (internal, not wired yet).** New pure C++ code for the single settings file `userConfig.json`: a JSON codec (`mb_json.hpp`) and the store (`mb_ucore.hpp`: load, per-save override resolve, read-modify-write, atomic write, schema version, corrupt-file `.bad` copy, `_new` rename, legacy-file importer, INI text builder). Nothing reads or writes the file yet and no setting changes; the engine and UI wiring follow in later slices. The default `FleetSettings.ini` text moved into one constant (same text, same behaviour).

- **Miner in a dangerous sector.** When every other sector is dangerous or excluded and the miner's own sector is dangerous, the miner now goes home to its dock instead of waiting in the dangerous sector. It does not go home when it is already flying or waiting home, or docked. A miner whose own sector is safe still waits as before.

## 0.10.1 (2026-12-08)

- **Miner search.** A miner with no rock in its sector searches again: its skips are wiped every 60 s and the search retries every 60 s. No sector with the ore no longer halts a miner.
- **Registry sector choice.** A miner leaves its sector only for a sector with live rocks of its ore, read from the rock registry. Without a usable registry the old static ore list decides. A docked miner with no rock in its sector undocks and warps to such a sector.
- **Search log lines.** `SEARCH sector=<id> '<name>' ore=<item> reg=<n> loaded=<n|-> nearest=<m|-> verdict=<...>` once per sector considered (again only when it changes), with ` DISAGREE` when registry and loaded rocks differ. Also `SEARCH wipe` and `SEARCH docked hop`.
- **No-ore status.** When no sector has the ore the status reads `Idle: no ore (rocks: <name> <id> <count>, ...)` and the search runs again after 60 s.
- **Miners tab rock counts.** In the Sector Selector each ore with rocks in a sector shows its icon with the rock count to the right (up to 9 ores, two lines when more than 5). The ship's ore comes first, in amber; the rest by count. `64+` marks the capped fallback, `?` means the registry is not ready, `no rocks` marks an empty sector. Stations sit on their own line. Needs the updated FleetUI pak; an older pak shows the icons only.
- **Fuel counts what the ship holds.** The refuel check, the refuel wait and the Miners tab count warp fuel in the warp drive plus warp fuel in cargo, so a full drive no longer sends a ship to refuel. `FUELCHK` lines carry `drive=` (the total), `tank=` (the drive) and `cargo=`.
- **Refuel filter follows the amounts.** A changed fuel amount on a miner that is refuelling re-applies its filter rows while it is docked.
- **Requires MSCore 0.10.1.**

## 0.10.0 (2026-12-08)

- **Switches in config.json.** Every switch lives in `Mods\MSFleet\config.json`. The old marker `.txt` files are imported once, then deleted after the write is verified. Downgrading to 0.9.x loses these switches.
- **State in .json files.** Ship state and dock data are `.json` files. Old `.txt` state is imported once, then deleted. Downgrading to 0.9.x loses this data.
- **Logs folder.** Logs go to `Mods\MSFleet\logs`. Telemetry stays in memory; no loose `.txt` files in `dlls`.
- **Armed jump target cleared.** A ship Fleet runs a dock job on, whose game jump target stays armed (frozen throttle, no dock move), now gets the target cancelled through MSCore jump_cancel (MSCore API 32, optional; older MSCore: logged `DOCK jump-target cancel failed`, nothing else). Done at the dock stall, when a Fleet warp run is cancelled or times out, and when the dock job is cancelled. Never for a ship you pilot or warp by hand, a ship with a Fleet warp run active, or a jump that is charging. Log line `DOCK jump-target cancelled ship=..`.
- **Fixed: zero-fuel ship.** A ship with no fuel is flown by hand to its dock: manual flight starts beyond 25 m and stops 15 m from the dock.
- **Fixed: refuel dock with some fuels.** A ship at a refuel dock that serves only some fuels (e.g. a warp-only dock) leaves when those are full and no longer waits for a fuel the dock does not serve.
- **Ghost-dock heal.** The ghost-dock heal runs at job start, on ledger mismatch and on dock retry (MSCore API 31, optional).
- **Removed docks.** Removed docks drop out of the dock lists (MSCore API 30, optional).
- **Waiting ships float.** Ships waiting for a busy dock (refuel, return and retreat queue) float at a float point instead of hovering at the dock. A ship that undocks with no parking dock floats at the dock float point.
- **Known limit.** A ship that loads attached to a station (sim parent) cannot dock.
- **Requires MSCore 0.10.0.**

## 0.9.6 (2026-12-04)

- **Fixed: picked dock.** A ship sent to a specific (picked) dock no longer fails with "no ore lists this dock".

## 0.9.5 (2026-12-04)

- **Attackers need a group.** Attackers, escorts, defenders, haulers and cleaners do not start until they are in a group. Start is refused with a message.
- **Attacker warps.** A new attacker warps instead of flying after undock. The game autopilot no longer blocks warp.
- **Recall on foot.** Recall works when you are on foot.
- **Group header count.** The group header count matches the listed ships.
- **Repair at refuel.** Repair at refuel works for every ship, not only attackers.
- **Two-dock refuel.** Refuel with warp and deuterium at separate stations goes to the next fuel's dock instead of stalling.
- **Dock-idle fixes.** Ghost dock clear, stale holder release, leftover <=10% keeps mining, max 2 miners per ore row. Removed docks no longer linger once MSCore exposes dock_listed (MSCore API 30, optional; no filter until then).

## 0.9.4 (2026-12-03)

- **Fixed: low-fuel group.** A low-fuel group with a fuel the ship holds 0 of is now refuelled (fuel_group_low).
- **Fixed: repair at refuel dock.** Repair no longer waits for refuel to finish. Adds a `[FLEET] repair decision` diagnostic log line.
- **Fixed: Settings tabs.** Global Settings tab chips shortened so the row fits the modal.

## 0.9.3

- **Pool ore beats leftover INI items.** A ship with a leftover per-ship `items=` key in FleetSettings.ini now takes its Fleet pool ore. Fixes waterice miners mining silica.

## 0.9.2

- **Fuel column.** The Miners tab Fuel/Warp column counts hydrogen plus deuterium. Shows "-" only when both are unreadable.
- **No crawl handling.** Fleet no longer shows crawling status or ETA, caps ship speed, or reroutes when the warp read is 0. The game handles it.

## 0.9.1

- **Row cog fix.** The ship row paint called an undefined function for the cog tooltip. Fixed.
- **Requires MSCore 0.9.8.**

## 0.9.0

- **Dock modes.** Each miner ore has a dock mode: Queue, Rotation, Least supplied or Manual. The Miners tab lists every ore with its docks, and the Docks button picks one manual dock per ship.
- **Instant ore switch.** Changing a miner's ore unloads first, then starts the new ore, without waiting for the trip to end.
- **Jolly miner.** A wildcard miner that rotates across all ores at each dock turn, and donates to the ore that needs it most.
- **Forced + / - and Rebalance.** The + and - buttons on the Miners tab apply at once with feedback on the ship; Rebalance always redistributes the miners.
- **Ship settings cog.** Every ship row (Fleet tab and every role tab) has a cog that opens that ship's settings. The Select button is gone.
- **Settings windows load at start.** Ship settings and dev settings are built when the world starts, so the cog works without closing and reopening the Fleet window first.
- **Ship name tags.** Ship names show role and ore tags ("Name N [ROLE] [ORE]"). Turn them off in settings or with `tags_off.txt`.
- **Fuel boxes.** Docks > General fuel boxes save at once and keep their state. Dock tags only route ships; they never switch fuel on.
- **Truncated text.** Shortened names and roles show the full text on hover.

## 0.8.0

- **Per-ship settings.** Each ship has its own settings. Select one or more ships and press **Settings** in the Fleet window. The settings window has one category page at a time, and a dot marks each value that differs from its group or role default. Several selected ships with different values show "Mixed".
- **Per-ship role options.** Every role option can be set per ship: miner ores, cleaner kinds, movement, combat, attack and defend, haul, escort flee, sector danger, refuel and park docks, and thruster fuel choice. A value left unset keeps the group or INI value.
- **Auto start per ship.** Each ship can override the auto-start checks on the settings cog (on, off or inherit). All roles start on load; Cleaner, Escort and Hauler also start when the role is set.
- Miners say "No allowed ore" when a ship has no ore it may mine.
- Fleet no longer writes ore tags into ship names.

## 0.7.0

- **Sector danger.** The Attackers tab has a new Sectors list: estimated enemy ships per sector, a danger level (None, Low, Medium, High) and how old the estimate is. Estimates come from fleet scans (every 10 s per system that holds a fleet ship); a sector nobody scanned shows "?".
- **Scan button.** Each sector row has a Scan button that loads the sector, counts its enemies and unloads it again, without sending a ship.
- **Avoid dangerous sectors.** Miners, haulers, cleaners and escorts each have an "Avoid dangerous sectors" checkbox (on by default) and a shared "Avoid at" level (Low, Medium or High, default Medium). A ship skips a sector at or above that level, shows "avoiding danger" and resumes when it drops. A ship already inside a dangerous sector is not pulled out, and unscanned sectors are never avoided.
- **One sector selector for every role.** Miner, hauler, cleaner, escort, attacker and defender target pickers now share one modal: distance, risk, ores (miners) and your own stations in each sector. The old separate pickers are gone.
- **Fleet window.** Fixed 1400 x 750 window size that no longer changes with the text size; the text size setting only scales the text. List cells are clipped and long Name, Role and Doing text is shortened, so columns no longer overlap at 80, 100 or 150 percent text. The settings cog no longer has the repair-after-refuel checkbox (the Docks tab one stays).
- **Attackers.** Fixed attackers returning home while enemies were still in the sector (a hold-less empty scan counted as "sector clear"); they now sweep the sector first and only return when it is clear. Fixed a docked attacker being undocked again while returning to a dock.
- Attackers no longer say "enemies export missing" when the MSCore combat module is on by default. Requires **MSCore 0.9.7** (combat is on without a `combat_on.txt`).
- Idle text is clearer: "combat module is disabled" when the MSCore combat module is off, and "MSCore too old or enemies export missing - update MSCore" when MSCore is older than the combat module.
- New default settings tuned from the maintainer's config: flee range 2 km, flee resume 60 s, escort band 50 m, fight range 50-300 m, bullet speed 138 m/s, fire gate 2 degrees, station finish 50 percent, and related escort values. Saved settings move to the new defaults where they still held the old defaults; values you changed are kept.

## 0.6.0 (beta)

- Renamed Fleet to **MSFleet**. The mod folder is now `Mods\MSFleet`; the Fleet window (F5) is unchanged.
- Startup recovery: ships with a running loop pick up again after loading a save; auto-start waits for the docks to be known.
- Automatic retry: ships that stopped for a passing reason (for example a failed undock) retry a limited number of times instead of staying stopped.
- Ships never hold a dock that is not a `[PARKING]` dock. Idle ships undock, then park at a parking dock or float.
- Attackers: fixed a docked attacker not sending the refuel/repair command when it is below the flee level.
- Fleet window: opened while the ship list is still loading, it now waits for a stable list before showing rows, and a popup size error is guarded.
- Requires **ShipControl 0.7.1** and **MSCore 0.9.4** (the MSCore manager installs them).
- Packaging: one package installs and removes everything (`Mods\MSFleet`, `Mods\FleetUI`, `Paks\pakchunk103-FleetUI_P.*`). Debug probes are off and not shipped.
