import shutil
import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\depsirst\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


PRE = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") end end
'''.replace("@SRC@", SCR.replace("\\", "/") + "/")


def run(body):
    lua = find_lua()
    assert lua, "lua.exe not found"
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(PRE + body + "\nprint('N ' .. n .. ' ' .. fails)\n")
        r = subprocess.run([lua, drv], capture_output=True, text=True, encoding="utf-8", timeout=30)
    out = r.stdout.splitlines()
    assert r.returncode == 0, r.stderr
    assert out and out[-1].startswith("N "), out
    bad = [l for l in out if l.startswith("FAIL")]
    assert not bad, chr(10).join(bad)
    print("ok %s asserts" % out[-1].split()[1])


BODY = r"""
local FL = dofile(SRC .. "fleets.lua")
local f = FL.parse({
  { id = 1, name = "A", ships = { 5, "5", 6, 7, 6 } },
  { name = "noid", ships = {} },
  { id = 2, ships = {} },
  { id = "x", name = "B" },
  "junk",
  { id = 3, name = "C", ships = { 6 } },
})
eq(#f, 3, "count"); eq(f[1].id, "1", "id string"); eq(#f[1].ships, 3, "dedupe"); eq(f[1].ships[1], "5", "ship string")
eq(f[1].ships[3], "7", "order"); eq(#f[2].ships, 0, "no ships ok"); eq(f[3].id, "3", "list order")
eq(#FL.parse(nil), 0, "nil"); eq(#FL.parse("x"), 0, "str"); eq(#FL.parse(5), 0, "num")
local m = FL.by_ship(f)
eq(#m["6"], 2, "ship 6 in two"); eq(m["6"][1], 1, "idx1"); eq(m["6"][2], 3, "idx3"); eq(#m["5"], 1, "ship 5"); eq(m["9"], nil, "unknown ship")
for _, v in ipairs({ "nil", "bad" }) do
  local c = FL.caps(v == "nil" and nil or "bad"); eq(c.read, false, v .. " read"); eq(c.write, false, v .. " write")
end
local c = FL.caps({ read = 1, write = "yes" }); eq(c.read, false, "non-bool read"); eq(c.write, false, "non-bool write")
c = FL.caps({ read = true, write = false }); eq(c.read, true, "read"); eq(c.write, false, "write")
local s1 = FL.sig(f)
f[1].ships[#f[1].ships + 1] = "99"; local s2 = FL.sig(f); ok = s1 ~= s2; eq(ok, true, "sig ships")
f[1].name = "Z"; eq(FL.sig(f) ~= s2, true, "sig name")
eq(FL.sig({}), "", "sig empty"); eq(FL.sig(FL.parse(nil)), "", "sig nil")
"""


def test_fleets():
    run(BODY)


STUB_BODY = r"""
local calls = {}
local W = "ok"
local AC = "ok"
package.preload["mscore_wbp"] = function() return {
  open_fleets_window = function() calls[#calls + 1] = "win"; return true end,
  open_fleet_assign = function(id) calls[#calls + 1] = "assign:" .. type(id) .. id; if id == 3 then return false, "boom" end return true end,
  fleet_assign_caps = function() return AC end,
} end
package.preload["mscore_fleets"] = function() return {
  list = function() return { { id = 7, name = "Alpha", ships = { 1, 2, 2 } }, { id = 8 }, { id = 9, name = "Beta" } } end,
  caps = function() return "ok" end,
  write_caps = function() return W end,
  of_ship = function(id) return { 7 } end,
} end
local S = dofile(SRC .. "fleet_stubs.lua")
local l = S.fleets_list()
eq(#l, 2, "list n"); eq(l[1].id, "7", "id string"); eq(type(l[1].id), "string", "id type"); eq(#l[1].ships, 2, "ships dedupe"); eq(l[1].ships[2], "2", "ship string")
eq(l[2].name, "Beta", "second"); eq(#l[2].ships, 0, "no ships")
local c = S.fleets_caps(); eq(c.read, true, "read")
eq(S.fleet_of_ship("4")[1], 7, "of_ship")
for _, n in ipairs({ "fleet_create", "fleet_rename", "fleet_delete", "fleet_assign", "fleet_unassign" }) do eq(S[n], nil, n .. " gone") end
eq(S.fleet_open_window(), true, "open window"); eq(calls[1], "win", "window called")
eq(S.fleet_open_assign("7"), true, "open assign"); eq(calls[2], "assign:number7", "id as number")
local o2, e2 = S.fleet_open_assign("3"); eq(o2, false, "assign err"); eq(e2, "boom", "err text")
eq(S.fleet_assign_caps(), "ok", "caps pass"); AC = "off:unverified"; eq(S.fleet_assign_caps(), "off:unverified", "caps off")
package.loaded["mscore_wbp"] = nil
package.preload["mscore_wbp"] = function() return {} end
local S2 = dofile(SRC .. "fleet_stubs.lua")
local o3, e3 = S2.fleet_open_window(); eq(o3, false, "old window"); eq(e3, "MSCore too old", "old window why")
local o4, e4 = S2.fleet_open_assign("7"); eq(o4, false, "old assign"); eq(e4, "MSCore too old", "old assign why")
eq(S2.fleet_assign_caps(), "off:missing", "old caps")
"""


def test_stubs():
    run(STUB_BODY)


if __name__ == "__main__":
    test_fleets()
    test_stubs()
