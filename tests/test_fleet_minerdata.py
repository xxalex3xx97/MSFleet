"""fleet_stubs.lua miner readers/writers (pool_ships, ship_fuel, pins_load/pins_save) + real_ships wait/run, under lua.exe against a temp MSFleet/dlls dir (never the repo).
Run: python -I tests\\test_fleet_minerdata.py"""
import json
import os
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ucwire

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
out("save", fleet.pins_save({ ["3"] = { ore = "nickel", once = true, seq = 5 }, ["1"] = { ore = "titanium", once = false, seq = 0 }, ["10"] = { ore = "copper", once = false } }))
local pl = fleet.pins_load()
out("pins1", count(pl))
out("pin3", pl["3"].ore .. "|" .. tostring(pl["3"].once) .. "|" .. pl["3"].seq)
out("pin1", pl["1"].ore .. "|" .. tostring(pl["1"].once) .. "|" .. pl["1"].seq)
local US = dofile(SRC .. "uc_store.lua"); local UC = US.get(); local pr = {}; for _, r in ipairs(UC.section("poolPins")) do pr[#pr + 1] = r end; pr[#pr + 1] = { sid = 7, ore = "cobalt", once = true }; UC.set_section("poolPins", US.json().array(pr), "world")   -- old 3-field row (seq 0) appended, in the store
local pl2 = fleet.pins_load()
out("pins2", count(pl2))
out("old7", pl2["7"].ore .. "|" .. tostring(pl2["7"].once) .. "|" .. pl2["7"].seq)
out("save2", fleet.pins_save(pl2))   -- rewrite keeps every seq
local ships = fleet.get_state().ships
out("wait1", ships[1].wait)
out("run1", ships[1].run)
out("wait2", tostring(ships[2].wait))
out("run2", tostring(ships[2].run))
local MC = dofile(SRC .. "mine_cfg.lua")
local ucs = dofile(SRC .. "uc_store.lua").get(); ucs.set("ini", "dock_mode", "3", "world"); ucs.set("ini", "dock_mode_nickel", "4", "world")   -- settings live in userConfig.json
out("dm_g", MC.get_dock_mode(MC.read(), nil))
out("dm_n", MC.get_dock_mode(MC.read(), "nickel"))
out("dm_t", MC.get_dock_mode(MC.read(), "titanium"))
MC.cycle_dock_mode(nil)                  -- 3 -> 4
out("dm_g2", MC.get_dock_mode(MC.read(), nil))
MC.cycle_dock_mode("nickel")             -- 4 -> 0 (wrap to Global)
out("dm_n2", MC.get_dock_mode(MC.read(), "nickel"))
MC.cycle_dock_mode("titanium")           -- 0 -> 1
out("dm_t2", MC.get_dock_mode(MC.read(), "titanium"))
MC.cycle_dock_mode(nil); MC.cycle_dock_mode(nil)   -- 4 -> 1 (wrap), 1 -> 2
out("dm_g3", MC.get_dock_mode(MC.read(), nil))
out("dm_names", MC.dock_mode_names[0] .. "|" .. MC.dock_mode_names[1] .. "|" .. MC.dock_mode_names[4])
-- ore docks: titanium has 1 tagged dock (no INI), nickel 2 INI docks (99 unknown -> hidden), misc/refuel/parking never ore cards
local tg = { titanium = { "9" }, nickel = {} }
local gl = { unload_docks_nickel = "7,8,99", unload_docks_titanium = "", unload_docks_misc = "11", refuel_docks = "12", parking_docks = "13" }
local nm = { ["7"] = "[NICKEL] 1 Dock", ["8"] = "[NICKEL] 2 Dock", ["9"] = "[TI] Tagged" }
local od = MC.ore_docks(gl, tg, nm, { ["7"] = true, ["8"] = true, ["9"] = true })
out("od", #od .. "|" .. od[1].label .. "|" .. #od[1].docks .. "|" .. od[2].label .. "|" .. #od[2].docks .. "|" .. od[2].docks[1].name)
local op = MC.dock_pick_opts(od, "nickel")
out("opt", #op .. "|" .. op[1].id .. "|" .. op[2].text .. "|" .. op[3].id)
local opa = MC.dock_pick_opts(od, nil)
out("optall", #opa .. "|" .. opa[2].text)
MC.set_dock_mode("nickel", 2)
out("sm_n", MC.get_dock_mode(MC.read(), "nickel"))
MC.set_dock_mode(nil, 1)
out("sm_g", MC.get_dock_mode(MC.read(), nil))
MC.set_dock_mode("nickel", 0)
out("sm_n0", MC.get_dock_mode(MC.read(), "nickel"))
'''

FLEET_SHIPS = "1|Alpha|1|0|0|-|100|100|0|\n2|Beta|1|0|0|-|100|100|0|\n"
POOL_SHIPS = "1|titanium|5|84.5|10|1700000000|200\n1|titanium|5|40|0|0|0\n2|nickel|7|30|2|1700000001|\n"
SHIP_FUEL = "1|120|3\n2|-1|-1\n"
NET_SHIPS = "1|unload|5|5||120|\n"
MINING_X = "1|0|3\n"
WANT = {
    "ps1n": "2", "ps1a": "titanium|84.5|10|200", "ps1b": "40|0", "ps2": "nickel|30|0", "ps9": "nil",
    "sf1": "120|3", "sf2": "nil|nil", "pins0": "0", "save": "true", "pins1": "3",
    "pin3": "nickel|true|5", "pin1": "titanium|false|0", "pins2": "4", "old7": "cobalt|true|0", "save2": "true",
    "wait1": "120", "run1": "0", "wait2": "nil", "run2": "nil",
    "dm_g": "3", "dm_n": "4", "dm_t": "0", "dm_g2": "4", "dm_n2": "0", "dm_t2": "1", "dm_g3": "2", "dm_names": "Global|Queue|Manual",
    "od": "2|Titanium|1|Nickel|2|[NICKEL] 1 Dock", "opt": "3|auto|[NICKEL] 1 Dock (7)|8", "optall": "4|Titanium: [TI] Tagged (9)",
    "sm_n": "2", "sm_g": "1", "sm_n0": "0",
}
# final file after save2: sid-ascending, 4 fields everywhere (old 3-field row written with seq 0); seq 5 kept on rewrite
PINS_FILE = "1|titanium|0|0\n3|nickel|1|5\n7|cobalt|1|0\n10|copper|0|0\n"
PINS_ROWS = [{"sid": 1, "ore": "titanium", "once": False, "seq": 0}, {"sid": 3, "ore": "nickel", "once": True, "seq": 5}, {"sid": 7, "ore": "cobalt", "once": True, "seq": 0}, {"sid": 10, "ore": "copper", "once": False, "seq": 0}]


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
        ucwire.seed(dlls)
        for f in os.listdir(SCR):
            if f.endswith(".lua"):
                shutil.copy(os.path.join(SCR, f), scr)
        for name, text in (("FleetShips.txt", FLEET_SHIPS), ("PoolShips.txt", POOL_SHIPS), ("ShipFuel.txt", SHIP_FUEL),
                           ("NetShips.txt", NET_SHIPS), ("MiningStatusX.txt", MINING_X)):
            with open(os.path.join(dlls, name), "w", encoding="utf-8", newline="\n") as fh:
                fh.write(text)
        drv = os.path.join(base, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(DRIVER.replace("@SRC@", scr.replace("\\", "/") + "/").replace("@DLLS@", dlls.replace("\\", "/") + "/"))
        r = subprocess.run([lua, drv], capture_output=True, text=True, encoding="utf-8", timeout=30)
        if r.returncode:
            fails.append("lua: " + r.stderr.strip())
        got = dict(l.split("=", 1) for l in r.stdout.splitlines() if "=" in l)
        for k, want in WANT.items():
            if got.get(k) != want:
                fails.append("%s: got %r want %r" % (k, got.get(k), want))
        rows = ucwire.doc(dlls).get("worlds", {}).get("_default", {}).get("poolPins")   # pins are stored in userConfig.json (section poolPins, current save)
        if rows != PINS_ROWS:
            fails.append("userConfig.json poolPins: %r want %r" % (rows, PINS_ROWS))
        if ucwire.legacy(dlls):
            fails.append("legacy config files written: %r" % ucwire.legacy(dlls))
    finally:
        shutil.rmtree(base, ignore_errors=True)
    print("FAIL" if fails else "PASS")
    for f in fails:
        print("  " + f)
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
