"""Per-ship settings widget names: every name shipset_model.lua implies exists in the WBP manifest; widget literals in shipset_ui.lua / shipset_model.lua too.
Run: python -I tests\\test_fleet_shipset_names.py"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")
MAN = os.path.join(HERE, "data", "ship_settings_widgets.txt")   # names still built in the main WBP: Btn_FlSettings + cog checks
WMAN = os.path.join(HERE, "data", "ship_win_widgets.txt")   # the own window WBP_FleetShipSettings (field rows come from the model)
EXTRA = {"Pnl_Settings", "Bdr_FlActionBar"}   # existing widgets (not part of the new manifest)
LIT = re.compile(r'"((?:Row|Txt|Edt|Chk|Sel|Btn|Pnl|Img|Sb|Col|Bdr)_\w+)"(?!\s*\.\.)')   # complete literals; "Btn_Ss" .. x prefixes skipped


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


BODY = r'''
local SC = dofile("@SRC@shipcfg.lua")
local ores = {}
for _, i in ipairs({ "titanium", "nickel", "cobalt", "iridium", "waterice", "silica", "graphite", "lonsdaleite", "strangematter" }) do ores[#ores + 1] = { id = i, text = i, item = "ITEM_" .. i } end
local M = dofile("@SRC@shipset_model.lua")(SC, { ores = ores })
for _, n in ipairs(M.all_names()) do print("NAME " .. n) end
'''


def main():
    lua = find_lua()
    if not lua:
        print("FAIL lua.exe not found")
        return 1
    with open(MAN, encoding="utf-8") as fh:
        man = {l.split("\t")[0].strip() for l in fh if l.strip()}
    with open(WMAN, encoding="utf-8") as fh:
        wman = {l.split("\t")[0].strip() for l in fh if l.strip()}
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(BODY.replace("@SRC@", SCR.replace("\\", "/") + "/"))
        p = subprocess.run([lua, drv], capture_output=True, text=True)
    if p.returncode != 0:
        print("FAIL lua rc %d: %s" % (p.returncode, p.stderr.strip()))
        return 1
    names = [l[5:] for l in p.stdout.splitlines() if l.startswith("NAME ")]
    fails = 0
    print("info all_names %d, manifest %d, window manifest %d" % (len(names), len(man), len(wman)))
    if len(names) != len(set(names)):
        print("FAIL duplicate names: %s" % sorted({n for n in names if names.count(n) > 1}))
        fails += 1
    for n in names:
        if n not in man and n not in wman:
            print("FAIL model name not in manifest: " + n)
            fails += 1
        if n not in man and not n.startswith(("Btn_", "Chk_", "Row_St", "Txt_SsAuto")) and n not in wman:
            print("FAIL field name not in ship_win_widgets: " + n)
            fails += 1
    for n in sorted(man - set(names)):
        print("FAIL manifest name not covered by model: " + n)
        fails += 1
    for fn in ("shipset_ui.lua", "shipset_model.lua", "ship_win.lua"):
        path = os.path.join(SCR, fn)
        if not os.path.exists(path):
            print("info %s not present, skipped" % fn)
            continue
        with open(path, encoding="utf-8") as fh:
            lits = set(LIT.findall(fh.read()))
        for n in sorted(lits):
            if n not in man and n not in wman and n not in EXTRA:
                print("FAIL %s literal not in manifest: %s" % (fn, n))
                fails += 1
        print("info %s literals checked: %d" % (fn, len(lits)))
    if fails:
        print("FAIL test_fleet_shipset_names (%d)" % fails)
        return 1
    print("ok shipset names")
    return 0


if __name__ == "__main__":
    sys.exit(main())
