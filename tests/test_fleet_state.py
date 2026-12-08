"""rows_json.lua state load (slice 5a): legacy .txt imported once into .json, json wins after, .txt kept, '|' inside a value survives. Runs under lua.exe on a temp dir (never the repo).
Run: python -I tests\\test_fleet_state.py"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts").replace("\\", "/") + "/"

WANT = {"n1": "2", "json1": "true", "txt_gone": "true", "id1": "12", "ore1": "waterice",
        "n2": "2", "first2": "12", "pipe": "Bob|Ice [MINER]", "none": "0",
        "nan_rows": "1", "nan_txt_kept": "true", "dir_rows": "1", "dir_txt_kept": "true",
        "live_rows": "1", "live_txt_kept": "true", "live_json_absent": "true"}

DRIVER = r'''
local J = dofile("@SRC@rows_json.lua")
local D = "@TMP@"
local function rd(p) local f = io.open(p, "rb"); if not f then return nil end; local s = f:read("a"); f:close(); return s end
local function wr(p, s) local f = assert(io.open(p, "wb")); f:write(s); f:close() end
local function imp(text)
  local o = {}
  for line in text:gmatch("[^\n]+") do
    local id, k = line:gsub("\r$", ""):match("^(%d+)|(%a+)$")
    if id then o[#o + 1] = { id = tonumber(id), ore = k } end
  end
  return o
end
wr(D .. "FleetTags.txt", "12|waterice\n13|nickel\r\n")
local r1 = J.load_state(D, "FleetTags", imp)
print("n1=" .. #r1)
print("json1=" .. tostring(rd(D .. "FleetTags.json") ~= nil))
print("txt_gone=" .. tostring(rd(D .. "FleetTags.txt") == nil))
print("id1=" .. tostring(r1[1].id))
print("ore1=" .. r1[1].ore)
wr(D .. "FleetTags.txt", "99|cobalt\n")
local r2 = J.load_state(D, "FleetTags", imp)
print("n2=" .. #r2)
print("first2=" .. tostring(r2[1].id))
wr(D .. "Names.json", J.encode({ { id = 5, name = "Bob|Ice [MINER]" } }))
print("pipe=" .. J.load_state(D, "Names", imp)[1].name)
print("none=" .. #J.load_state(D, "Nothing", imp))
-- mismatch: NaN is not valid json -> read back differs -> txt kept
wr(D .. "Nan.txt", "x\n")
local rn = J.load_state(D, "Nan", function() return { { v = 0/0 } } end)
print("nan_rows=" .. #rn)
print("nan_txt_kept=" .. tostring(rd(D .. "Nan.txt") ~= nil))
-- failed write: json path is a non-empty dir -> rename fails -> txt kept
wr(D .. "Dir.txt", "5|a\n")
os.execute('mkdir "' .. (D .. "Dir.json"):gsub("/", "\\") .. '"')
wr(D .. "Dir.json/keep", "x")
local rd2 = J.load_state(D, "Dir", imp)
print("dir_rows=" .. #rd2)
print("dir_txt_kept=" .. tostring(rd(D .. "Dir.txt") ~= nil))
-- LIVE name: read legacy, no json on disk, txt kept
wr(D .. "Sectors.txt", "3|x\n")
local rl = J.load_state(D, "Sectors", imp)
print("live_rows=" .. #rl)
print("live_txt_kept=" .. tostring(rd(D .. "Sectors.txt") ~= nil))
print("live_json_absent=" .. tostring(rd(D .. "Sectors.json") == nil))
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
    base = tempfile.mkdtemp(prefix="fleet_state_")
    fails = []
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


PINS_DRIVER = r'''
local fleet = dofile("@SRC@fleet_stubs.lua")
local keys = {}
for k, v in pairs(fleet.pins_load()) do keys[#keys + 1] = k .. ":" .. v.ore .. ":" .. tostring(v.once) .. ":" .. v.seq end
table.sort(keys)
print("pins=" .. table.concat(keys, ","))
'''
PINS_LEGACY = "abc|cobalt|1|3\n007|x|0\n7|nickel\n"
PINS_WANT = "pins=007:x:false:0,7:nickel:false:0,abc:cobalt:true:3"


def run_pins():
    lua = find_lua()
    if not lua:
        print("SKIP legacy pins: lua.exe not found")
        return 0
    base = tempfile.mkdtemp(prefix="fleet_pins_")
    fails = []
    try:
        scr = os.path.join(base, "Mods", "Scripts")
        dlls = os.path.join(base, "MSFleet", "dlls")
        os.makedirs(scr)
        os.makedirs(dlls)
        for f in os.listdir(SRC):
            if f.endswith(".lua"):
                shutil.copy(os.path.join(SRC, f), scr)
        # pins now come from userConfig.json (section poolPins, rows as the C++ importer writes them); the legacy-file import is C++ only (test_userconfig.cpp)
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import ucwire
        ucwire.seed(dlls, {"poolPins": [{"sid": "abc", "ore": "cobalt", "once": True, "seq": 3}, {"sid": "007", "ore": "x", "once": False}, {"sid": 7, "ore": "nickel"}]})
        with open(os.path.join(dlls, "FleetPoolPins.txt"), "w", encoding="utf-8", newline="\n") as fh:
            fh.write(PINS_LEGACY)
        drv = os.path.join(base, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(PINS_DRIVER.replace("@SRC@", scr.replace("\\", "/") + "/"))
        r = subprocess.run([lua, drv], capture_output=True, text=True, encoding="utf-8", timeout=30)
        out = [l for l in r.stdout.splitlines() if l.startswith("pins=")]
        if r.returncode or out != [PINS_WANT]:
            fails.append("legacy pins: rc=%s got %r want %r %s" % (r.returncode, out, PINS_WANT, r.stderr.strip()))
        if os.path.exists(os.path.join(dlls, "FleetPoolPins.json")):
            fails.append("legacy pins: Lua must not write FleetPoolPins.json")
        if open(os.path.join(dlls, "FleetPoolPins.txt"), encoding="utf-8", newline="").read() != PINS_LEGACY:
            fails.append("legacy pins: Lua must not touch the legacy FleetPoolPins.txt")
    finally:
        shutil.rmtree(base, ignore_errors=True)
    for f in fails:
        print("FAIL " + f)
    print("PASS legacy pins" if not fails else "FAIL legacy pins")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(run() + run_pins())
