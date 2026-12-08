"""FleetShips.json Lua codec/storage checks: shipcfg.lua decode/encode/read/write/helpers vs the C++ fixture.
Run: python -I tests\\test_fleet_shipcfg.py"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")
FIX = os.path.join(HERE, "data", "shipcfg_sample.json")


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
local TMP = "@TMP@"
local FIX = "@FIX@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") else print("ok " .. name) end end
local function slurp(p) local f = io.open(p, "rb"); if not f then return nil end local d = f:read("*a"); f:close(); return d end
local function put(p, s) local f = io.open(p, "wb"); f:write(s); f:close() end
local S = dofile(SRC .. "shipcfg.lua")

-- fixture = same values the C++ resolver test expects
local fx = slurp(FIX)
local d = S.decode(fx)
eq(d ~= nil, true, "fixture decodes")
eq(S.get(d, "ship", 1234, "fuel.h2.below"), 300, "ship value")
eq(S.get(d, "ship", "1234", "move.allow_warp"), false, "ship bool false kept")
eq(S.get(d, "ship", 1234, "gen.note"), 'a"b\\c', "string escapes")
eq(S.get(d, "group", "Convoy A", "fuel.h2.below"), 200, "group value")
eq(S.get(d, "role", "mine", "fuel.h2.below"), 100, "role value")
eq(S.get(d, "global", nil, "gen.autostart_load"), true, "global bool")
eq(S.get(d, "global", nil, "fuel.thruster"), "best", "global string")
eq(S.get(d, "ship", "01234", "fuel.h2.below"), nil, "id 01234 no match")
eq(S.get(d, "ship", 1234, "nope"), nil, "absent key nil")

-- roundtrip
local e = S.encode(d)
eq(e:sub(-1), "\n", "encode ends with newline"); eq(select(2, e:gsub("\n", "")), 1, "encode one line")
local d2 = S.decode(e)
eq(S.encode(d2), e, "roundtrip stable")
eq(S.encode(S.empty()), '{"v":1,"global":{},"role":{},"group":{},"ship":{}}\n', "empty encode")
eq(S.encode({ global = { x = 0.1 + 0.2 }, role = {}, group = {}, ship = {} }):find('"x":0.3}', 1, true) ~= nil, true, "%.14g number")

-- empty / accepted odd inputs
eq(S.decode("{}") ~= nil, true, "{} ok")
eq(S.decode("\239\187\191{}") ~= nil, true, "BOM ok")
eq(S.decode(' {"v":1,"x":"s"} ') ~= nil, true, "unknown scalar top key ok")
local dn = S.decode('{"global":{"a":1,"a":null}}')
eq(S.get(dn, "global", nil, "a"), nil, "null removes key")
eq(S.get(S.decode('{"global":{"a":1,"a":2}}'), "global", nil, "a"), 2, "dup last wins")

-- 15 corrupt inputs -> nil
local bad = {
  ["empty"] = "", ["ws"] = "  \n", ["open"] = "{", ["array"] = "[]", ["nope"] = "nope",
  ["truncated"] = '{"global":{"a":1', ["trailing text"] = '{} x', ["nan"] = '{"global":{"a":nan}}',
  ["1e999"] = '{"global":{"a":1e999}}', ["u escape"] = '{"global":{"a":"\\u0041"}}',
  ["nested value"] = '{"global":{"a":{"b":1}}}', ["unknown top object"] = '{"zzz":{"a":1}}',
  ["NUL"] = '{"global":{"a":"x\0y"}}', ["trailing comma"] = '{"global":{"a":1,}}', ["single quotes"] = "{'global':{}}",
}
for k, v in pairs(bad) do eq(S.decode(v), nil, "corrupt: " .. k) end
eq(S.decode(string.rep(" ", S.MAXBYTES) .. "{}"), nil, "oversize decode -> nil")

-- encode refusals
eq(S.encode({ global = { a = "x\1y" }, role = {}, group = {}, ship = {} }), nil, "control char -> nil")
eq(S.encode({ global = { a = 0 / 0 }, role = {}, group = {}, ship = {} }), nil, "nan -> nil")
eq(S.encode({ global = { a = {} }, role = {}, group = {}, ship = {} }), nil, "table value -> nil")
eq(S.encode({ global = { a = "t\tn\nr\r" }, role = {}, group = {}, ship = {} }):find('"a":"t\\tn\\nr\\r"', 1, true) ~= nil, true, "\\n\\t\\r escaped")

-- storage
local US = dofile(SRC .. "uc_store.lua")   -- storage = userConfig.json section "ships"
local USER = TMP .. "/userConfig.json"
US.init(USER, { wait_import = false, stamp = function() return "T" end })
local r, st = S.read()
eq(st, "missing", "missing status"); eq(S.get(r, "global", nil, "x"), nil, "missing -> empty doc")
S.set(r, "ship", 7, "fuel.h2.below", 55)
eq(S.write(r), true, "write ok")
local r2, st2 = S.read()
eq(st2, "ok", "read ok"); eq(S.get(r2, "ship", 7, "fuel.h2.below"), 55, "read back")
eq(slurp(USER .. ".tmp"), nil, "tmp removed"); eq(slurp(FleetShipsLegacy or (TMP .. "/FleetShips.json")), nil, "no legacy FleetShips.json written")
S.set(r2, "ship", 7, "fuel.h2.below", 66)
eq(S.write(r2), true, "overwrite ok")
eq(S.get(S.read(), "ship", 7, "fuel.h2.below"), 66, "overwrite read back")

-- corrupt userConfig.json: the store keeps a copy (userConfig.<stamp>.bad), the doc is empty, a later write works
put(USER, "garbage")
US.init(USER, { wait_import = false, stamp = function() return "T" end })
local rd, sd = S.read()
eq(sd, "missing", "corrupt store file -> empty doc"); eq(S.get(rd, "ship", 7, "fuel.h2.below"), nil, "corrupt -> empty doc")
eq(slurp(TMP .. "/userConfig.T.bad"), "garbage", "corrupt copy kept (data not lost)")
S.set(rd, "ship", 8, "move.allow_warp", false)
eq(S.write(rd), true, "write after corrupt")
eq(S.get(S.read(), "ship", 8, "move.allow_warp"), false, "new content read")

-- a ships section that fails the strict decode -> corrupt status, empty doc (everything inherits)
US.get().set_section("ships", { global = { a = { 1 } } }, "world")
local rbad, sbad = S.read(); eq(sbad, "corrupt", "section with a table value is corrupt"); eq(S.get(rbad, "ship", 8, "move.allow_warp"), nil, "bad section -> empty doc")

-- oversize doc refused
local big = S.empty(); S.set(big, "global", nil, "x", string.rep("a", S.MAXBYTES + 1))
eq(S.write(big), false, "oversize doc refused")

-- write failure (store file unwritable)
US.init(TMP .. "/no_such_dir/userConfig.json", { wait_import = false })
eq(S.write(S.empty()), false, "write failure -> false")
US.init(USER, { wait_import = false, stamp = function() return "T" end })

-- helpers
local h = S.empty()
eq(S.set(h, "ship", 1, "fuel.h2.on", true), true, "set bool"); eq(S.set(h, "ship", 1, "fuel.h2.below", 5), true, "set num")
eq(S.set(h, "ship", 1, "move.x", "s"), true, "set str"); eq(S.set(h, "ship", 1, "bad", {}), false, "set table refused")
eq(S.set(h, "ship", 1, "bad", function() end), false, "set function refused")
eq(S.count(h, 1, "fuel"), 2, "count fuel"); eq(S.count(h, 1, "move"), 1, "count move"); eq(S.count(h, 1, "dock"), 0, "count dock"); eq(S.count(h, 2, "fuel"), 0, "count other ship")
S.set(h, "ship", 1, "fuel.h2.on", nil); eq(S.count(h, 1, "fuel"), 1, "set nil removes")
S.set(h, "ship", 1, "fuel.h2.below", nil); S.set(h, "ship", 1, "move.x", nil)
eq(h.ship["1"], nil, "emptied layer pruned")
S.set(h, "group", "G", "k", 1); S.set(h, "role", "mine", "k", 2); S.set(h, "global", nil, "k", 3)
eq(S.get(h, "group", "G", "k"), 1, "group get"); eq(S.get(h, "role", "mine", "k"), 2, "role get"); eq(S.get(h, "global", nil, "k"), 3, "global get")
S.set(h, "ship", 9, "a", 1); S.reset_ship(h, 9); eq(h.ship["9"], nil, "reset_ship")
print("info shipcfg checks " .. n .. ", failed " .. fails)

-- drop_start: autostart_role=false removes start steps only
local plan = { {kind="enable",id=1}, {kind="write"}, {kind="start",id=1} }
local dd = S.decode('{"v":1,"global":{"gen.autostart_role":false}}')
local po = S.drop_start(dd, plan)
local hasStart = false; for _, e in ipairs(po) do if e.kind == "start" then hasStart = true end end
eq(hasStart, false, "drop_start removes start"); eq(#po, 2, "drop_start keeps others")
eq(#S.drop_start(S.empty(), plan), 3, "drop_start missing key keeps all")
eq(#S.drop_start(S.decode('{"v":1,"global":{"gen.autostart_role":true}}'), plan), 3, "drop_start true keeps all")

-- role_start: autostart_role on (missing) starts Clean/Escort/Haul, off = nothing
local on, off = S.empty(), S.decode('{"v":1,"global":{"gen.autostart_role":false}}')
eq(S.role_start(on, "Clean"), "clean", "role_start Clean on"); eq(S.role_start(on, "Escort"), "resume", "role_start Escort on"); eq(S.role_start(on, "Haul"), "resume", "role_start Haul on")
eq(S.role_start(off, "Clean"), nil, "role_start Clean off"); eq(S.role_start(off, "Escort"), nil, "role_start Escort off"); eq(S.role_start(off, "Haul"), nil, "role_start Haul off")
-- per-ship: ship layer first, then global (drop_start/role_start read gen.autostart_role)
local plan2 = { {kind="enable",id=1}, {kind="enable",id=2}, {kind="write"}, {kind="start",id=1}, {kind="start",id=2} }
local function starts(p) local o = {}; for _, e in ipairs(p) do if e.kind == "start" then o[#o + 1] = e.id end end return o end
local d1 = S.decode('{"v":1,"global":{"gen.autostart_role":true},"ship":{"2":{"gen.autostart_role":false}}}')
local s1 = starts(S.drop_start(d1, plan2)); eq(#s1, 1, "drop_start ship off: one start"); eq(s1[1], 1, "drop_start ship off keeps ship 1")
eq(#S.drop_start(d1, plan2), 4, "drop_start ship off keeps enable/write")
local d2 = S.decode('{"v":1,"global":{"gen.autostart_role":false},"ship":{"1":{"gen.autostart_role":true}}}')
local s2 = starts(S.drop_start(d2, plan2)); eq(#s2, 1, "drop_start global off + ship on: one start"); eq(s2[1], 1, "drop_start ship on survives global off")
eq(#starts(S.drop_start(S.empty(), plan2)), 2, "drop_start no overrides keeps all")
eq(S.role_start(d1, "Clean", "2"), nil, "role_start ship 2 off"); eq(S.role_start(d1, "Clean", "1"), "clean", "role_start ship 1 on")
eq(S.role_start(d2, "Escort", "1"), "resume", "role_start global off + ship on"); eq(S.role_start(d2, "Escort", "2"), nil, "role_start global off other ship")
eq(S.role_start(on, "Clean", "1"), "clean", "role_start no overrides with sid")
-- mine.docks (csv of dock ids, Manual dock mode): plain scalar string, round-trips, absent = nil
local md = S.decode('{"v":1,"ship":{"4":{"mine.docks":"12,40"}}}')
eq(S.get(md, "ship", 4, "mine.docks"), "12,40", "mine.docks string")
eq(S.get(md, "ship", 5, "mine.docks"), nil, "mine.docks default absent")
eq(S.decode(S.encode(md)).ship["4"]["mine.docks"], "12,40", "mine.docks roundtrip")
eq(S.role_start(on, "Attack"), nil, "role_start Attack none"); eq(S.role_start(on, "Defend"), nil, "role_start Defend none"); eq(S.role_start(on, "Mine"), nil, "role_start Mine none"); eq(S.role_start(on, "None"), nil, "role_start None none")
'''


def main():
    lua = find_lua()
    if not lua:
        print("FAIL lua.exe not found")
        return 1
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        fwd = lambda p: p.replace("\\", "/")
        body = BODY.replace("@SRC@", fwd(SCR) + "/").replace("@TMP@", fwd(td)).replace("@FIX@", fwd(FIX))
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(body)
        p = subprocess.run([lua, drv], capture_output=True, text=True)
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    bad = [l for l in out if l.startswith("FAIL")]
    if p.returncode != 0 or bad:
        print("FAIL test_fleet_shipcfg (lua rc %d, %d failed)" % (p.returncode, len(bad)))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
