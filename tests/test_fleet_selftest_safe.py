import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
# lua.exe lookup: test_fleet_pager.find_lua reads MS_MODS_ROOT\tools\lua\lua.exe (this machine: F:\MainSequence)
os.environ.setdefault("MS_MODS_ROOT", r"F:\MainSequence")
import test_fleet_pager as T

BODY = r"""
local SE = dofile(SRC .. "selftest_engine.lua")
local SS = dofile(SRC .. "selftest_steps_safe.lua")
local CLK = 0

-- stub env: probe replies by command text, files, names, dev toggles, fleet calls
local function mk(o)
  o = o or {}
  local e = { ver = 0, text = "", sent = {}, probe = o.probe or {}, files = {}, name = "Orig",
    dev = { Tog = false }, sid = 65281, open = {}, reasons = {} }
  e.version = function() return e.ver end
  e.get = function() return e.text end
  e.send = function(c)
    e.sent[#e.sent + 1] = c
    local t = e.probe[c]
    if t then e.ver = e.ver + 1; e.text = "seq=" .. e.ver .. "\n" .. t end
  end
  e.cfg_path = function(sid) return "cfg/" .. sid .. ".txt" end
  e.read_file = function(p) return e.files[p] end
  e.write_file = function(p, t) e.files[p] = t end
  e.cfg_set = function(sid, k, v) local p = e.cfg_path(sid); e.files[p] = (e.files[p] or "") .. k .. "=" .. v .. "\n" end
  e.cfg_get = function(sid, k) return (e.files[e.cfg_path(sid)] or ""):match(k .. "=(%S+)") end
  e.name_of = function() return e.name end
  e.rename = function(_, n) e.name = n end
  e.name_file = function() return "names.json" end
  e.ini = function() return { resource = "Ore", amount = "100", dock_hold_limit = "3", flee_on_target = "1" } end
  e.ini_path = function() return "ini.txt" end
  e.dev_keys = function() return { "Tog" } end
  e.dev_get = function(k) return e.dev[k] end
  e.dev_set = function(k, v) e.dev[k] = v end
  e.fleet = {
    ship_detail = function() end,
    emergency_stop = function(ids) e.stopped = ids[1] end,
    sector_scan = function() end,
    sector_scan_state = function() return true end,
    sector_danger = function() return { { x = 1 } } end,
    reasons = function() return e.reasons end,
    dock_to = function() e.reasons[#e.reasons + 1] = { "refused" } end,
    dock_tags = function() return {} end,
    docks = function() return {} end,
    dock_busy = function() return {} end,
  }
  for k, v in pairs(o.over or {}) do e[k] = v end
  return e
end

-- run the chosen steps (catalogue order) through the real engine
local function run(ids, e)
  local steps = {}
  for _, s in ipairs(SS.build(e)) do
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

local function list(n) local t = {}; for i = 1, n do t[i] = { i } end; return t end
local function has(s, sub) return s ~= nil and s:find(sub, 1, true) ~= nil end

-- A1 config + kill switch
do
  local d = run({ "A1" }, mk { probe = { ["st:probe:cfg"] = "config_exists=1\noff_markers=0\n" } })
  eq(d.results[1].result, "PASS", "A1 pass")
  d = run({ "A1" }, mk { probe = { ["st:probe:cfg"] = "config_exists=1\noff_markers=1\noff_marker=x_off.txt\n" } })
  eq(d.results[1].result, "FAIL", "A1 marker fail"); eq(has(d.results[1].detail, "x_off.txt"), true, "A1 marker detail")
  local e = mk {}; e.version = nil
  eq(run({ "A1" }, e).results[1].result, "SKIP", "A1 skip nil hook")
end

-- A2 ini vs effective
do
  local probe = { ["st:probe:cfg"] = "resource=Ore\namount=100\ndock_hold_limit=3\nflee_on_target=1\n" }
  eq(run({ "A2" }, mk { probe = probe }).results[1].result, "PASS", "A2 pass")
  probe = { ["st:probe:cfg"] = "resource=Ore\namount=50\ndock_hold_limit=3\nflee_on_target=1\n" }
  local d = run({ "A2" }, mk { probe = probe })
  eq(d.results[1].result, "FAIL", "A2 mismatch"); eq(has(d.results[1].detail, "amount"), true, "A2 detail")
end

-- A3 per-ship key: temp write, read back, byte-restore (also when the read-back fails)
do
  local e = mk {}; e.files["cfg/65281.txt"] = "a=1\n"
  local d = run({ "A3" }, e)
  eq(d.results[1].result, "PASS", "A3 pass"); eq(e.files["cfg/65281.txt"], "a=1\n", "A3 restored after pass")
  e = mk {}; e.files["cfg/65281.txt"] = "a=1\n"; e.cfg_get = function() return nil end
  d = run({ "A3" }, e)
  eq(d.results[1].result, "FAIL", "A3 fail"); eq(e.files["cfg/65281.txt"], "a=1\n", "A3 undo restores after fail")
  e = mk {}; e.files["cfg/65281.txt"] = "a=1\n"; e.cfg_path = nil
  d = run({ "A3" }, e)
  eq(d.results[1].result, "SKIP", "A3 skip"); eq(e.files["cfg/65281.txt"], "a=1\n", "A3 skip no write")
end

-- A4 memory-only telemetry
do
  -- cycle name A.txt rises with the clock; B.txt is event-driven (not a cycle name)
  local e = mk {}; e.live_names = function() return { "A.txt", "B.txt" } end
  e.live_cycle_names = function() return { "A.txt" } end
  e.get = function() return "x" end; e.version = function() return math.floor(CLK / 2) + 1 end; e.disk_has = function() return false end
  eq(run({ "A4" }, e).results[1].result, "PASS", "A4 pass")
  -- stale leftover: on disk at run start and unchanged = info, a file the session wrote (changed bytes) = FAIL
  e.get = function() return "x" end; e.disk_has = function(n) return n == "A.txt" end
  e.data_file = function(n) return "dll/" .. n end; e.files["dll/A.txt"] = "old"
  e.RUN = { disk0 = { ["A.txt"] = "old" } }
  local ds = run({ "A4" }, e)
  eq(ds.results[1].result, "PASS", "A4 stale file is info"); eq(has(ds.results[1].detail, "stale on disk"), true, "A4 stale text")
  e.files["dll/A.txt"] = "new"
  eq(run({ "A4" }, e).results[1].result, "FAIL", "A4 file rewritten this session fails")
  e.data_file = nil; e.RUN = nil; e.disk_has = function() return false end
  e.get = function(n) return n == "A.txt" and "x" or nil end
  local d = run({ "A4" }, e)
  eq(d.results[1].result, "PASS", "A4 unpublished event name is info"); eq(has(d.results[1].detail, "not published yet (event-driven): B.txt"), true, "A4 info detail")
  e.get = function() return "x" end; e.version = function() return 1 end
  d = run({ "A4" }, e)
  eq(d.results[1].result, "FAIL", "A4 cycle name not rising"); eq(has(d.results[1].detail, "A.txt"), true, "A4 cycle detail")
  e.version = function() return math.floor(CLK / 2) + 1 end; e.disk_has = function(n) return n == "A.txt" end
  d = run({ "A4" }, e)
  eq(d.results[1].result, "FAIL", "A4 on disk"); eq(has(d.results[1].detail, "on disk"), true, "A4 disk detail")
end

-- A5 on-demand dump
do
  local e = mk {}; e.live_names = function() return { "A.txt", "B.txt" } end
  e.dump = function() return "dump.txt" end
  e.read_path = function() return "== A.txt ==\n== B.txt ==" end
  eq(run({ "A5" }, e).results[1].result, "PASS", "A5 pass")
  e.read_path = function() return "== A.txt ==" end
  eq(run({ "A5" }, e).results[1].result, "FAIL", "A5 missing section")
  e.get = function(n) return n == "A.txt" and "x" or nil end   -- B.txt not published: info, no section needed
  local d = run({ "A5" }, e)
  eq(d.results[1].result, "PASS", "A5 unpublished info pass"); eq(has(d.results[1].detail, "B.txt"), true, "A5 unpublished info")
  e.dump = nil
  eq(run({ "A5" }, e).results[1].result, "SKIP", "A5 skip")
end

-- A6 state files, A7 logs
do
  local e = mk {}; e.state_names = function() return { "a.json" } end; e.state_check = function() return true, 2 end
  eq(run({ "A6" }, e).results[1].result, "PASS", "A6 pass")
  e.state_check = function() return false end
  eq(run({ "A6" }, e).results[1].result, "FAIL", "A6 fail")
  e = mk {}; e.logs_writable = function() return true end; e.log_rows = function() return 3 end
  eq(run({ "A7" }, e).results[1].result, "PASS", "A7 pass")
  e.log_rows = function() return 0 end
  eq(run({ "A7" }, e).results[1].result, "PASS", "A7 no rows = info, still PASS")
  e.logs_writable = function() return false end
  eq(run({ "A7" }, e).results[1].result, "FAIL", "A7 logs folder not writable = FAIL")
  e.logs_writable = function() return true end
  e.log_rows = function() return { { "r1" }, { "r2" } } end   -- real shape: fleet.log returns a table of rows
  eq(run({ "A7" }, e).results[1].result, "PASS", "A7 real table pass")
  e.log_rows = function() return {} end
  eq(run({ "A7" }, e).results[1].result, "PASS", "A7 real empty table = info")
end

-- A8 MSCore caps
do
  local probe = { ["st:probe:caps"] = "ms_loaded=1\napi=33\nexport_heal=1\nexport_jump_cancel=1\nexport_threat=1\nexport_repair=1\n" }
  eq(run({ "A8" }, mk { probe = probe }).results[1].result, "PASS", "A8 pass")
  probe = { ["st:probe:caps"] = "ms_loaded=1\napi=33\nexport_heal=1\nexport_jump_cancel=1\nexport_threat=0\nexport_repair=1\n" }
  local d = run({ "A8" }, mk { probe = probe })
  eq(d.results[1].result, "FAIL", "A8 missing export"); eq(has(d.results[1].detail, "export_threat"), true, "A8 detail")
end

-- B1 ship telemetry
do
  local probe = { ["st:snap"] = "hull=100/100\nshield=50/50\ncargo=Ore:10\nfuel_hydrogen=5\n" }
  eq(run({ "B1" }, mk { probe = probe }).results[1].result, "PASS", "B1 pass")
  -- real shape: cargo = the configured mining resource, "none" when unset (not a read failure)
  probe = { ["st:snap"] = "hull=100/100\nshield=50/50\ncargo=none\nfuel_hydrogen=5\n" }
  local d0 = run({ "B1" }, mk { probe = probe })
  eq(d0.results[1].result, "PASS", "B1 cargo none is info"); eq(has(d0.results[1].detail, "no mining resource set"), true, "B1 cargo none text")
  probe = { ["st:snap"] = "hull=-1/-1\nshield=50/50\ncargo=Ore:10\nfuel_hydrogen=5\n" }
  local d = run({ "B1" }, mk { probe = probe })
  eq(d.results[1].result, "FAIL", "B1 fail"); eq(has(d.results[1].detail, "hull"), true, "B1 detail")
end

-- B2 details panel
do
  local e = mk {}; e.detail = function() return { id = 65281, speed = 1, energy = 2, items = 3 } end
  eq(run({ "B2" }, e).results[1].result, "PASS", "B2 pass")
  e.detail = function() return { id = 65281, speed = 1, energy = 2 } end
  local d = run({ "B2" }, e)
  eq(d.results[1].result, "FAIL", "B2 fail"); eq(has(d.results[1].detail, "items"), true, "B2 detail")
  e = mk {}; e.fleet.ship_detail = nil; e.detail = function() return {} end
  eq(run({ "B2" }, e).results[1].result, "SKIP", "B2 skip")
  -- real shape: speed -1 on the first sample, energy -1 without the power grid: judged from the second sample, energy is info
  e = mk {}; local n = 0
  e.detail = function() n = n + 1; return { id = 65281, speed = (n <= 1) and -1 or 3, energy = -1, items = 2 } end
  local d2 = run({ "B2" }, e)
  eq(d2.results[1].result, "PASS", "B2 passes on the second sample"); eq(has(d2.results[1].detail, "power grid not readable"), true, "B2 energy info")
end

-- B3 rename persistence: undo restores the name (pass and fail)
do
  local e = mk {}; e.name_file = function() return "names.json" end
  local d = run({ "B3" }, e)
  eq(d.results[1].result, "PASS", "B3 pass"); eq(e.name, "Orig", "B3 name restored")
  e = mk {}; e.rename = function() end
  d = run({ "B3" }, e)
  eq(d.results[1].result, "FAIL", "B3 fail"); eq(e.name, "Orig", "B3 fail name kept")
  e = mk {}; e.name_file = nil   -- names live in the game: the hook is optional, the name read-back is the check
  eq(run({ "B3" }, e).results[1].result, "PASS", "B3 pass without name_file"); eq(e.name, "Orig", "B3 name restored without name_file")
  e = mk {}; e.name_of = nil
  eq(run({ "B3" }, e).results[1].result, "SKIP", "B3 skip without name_of")
end

-- C8 group header count
do
  local e = mk {}; e.group_counts = function() return { { header = 2, listed = 2 } } end
  eq(run({ "C8" }, e).results[1].result, "PASS", "C8 pass")
  e.group_counts = function() return { { header = 2, listed = 1 } } end
  eq(run({ "C8" }, e).results[1].result, "FAIL", "C8 fail")
  e = mk {}
  local d = run({ "C8" }, e)
  eq(d.results[1].result, "SKIP", "C8 permanent SKIP without a source"); eq(has(d.results[1].detail, "permanent SKIP"), true, "C8 reason")
end

-- D1 dock tags, D2 busy view
do
  -- real shapes: dock_tags = tag key -> list of dock ids; docks = rows with .id, .text; dock_busy = dock id -> occupant or true
  local e = mk {}; e.fleet.dock_tags = function() return { refuel = { "D1" }, Iron = { "D1" } } end
  e.fleet.docks = function() return { { id = "D1", text = "Dock A (D1)" } } end
  eq(run({ "D1" }, e).results[1].result, "PASS", "D1 pass")
  e.fleet.dock_tags = function() return { refuel = { "Gone" } } end
  local d = run({ "D1" }, e)
  eq(d.results[1].result, "FAIL", "D1 fail"); eq(has(d.results[1].detail, "Gone"), true, "D1 detail")
  e = mk {}; e.fleet.dock_busy = function() return { D1 = "65281", D2 = true } end
  d = run({ "D2" }, e)
  eq(d.results[1].result, "PASS", "D2 pass"); eq(has(d.results[1].detail, "2 busy"), true, "D2 counts map rows")
  e.fleet.dock_busy = function() return { D1 = 5 } end
  eq(run({ "D2" }, e).results[1].result, "FAIL", "D2 fail")
end

-- D6 ghost heal: real ghost -> observe only; healthy -> heal_r 0
do
  local e = mk { probe = { ["st:snap"] = "ghost=1\ndock_id=5\n" } }
  local d = run({ "D6" }, e)
  eq(d.results[1].result, "PASS", "D6 ghost pass"); eq(has(table.concat(e.sent, ","), "st:heal"), false, "D6 no heal on ghost")
  e = mk { probe = { ["st:snap"] = "ghost=0\n", ["st:heal"] = "heal_r=0\n" } }
  d = run({ "D6" }, e)
  eq(d.results[1].result, "PASS", "D6 healthy pass"); eq(has(table.concat(e.sent, ","), "st:heal"), true, "D6 heal sent")
  e = mk { probe = { ["st:snap"] = "ghost=0\n", ["st:heal"] = "heal_r=3\n" } }
  eq(run({ "D6" }, e).results[1].result, "FAIL", "D6 fail")
end

-- D7 always SKIP, nothing sent
do
  local e = mk {}
  local d = run({ "D7" }, e)
  eq(d.results[1].result, "SKIP", "D7 skip"); eq(has(d.results[1].detail, "cannot be forced"), true, "D7 reason"); eq(#e.sent, 0, "D7 nothing sent")
end

-- D11 repair: SKIP on full hull (uses B1 snapshot), PASS on damaged hull
do
  local probe = { ["st:snap"] = "hull=50/100\nshield=1/1\ncargo=Ore:1\nfuel_hydrogen=1\n", ["st:probe:repair"] = "repair_need=12\n" }
  local d = run({ "B1", "D11" }, mk { probe = probe })
  eq(d.results[2].result, "PASS", "D11 damaged pass")
  probe = { ["st:snap"] = "hull=100/100\nshield=1/1\ncargo=Ore:1\nfuel_hydrogen=1\n", ["st:probe:repair"] = "repair_need=0\n" }
  d = run({ "B1", "D11" }, mk { probe = probe })
  eq(d.results[2].result, "SKIP", "D11 full hull skip"); eq(d.results[2].detail, "hull not damaged", "D11 reason")
end

-- E1 stop: per-ship only, PASS and FAIL
do
  local probe = { ["st:snap"] = "autopilot=0\ndock_job=0\n" }
  local e = mk { probe = probe }
  eq(run({ "E1" }, e).results[1].result, "PASS", "E1 pass"); eq(e.stopped, 65281, "E1 per-ship id")
  e = mk { probe = { ["st:snap"] = "autopilot=1\ndock_job=0\n" } }
  local d = run({ "E1" }, e)
  eq(d.results[1].result, "FAIL", "E1 fail"); eq(has(d.results[1].detail, "autopilot"), true, "E1 detail")
  e = mk {}; e.fleet.emergency_stop = nil
  eq(run({ "E1" }, e).results[1].result, "SKIP", "E1 skip")
end

-- F2 sector scan + danger table
do
  -- real shapes: sector_scan returns a boolean, sector_scan_state returns { state, sector, seq, msg }
  local function f2() local e = mk {}; e.belt_sector = function() return "S1" end; e.fleet.sector_scan = function() return true end
    e.fleet.sector_scan_state = function() return { state = "done", sector = "S1", seq = 1, msg = "" } end; return e end
  local e = f2()
  eq(run({ "F2" }, e).results[1].result, "PASS", "F2 pass")
  e = f2(); e.fleet.sector_danger = function() return 5 end
  eq(run({ "F2" }, e).results[1].result, "FAIL", "F2 fail")
  e = f2(); e.fleet.sector_scan_state = function() return { state = "fail", sector = "S1", msg = "no" } end
  eq(run({ "F2" }, e).results[1].result, "FAIL", "F2 scan fail")
  e = f2(); e.belt_sector = function() return nil end
  eq(run({ "F2" }, e).results[1].result, "FAIL", "F2 no sector")
  e = mk {}; e.fleet.sector_scan = nil
  eq(run({ "F2" }, e).results[1].result, "SKIP", "F2 skip")
end

-- G3 refusal reasons
do
  local e = mk {}; e.RUN = { taken = true }
  eq(run({ "G3" }, e).results[1].result, "PASS", "G3 pass")
  e = mk {}; e.RUN = { taken = true }; e.fleet.dock_to = function() end
  local d = run({ "G3" }, e)
  eq(d.results[1].result, "FAIL", "G3 fail"); eq(has(d.results[1].detail, "999999"), true, "G3 detail")
  -- never changes fleet state: no run-start snapshot = SKIP, dock_to never called
  e = mk {}; e.fleet.dock_to = function() e.called = true end
  d = run({ "G3" }, e)
  eq(d.results[1].result, "SKIP", "G3 skip before the snapshot"); eq(e.called, nil, "G3 sent nothing before the snapshot")
  -- docked ship: no skip any more (stale docked skip removed), G3 runs and sends dock_to
  e = mk {}; e.RUN = { taken = true, dock = "45005" }; e.fleet.dock_to = function() e.called = true end
  d = run({ "G3" }, e)
  eq(d.results[1].result ~= "SKIP", true, "G3 runs on a docked ship"); eq(e.called, true, "G3 sends dock_to on a docked ship")
  e = mk {}; e.fleet.reasons = nil
  eq(run({ "G3" }, e).results[1].result, "SKIP", "G3 skip")
end

-- G4 windows open and close
do
  local e = mk {}; e.windows = function() return { "A", "B" } end
  e.win_open = function(w) e.open[w] = true end
  e.win_close = function(w) e.open[w] = false end
  e.win_is_open = function(w) return e.open[w] == true end
  eq(run({ "G4" }, e).results[1].result, "PASS", "G4 pass"); eq(e.open.A or e.open.B, false, "G4 closed")
  e = mk {}; e.windows = function() return { "A", "B" } end
  e.win_open = function(w) if w ~= "B" then e.open[w] = true end end
  e.win_close = function(w) e.open[w] = false end
  e.win_is_open = function(w) return e.open[w] == true end
  local d = run({ "G4" }, e)
  eq(d.results[1].result, "FAIL", "G4 fail"); eq(has(d.results[1].detail, "B"), true, "G4 detail")
  e = mk {}; e.windows = nil
  eq(run({ "G4" }, e).results[1].result, "SKIP", "G4 skip")
end

-- G5 dev toggle: ini shows it, undo restores the original value (pass and fail)
do
  local e = mk {}; e.ini = function() return { Tog = tostring(e.dev.Tog) } end
  eq(run({ "G5" }, e).results[1].result, "PASS", "G5 pass"); eq(e.dev.Tog, false, "G5 restored")
  e = mk {}; e.ini = function() return { Tog = "x" } end
  local d = run({ "G5" }, e)
  eq(d.results[1].result, "FAIL", "G5 fail"); eq(e.dev.Tog, false, "G5 fail restored")
  e = mk {}; e.dev_keys = function() return {} end
  eq(run({ "G5" }, e).results[1].result, "SKIP", "G5 skip"); eq(e.dev.Tog, false, "G5 skip untouched")
end

-- G6 combat sections
do
  local e = mk {}; e.combat_sections = function() return list(8) end
  eq(run({ "G6" }, e).results[1].result, "PASS", "G6 pass")
  e.combat_sections = function() return list(7) end
  eq(run({ "G6" }, e).results[1].result, "FAIL", "G6 fail")
  e.combat_sections = nil
  eq(run({ "G6" }, e).results[1].result, "SKIP", "G6 skip")
end

-- G1/G2/F3.evade: SKIP with the reason, so the report lists them
do
  local e = mk {}
  local d = run({ "G1", "G2", "F3.evade" }, e)
  eq(d.results[1].result, "SKIP", "G1 skip"); eq(has(d.results[1].detail, "covered by C1"), true, "G1 reason")
  eq(d.results[2].result, "SKIP", "G2 skip"); eq(has(d.results[2].detail, "needs a save reload"), true, "G2 reason")
  eq(d.results[3].result, "SKIP", "F3.evade skip"); eq(has(d.results[3].detail, "cannot be forced safely on one ship"), true, "F3.evade reason")
  eq(#e.sent, 0, "G1/G2/F3.evade send nothing")
end
"""

if __name__ == "__main__":
    try:
        T.run(BODY)
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
