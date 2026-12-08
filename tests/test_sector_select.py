"""Sector selector model checks: sectors.lua M.options with ctx (risk, stations, distance sort, ores gate, specials pass-through).
Real danger_cfg.lua rows (engine text format) feed ctx.danger. Legacy no-ctx calls checked too.
Run: python -I tests\test_sector_select.py"""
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
            pth = os.path.join(root, r"tools\lua\lua.exe")
            if os.path.exists(pth):
                return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


BODY = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") else print("ok " .. name) end end
local S = dofile(SRC .. "sectors.lua")
local D = dofile(SRC .. "danger_cfg.lua")

local secs = S.parse({
  { "1", "Near", "Iron", "ITEM_Iron", "1,10,10,10" },
  { "2", "Far", "", "", "1,100,100,100" },
  { "2225", "Icy Asteroid Field", "", "", "1,12,10,10" },
  { "5", "Scan Me", "", "", "1,13,10,10" },
  { "9", "Nowhere", "", "", "" },
})
local me = { 1, 0, 0, 0 }
local danger = D.rows({
  { "2225", "Icy Asteroid Field", "180", "High", "0" },
  { "5", "Scan Me", "-1", "?", "-1" },
})
local stations = {
  { name = "A", sector = 1 }, { name = "B", sector = 1 }, { name = "C", sector = 1 },
  { name = "D", sector = 2225 }, { name = "E", sector = 2225 }, { name = "F", sector = 2 },
  { name = "NoSector" },
}
local function ids(o) local q = {} for _, x in ipairs(o) do q[#q + 1] = x.id end return table.concat(q, ",") end
local function byid(o, id) for _, x in ipairs(o) do if x.id == id then return x end end end

local ctx = { danger = danger, stations = stations, ores = true }
local o = S.options(secs, me, {}, ctx)

-- distance sort, unknown distance last (1=35km, 2225=38km, 5=39km, 2=355km, 9=unknown)
eq(ids(o), "1,2225,5,2,9", "distance sort, unknown last")

-- risk text: real engine rows -> "<count> <LevelName>", unscanned or missing -> '?'
eq(byid(o, "2225").cols[4], "180 High", "risk text High")
eq(byid(o, "2225").risk, 3, "risk level High = 3")
eq(byid(o, "5").cols[4], "?", "unscanned -> ?")
eq(byid(o, "5").risk, -1, "unscanned risk -1")
eq(byid(o, "1").cols[4], "?", "no danger row -> ?")
eq(byid(o, "9").risk, -1, "missing row risk -1")

-- stations text
eq(byid(o, "2225").cols[5], "? rocks | 2 stations: D, E", "2 stations text")
eq(byid(o, "1").cols[5], "? rocks | 3 stations: A, B +1", "3+ truncation text")
eq(byid(o, "2").cols[5], "? rocks | 1 station: F", "1 station text")
eq(byid(o, "9").cols[5], "? rocks", "no stations -> empty")

-- cols layout and km
eq(byid(o, "1").cols[1] .. "|" .. byid(o, "1").cols[2] .. "|" .. byid(o, "1").cols[3], "Near|1|35 km", "name/id/km cols")
eq(byid(o, "1").km_num, 35, "km_num")
eq(byid(o, "9").km_num, nil, "km_num unknown nil")

-- ores gate
eq(byid(o, "1").ores[1], "ITEM_Iron", "ores kept when ctx.ores true")
local o2 = S.options(secs, me, {}, { danger = danger, stations = stations, ores = false })
eq(byid(o2, "1").ores, nil, "ores stripped when ctx.ores false")

-- specials pass through untouched, specials first in given order
local sp = { { id = "auto", text = "AUTO", cols = { "AUTO", "x", "y" } }, { id = "none", text = "(none)" } }
local o3 = S.options(secs, me, sp, ctx)
eq(o3[1].id .. "," .. o3[2].id .. "," .. o3[3].id, "auto,none,1", "specials first, order kept")
eq(o3[1].cols[2] .. o3[1].cols[3], "xy", "special own cols passed through")
eq(o3[2].cols[1], "(none)", "special without cols gets text col")
eq(o3[1].special, true, "special flag")

-- legacy no-ctx call: 3 cols, ores kept, input order kept
local o4 = S.options(secs, me, nil)
eq(#o4[1].cols, 3, "no ctx keeps 3 cols")
eq(ids(o4), "2,2225,1,9,5", "no ctx keeps parse (name) order")
eq(byid(o4, "1").ores[1], "ITEM_Iron", "no ctx keeps ores")

print("info sector select checks " .. n .. ", failed " .. fails)
'''


def main():
    lua = find_lua()
    if not lua:
        print("FAIL lua.exe not found")
        return 1
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        body = BODY.replace("@SRC@", SCR.replace("\\", "/") + "/")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(body)
        p = subprocess.run([lua, drv], capture_output=True, text=True)
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    bad = [l for l in out if l.startswith("FAIL")]
    if p.returncode != 0 or bad:
        print("FAIL test_sector_select (lua rc %d, %d failed)" % (p.returncode, len(bad)))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
