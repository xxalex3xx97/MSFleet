# Changelog

## 0.10.1 (not released)

- **Miner search with evidence.** A miner with no rock in range never idles on "nothing in range": it searches again (wipes its skips every 60 s, retries every 60 s). Belt hops go only to sectors where the rock registry shows live rocks of the ore. Log lines `SEARCH sector=.. reg=.. loaded=.. nearest=.. verdict=..` per candidate sector (`DISAGREE` when registry and loaded rocks disagree), `SEARCH wipe`, `SEARCH docked hop`. Status when no sector has the ore lists the sectors checked with their rock counts.
- **Registry sector choice.** A docked miner with no rock in its sector undocks and warps only to a sector with live rocks. Without a usable registry the old static ore list decides.
- **Miners tab rock counts.** The sector selector shows the rocks of the ship's ore per sector (`N rocks`, `64+` for the capped fallback, `? rocks` while the registry is not ready). Exact counts need MSCore 0.10.1 (API 34, `MSCore_rockreg_count`); older MSCore shows capped counts.
- **Refuel trips now consider the drive tank.** The warp refuel trigger counts the drive tank (GetAvailableJumpFuel) on top of the cargo, but only after a warp of that ship was seen to drain it (log line `WARPTANK validated`). Until then the trigger counts cargo only, as before. `FUELCHK` lines carry `getter=` and `cargo=`.
- **Refuel filter follows the fuel amounts.** A changed fuel amount on a refuelling miner re-applies the logistic filter (`FILTERS start` once per change).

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
