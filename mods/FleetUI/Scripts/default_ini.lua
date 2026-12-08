-- default_ini.lua: the default settings text = COPY of mbuc::DEFAULT_INI in mods/MSFleet/mb_ucore.hpp (base layer of UC.ini_text). Keep both identical (tests/test_fleet_uc_wire.py compares them when the header is present).
return [==[
# MiningBench.ini - set your own values. Lines starting with # are comments.
# enabled: 1 = mod active, 0 = off
enabled=1
# resource: item name (object name or display name) or numeric item id to mine
resource=
# amount: ore amount to mine on this row (ore gained); 0 = unlimited (mine until cargo full)
amount=0
# dock_id: numeric dock ID (see docks.txt / Mining tab) OR the dock's in-game name (case-insensitive exact match first, then contains; must match exactly one dock)
dock_id=0
# dock_name_filter: optional. If non-empty, the dock whose in-game name equals (else contains) this text is used and dock_id is ignored
dock_name_filter=
# range_raw: raw PNum Value passed to MiningBeacon::SetRange once per dock (scale unknown, see 'Range raw' log lines). 0 = leave unchanged
range_raw=0
# max_radius: legacy, ignored (kept so old INIs parse)
max_radius=50km
# radius: mining radius, e.g. 5km, 2500m or plain meters; replaces range_raw when set. UNCALIBRATED scale
radius=
# per-ship overrides: add sections [ship.<id>] at the END of the file with keys enabled, repeat, resource, amount, items, dock_id, dock_name_filter, radius, idle_seconds; missing key = global value
# items: per-ship ordered queue ITEM_Cobalt:500,ITEM_Graphite:500; replaces resource/amount
# idle_seconds: mining loop idle limit: go home after this many idle seconds (no rock in range / no ore gained); refuel stall halt after wait_seconds. 0 = off
idle_seconds=0
# log_interval_seconds: how often the ship scan / discovery runs
log_interval_seconds=10
# order_retry_seconds: min seconds between order attempts per ship
order_retry_seconds=30
# max_attempts: max order attempts per ship per game session
max_attempts=3
# repeat: 1 = after unloading undock and mine again, 0 = stop and wait (per-ship key allowed). Not acted on yet in M3a
repeat=0
# record: no effect since 0.0.1 (recorder removed)
record=0
# record_interval_seconds: seconds between recorder lines (global only)
record_interval_seconds=2
# flee_on_target: 1 = a ship targeted by a hostile (2 samples in a row) or in combat flees to a dock like after a hull hit (global only)
flee_on_target=1
# path_clearance_m: clear-path check, metres kept from a rock beyond its block radius (0-100, global only)
path_clearance_m=4
# bubble_clearance_m: bubble reflex, metres beyond ship radius + rock block radius (0-100, global only)
bubble_clearance_m=6
# flee_target_range_km: a hostile targeter farther than this many km does not trigger the flee (1-100, global only)
flee_target_range_km=5
# flee_resume: 1 = a pool miner that fled and docked resumes mining once its hull is back to 80% and it was calm, 0 = stays stopped (global only)
flee_resume=1
# flee_resume_calm_s: seconds without a hostile sign before the flee resume (1-3600, global only)
flee_resume_calm_s=120
# low_power_return: 1 = a ship in low power for 10 s while flying or mining goes to dock to refuel like fuel low, 0 = off (global only)
low_power_return=1
# reactor_auto_input: 1 = reactors of active mining ships get bAutoInputFuel on (at task start and every 60 s), 0 = off (global only)
reactor_auto_input=1
# refuel_dock_id: numeric dock id OR in-game dock name of the refuel dock (empty = none; per-ship key allowed)
refuel_dock_id=
]==]
