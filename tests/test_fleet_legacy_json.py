"""Legacy .txt -> .json import for MiningPinned (runs the real fleet.pinned body from fleet_stubs.lua under lua.exe on a temp dir, never the repo),
plus source checks for DockPos (C++, needs UE so it is checked by text only). Run: python -I tests\\test_fleet_legacy_json.py"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SCRIPTS = os.path.join(ROOT, "mods", "FleetUI", "Scripts")
SRC_LUA = os.path.join(SCRIPTS, "fleet_stubs.lua")
LUA = os.environ.get("MS_LUA") or shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54") or r"F:\MainSequence\tools\lua\lua.exe"
fails = 0


def check(ok, name):
    global fails
    if ok:
        print("ok " + name)
    else:
        fails += 1
        print("FAIL " + name)


def read(p):
    with open(p, "r", encoding="utf-8") as f:
        return f.read()


# ---- MiningPinned: the real fleet.pinned body ----
src = read(SRC_LUA)
m = re.search(r"function fleet\.pinned\(\)\n(.*?)\nend\n", src, re.S)
check(m is not None, "fleet.pinned found in fleet_stubs.lua")
BODY = m.group(1) if m else "return 0"
SRC_DIR = SCRIPTS.replace("\\", "/") + "/"


def run_pinned(files):
    """files: {name: text}. Returns (printed value, data dir)."""
    tmp = tempfile.mkdtemp(prefix="pinned_")
    data = tmp.replace("\\", "/") + "/"
    for name, text in files.items():
        with open(os.path.join(tmp, name), "w", encoding="utf-8", newline="") as f:
            f.write(text)
    drv = os.path.join(tmp, "driver.lua")
    with open(drv, "w", encoding="utf-8") as f:
        f.write('local fleet = {}\nlocal SRC = "%s"\nlocal DATA = "%s"\n' % (SRC_DIR, data))
        f.write("function fleet.pinned()\n" + BODY + "\nend\nprint(fleet.pinned())\n")
    out = subprocess.run([LUA, drv], capture_output=True, text=True, timeout=60)
    return out.stdout.strip(), tmp, out.stderr


# legacy only: value imported, json written, txt kept
val, d, err = run_pinned({"MiningPinned.txt": "42\n"})
check(val == "42" and not err, "legacy MiningPinned.txt '42' read as 42 %s" % err.strip())
check(os.path.exists(os.path.join(d, "MiningPinned.json")), "legacy import writes MiningPinned.json")
check(not os.path.exists(os.path.join(d, "MiningPinned.txt")), "legacy MiningPinned.txt removed after verified json")
with open(os.path.join(d, "MiningPinned.json"), encoding="utf-8") as f:
    check(f.read() == '[{"id":42}]', "imported json is [{\"id\":42}]")

# json wins over a stale legacy txt
val, _, err = run_pinned({"MiningPinned.json": '[{"id":7}]', "MiningPinned.txt": "42\n"})
check(val == "7" and not err, "json wins over legacy txt (7) %s" % err.strip())

# empty legacy and no files: 0
val, _, err = run_pinned({"MiningPinned.txt": ""})
check(val == "0" and not err, "empty legacy reads 0")
val, _, err = run_pinned({})
check(val == "0" and not err, "no files reads 0")

# legacy with a pipe field: first field only, as before
val, _, err = run_pinned({"MiningPinned.txt": "9|junk\n"})
check(val == "9" and not err, "legacy first field only (9)")

# ---- docks: fleet.docks json rows; legacy docks.txt imported once (real body under lua.exe) ----
DOCKS_BODY = re.search(r"function fleet\.docks\(\)\n(.*?)\nend\n", src, re.S).group(1)
STATE_LINES = re.search(r"local function state_lines\(name, cols\)\n.*?\nend\n", src, re.S).group(0)


def run_docks(files):
    tmp = tempfile.mkdtemp(prefix="docks_")
    data = tmp.replace("\\", "/") + "/"
    for name, text in files.items():
        with open(os.path.join(tmp, name), "w", encoding="utf-8", newline="") as f:
            f.write(text)
    drv = os.path.join(tmp, "driver.lua")
    with open(drv, "w", encoding="utf-8") as f:
        f.write('local fleet = {}\nlocal SRC = "%s"\nlocal DATA = "%s"\n' % (SRC_DIR, data))
        f.write(STATE_LINES + "\nfunction fleet.docks()\n" + DOCKS_BODY + "\nend\n")
        f.write('local o = fleet.docks()\nprint(#o)\nfor _, d in ipairs(o) do print(d.id .. "|" .. d.text .. "|" .. tostring(d.sid) .. "|" .. tostring(d.station) .. "|" .. d.kind .. "|" .. tostring(d.stale)) end\n')
    out = subprocess.run([LUA, drv], capture_output=True, text=True, timeout=60)
    return out.stdout.replace("\r", ""), tmp, out.stderr


DOCK_LEGACY = "5|Dock A|Dock_C_1|BP_Dock_C|Dock A|12|Home|1|0\n7|Other|X|BP_Dock_C|Other|-1||0|1\n"
DOCK_EXP = "2\n5|Dock A (5)|12|Home|1|false\n7|Other (7)|nil|nil|0|true\n"
out, d, err = run_docks({"docks.txt": DOCK_LEGACY})
check(out == DOCK_EXP and not err, "legacy docks.txt read as json rows %s" % err.strip())
check(os.path.exists(os.path.join(d, "docks.json")), "legacy docks.txt import writes docks.json")
check(not os.path.exists(os.path.join(d, "docks.txt")), "legacy docks.txt removed after verified import")
out, _, err = run_docks({"docks.json": '[{"id":"9","name":"J","obj":"o","class":"BP_Dock_C","display":"J","sid":"-1","sname":"","kind":"-1","stale":"0"}]', "docks.txt": DOCK_LEGACY})
check(out == "1\n9|J (9)|nil|nil|-1|false\n" and not err, "json wins over legacy docks.txt")
out, _, err = run_docks({"docks.json": "[]", "docks.txt": DOCK_LEGACY})
check(out == "0\n" and not err, "empty json [] wins over legacy docks.txt")
out, _, err = run_docks({})
check(out == "0\n" and not err, "no docks files reads 0 rows")
docks_src = read(os.path.join(ROOT, "mods", "MSFleet", "mb_docks.hpp"))
check('state_file(dir, "docks", ".json")' in docks_src and 'write_atomic(dir / "docks.txt"' not in docks_src, "docks writer targets docks.json")

# ---- DockPos (C++ source checks) ----
net = read(os.path.join(ROOT, "mods", "MSFleet", "mb_net.hpp"))
check('state_load(get_dll_dir(), "DockPos", rows,' in net, "net_load_dockpos uses state_load DockPos")
check('state_file(get_dll_dir(), "DockPos", ".json")' in net, "DockPos writer targets DockPos.json")
check('write_atomic(get_dll_dir() / "DockPos.txt"' not in net, "no write of DockPos.txt")
pin = read(os.path.join(ROOT, "mods", "MSFleet", "mb_pin.hpp"))
check('write_atomic(get_dll_dir() / "MiningPinned.txt"' not in pin and '"MiningPinned", ".json"' in pin, "pin writer targets MiningPinned.json")

print("test_fleet_legacy_json: %s" % ("PASS" if fails == 0 else "FAIL %d" % fails))
sys.exit(1 if fails else 0)
