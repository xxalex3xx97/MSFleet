"""Miners tab checks: every widget name miners_tab.lua MT.NAMES uses exists in the pak builders (add_role_pages.py / add_fleet_window.py),
and fleet_ui.lua wires the tab (dofile, bind, repaint). Entries with %d are pooled rows (pak builds them as 'Name_%d' % i).
Run: python -I tests\\test_fleet_miners_ui.py"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCR = os.path.join(ROOT, "mods", "FleetUI", "Scripts")
MT = os.path.join(SCR, "miners_tab.lua")
FLEET = os.path.join(SCR, "fleet_ui.lua")
PY_FILES = [os.path.join(ROOT, "ue", "MiningUnitUI", "scripts", n) for n in ("add_role_pages.py", "add_fleet_window.py")]
FAILS = []


def read(p):
    with open(p, encoding="utf-8") as f:
        return f.read()


def main():
    lua = read(MT)
    m = re.search(r"MT\.NAMES = \{(.*?)\}", lua, re.S)
    names = re.findall(r'"([A-Za-z_][\w%]*)"', m.group(1)) if m else []
    if not names:
        FAILS.append("MT.NAMES not found in miners_tab.lua")
    py = "\n".join(read(p) for p in PY_FILES)
    missing = []
    for n in names:
        if "%d" in n:
            if ("'%s'" % n) in py or ('"%s"' % n) in py:
                continue
        elif ("'%s'" % n) in py or ('"%s"' % n) in py:
            continue
        # footer(w, pre, ...) builds 'Btn_%sStartAll' % pre: Btn_RlStartAll = Rl + StartAll
        mm = re.match(r"^Btn_(\w+)StartAll$", n)
        if mm and "'Btn_%sStartAll'" in py and mm.group(1) == "Rl":
            continue
        missing.append(n)
    print("info miners names: %d in MT.NAMES, %d missing" % (len(names), len(missing)))
    if missing:
        FAILS.append("MT.NAMES not in add_role_pages.py / add_fleet_window.py: " + ", ".join(missing))

    fl = read(FLEET)
    for needle, what in (('UI.MT = dofile(SRC .. "miners_tab.lua")', "dofile of miners_tab.lua in M.bind"),
                         ("UI.MT.bind()", "UI.MT.bind() call"),
                         ("UI.MT.repaint(ships)", "UI.MT.repaint(ships) in repaintBody")):
        if needle not in fl:
            FAILS.append("fleet_ui.lua missing " + what)
    if "return MT" not in lua:
        FAILS.append("miners_tab.lua does not return MT")


if __name__ == "__main__":
    main()
    if FAILS:
        for f in FAILS:
            print("FAIL", f)
        sys.exit(1)
    print("PASS test_fleet_miners_ui")
