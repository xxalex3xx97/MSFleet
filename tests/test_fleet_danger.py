"""Sector danger config checks: danger_cfg.lua parse/serialize/read/write, rows sort + bad-row skip, fleet.sector_danger wiring.
Run: python -I tests\\test_fleet_danger.py"""
import os
import shutil
import subprocess
import sys
import tempfile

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


BODY = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") else print("ok " .. name) end end
local C = dofile(SRC .. "danger_cfg.lua")
local tmp = os.getenv("DANGER_TMP")

-- defaults
local d = C.parse(nil)
eq(d.level, 2, "nil -> level 2"); eq(d.miner, 1, "nil -> miner 1"); eq(d.escort, 1, "nil -> escort 1")
eq(C.parse("").haul, 1, "empty -> defaults")
eq(C.DEF.level, 2, "DEF not mutated by parse")
d.level = 3; eq(C.DEF.level, 2, "parse returns a copy")

-- bad values
eq(C.parse("level=abc").level, 2, "bad level -> 2")
eq(C.parse("level=0").level, 1, "level 0 clamps to 1")
eq(C.parse("level=9").level, 3, "level 9 clamps to 3")
eq(C.parse("miner=7").miner, 1, "bad flag -> 1")
eq(C.parse("miner=0").miner, 0, "flag 0 -> 0")
eq(C.parse("haul=0\nfoo=5\nbogus").haul, 0, "unknown keys ignored, good key kept")
eq(C.parse("  clean = 0  \r\n").clean, 0, "spaces and CRLF tolerated")

-- round trip
local t = { level = 3, miner = 0, haul = 1, clean = 0, escort = 1 }
local s = C.serialize(t)
eq(s, "level=3\nminer=0\nhaul=1\nclean=0\nescort=1\n", "serialize order")
local back = C.parse(s)
eq(back.level, 3, "round trip level"); eq(back.miner, 0, "round trip miner"); eq(back.clean, 0, "round trip clean")

-- store read/write (userConfig.json section danger, current save = world _default)
local US = dofile(SRC .. "uc_store.lua")
US.init(tmp .. "/userConfig.json", { wait_import = false })
local function slurp(f) local h = io.open(f, "rb"); if not h then return nil end local d = h:read("a"); h:close(); return d end
eq(C.read().level, 2, "empty store -> defaults")
eq(C.write(C.DEF), true, "writing the defaults changes nothing")
eq(slurp(tmp .. "/userConfig.json"), nil, "unchanged values write no file")
eq(C.write({ level = 1, miner = 0, haul = 1, clean = 1, escort = 0 }), true, "write ok")
local r = C.read()
eq(r.level, 1, "read back level"); eq(r.miner, 0, "read back miner"); eq(r.escort, 0, "read back escort")
local f = slurp(tmp .. "/userConfig.json")
eq(f ~= nil and f:find('"_default"', 1, true) ~= nil and f:find('"miner": "0"', 1, true) ~= nil, true, "toggle OFF stored in the current save's override (engine re-reads it)")
eq(slurp(tmp .. "/FleetDanger.txt"), nil, "no legacy FleetDanger.txt written")
US.init(tmp .. "/no_such_dir/userConfig.json", { wait_import = false })
eq(C.write({ level = 1, miner = 0, haul = 1, clean = 1, escort = 0 }), false, "write failure -> false")
US.init(tmp .. "/other.json", { wait_import = true })
eq(C.write({ level = 1, miner = 0, haul = 1, clean = 1, escort = 0 }), false, "store not imported/ready -> write false (UI shows Could not write)")

-- levels + colours
eq(#C.levels, 3, "three selector levels"); eq(C.levels[2].id, 2, "level ids")
eq(C.COLOR[3], "red", "high colour"); eq(C.COLOR[-1], "grey", "unknown grey")

-- rows: real engine format (text level), High first, unscanned ('?') last with unknown set
local rows = C.rows({
  { "1903", "X", "0", "None", "0" },
  { "5", "Y", "-1", "?", "-1" },
  { "2225", "Icy Asteroid Field", "180", "High", "0" },
})
eq(#rows, 3, "real-format rows all kept")
eq(rows[1].name, "Icy Asteroid Field", "High sorted first")
eq(rows[1].level, 3, "High -> 3"); eq(rows[1].count, 180, "count parsed")
eq(rows[2].level, 0, "None -> 0")
eq(rows[3].name, "Y", "unscanned last")
eq(rows[3].unknown, true, "unknown flag set")
eq(rows[3].count, -1, "unknown count kept as -1")

-- numeric level still accepted; bad rows skipped; sort level desc, count desc, name asc
local rows2 = C.rows({
  { "10", "Beta", "5", "2", "30" },
  { "11", "Alpha", "5", "2", "10" },
  { "12", "Gamma", "20", "1", "5" },
  { "13", "Delta", "3", "3", "0" },
  { "14", "Zed", "x", "2", "1" },
  { "", "NoId", "1", "1", "1" },
  { "15", "Short", "1", "1" },
  { "16", "Neg", "-1", "1", "1" },
  { "17", "BadLvl", "1", "9", "1" },
  { "18", "Zu", "-1", "-1", "0" },
  { "19", "Au", "-1", "-1", "0" },
  { "20", "NoAge", "-1", "-1" },
  { "21", "Bogus", "1", "Huge", "1" },
})
eq(#rows2, 6, "bad rows skipped, unknown kept")
eq(rows2[1].name, "Delta", "level 3 first")
eq(rows2[2].name, "Alpha", "tie count: name asc")
eq(rows2[3].name, "Beta", "tie count second")
eq(rows2[4].name, "Gamma", "level 1 last")
eq(rows2[5].name, "Au", "unknown after known, name asc")
eq(rows2[6].name, "Zu", "unknown last")
eq(rows2[2].age, 10, "age parsed"); eq(rows2[1].count, 3, "count parsed")
eq(#C.rows(nil), 0, "nil rows -> empty")

-- fleet.sector_danger wiring (stubs file is only checked as text here)
local f = io.open(SRC .. "fleet_stubs.lua", "rb"); local src = f:read("*a"); f:close()
eq(src:find("function fleet.sector_danger()", 1, true) ~= nil, true, "stubs define fleet.sector_danger")
eq(src:find('"SectorDanger.txt"', 1, true) ~= nil, true, "stubs read SectorDanger.txt")
print("info danger checks " .. n .. ", failed " .. fails)
'''


def main():
    lua = find_lua()
    if not lua:
        print("FAIL lua.exe not found")
        return 1
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        body = BODY.replace("@SRC@", SCR.replace("\\", "/") + "/").replace('os.getenv("DANGER_TMP")', '"%s"' % td.replace("\\", "/"))
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(body)
        p = subprocess.run([lua, drv], capture_output=True, text=True)
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    bad = [l for l in out if l.startswith("FAIL")]
    if p.returncode != 0 or bad:
        print("FAIL test_fleet_danger (lua rc %d, %d failed)" % (p.returncode, len(bad)))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
