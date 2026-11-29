"""fleet_stubs.lua miner readers/writers (pool_ships, ship_fuel, pins_load/pins_save) + real_ships wait/run, under lua.exe against a temp MSFleet/dlls dir (never the repo).
Run: python -I tests\\test_fleet_minerdata.py"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


DRIVER = r'''
local SRC = "@SRC@"
local fleet = dofile(SRC .. "fleet_stubs.lua")
local function out(k, v) print(k .. "=" .. tostring(v)) end
local function count(m) local n = 0; for _ in pairs(m) do n = n + 1 end; return n end
local ps = fleet.pool_ships()
out("ps1n", #ps["1"])
out("ps1a", ps["1"][1].ore .. "|" .. ps["1"][1].rate .. "|" .. ps["1"][1].n .. "|" .. ps["1"][1].secs)
out("ps1b", ps["1"][2].rate .. "|" .. ps["1"][2].secs)
out("ps2", ps["2"][1].ore .. "|" .. ps["2"][1].rate .. "|" .. ps["2"][1].secs)
out("ps9", tostring(ps["9"]))
local sf = fleet.ship_fuel()
out("sf1", sf["1"].fuel .. "|" .. sf["1"].warp)
out("sf2", tostring(sf["2"].fuel) .. "|" .. tostring(sf["2"].warp))
out("pins0", count(fleet.pins_load()))
out("save", fleet.pins_save({ ["3"] = { ore = "nickel", once = true }, ["1"] = { ore = "titanium", once = false }, ["10"] = { ore = "copper", once = false } }))
local pl = fleet.pins_load()
out("pins1", count(pl))
out("pin3", pl["3"].ore .. "|" .. tostring(pl["3"].once))
out("pin1", pl["1"].ore .. "|" .. tostring(pl["1"].once))
local ships = fleet.get_state().ships
out("wait1", ships[1].wait)
out("run1", ships[1].run)
out("wait2", tostring(ships[2].wait))
out("run2", tostring(ships[2].run))
'''

FLEET_SHIPS = "1|Alpha|1|0|0|-|100|100|0|\n2|Beta|1|0|0|-|100|100|0|\n"
POOL_SHIPS = "1|titanium|5|84.5|10|1700000000|200\n1|titanium|5|40|0|0|0\n2|nickel|7|30|2|1700000001|\n"
SHIP_FUEL = "1|120|3\n2|-1|-1\n"
NET_SHIPS = "1|unload|5|5||120|\n"
MINING_X = "1|0|3\n"
WANT = {
    "ps1n": "2", "ps1a": "titanium|84.5|10|200", "ps1b": "40|0", "ps2": "nickel|30|0", "ps9": "nil",
    "sf1": "120|3", "sf2": "nil|nil", "pins0": "0", "save": "true", "pins1": "3",
    "pin3": "nickel|true", "pin1": "titanium|false",
    "wait1": "120", "run1": "0", "wait2": "nil", "run2": "nil",
}
PINS_FILE = "1|titanium|0\n3|nickel|1\n10|copper|0\n"


def main():
    lua = find_lua()
    assert lua, "lua.exe not found"
    base = tempfile.mkdtemp()
    fails = []
    try:
        scr = os.path.join(base, "Mods", "Scripts")
        dlls = os.path.join(base, "MSFleet", "dlls")
        os.makedirs(scr)
        os.makedirs(dlls)
        for f in os.listdir(SCR):
            if f.endswith(".lua"):
                shutil.copy(os.path.join(SCR, f), scr)
        for name, text in (("FleetShips.txt", FLEET_SHIPS), ("PoolShips.txt", POOL_SHIPS), ("ShipFuel.txt", SHIP_FUEL),
                           ("NetShips.txt", NET_SHIPS), ("MiningStatusX.txt", MINING_X)):
            with open(os.path.join(dlls, name), "w", encoding="utf-8", newline="\n") as fh:
                fh.write(text)
        drv = os.path.join(base, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(DRIVER.replace("@SRC@", scr.replace("\\", "/") + "/"))
        r = subprocess.run([lua, drv], capture_output=True, text=True, encoding="utf-8", timeout=30)
        if r.returncode:
            fails.append("lua: " + r.stderr.strip())
        got = dict(l.split("=", 1) for l in r.stdout.splitlines() if "=" in l)
        for k, want in WANT.items():
            if got.get(k) != want:
                fails.append("%s: got %r want %r" % (k, got.get(k), want))
        p = os.path.join(dlls, "FleetPoolPins.txt")
        text = open(p, encoding="utf-8").read() if os.path.exists(p) else None
        if text != PINS_FILE:
            fails.append("FleetPoolPins.txt: %r want %r" % (text, PINS_FILE))
    finally:
        shutil.rmtree(base, ignore_errors=True)
    print("FAIL" if fails else "PASS")
    for f in fails:
        print("  " + f)
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
