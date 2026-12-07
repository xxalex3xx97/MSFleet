import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
# lua.exe lookup: test_fleet_pager.find_lua reads MS_MODS_ROOT\tools\lua\lua.exe (this machine: F:\MainSequence)
os.environ.setdefault("MS_MODS_ROOT", r"F:\MainSequence")
import test_fleet_pager as T

BODY = r"""
local SE = dofile(SRC .. "selftest_engine.lua")
local SM = dofile(SRC .. "selftest_steps_move.lua")
local CLK = 0
local RG, ESC, HG, RT = "D/FleetRoleGroups.txt", "D/FleetEscort.txt", "D/FleetHaulGroups.txt", "D/FleetHaulRoute_990001.txt"

-- stub env: probe replies by command (a function = next reply, called at send time), files, roles, fleet calls
local function mk(o)
  o = o or {}
  local e = { ver = 0, text = "", sent = {}, probe = o.probe or {}, files = { [RG] = "rg0", [ESC] = "esc0" },
    sid = 65281, sel = { 65281 }, roles = { ["65281"] = "Mine" }, rg = {}, eg = {}, applied = {}, log = {},
    doing_text = "Idle", tags = {}, docks = { { id = 7, name = "D7" } }, dock_calls = {} }
  e.version = function() return e.ver end
  e.get = function() return e.text end
  e.send = function(c)
    e.sent[#e.sent + 1] = c
    local t = e.probe[c]
    if type(t) == "function" then t = t() end
    if t then e.ver = e.ver + 1; e.text = "seq=" .. e.ver .. "\n" .. t end
  end
  e.data_file = function(n) return "D/" .. n end
  e.read_file = function(p) return e.files[p] end
  e.write_file = function(p, t) e.files[p] = t end
  e.sel_ids = function() return e.sel end
  e.ship_row = function() return { rmask = 63, role = e.roles["65281"] } end
  e.doing = function() return e.doing_text end
  e.on_foot = function() return false end
  e.busy_dock = function() return nil end
  e.apply_role = function(ids, r) e.roles[tostring(ids[1])] = r; e.applied[#e.applied + 1] = r end
  local F = {}
  F.roles_load = function() return e.roles end
  F.rgroups_load = function() return e.rg end
  F.rgroups_save = function(g) e.rg = g; e.files[RG] = "saved" end
  F.group_missing = function(id, role)
    local list = role == "Escort" and e.eg or e.rg
    for _, g in ipairs(list) do for _, x in ipairs(g.ids) do if x == tostring(id) then return false end end end
    return true
  end
  F.escort_load_groups = function() return e.eg end
  F.escort_save_groups = function(g) e.eg = g; e.files[ESC] = "saved" end
  F.role_ok = function(_, r) return o.role_ok == nil or o.role_ok(r) end
  F.start = function() e.log[#e.log + 1] = "start" end
  F.hold = function() e.log[#e.log + 1] = "hold" end
  F.emergency_stop = function(i) e.log[#e.log + 1] = "stop"; e.stops = (e.stops or 0) + 1; e.stop_ids = i end
  F.clean_go = function() e.log[#e.log + 1] = "clean_go" end
  F.haul_route_save = function(steps, _, rid) e.route = steps; e.rid = rid; e.files["D/FleetHaulRoute_" .. rid .. ".txt"] = "route" end
  F.haul_route_load = function() return nil end
  F.haul_groups_save = function(g) e.hgroups = g; e.files[HG] = "hg" end
  F.dock = function() e.dock_calls[#e.dock_calls + 1] = "dock" end
  F.undock = function() e.log[#e.log + 1] = "undock" end
  F.unload = function() e.log[#e.log + 1] = "unload" end
  F.refuel = function() e.log[#e.log + 1] = "refuel" end
  F.clean_set = function(ids, v) e.clean_v = v; e.log[#e.log + 1] = "clean_set"; e.files["D/FleetClean.txt"] = "clean" end
  F.park = function() e.log[#e.log + 1] = "park" end
  F.dock_to = function(_, d) e.dock_calls[#e.dock_calls + 1] = tostring(d) end
  F.dock_tags = function() return e.tags end
  F.docks = function() return e.docks end
  F.dock_busy = function() return e.busy or {} end
  e.fleet = F
  for k, v in pairs(o.over or {}) do e[k] = v end
  return e
end

-- run the chosen steps (catalogue order) through the real engine, then the restore ladder
local function run(ids, e)
  local steps = {}
  for _, s in ipairs(SM.build(e)) do
    for _, id in ipairs(ids) do if s.id == id then steps[#steps + 1] = s end end
  end
  local eng = SE.new(e, steps, {})
  for _ = 1, 600 do
    CLK = CLK + 1
    eng:tick(CLK)
    if eng:state() == "DONE" then break end
  end
  return eng:data(true)
end

local function has(s, sub) return s ~= nil and s:find(sub, 1, true) ~= nil end
local function seq(...) local t, i = { ... }, 0; return function() i = i + 1; return t[i] or t[#t] end end
local function find(d, id) for _, r in ipairs(d.results) do if r.id == id then return r end end end

-- C1 role cycle: all six roles, original role and group bytes restored
do
  local e = mk {}
  local d = run({ "C1" }, e)
  eq(d.results[1].result, "PASS", "C1 pass")
  eq(table.concat(e.applied, ","), "Mine,Haul,Clean,Escort,Defend,Attack,Mine", "C1 role order then original back")
  eq(e.roles["65281"], "Mine", "C1 original role restored")
  eq(e.files[RG], "rg0", "C1 role-group bytes restored")
  eq(e.files[ESC], "esc0", "C1 escort bytes restored")
  eq(has(d.results[1].detail, "Cleaner PASS"), true, "C1 detail per role")
end

-- C1 caps: roles the ship cannot take are SKIP, the rest still run
do
  local e = mk { role_ok = function(r) return r ~= "Defend" and r ~= "Attack" end }
  local d = run({ "C1" }, e)
  eq(d.results[1].result, "PASS", "C1 caps still pass")
  eq(has(d.results[1].detail, "Defender SKIP (caps"), true, "C1 caps skip detail")
  eq(table.concat(e.applied, ","), "Mine,Haul,Clean,Escort,Mine", "C1 caps: no Defend/Attack applied")
end

-- C1 FAIL when the role never reaches FleetRoles; undo still restores
do
  local e = mk { apply_role = nil }
  e.apply_role = function(ids, r) e.applied[#e.applied + 1] = r end
  local d = run({ "C1" }, e)
  eq(d.results[1].result, "FAIL", "C1 role not written -> FAIL")
  eq(e.files[RG], "rg0", "C1 fail still restores group bytes")
end

-- C1 pre: the selected ship must be the test ship
do
  local e = mk { sel = nil }
  e.sel_ids = function() return { 1 } end
  eq(run({ "C1" }, e).results[1].result, "FAIL", "C1 wrong selection -> FAIL")
  eq(#e.applied, 0, "C1 wrong selection: nothing applied")
end

-- C2 miner loop: start, doing text PASS; undo = per-ship stop
do
  local e = mk {}
  e.doing_text = "Mining"
  local d = run({ "C2" }, e)
  eq(d.results[1].result, "PASS", "C2 pass")
  eq(e.log[1], "start", "C2 start sent")
  eq(e.stop_ids[1], "65281", "C2 undo stops this ship only")
  e = mk {}
  eq(run({ "C2" }, e).results[1].result, "FAIL", "C2 nothing running -> FAIL")
end

-- E2 start / hold: start, then hold, then autopilot off in st:snap
do
  -- real shape: the mining state is mine_run in st:snap, the row text is not read
  local e = mk { probe = { ["st:snap"] = "mine_run=1\nautopilot=0\ndock_job=none\n" } }
  e.doing_text = "Idle"
  local d = run({ "E2" }, e)
  eq(d.results[1].result, "PASS", "E2 pass")
  eq(table.concat(e.log, ","), "start,hold,stop", "E2 start, hold, undo stop")
end

-- C3 hauler convoy: route Wait 5 s + Park, undo deletes the route and restores the group bytes
do
  local e = mk {}
  e.tags = { park = { 7 } }
  e.doing_text = "Hauling"
  local d = run({ "C3" }, e)
  eq(d.results[1].result, "PASS", "C3 pass")
  eq(e.route[1].act, "wait", "C3 route first step wait")
  eq(e.route[1].amt, 5, "C3 wait 5 s")
  eq(e.route[2].act, "park", "C3 route then park")
  eq(e.hgroups[1].ids[1], "65281", "C3 convoy of 1")
  eq(e.files[RT], nil, "C3 undo deletes the test route")
  eq(e.files[HG], nil, "C3 undo: group file was absent, deleted")
  e = mk {}
  e.files[HG] = "hg0"
  e.doing_text = "Hauling"
  run({ "C3" }, e)
  eq(e.files[HG], "hg0", "C3 undo restores original group bytes")
  e = mk {}
  e.files[RT] = "stale"   -- leftover of a crashed run: never reused, never deleted, the next free id is taken
  e.doing_text = "Hauling"
  eq(run({ "C3" }, e).results[1].result, "PASS", "C3 stale route id: next free id used")
  eq(e.rid, 990002, "C3 takes the first free test route id")
  eq(e.files[RT], "stale", "C3 leaves the stale route alone")
  eq(e.files["D/FleetHaulRoute_990002.txt"], nil, "C3 undo removes its own route file")
  e = mk {}
  for i = 0, 19 do e.files["D/FleetHaulRoute_" .. (990001 + i) .. ".txt"] = "stale" end
  eq(run({ "C3" }, e).results[1].result, "SKIP", "C3 skip when every test route id is taken")
  e = mk {}   -- convoy never starts (FAIL path = same undo as an abort): route file and group line are removed
  e.files[HG] = "hg0"
  eq(run({ "C3" }, e).results[1].result, "FAIL", "C3 nothing running -> FAIL")
  eq(e.files[RT], nil, "C3 undo after fail: route file removed")
  eq(e.files[HG], "hg0", "C3 undo after fail: group file bytes restored")
end

-- C3 observation: AUTOSTART role=haul in the log counts when the row text is still Idle; no parking dock = no Park step
do
  local e = mk { probe = { ["st:log:AUTOSTART"] = "log=AUTOSTART ship=65281 role=haul\n" } }
  e.doing_text = "Idle"
  eq(run({ "C3" }, e).results[1].result, "PASS", "C3 AUTOSTART role=haul observed")
  eq(#e.route, 1, "C3 no parking dock: route is the wait step only")
end

-- C4 cleaner: the temp group is written through clean_set (the Fleet window call) before clean_go
do
  local e = mk {}
  e.doing_text = "Cleaning"
  eq(run({ "C4" }, e).results[1].result, "PASS", "C4 pass")
  eq(table.concat(e.log, ","):find("clean_set", 1, true) ~= nil, true, "C4 group through clean_set")
  eq(e.files["D/FleetClean.txt"], nil, "C4 undo restores FleetClean.txt (was absent)")
  eq(e.clean_v.grp, 65281, "C4 clean_set carries grp > 0 (engine clean_grouped needs it)")
end

-- M0 run-start snapshot: dock, role, sector, fuel, telemetry files on disk
do
  local e = mk { probe = { ["st:snap"] = "dock_id=45005\nsector=2229\nfuel_hydrogen=9\npos_uu=1,2,3\n" } }
  e.live_names = function() return { "A.txt" } end
  e.files["D/A.txt"] = "stale"
  run({ "M0" }, e)
  eq(e.RUN.taken, true, "M0 sets taken"); eq(e.RUN.dock, "45005", "M0 start dock"); eq(e.RUN.role0, "Mine", "M0 start role")
  eq(e.RUN.sector, "2229", "M0 sector"); eq(e.RUN.fuel.hydrogen, "9", "M0 fuel"); eq(e.RUN.disk0["A.txt"], "stale", "M0 telemetry bytes")
end

-- C4 caps skip; C5 escort: SKIP on foot
do
  local e = mk { role_ok = function(r) return r ~= "Clean" end }
  eq(run({ "C4" }, e).results[1].result, "SKIP", "C4 caps skip")
  e = mk {}
  e.on_foot = function() return true end
  local d = run({ "C5" }, e)
  eq(d.results[1].result, "SKIP", "C5 on foot skip")
  eq(has(d.results[1].detail, "on foot"), true, "C5 skip reason")
end

-- D3 refuel / unload are risky 'R' and in the list; refuel SKIP without a refuel tag
do
  local e = mk {}
  local risk = {}
  for _, s in ipairs(SM.build(e)) do risk[s.id] = s.risk end
  eq(risk["D3.refuel"], "R", "D3 refuel risky")
  eq(risk["D3.unload"], "R", "D3 unload risky")
  eq(risk["F1"], "S", "F1 safe stop")
  eq(run({ "D3.refuel" }, e).results[1].result, "SKIP", "D3 refuel skip without tag")
  e = mk { probe = { ["st:snap"] = "dock_id=3\n" } }
  e.tags = { park = { 3 } }
  eq(run({ "D3.park" }, e).results[1].result, "PASS", "D3 park pass (docked after)")
  eq(e.log[1], "park", "D3 park sent")
  -- D3.settle: stop sent and autopilot read off before the refuel order; SKIP without refuel tag
  e = mk {}
  eq(run({ "D3.settle" }, e).results[1].result, "SKIP", "D3.settle skip without refuel tag")
  e = mk { probe = { ["st:snap"] = "autopilot=0\ndock_job=none\n" } }
  e.tags = { refuel = { 3 } }
  local d = run({ "D3.settle" }, e)
  eq(d.results[1].result, "PASS", "D3.settle pass")
  eq(e.log[1], "stop", "D3.settle sends stop")
end

-- D3 dock PASS on docked dock_id; D4 undock: snap docked then undocked
do
  local e = mk { probe = { ["st:snap"] = "dock_id=5\n" } }
  eq(run({ "D3.dock" }, e).results[1].result, "PASS", "D3 dock pass")
  e = mk { probe = { ["st:snap"] = seq("dock_id=5\n", "dock_id=5\n", "dock_id=0\n") } }
  local d = run({ "M0c", "D4" }, e)
  eq(find(d, "D4").result, "PASS", "D4 undock pass")
  e = mk { probe = { ["st:snap"] = "dock_id=0\n" } }
  eq(find(run({ "M0c", "D4" }, e), "D4").result, "SKIP", "D4 skip not docked")
end

-- D3.dock queued behind a busy dock: a FREE dock is sent after QUEUE_REDIRECT_SECS; no free dock = PASS with a note at the deadline
do
  local e = mk { probe = { ["st:snap"] = "dock_id=0\nnet_wait=wait_busy holder=65281\n" } }
  e.docks = { { id = 7 }, { id = 9 } }
  e.busy = { ["7"] = "65281" }
  local d = run({ "D3.dock" }, e)
  eq(e.dock_calls[#e.dock_calls], "9", "D3.dock redirects to the free dock via dock_to")
  eq(d.results[1].result, "FAIL", "D3.dock redirect: ship never docks in the stub -> FAIL after the second window")
  e = mk { probe = { ["st:snap"] = "dock_id=0\nnet_wait=wait_busy holder=65281\n" } }
  e.docks = { { id = 7 } }
  e.busy = { ["7"] = "65281" }
  d = run({ "D3.dock" }, e)
  eq(d.results[1].result, "PASS", "D3.dock queued with no free dock = PASS with note")
  eq(has(d.results[1].detail, "queued behind a busy dock"), true, "D3.dock queued note")
  e = mk { probe = { ["st:snap"] = "dock_id=0\nnet_wait=wait_busy holder=65281\n" } }
  e.docks = { { id = 7 }, { id = 9 } }
  e.busy = { ["7"] = "65281" }
  e.fleet.dock_to = function(_, dk) e.dock_calls[#e.dock_calls + 1] = tostring(dk); e.probe["st:snap"] = "dock_id=" .. dk .. "\n" end
  d = run({ "D3.dock" }, e)
  eq(d.results[1].result, "PASS", "D3.dock redirected and docked = PASS")
  eq(has(d.results[1].detail, "redirected to free dock 9"), true, "D3.dock redirect note")
end

-- D3.dock on a ship that STARTED docked: dock_to its own start dock (undock + re-dock cycle), PASS with note
do
  local e = mk { probe = { ["st:snap"] = seq("dock_id=5\n", "dock_id=5\n", "dock_id=0\n", "dock_id=5\n") } }
  local d = run({ "M0b", "D3.dock" }, e)
  eq(find(d, "D3.dock").result, "PASS", "D3.dock started docked: PASS after undock+dock cycle")
  eq(e.dock_calls[#e.dock_calls], "5", "D3.dock started docked: dock_to the start dock")
  eq(has(find(d, "D3.dock").detail, "started docked"), true, "D3.dock started docked: note")
  -- never leaves the start dock: PASS-with-note at the deadline (dock_to may be a no-op there)
  e = mk { probe = { ["st:snap"] = "dock_id=5\n" } }
  d = run({ "M0b", "D3.dock" }, e)
  eq(find(d, "D3.dock").result, "PASS", "D3.dock no cycle: " .. tostring(find(d, "D3.dock").detail))
  eq(has(find(d, "D3.dock").detail, "no undock observed"), true, "D3.dock no-cycle note")
end

-- D5 busy-dock float: SKIP without a second ship
do
  local e = mk {}
  eq(run({ "D5" }, e).results[1].result, "SKIP", "D5 skip without 2nd ship")
end

-- M0 start snapshot: undo re-docks a ship that started docked
do
  local e = mk { probe = { ["st:snap"] = seq("dock_id=5\n", "dock_id=0\n", "dock_id=5\n") } }
  local d = run({ "M0" }, e)
  eq(d.results[1].result, "PASS", "M0 pass")
  eq(e.dock_calls[1], "5", "M0 undo re-docks at the start dock")
end

-- F1 stop per ship: only this ship id, never a stop_all_ships call
do
  local e = mk { probe = { ["st:snap"] = "autopilot=0\ndock_job=none\n" } }
  local d = run({ "F1" }, e)
  eq(d.results[1].result, "PASS", "F1 pass")
  eq(#e.stop_ids, 1, "F1 one ship id")
  eq(e.stop_ids[1], "65281", "F1 stops the test ship")
end
"""

if __name__ == "__main__":
    try:
        T.run(BODY)
        src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mods", "FleetUI", "Scripts", "selftest_steps_move.lua"), encoding="utf-8").read()
        for line in src.splitlines():
            assert "stop_all_ships" not in line or line.lstrip().startswith("--"), "stop_all_ships used in code: " + line
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
