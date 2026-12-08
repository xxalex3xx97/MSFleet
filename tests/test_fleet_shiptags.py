import shutil
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\depsirst\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


PRE = r'''
local SRC = "@SRC@"
local TMP = "@TMP@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") end end
function LoopInGameThreadWithDelay() return 1 end
function CancelDelayedAction() end
local T = dofile(SRC .. "ship_tags.lua")
T.DATA = TMP
local US = dofile(SRC .. "uc_store.lua")   -- tags (rows) and roleTags (text) live in userConfig.json, current save
US.init(TMP .. "userConfig.json", { wait_import = false })
local function file()   -- section "tags" as compact JSON rows; nil = nothing stored
  local rows = US.get().section("tags"); if rows == nil then return nil end
  local o = {}
  for _, r in ipairs(rows) do o[#o + 1] = string.format('{"id":%d,"ore":"%s"}', r.id, r.ore) end
  return "[" .. table.concat(o, ",") .. "]"
end
'''

BODY = r'''
-- desired: tag goes last, replaced, removed
eq(T.desired("Bob", "Mine", "titanium"), "Bob [MINER] [TITANIUM]", "add")
eq(T.desired("Bob [TITANIUM]", "Mine", "iron"), "Bob [MINER]", "unknown ore key = role tag only")
eq(T.desired("Bob [TITANIUM]", "Mine", "nickel"), "Bob [MINER] [NICKEL]", "replace")
eq(T.desired("Bob [NICKEL]", "None", nil), "Bob", "remove on role None")
eq(T.desired("Bob [NICKEL]", "Escort", "nickel"), "Bob [ESCORT]", "non-mining role: role tag, no ore")
eq(T.desired("Bob", "Mine", nil), "Bob [MINER]", "no ore: role tag only")
eq(T.desired("Bob [MINER] [TITANIUM]", "Mine", "titanium"), nil, "idempotent")
eq(T.desired("Bob [Hot] x", "Mine", "cobalt"), "Bob [Hot] x [MINER] [COBALT]", "non-ore brackets kept")
eq(T.desired("Bob [Hot] x [COBALT]", "None", nil), "Bob [Hot] x", "remove keeps other brackets")
eq(T.desired("Bob [MINER] [TITANIUM]", "Mine", "nickel", { rown = "MINER" }), "Bob [MINER] [NICKEL]", "ore change with own role tag")
eq(T.desired("Bob [HAULER]", "Mine", nil, { rown = "HAULER" }), "Bob [MINER]", "role change")
eq(T.desired("Bob [MINER]", "None", nil, { rown = "MINER" }), "Bob", "own role tag removed on None")
eq(T.desired("Bob [MINER]", "Mine", nil), nil, "role tag present: no change")
eq(T.desired("Bob [Hot]", "Escort", nil), "Bob [Hot] [ESCORT]", "other brackets kept, role tag added")
eq(T.desired("Bob [MINER] [WATERICE]", "Mine", "waterice", { on = false, rown = "MINER" }), "Bob", "off: no role/ore tag")
eq(T.desired("Bob", "Mining mod", nil), nil, "unknown role: nothing")
eq(T.key_of_label("Water ice"), "waterice", "label map")
eq(T.key_of_label("Strange Matter Crystal"), "strangematter", "label map 9")
eq(T.key_of_label("Misc"), nil, "misc not an ore")

-- run: queue + FleetTags.txt order
local order, q = {}, {}
local R; R = { pending = {}, confirm = function(id, nm) if R.pending[id] == nm then R.pending[id] = nil end end,
  queue = function(k, id, nm) order[#order + 1] = "queue:" .. id .. "=" .. nm; q[id] = nm; R.pending[id] = nm; return true end }
local realsave = T.save
local realrsave = T.rsave
T.rsave = function(...) local ok = realrsave(...); local c = US.get().section("roleTags") or ""; order[#order + 1] = "rsave:" .. c:gsub("\n", ";"); return ok end
local function rfile() return US.get().section("roleTags") end
T.save = function(...) local ok = realsave(...); order[#order + 1] = "save:" .. (file() or ""):gsub("\n", ";"); return ok end
local ships = { { id = "7", name = "Bob", role = "Mine", assign = { ore = "Titanium" } } }
eq(T.run(ships, R), 1, "run 1 queued")
eq(order[1], "save:[{\"id\":7,\"ore\":\"titanium\"}]", "entry written first")
eq(order[2], "rsave:7|MINER;", "role entry written before queue")
eq(order[3], "queue:7=Bob [MINER] [TITANIUM]", "then rename queued")
eq(T.rown["7"], "MINER", "rown set")
eq(rfile(), "7|MINER\n", "role file content")
eq(file(), "[{\"id\":7,\"ore\":\"titanium\"}]", "file content")
-- pending: no re-queue; confirm
eq(T.run(ships, R), 0, "pending blocks")
ships[1].name = "Bob [MINER] [TITANIUM]"
eq(T.run(ships, R), 0, "confirmed, idempotent")
-- ore changes
ships[1].assign = { ore = "Nickel" }
eq(T.run(ships, R), 1, "ore change queued")
eq(file(), "[{\"id\":7,\"ore\":\"nickel\"}]", "entry updated before rename")
ships[1].name = "Bob [MINER] [NICKEL]"; T.run(ships, R)
-- role None removes, then entry deleted once name is clean
ships[1].role = "None"; ships[1].assign = nil
eq(T.run(ships, R), 1, "remove queued")
eq(q["7"], "Bob", "name restored")
eq(file(), "[{\"id\":7,\"ore\":\"nickel\"}]", "entry kept until name is clean")
eq(T.rown["7"], "MINER", "role entry kept while tag in name")
ships[1].name = "Bob"
for _ = 1, 4 do T.run(ships, R) end
eq(T.own["7"], "nickel", "4 runs gone: entry kept")
eq(T.rown["7"], nil, "role entry dropped on clean name")
eq(rfile(), "", "role file emptied")
T.run(ships, R)
eq(file(), "[]", "5th run: entry deleted after removal")
-- user tags untouched
local u = { { id = "8", name = "Nick [NICKEL:100]", role = "Mine", assign = { ore = "Titanium" } },
  { id = "9", name = "Zed [COBALT]", role = "Mine", assign = { ore = "Titanium" } },
  { id = "10", name = "Zed2 [COBALT]", role = "None" },
  { id = "11", name = "Fine", role = "Mine", assign = nil },
  { id = "12", name = "Ice [Hot]", role = "Mine", assign = { ore = "Water ice" } } }
order = {}
eq(T.run(u, R), 2, "only the plain ships renamed")
eq(q["11"], "Fine [MINER]", "role tag on Mine w/o ore")
eq(q["12"], "Ice [Hot] [MINER] [WATERICE]", "non-ore bracket preserved")
eq(q["8"], nil, "[NICKEL:100] untouched"); eq(q["9"], nil, "unowned [COBALT] untouched"); eq(q["10"], nil, "user tag with role None untouched")
-- user-owned: entry differs from tag
T.own["9"] = "iridium"
eq(T.run({ u[2] }, R), 1, "single exact tag with own entry: Fleet's (deadlock fix)")
T.own["13"] = "iridium"
eq(T.run({ { id = "13", name = "Zed [COBALT] [NICKEL]", role = "Mine", assign = { ore = "Titanium" } } }, R), 0, "two tags with own entry: user-owned")
T.own["14"] = "iridium"
eq(T.run({ { id = "14", name = "Zed [COBALT:50]", role = "Mine", assign = { ore = "Titanium" } } }, R), 0, "amount tag with own entry: user-owned")
-- reload from disk
T.own = {}; T.rown = {}; T.loaded = false; T.run({}, R)
eq(T.own["12"], "waterice", "FleetTags.txt reloaded")
eq(T.rown["12"], "MINER", "FleetRoleTags.txt reloaded")
-- empty / unreadable name and Mine ship without assign never drop
T.own["30"] = "nickel"; T.save(true)
for _ = 1, 6 do T.run({ { id = "30", name = "", role = "Mine" } }, R) end
eq(T.own["30"], "nickel", "empty name: entry kept")
for _ = 1, 6 do T.run({ { id = "30", name = "Gx", role = "Mine" } }, R) end
eq(T.own["30"], "nickel", "Mine without assign: entry kept")
R.pending["30"] = nil
-- 4 runs gone: kept; 5th: dropped
for _ = 1, 4 do T.run({ { id = "30", name = "Gx", role = "None" } }, R) end
eq(T.own["30"], "nickel", "4 runs gone: kept")
T.run({ { id = "30", name = "Gx", role = "None" } }, R)
eq(T.own["30"], nil, "5th run gone: dropped")
-- save never writes fewer entries than on disk unless forced
T.own["31"] = "cobalt"; T.save()
local before = file()
T.own = {}; eq(T.save(), false, "fewer entries refused"); eq(file(), before, "refused save leaves file")
-- PoolAssign.txt restores a lost entry when the single exact tag equals the pool ore
local pf = io.open(TMP .. "PoolAssign.txt", "w"); pf:write("40|titanium|5\n41|cobalt|6\n42|titanium|7\n43|titanium|8\n"); pf:close()
T.own = {}; T.rown = {}; T.loaded = false; T.run({}, R)
eq(T.pool["40"], "titanium", "PoolAssign loaded")
eq(T.pool["41"], "cobalt", "PoolAssign loaded 2")
T.run({ { id = "40", name = "Mini [TITANIUM]", role = "Mine", assign = { ore = "Titanium" } } }, R)
eq(T.own["40"], "titanium", "pool match restores entry")
T.run({ { id = "41", name = "Mini [TITANIUM]", role = "Mine", assign = { ore = "Cobalt" } } }, R)
eq(T.own["41"], nil, "pool differs from tag: user's, not adopted")
T.run({ { id = "42", name = "Mini [TITANIUM:100]", role = "Mine", assign = { ore = "Titanium" } } }, R)
eq(T.own["42"], nil, "amount tag: not adopted")
T.run({ { id = "43", name = "Mini [TITANIUM] [COBALT]", role = "Mine", assign = { ore = "Titanium" } } }, R)
eq(T.own["43"], nil, "two tags: not adopted")
-- own role tag with role None: strip queued, entry dropped on a later clean run
R.pending = {}; T.rown = {}; T.own = {}
T.rown["50"] = "MINER"; T.own["50"] = "titanium"
eq(T.run({ { id = "50", name = "Bob [MINER] [TITANIUM]", role = "None" } }, R), 1, "strip queued")
eq(q["50"], "Bob", "stripped name")
eq(T.rown["50"], "MINER", "entry kept while tag shown")
T.run({ { id = "50", name = "Bob", role = "None" } }, R)
eq(T.rown["50"], nil, "entry dropped on clean name")
-- user [MINER] without entry: never stripped
eq(T.run({ { id = "51", name = "Zed [MINER]", role = "None" } }, R), 0, "user [MINER] untouched")
-- off: strips own tags, writes nothing
T.rown["52"] = "MINER"; T.own["52"] = "waterice"
local fb, rb = file(), rfile()
eq(T.run({ { id = "52", name = "Rex [MINER] [WATERICE]", role = "Mine", assign = { ore = "Water ice" } } }, R, false), 1, "off: strip queued")
eq(q["52"], "Rex", "off: stripped")
eq(file(), fb, "off: FleetTags.txt untouched"); eq(rfile(), rb, "off: FleetRoleTags.txt untouched")
-- reload role file
T.rsave(); T.rown = {}; T.loaded = false; T.run({}, R)
eq(T.rown["52"], "MINER", "role file reloaded")
-- NO LOOP: feed the queued name back
R.pending = {}
local lp = { id = "53", name = "Bob", role = "Mine", assign = { ore = "Titanium" } }
eq(T.run({ lp }, R), 1, "loop: first rename")
lp.name = q["53"]
eq(T.run({ lp }, R), 0, "loop: no second rename")
eq(T.run({ lp }, R), 0, "loop: still none")
for _, role in ipairs({ "Mine", "Haul", "Defend", "Attack", "Escort", "Clean", "None" }) do
  for _, ore in ipairs({ "titanium", "waterice", "nickel" }) do
    local o = role == "Mine" and ore or nil
    local nn = T.desired("Zed", role, o)
    if nn then
      eq(T.desired(nn, role, o), nil, "own output stable (no entry) " .. role .. ore)
      eq(T.desired(nn, role, o, { rown = T.RT[role] }), nil, "own output stable (entry) " .. role .. ore)
    end
  end
end
-- names never alter role/assign
for i, nm in ipairs({ "Bob", "[MINER]", "[ICE:5]", "", "Zed [WATERICE] [HAULER]" }) do
  local sh = { id = "6" .. i, name = nm, role = "Mine", assign = { ore = "Titanium", dock = 3 } }
  R.pending = {}; T.run({ sh }, R)
  local cnt = 0; for _ in pairs(sh.assign) do cnt = cnt + 1 end
  eq(sh.role .. sh.assign.ore .. sh.assign.dock .. cnt, "MineTitanium32", "name " .. i .. " leaves role/assign alone")
end
-- throttle
T.at = 100
eq(T.tick(function() return u end, R, 100.5), 0, "throttled")
eq(T.PERIOD, 1, "tick every second")
-- T.enabled: cached 5 s, no io.open inside the window; reset forces a recheck
do
  local realopen, realclock = io.open, os.clock
  local clk, opens = 0, 0
  io.open = function(p, m) opens = opens + 1; return realopen(p, m) end
  os.clock = function() return clk end
  T.en_at = nil
  eq(type(T.enabled()), "boolean", "enabled returns boolean")
  local base = opens
  for i = 1, 49 do clk = i * 0.1; T.enabled() end   -- 0.1 .. 4.9 s
  eq(opens, base, "enabled: no io.open inside 5 s window")
  clk = 5.0; T.enabled()
  local second = opens
  eq(second > base, true, "enabled: rechecked at 5 s")
  for i = 1, 49 do clk = 5.0 + i * 0.1; T.enabled() end
  eq(opens, second, "enabled: no io.open in second window")
  T.enabled_reset(); T.enabled()
  eq(opens > second, true, "enabled: reset forces recheck")
  io.open, os.clock = realopen, realclock
end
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


def test_shiptags():
    run()


if __name__ == "__main__":
    try:
        run()
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
