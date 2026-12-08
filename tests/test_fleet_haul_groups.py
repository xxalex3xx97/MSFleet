"""fleet_stubs.lua haul/AttackState readers+writers, run under lua.exe against a temp MSFleet/dlls dir (never the repo).
Run: python -I tests\\test_fleet_haul_groups.py"""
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
local RG = dofile(SRC .. "role_groups.lua")
local function out(k, v) print(k .. "=" .. tostring(v)) end
fleet.haul_route_save({}, true, 2)
fleet.haul_route_save({}, false, 0)
local _, r2 = fleet.haul_route_load(2); out("rep2", r2)
local _, r0 = fleet.haul_route_load(0); out("rep0", r0)
local _, r7 = fleet.haul_route_load(7); out("rep7", r7)
local g = RG.parse("Haul|route|rid=2;sp=150|5,6\nHaul|route|rid=0;sp=200|7\nClean|any||8\n")
out("groups_ok", fleet.haul_groups_save(g))
out("hs2", fleet.haul_state()["2"])
out("hs9", tostring(fleet.haul_state()["9"]))
local ships = fleet.get_state().ships
local function atk(s) local a = s.atk; if not a then return "nil" end; return a.kind .. "|" .. a.state .. "|" .. a.note .. "|" .. a.detail end
out("a1", atk(ships[1]))
out("a2", atk(ships[2]))
out("a3", atk(ships[3]))
'''

FLEET_SHIPS = "1|Alpha|1|0|0|-|100|100|0|\n2|Beta|1|0|0|-|100|100|0|\n3|Gamma|1|0|0|-|100|100|0|\n"
ATTACK_STATE = "1|A|FIGHT|engaging|Station 1 of 2 under attack\n2|D|IDLE|hold|\n"
HAUL_STATE = "2|1/3|5|5|to dock 5\n"
WANT = {
    "rep2": "true", "rep0": "false", "rep7": "false",
    "groups_ok": "true", "hs2": "to dock 5", "hs9": "nil",
    "a1": "A|FIGHT|engaging|Station 1 of 2 under attack",
    "a2": "D|IDLE|hold|",
    "a3": "nil",
}


def main():
    lua = find_lua()
    assert lua, "lua.exe not found"
    base = tempfile.mkdtemp()
    fails = []
    try:
        # fleet_stubs DATA = SRC/../../MSFleet/dlls/ -> Mods/Scripts layout under base
        scr = os.path.join(base, "Mods", "Scripts")
        dlls = os.path.join(base, "MSFleet", "dlls")
        os.makedirs(scr)
        os.makedirs(dlls)
        for f in os.listdir(SCR):
            if f.endswith(".lua"):
                shutil.copy(os.path.join(SCR, f), scr)
        ucwire.seed(dlls)   # haul route / group config lives in userConfig.json
        for name, text in (("FleetShips.txt", FLEET_SHIPS), ("AttackState.txt", ATTACK_STATE), ("HaulState.txt", HAUL_STATE)):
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

        SEC = {"FleetHaulGroups.txt": "haulGroups", "FleetHaulRoute_2.txt": "haulRoute_2", "FleetHaulRoute.txt": "haulRoute", "FleetHaulRoute_0.txt": "haulRoute_0"}

        def rd(name):   # the legacy name's section in the current save's override
            return ucwire.doc(dlls).get("worlds", {}).get("_default", {}).get(SEC[name])

        if rd("FleetHaulGroups.txt") != "2|150|1|5,6\n0|200|0|7\n":
            fails.append("FleetHaulGroups.txt: %r" % rd("FleetHaulGroups.txt"))
        if rd("FleetHaulRoute_2.txt") is None:
            fails.append("FleetHaulRoute_2.txt not written")
        if rd("FleetHaulRoute.txt") is None:
            fails.append("FleetHaulRoute.txt (rid 0) not written")
        if rd("FleetHaulRoute_0.txt") is not None:
            fails.append("rid 0 must use FleetHaulRoute.txt, not _0")
        if ucwire.legacy(dlls) or any(n.startswith("FleetHaulRoute") for n in os.listdir(dlls)):
            fails.append("legacy config files written: %r" % os.listdir(dlls))
    finally:
        shutil.rmtree(base, ignore_errors=True)
    print("FAIL" if fails else "PASS")
    for f in fails:
        print("  " + f)
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
