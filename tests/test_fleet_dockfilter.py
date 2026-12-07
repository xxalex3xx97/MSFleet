import shutil
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")
SCRIPT = os.path.join(SCR, "dock_filter.lua")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\depsirst\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


# stubs: fake MSCore set_dock_filter (records slots), fake DockFilter.txt via io.open, captured loop tick
PRE = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") end end
local calls = {}
local FN = { set_dock_filter = function(id, slot, item, z) calls[#calls + 1] = id .. ":" .. slot .. "=" .. item; return true end }
package.loaded["mscore"] = { factory_native = FN }
function ExecuteInGameThread(f) f() end
local tick
function LoopInGameThreadWithDelay(ms, f) tick = f; return 1 end
function CancelDelayedAction() end
local FILE = ""
local realopen = io.open
local MISSING = false
io.open = function(p, m)
  if tostring(p):find("DockFilter", 1, true) and MISSING then return nil end
  if tostring(p):find("DockFilter.json", 1, true) then
    return { read = function() return FILE end, close = function() end }
  end
  return realopen(p, m)
end
local function run(txt)
  calls = {}
  local rows = {}
  for id, item in txt:gmatch("(%d+)|(%S+)") do rows[#rows + 1] = '{"id":"' .. id .. '","item":"' .. item .. '"}' end
  FILE = "[" .. table.concat(rows, ",") .. "]"
  tick()
end
local function joined() return table.concat(calls, " ") end
'''.replace("@SRC@", SCR.replace("\\", "/") + "/")


BODY = r'''
dofile(SRC .. "dock_filter.lua")
-- single ore: all 8 slots = that item (as before)
run("5|ITEM_A\n")
eq(joined(), "5:0=ITEM_A 5:1=ITEM_A 5:2=ITEM_A 5:3=ITEM_A 5:4=ITEM_A 5:5=ITEM_A 5:6=ITEM_A 5:7=ITEM_A", "single ore fills 8 slots")
run("5|ITEM_A\n")
eq(#calls, 0, "unchanged = applied once")
-- several ores: round robin over the 8 slots, file order
run("5|ITEM_A\n6|ITEM_A\n6|ITEM_B\n6|ITEM_C\n")
eq(joined(), "6:0=ITEM_A 6:1=ITEM_B 6:2=ITEM_C 6:3=ITEM_A 6:4=ITEM_B 6:5=ITEM_C 6:6=ITEM_A 6:7=ITEM_B", "three ores round robin")
-- ore list changed -> applied again; dock 5 stays done
run("5|ITEM_A\n6|ITEM_B\n6|ITEM_A\n")
eq(joined(), "6:0=ITEM_B 6:1=ITEM_A 6:2=ITEM_B 6:3=ITEM_A 6:4=ITEM_B 6:5=ITEM_A 6:6=ITEM_B 6:7=ITEM_A", "reordered list reapplies only that dock")
-- file missing = early return, applied state kept (no re-apply when file comes back unchanged)
MISSING = true
calls = {}
tick()
eq(#calls, 0, "missing file returns early")
MISSING = false
run("5|ITEM_A\n6|ITEM_B\n6|ITEM_A\n")
eq(#calls, 0, "state kept across missing file")
print("N " .. n .. " " .. fails)
'''


def run(body):
    lua = find_lua()
    assert lua, "lua.exe not found"
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(PRE + body)
        p = subprocess.run([lua, drv], capture_output=True, text=True, timeout=30)
        out = p.stdout + p.stderr
        assert p.returncode == 0, "lua error: " + out
        fails = [l for l in out.splitlines() if l.startswith("FAIL")]
        assert not fails, "; ".join(fails)
        m = re.search(r"^N (\d+) (\d+)$", out, re.M)
        assert m and int(m.group(1)) > 0 and m.group(2) == "0", "no checks ran: " + out


def test_lua():
    assert os.path.exists(SCRIPT), "missing " + SCRIPT
    run(BODY)


if __name__ == "__main__":
    try:
        test_lua()
        print("ok lua dock_filter")
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
