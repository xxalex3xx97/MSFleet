"""FleetUI Lua wiring of userConfig.json (slice S3b): the config choke point (legacy name -> section, writes go to the store), the mine_cfg INI mapping,
ship tags/names/role tags/pins/shipcfg round trips through the store, not-ready writes, and: Lua never writes a legacy config file.
Also compares default_ini.lua with mbuc::DEFAULT_INI in mods/MSFleet/mb_ucore.hpp when that header exists (skipped otherwise).
Run: python -I tests\\test_fleet_uc_wire.py"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ucwire  # noqa: E402

SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")
HPP = os.path.join(os.path.dirname(HERE), "mods", "MSFleet", "mb_ucore.hpp")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods", r"F:\MainSequence"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


DRIVER = r'''
local SRC = "@SRC@"
local n, bad = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then bad = bad + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") end end
local US = dofile(SRC .. "uc_store.lua")
local UC = US.init("@UCPATH@", { wait_import = false })
-- section map
eq(US.section_of("FleetRoles.txt"), "roles", "roles"); eq(US.section_of("FleetRoleGroups.txt"), "roleGroups", "roleGroups")
eq(US.section_of("FleetHaulRoute.txt"), "haulRoute", "haulRoute"); eq(US.section_of("FleetHaulRoute_3.txt"), "haulRoute_3", "haulRoute_3")
eq(US.section_of("FleetNames.txt"), "names", "names"); eq(US.section_of("FleetRoleTags.txt"), "roleTags", "roleTags")
eq(US.section_of("MiningCmd.txt"), nil, "export names are not config")
-- choke point: write lands in the store (current save), read gives it back, rdlines-style readers see it
eq(US.read_text("FleetRoles.txt"), "", "empty store reads empty")
eq(US.write_text("FleetRoles.txt", "5|Haul\n"), true, "write_text ok")
eq(US.read_text("FleetRoles.txt"), "5|Haul\n", "read_text back")
eq(US.write_text("MiningCmd.txt", "x"), false, "non-config name refused")
local fleet = dofile(SRC .. "fleet_stubs.lua")
eq(fleet.roles_load()["5"], "Haul", "fleet.roles_load reads the store")
eq(fleet.roles_save({ ["6"] = "Attack" }), true, "fleet.roles_save ok")
eq(US.read_text("FleetRoles.txt"), "6|Attack\n", "fleet.roles_save wrote the store")
eq(fleet.pins_save({ ["3"] = { ore = "nickel", once = true, seq = 2 } }), true, "pins_save ok")
eq(fleet.pins_load()["3"].ore, "nickel", "pins round trip")
-- ship tags / names / role tags
local T = dofile(SRC .. "ship_tags.lua"); T.own["7"] = "titanium"; T.rown["7"] = "MINER"
eq(T.save(true), true, "tags save"); eq(T.rsave(), true, "role tags save")
T.own, T.rown = {}, {}; T.load()
eq(T.own["7"], "titanium", "tags reload"); eq(T.rown["7"], "MINER", "role tags reload")
local N = dofile(SRC .. "ship_numbers.lua"); N.map = { ["9"] = { n = 2, base = "Prospector" } }
eq(N.save(), true, "names save"); N.map = {}; N.load(); eq(N.map["9"] and N.map["9"].base, "Prospector", "names reload")
-- shipcfg doc
local SC = dofile(SRC .. "shipcfg.lua")
local d = SC.read(); SC.set(d, "ship", "4", "fuel.on", true)
eq(SC.write(d), true, "shipcfg write"); eq(SC.get(SC.read(), "ship", "4", "fuel.on"), true, "shipcfg read back")
-- mine_cfg: only changed keys / ship sections reach the store
local MC = dofile(SRC .. "mine_cfg.lua")
local lines, eol = MC.read()
eq(MC.get(lines, nil).max_attempts, "3", "default INI value visible")
MC.patch(lines, nil, { max_attempts = "5" }, { "max_attempts" }); MC.patch(lines, "ship.4", { radius = "9km" }, { "radius" })
eq(MC.write(lines, eol), true, "mine_cfg write")
local l2 = MC.read(); eq(MC.get(l2, nil).max_attempts, "5", "ini key read back"); eq(MC.get(l2, "ship.4").radius, "9km", "ship key read back")
eq(UC.get("ini", "max_attempts"), "5", "stored in section ini"); eq(UC.get("ini", "enabled"), nil, "unchanged keys are not stored")
-- ui text size is global
local D = dofile(SRC .. "danger_cfg.lua"); eq(D.write({ level = 2, miner = 0, haul = 1, clean = 1, escort = 1 }), true, "danger write")
-- not ready store: writes false, reads still answer
US.init("@UCPATH2@", { wait_import = true })
eq(US.write_text("FleetRoles.txt", "1|Haul\n"), false, "not imported: write_text false")
eq(fleet.roles_save({ ["1"] = "Haul" }), false, "not imported: roles_save false")
eq(MC.write(MC.read()), true, "not imported: nothing changed writes nothing")
lines = MC.read(); MC.patch(lines, nil, { max_attempts = "6" }, { "max_attempts" }); eq(MC.write(lines), false, "not imported: mine_cfg write false")
print(bad == 0 and "ok" or "bad"); print("checks " .. n)
'''


def default_ini_cpp():
    if not os.path.exists(HPP):
        return None
    src = open(HPP, encoding="utf-8").read()
    m = re.search(r"DEFAULT_INI =\s*((?:\s*\"(?:[^\"\\]|\\.)*\"\s*)+);", src)
    if not m:
        return None
    parts = re.findall(r"\"((?:[^\"\\]|\\.)*)\"", m.group(1))
    return "".join(parts).encode("utf-8").decode("unicode_escape")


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
        ucwire.seed(dlls)
        drv = os.path.join(base, "drv.lua")
        ucp = ucwire.path(dlls).replace("\\", "/")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(DRIVER.replace("@SRC@", scr.replace("\\", "/") + "/").replace("@UCPATH@", ucp).replace("@UCPATH2@", ucp.replace("userConfig", "notImported")))
        r = subprocess.run([lua, drv], capture_output=True, text=True, encoding="utf-8", timeout=60)
        if r.returncode:
            fails.append("lua: " + r.stderr.strip())
        for line in r.stdout.splitlines():
            if line.startswith("FAIL"):
                fails.append(line)
        if "ok" not in r.stdout.splitlines():
            fails.append("driver did not finish ok: " + r.stdout[-300:])
        if ucwire.legacy(dlls) or any(n.startswith("FleetHaulRoute") for n in os.listdir(dlls)):
            fails.append("legacy config files written into dlls: %r" % os.listdir(dlls))
        leftovers = [n for n in os.listdir(os.path.dirname(ucwire.path(dlls))) if n.endswith(".tmp")]
        if leftovers:
            fails.append("tmp files left: %r" % leftovers)
        w = ucwire.doc(dlls).get("worlds", {}).get("_default", {})
        if w.get("danger", {}).get("miner") != "0":
            fails.append("danger toggle not in the current save's override: %r" % w.get("danger"))
        if "ui" in w:
            fails.append("ui prefs must be global only: %r" % w.get("ui"))
        want = default_ini_cpp()
        have = open(os.path.join(SCR, "default_ini.lua"), encoding="utf-8").read()
        m = re.search(r"\[==\[\r?\n(.*)\]==\]", have, re.S)
        if want is not None and (m is None or m.group(1).replace("\r\n", "\n") != want):
            fails.append("default_ini.lua differs from mbuc::DEFAULT_INI")
    finally:
        shutil.rmtree(base, ignore_errors=True)
    print("FAIL" if fails else "PASS")
    for f in fails:
        print("  " + f)
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
