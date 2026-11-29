# Changelog

## 0.6.0 (beta)

- Renamed Fleet to **MSFleet**. The mod folder is now `Mods\MSFleet`; the Fleet window (F5) is unchanged.
- Startup recovery: ships with a running loop pick up again after loading a save; auto-start waits for the docks to be known.
- Automatic retry: ships that stopped for a passing reason (for example a failed undock) retry a limited number of times instead of staying stopped.
- Ships never hold a dock that is not a `[PARKING]` dock. Idle ships undock, then park at a parking dock or float.
- Attackers: fixed a docked attacker not sending the refuel/repair command when it is below the flee level.
- Fleet window: opened while the ship list is still loading, it now waits for a stable list before showing rows, and a popup size error is guarded.
- Requires **ShipControl 0.7.1** and **MSCore 0.9.4** (the MSCore manager installs them).
- Packaging: one package installs and removes everything (`Mods\MSFleet`, `Mods\FleetUI`, `Paks\pakchunk103-FleetUI_P.*`). Debug probes are off and not shipped.
