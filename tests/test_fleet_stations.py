"""stations.txt / StationAnchors.txt legacy import (json state): fleet.station_list() and fleet.stations() read a legacy .txt once into .json, json wins after, .txt kept. Runs under lua.exe on a temp dir (never the repo).
Run: python -I tests\\test_fleet_stations.py"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")

STATIONS_LEGACY = "12|Alpha Dock|2|0|1\n13||0|1|-1\nxx|bad|1|0|0\n"
ANCHORS_LEGACY = "7|Beta Yard|2|500|1,10,20,30|4,5|9\n8|Gamma|0|100|1,1,2,3||0\n"

WANT_STATIONS = ["st=12|Alpha Dock|2|false|1", "st=13|Station 13|0|true|-1"]
WANT_ANCHORS = ["sa=7|Beta Yard|2|500|1,10,20,30|4,5|9", "sa=8|Gamma|0|100|1,1,2,3||nil"]
WANT_JSON = ["stations_json=true", "anchors_json=false", "st_json_wins=12"]   # StationAnchors is LIVE (kLiveOnly): no json on disk

DRIVER = r'''
local fleet = dofile("@SRC@fleet_stubs.lua")
for _, s in ipairs(fleet.station_list()) do
  print("st=" .. s.id .. "|" .. s.name .. "|" .. s.docks .. "|" .. tostring(s.stale) .. "|" .. s.player)
end
for _, s in ipairs(fleet.stations()) do
  print("sa=" .. s.id .. "|" .. s.name .. "|" .. s.docks .. "|" .. s.extent .. "|" .. table.concat(s.at or {}, ",") .. "|" .. table.concat(s.dock_ids, ",") .. "|" .. tostring(s.sector))
end
local function exists(p) local f = io.open(p, "rb"); if f then f:close(); return true end; return false end
print("stations_json=" .. tostring(exists("@DLLS@stations.json")))
print("anchors_json=" .. tostring(exists("@DLLS@StationAnchors.json")))
local f = assert(io.open("@DLLS@stations.txt", "wb")); f:write("99|Zed|0|0|0\n"); f:close()
print("st_json_wins=" .. tostring(fleet.station_list()[1].id))
'''


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT", ""), r"F:\MSDemoMods"):
        for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
            p = os.path.join(root, sub) if root else ""
            if p and os.path.exists(p):
                return p
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


def run():
    lua = find_lua()
    if not lua:
        print("SKIP lua.exe not found")
        return 0
    base = tempfile.mkdtemp(prefix="fleet_stations_")
    fails = []
    try:
        scr = os.path.join(base, "Mods", "Scripts")
        dlls = os.path.join(base, "MSFleet", "dlls")
        os.makedirs(scr)
        os.makedirs(dlls)
        for f in os.listdir(SRC):
            if f.endswith(".lua"):
                shutil.copy(os.path.join(SRC, f), scr)
        with open(os.path.join(dlls, "stations.txt"), "w", encoding="utf-8", newline="\n") as fh:
            fh.write(STATIONS_LEGACY)
        with open(os.path.join(dlls, "StationAnchors.txt"), "w", encoding="utf-8", newline="\n") as fh:
            fh.write(ANCHORS_LEGACY)
        drv = os.path.join(base, "drv.lua")
        dl = dlls.replace("\\", "/") + "/"
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(DRIVER.replace("@SRC@", scr.replace("\\", "/") + "/").replace("@DLLS@", dl))
        r = subprocess.run([lua, drv], capture_output=True, text=True, encoding="utf-8", timeout=30)
        out = [l for l in r.stdout.splitlines() if l]
        if r.returncode:
            fails.append("lua: rc=%s %s" % (r.returncode, r.stderr.strip()))
        st = [l for l in out if l.startswith("st=")]
        sa = [l for l in out if l.startswith("sa=")]
        js = [l for l in out if l.startswith(("stations_json=", "anchors_json=", "st_json_wins="))]
        if st != WANT_STATIONS:
            fails.append("stations.txt import: got %r want %r" % (st, WANT_STATIONS))
        if sa != WANT_ANCHORS:
            fails.append("StationAnchors.txt import: got %r want %r" % (sa, WANT_ANCHORS))
        if js != WANT_JSON:
            fails.append("json state: got %r want %r" % (js, WANT_JSON))
    finally:
        shutil.rmtree(base, ignore_errors=True)
    for f in fails:
        print("FAIL " + f)
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(run())
