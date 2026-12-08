"""fleet_stubs.lua role start/stop (fleet.start / fleet.hold), role file writers (attack_set / defend_set) and fleet.stations(),
under lua.exe against a temp MSFleet/dlls dir (never the repo). MiningCmd.txt writes are captured, not sent.
Run: python -I tests\\test_fleet_roles.py"""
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
local LOG = {}
local real_open = io.open
io.open = function(path, mode)
  if type(path) == "string" and path:match("MiningCmd%.txt$") and mode == "w" then
    return { write = function(self, s) LOG[#LOG + 1] = s:match("^%d+|(.-)\n") end, close = function() end }
  end
  return real_open(path, mode)
end
ExecuteWithDelay = function(ms, fn) fn() end
local fleet = dofile(SRC .. "fleet_stubs.lua")
local function out(k, v) print(k .. "=" .. tostring(v)) end
local function flush(k)
  table.sort(LOG)
  out(k, table.concat(LOG, ";"))
  LOG = {}
end
local ids = { "1", "2", "3", "4", "5", "6" }
fleet.start(ids)
flush("start")
fleet.hold(ids)
flush("hold")
fleet.attack_set({ "7" }, { search = "current", warp = 1 })
flush("attack_cmds")
fleet.defend_set({ "8" }, { anchor = "station:12", loiter = "circle", lkm = 2 })
flush("defend_cmds")
local st = fleet.stations()
out("nst", #st)
out("st1", st[1].id .. "|" .. st[1].name .. "|" .. st[1].docks .. "|" .. st[1].extent .. "|" .. table.concat(st[1].at, ","))
out("sec1", st[1].sector)
out("sec2", st[2].sector)
'''

ROLES = "2|Haul\n3|Attack\n4|Clean\n6|Defend\n"
ESCORT = "5\n"
STATIONS = "12|Alpha Base|3|1200|1,0,0,0|5,6|7\n13|Beta|2|900|1,0,0,0|5\nxx|Bad Row|1|5|\n"   # 12 = 7 cols (sector 7), 13 = 6 cols (sector nil)
START = ["1|do:mine_start", "2|escort_on", "3|escort_on", "4|clean_on", "5|escort_on", "6|escort_on"]
HOLD = ["1|mine_stop", "2|stop_all", "3|stop_all", "4|stop_all", "5|stop_all", "6|stop_all"]
WANT = {
    "start": ";".join(sorted(START)),
    "hold": ";".join(sorted(HOLD)),
    "attack_cmds": "7|escort_on",
    "defend_cmds": "8|escort_on",
    "nst": "2",
    "st1": "12|Alpha Base|3|1200|1,0,0,0",
    "sec1": "7",
    "sec2": "nil",
}
ATTACK_ROW = "7|current|30|closest|30|hold|1|0|return|1|0|0|0\n"
DEFEND_ROW = "8|station:12|15|25|30|closest|0|circle|2|0\n"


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
        ucwire.seed(dlls, {"roles": ROLES, "escort": ESCORT})   # roles/escort live in userConfig.json (sections roles, escort)
        with open(os.path.join(dlls, "StationAnchors.txt"), "w", encoding="utf-8", newline="\n") as fh:
            fh.write(STATIONS)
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
        for sec, want in (("attack", ATTACK_ROW), ("defend", DEFEND_ROW)):   # written into the store, current save
            text = ucwire.doc(dlls).get("worlds", {}).get("_default", {}).get(sec)
            if text != want:
                fails.append("section %s: %r want %r" % (sec, text, want))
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
