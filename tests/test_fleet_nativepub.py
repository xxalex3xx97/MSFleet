"""rows_json native-first read (slice 5b-2): LIVE names come from MSFleetNative_get when it returns a string, else the file.
Checks: stub == file for a LIVE .txt and a LIVE .json; stub absent -> file; nil or error from stub -> file; non-LIVE name ignores the stub;
Lua LIVE list == kLiveOnly in mods/MSFleet/mb_publish.hpp. Runs under lua.exe on a temp dir (never the repo).
Run: python -I tests\\test_fleet_nativepub.py"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC = os.path.join(ROOT, "mods", "FleetUI", "Scripts").replace("\\", "/") + "/"
HPP = os.path.join(ROOT, "mods", "MSFleet", "mb_publish.hpp")
RJ = os.path.join(ROOT, "mods", "FleetUI", "Scripts", "rows_json.lua")

WANT = {
    "txt_file": "2:1^alpha^x;2^beta^y",
    "txt_native_eq": "true",
    "txt_native_wins": "1:9^nine",
    "json_file": "1:5/nickel",
    "json_native": "1:7/cobalt",
    "json_native_eq": "true",
    "json_absent": "1:5/nickel",
    "json_nil": "1:5/nickel",
    "json_err": "1:5/nickel",
    "nonlive": "1:42^x",
}

DRIVER = r'''
local J = dofile("@SRC@rows_json.lua")
local D = "@TMP@"
local function wr(p, s) local f = assert(io.open(p, "wb")); f:write(s); f:close() end
local function ser(rows) local o = {} for i, r in ipairs(rows) do o[i] = table.concat(r, "^") end return #rows .. ":" .. table.concat(o, ";") end
local function jser(rows) return #rows .. ":" .. tostring(rows[1] and rows[1].id) .. "/" .. tostring(rows[1] and rows[1].ores) end
local TXT = "1|alpha|x\n2|beta|y\r\n"
local JSON = J.encode({ { id = "5", ores = "nickel" } })
wr(D .. "NetShips.txt", TXT)
wr(D .. "DockTags.json", JSON)
wr(D .. "MiningPinned.txt", "42|x\n")
local function imp(text) local o = {} for id, k in text:gmatch("(%d+)|(%a+)") do o[#o + 1] = { id = id, ores = k } end return o end

MSFleetNative_get = nil
local txt_file = ser(J.read_lines(D .. "NetShips.txt"))
print("txt_file=" .. txt_file)
MSFleetNative_get = function(n) assert(n == "NetShips.txt"); return TXT end
print("txt_native_eq=" .. tostring(ser(J.read_lines(D .. "NetShips.txt")) == txt_file))
MSFleetNative_get = function(n) return "9|nine\n" end
print("txt_native_wins=" .. ser(J.read_lines(D .. "NetShips.txt")))

MSFleetNative_get = nil
local json_file = jser(J.load_state(D, "DockTags", imp))
print("json_file=" .. json_file)
MSFleetNative_get = function(n) assert(n == "DockTags.json"); return J.encode({ { id = "7", ores = "cobalt" } }) end
print("json_native=" .. jser(J.load_state(D, "DockTags", imp)))
MSFleetNative_get = function(n) return JSON end
print("json_native_eq=" .. tostring(jser(J.load_state(D, "DockTags", imp)) == json_file))
MSFleetNative_get = nil
print("json_absent=" .. jser(J.load_state(D, "DockTags", imp)))
MSFleetNative_get = function(n) return nil end
print("json_nil=" .. jser(J.load_state(D, "DockTags", imp)))
MSFleetNative_get = function(n) error("boom") end
print("json_err=" .. jser(J.load_state(D, "DockTags", imp)))

MSFleetNative_get = function(n) return "7|y\n" end
print("nonlive=" .. ser(J.read_lines(D .. "MiningPinned.txt")))
'''


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT", ""), r"F:\MSDemoMods"):
        for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
            p = os.path.join(root, sub) if root else ""
            if p and os.path.exists(p):
                return p
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


def live_sets():
    hpp = open(HPP, encoding="utf-8").read()
    block = re.search(r"kLiveOnly\s*=\s*\{(.*?)\};", hpp, re.S).group(1)
    cpp = set(re.findall(r'"([^"]+)"', block))
    lua = open(RJ, encoding="utf-8").read()
    lblock = re.search(r"LIVE_LIST\s*=\s*\{(.*?)\n\}", lua, re.S).group(1)
    return cpp, set(re.findall(r'"([^"]+)"', lblock))


def run():
    fails = []
    cpp, lua_set = live_sets()
    if cpp != lua_set:
        fails.append("LIVE list drift: only C++ %s, only Lua %s" % (sorted(cpp - lua_set), sorted(lua_set - cpp)))
    # LIVE_CYCLE_NAMES (rows_json.lua) must be a subset of the LIVE list
    cblock = re.search(r"LIVE_CYCLE_LIST\s*=\s*\{(.*?)\}", open(RJ, encoding="utf-8").read(), re.S).group(1)
    cyc = set(re.findall(r'"([^"]+)"', cblock))
    if not cyc or not cyc <= lua_set:
        fails.append("LIVE_CYCLE list not a subset of LIVE: %s" % sorted(cyc - lua_set))
    lua = find_lua()
    if not lua:
        print("SKIP lua.exe not found")
        return 1 if fails else 0
    base = tempfile.mkdtemp(prefix="fleet_nativepub_")
    try:
        tmp = base.replace("\\", "/") + "/"
        drv = os.path.join(base, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(DRIVER.replace("@SRC@", SRC).replace("@TMP@", tmp))
        r = subprocess.run([lua, drv], capture_output=True, text=True, encoding="utf-8", timeout=30)
        if r.returncode:
            fails.append("lua: " + r.stderr.strip())
        got = dict(l.split("=", 1) for l in r.stdout.splitlines() if "=" in l)
        for k, want in WANT.items():
            if got.get(k) != want:
                fails.append("%s: got %r want %r" % (k, got.get(k), want))
    finally:
        shutil.rmtree(base, ignore_errors=True)
    for f in fails:
        print("FAIL " + f)
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(run())
