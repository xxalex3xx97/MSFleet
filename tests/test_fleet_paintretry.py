"""Paint retry: ui_core check_field returns true only when the widget was found and SetIsChecked ran; fleet_ui paintMine retries on false.
Run: python -I tests\\test_fleet_paintretry.py"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SC = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


DRIVER = r'''
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") else print("ok " .. name) end end
local C = dofile("@CORE@")
C.init({ ok = function(o) return type(o) == "table" end, reading = function() return true end, holdReads = function() end })
local w = { st = nil, SetIsChecked = function(s, v) s.st = v end }
local bad = { SetIsChecked = function() error("boom") end }
eq(C.check_field(function() return nil end, "Chk_X", true), false, "missing widget -> false")
eq(C.check_field(function() return w end, "Chk_X", true), true, "found widget -> true")
eq(w.st, true, "found widget got SetIsChecked(true)")
eq(C.check_field(function() return w end, "Chk_X", false), true, "found widget off -> true")
eq(w.st, false, "off value written")
eq(C.check_field(function() return bad end, "Chk_X", true), false, "SetIsChecked error -> false")
print(fails == 0 and ("LUA PASS " .. n) or ("LUA FAIL " .. fails))
os.exit(fails == 0 and 0 or 1)
'''


def main():
    fails = 0
    fl = open(os.path.join(SC, "fleet_ui.lua"), encoding="utf-8").read()
    want = 'if S.painted[key] ~= v and UI.check_field(fd, "Chk_RlM" .. f.w, v == "1") then S.painted[key] = v end'
    if want in fl:
        print("ok paintMine retries check on missing widget")
    else:
        print("FAIL paintMine check paint marks only on success")
        fails += 1
    lua = find_lua()
    if not lua:
        print("FAIL lua.exe not found")
        return 1
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        body = DRIVER.replace("@CORE@", os.path.join(SC, "ui_core.lua").replace("\\", "/"))
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(body)
        p = subprocess.run([lua, drv], capture_output=True, text=True)
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    bad = [l for l in out if l.startswith("FAIL")]
    fails += len(bad)
    if p.returncode != 0:
        fails += 1
    if fails:
        print("FAIL test_fleet_paintretry (%d failed)" % fails)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
