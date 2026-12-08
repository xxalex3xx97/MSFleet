"""Duplicate ship names (ship_numbers.lua): 'Prospector 1/2/3', numbers stick, user names untouched.
Run: python -I tests\\test_fleet_shipnames.py"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\depsirst\LuaRaw\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


PRE = r'''
local SRC = "@SRC@"
local TMP = "@TMP@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") end end
local N = dofile(SRC .. "ship_numbers.lua")
N.DATA = TMP
local US = dofile(SRC .. "uc_store.lua")   -- names live in userConfig.json section "names" (current save)
local USER = TMP .. "userConfig.json"
US.init(USER, { wait_import = false })
local function file() local s = US.get().section("names"); return s end   -- nil = nothing stored
'''

BODY = r'''
-- base: tags and trailing number stripped
eq(N.base("Prospector"), "Prospector", "base plain")
eq(N.base("Prospector 2"), "Prospector", "base number")
eq(N.base("Prospector [TITANIUM] 2"), "Prospector", "base tag stripped")
eq(N.base("Prospector [TITANIUM]"), "Prospector", "base tag only")
eq(N.base("Mk 2 Hauler"), "Mk 2 Hauler", "inner number kept")

-- R fake: confirm clears pending, queue records
local R = { pending = {}, q = {} }
function R.confirm(id, nm) if R.pending[id] == nm then R.pending[id] = nil end end
function R.queue(k, id, nm) R.q[id] = nm; R.pending[id] = nm; return true end
local function ships(list)
  local t = {}
  for _, p in ipairs(list) do t[#t + 1] = { id = p[1], name = p[2] } end
  return t
end
local function reset(name) R.q = {}; R.pending = {}; N.map = {}; N.loaded = true; N.at = -1e9; os.remove(USER); US.init(USER, { wait_import = false }) end

-- three Prospectors -> 1/2/3
reset()
local n3 = N.run(ships({ { "7", "Prospector" }, { "8", "Prospector" }, { "9", "Prospector" } }), R)
eq(n3, 3, "three queued")
eq(R.q["7"], "Prospector 1", "first gets 1")
eq(R.q["8"], "Prospector 2", "second gets 2")
eq(R.q["9"], "Prospector 3", "third gets 3")
eq(file(), "7|1|Prospector\n8|2|Prospector\n9|3|Prospector\n", "names section written")
-- once numbered, nothing more
eq(N.run(ships({ { "7", "Prospector 1" }, { "8", "Prospector 2" }, { "9", "Prospector 3" } }), R), 0, "numbered: no rename")

-- number sticks after one renamed away; 4th joining gets 4
R.q = {}; R.pending = {}; N.map = {}; N.loaded = false; N.load()
eq(N.run(ships({ { "7", "Prospector 1" }, { "8", "Prospector 2" }, { "9", "Prospector 3" } }), R), 0, "reload: no rename")
eq(N.run(ships({ { "7", "Foo" }, { "8", "Prospector 2" }, { "9", "Prospector 3" } }), R), 0, "1 renamed away: no rename, 2/3 stay")
eq(N.map["7"].n, 1, "renamed-away keeps its number")
eq(N.run(ships({ { "7", "Foo" }, { "8", "Prospector 2" }, { "9", "Prospector 3" }, { "10", "Prospector" } }), R), 1, "4th joins")
eq(R.q["10"], "Prospector 4", "4th gets 4")

-- user-renamed numbered ship is never touched
reset()
N.map = { ["20"] = { n = 2, base = "Prospector" } }
eq(N.run(ships({ { "20", "Dave" }, { "21", "Prospector" }, { "22", "Prospector" } }), R), 2, "user name skipped, other two get numbers")
eq(R.q["20"], nil, "user-renamed not queued")
eq(R.q["21"], "Prospector 1", "free number 1 (2 is reserved)")
eq(R.q["22"], "Prospector 3", "next free after reserved 2")

-- tag stripped from base for counting, kept on the numbered name; shared with bare name
reset()
eq(N.run(ships({ { "30", "Prospector [TITANIUM]" }, { "31", "Prospector" } }), R), 2, "tagged + bare share base")
eq(R.q["30"], "Prospector 1 [TITANIUM]", "tag kept in new name")
eq(R.q["31"], "Prospector 2", "bare gets 2")

-- two tagged ships: numbers before the tag, tag kept
reset()
eq(N.run(ships({ { "32", "Prospector [TITANIUM]" }, { "33", "Prospector [TITANIUM]" } }), R), 2, "two tagged queued")
eq(R.q["32"], "Prospector 1 [TITANIUM]", "first tagged gets 1 + tag")
eq(R.q["33"], "Prospector 2 [TITANIUM]", "second tagged gets 2 + tag")
eq(file(), "32|1|Prospector\n33|2|Prospector\n", "tagged: base saved without tag")

-- role/ore tags: numbers go before the tags; ship_tags sees the result as final
reset()
eq(N.run(ships({ { "1", "Medium Miner [MINER] [WATERICE]" }, { "2", "Medium Miner [MINER]" } }), R), 2, "role-tagged queued")
eq(R.q["1"], "Medium Miner 1 [MINER] [WATERICE]", "number before role+ore tags")
eq(R.q["2"], "Medium Miner 2 [MINER]", "number before role tag")
do
  local ST = dofile(SRC .. "ship_tags.lua")
  eq(ST.desired("Medium Miner 1 [MINER] [WATERICE]", "Mine", "waterice", { rown = "MINER" }), nil, "ship_tags leaves numbered name alone")
end

-- unique ship untouched; unreadable names never judged
reset()
eq(N.run(ships({ { "40", "Solo" }, { "41", "41" }, { "42", "" } }), R), 0, "unique + unreadable: no rename")

-- corrupt file = empty map
US.get().set_section("names", "garbage\n5|x\n", "world")
N.loaded = false; N.load()
eq(next(N.map), nil, "corrupt file: empty map")

-- throttle
N.at = 100
eq(N.tick(function() return {} end, R, 100.5), 0, "throttled")
print("N " .. n .. " " .. fails)
'''


def run():
    lua = find_lua()
    assert lua, "lua.exe not found"
    with tempfile.TemporaryDirectory() as td:
        pre = PRE.replace("@SRC@", SCR.replace("\\", "/") + "/").replace("@TMP@", td.replace("\\", "/") + "/")
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w", encoding="utf-8") as f:
            f.write(pre + BODY)
        p = subprocess.run([lua, drv], capture_output=True, text=True, timeout=30)
        out = p.stdout + p.stderr
    fails = [l for l in out.splitlines() if l.startswith("FAIL") or "lua:" in l]
    assert not fails, "; ".join(fails)
    m = re.search(r"^N (\d+) (\d+)$", out, re.M)
    assert m and int(m.group(1)) > 0 and m.group(2) == "0", "no checks ran: " + out


def test_shipnames():
    run()


if __name__ == "__main__":
    try:
        run()
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
