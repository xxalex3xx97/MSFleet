"""Shared helper for the Lua FleetUI tests: the settings live in userConfig.json (beside the dlls dir), not in legacy files.
seed() writes that file (with the 'imported' marker the C++ importer always writes, so the Lua store is ready); read() returns the effective text of a section
(current save _default, else global) the way the Lua store resolves it; legacy() lists legacy config names present in the dlls dir (must stay empty)."""
import json
import os

LEGACY = ("FleetSettings.ini", "FleetDanger.txt", "FleetUiPrefs.txt", "FleetShips.json", "FleetRoles.txt", "FleetRoleGroups.txt", "FleetEscort.txt",
          "FleetAttack.txt", "FleetDefend.txt", "FleetClean.txt", "FleetHaulGroups.txt", "FleetHaulRoute.txt", "FleetRoleTags.txt", "FleetNames.txt",
          "FleetTags.json", "FleetPoolPins.json", "MiningShipsExtra.json")


def path(dlls):
    return os.path.join(os.path.dirname(os.path.normpath(dlls)), "userConfig.json")


def seed(dlls, sections=None, world=None):
    """sections = {name: value} global layer, world = {name: value} for the key _default"""
    doc = {"version": 1, "global": sections or {}, "worlds": {"_default": world} if world else {}, "imported": {"at": "test"}}
    os.makedirs(os.path.dirname(path(dlls)), exist_ok=True)
    with open(path(dlls), "w", encoding="utf-8", newline="\n") as fh:
        json.dump(doc, fh, indent=2)


def doc(dlls):
    p = path(dlls)
    if not os.path.exists(p):
        return {"global": {}, "worlds": {}}
    with open(p, encoding="utf-8") as fh:
        return json.load(fh)


def read(dlls, sec, default=None):
    d = doc(dlls)
    w = d.get("worlds", {}).get("_default", {})
    if sec in w:
        return w[sec]
    return d.get("global", {}).get(sec, default)


def legacy(dlls):
    return [n for n in LEGACY if os.path.exists(os.path.join(dlls, n))]
