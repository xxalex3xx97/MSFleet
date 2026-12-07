import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
# lua.exe lookup: test_fleet_pager.find_lua reads MS_MODS_ROOT\tools\lua\lua.exe (this machine: F:\MainSequence)
os.environ.setdefault("MS_MODS_ROOT", r"F:\MainSequence")
import test_fleet_pager as T

BODY = r"""
local SE = dofile(SRC .. "selftest_engine.lua")
local SR = dofile(SRC .. "selftest_steps_risky.lua")
local CLK = 0

-- stub world: ship 65281 in sector 12, inventories 1 = cargo, 2 = WarpDrive, 3 = Blueprint Unit.
-- o.* switches: spawn (false = hook absent, else fn result), instant (warp completes at once), jc_move, piloted,
-- no_inv, unverified, cap = { [inv] = { item = units } } (free room), adj/enemy/belt sectors, role.
local function mk(o)
  o = o or {}
  local e = { ver = 0, text = "", sent = {}, sid = 65281, sector = "12", dock = 0, autop = 0, jump = o.jump or 1,
    pos = { 0, 0, 0 }, roles = { ["65281"] = o.role or "Mine" }, doing_text = o.doing or "Idle", stopped = 0,
    tags = o.tags or { refuel = { 7 } }, cap = o.cap or {}, inv = o.inv or { [1] = { Hydrogen = 10, Deuterium = 5 },
    [2] = { ["Warp fuel"] = 100 }, [3] = {} }, pend = nil, pend_clock = 0 }
  local function hyd() return e.inv[1].Hydrogen or 0 end
  local function deu() return e.inv[1].Deuterium or 0 end
  local function wrp() return e.inv[2]["Warp fuel"] or 0 end
  local function reply(t) e.ver = e.ver + 1; e.text = "seq=" .. e.ver .. "\n" .. t end
  local function snap()
    return table.concat({ "sector=" .. e.sector, string.format("pos_uu=%d,%d,%d", e.pos[1], e.pos[2], e.pos[3]),
      "dock_id=" .. e.dock, "jump_set=" .. e.jump, "charging=0", "autopilot=" .. e.autop, "dock_job=none",
      "hull=" .. (e.hull or "100/100"), "shield=" .. (e.shield or "50/50"),
      "fuel_hydrogen=" .. hyd(), "fuel_deuterium=" .. (deu() + (o.other_deu or 0)), "fuel_warp=" .. wrp() }, "\n") .. "\n"
  end
  e.version = function() return e.ver end
  e.get = function() return e.text end
  e.send = function(c)
    e.sent[#e.sent + 1] = c
    if c == "st:snap" then
      if e.pend and CLK - e.pend_clock >= 4 then e.sector, e.pend = e.pend, nil end
      reply(snap())
    elseif c == "st:jc" then
      e.jump = 0
      if o.jc_move then e.pos = { 5000, 0, 0 } end
      reply("sent=1\njump_set=0\n")
    elseif c == "st:log:manual-flight" then
      if hyd() == 0 and deu() == 0 then reply("token=manual-flight\nlog=manual-flight: fuel empty\n") else reply("token=manual-flight\n") end
    end
  end
  e.sid = 65281
  e.piloted = function() return o.piloted or false end
  e.doing = function() return e.doing_text end
  e.dock_dist = nil
  if not o.no_inv then
    e.inv_ids = function() return { 1, 2 } end
    e.unit_inv = function() return 3 end
    e.inv_slots = function(inv)
      local names, rows = {}, {}
      for k, q in pairs(e.inv[inv] or {}) do if q > 0 then names[#names + 1] = k end end
      table.sort(names)
      for i, k in ipairs(names) do rows[#rows + 1] = { slot = i, item = k, qty = e.inv[inv][k] } end
      return rows
    end
    e.inv_free = function(inv, item)
      local cap = e.cap[inv] and e.cap[inv][item] or math.huge
      return cap - (e.inv[inv][item] or 0)
    end
    e.inv_move = function(src, dst, slot, amount)
      local r
      for _, x in ipairs(e.inv_slots(src)) do if x.slot == slot then r = x end end
      if not r then return false end
      local n = math.min(r.qty, amount or r.qty, e.inv_free(dst, r.item))
      if n <= 0 then return false end
      e.inv[src][r.item] = e.inv[src][r.item] - n
      e.inv[dst][r.item] = (e.inv[dst][r.item] or 0) + n
      return true
    end
    e.plan_return = SE.plan_return
    e.invxfer_verified = (not o.unverified) and function() return true end or nil
  end
  e.adjacent_safe = function() if o.adj == false then return nil, "no other sector with danger None/Low" end; return o.adj or "13", o.adj_km or 20 end
  e.ship_row = function() return { role = e.roles["65281"] } end
  e.enemy_sector = function() return o.enemy or "33" end
  e.belt_sector = function() return o.belt or "9" end
  if o.spawn ~= false then e.spawn_enemy = o.spawn or function() return true end end
  -- S5c: the st:log:PROBE spawn reply; default = the game's ok line, spawn_line = false -> no line (reply not seen)
  e.spawn_line = (o.spawn_line == nil) and "test cmd: seq=7 result: ok spawn sent" or o.spawn_line
  local base_send = e.send
  e.send = function(c)
    if c ~= "st:log:test cmd: seq=" then return base_send(c) end
    e.sent[#e.sent + 1] = c
    e.ver = e.ver + 1
    e.text = "seq=" .. e.ver .. "\ntoken=test cmd: seq=\n" .. (e.spawn_line and ("log=" .. e.spawn_line .. "\n") or "")
  end
  local F = {}
  F.roles_load = function() return e.roles end
  F.dock_tags = function() return e.tags end
  F.recall = function() e.autop = 0 end
  F.dock_auto = function() e.dock = 7 end
  F.refuel = function() e.inv[1].Hydrogen = hyd() + 20; e.inv[2]["Warp fuel"] = wrp() + 100 end
  F.emergency_stop = function() e.autop = 0; e.stopped = e.stopped + 1 end
  F.start = function() end
  F.hold = function() e.autop = 0 end
  F.warp_to = function(_, sec)
    if o.instant then e.sector = tostring(sec) else e.pend, e.pend_clock = tostring(sec), CLK end
  end
  F.warp_belt = function() e.pend, e.pend_clock = tostring(o.belt or "9"), CLK end
  F.warp_abort = function() e.pend, e.jump = nil, 0 end
  e.fleet = F
  e.apply_role = function(_, r) e.roles["65281"] = r end
  return e
end

-- run the chosen steps (R0 snapshot always first) through the real engine, restore ladder included
local function run(ids, e)
  local steps = {}
  for _, s in ipairs(SR.build(e)) do
    for _, id in ipairs({ "R0", table.unpack(ids) }) do if s.id == id then steps[#steps + 1] = s; break end end
  end
  local eng = SE.new(e, steps, {})
  for _ = 1, 900 do
    CLK = CLK + 1
    eng:tick(CLK)
    if eng:state() == "DONE" then break end
  end
  return eng:data(true)
end

local function has(s, sub) return s ~= nil and s:find(sub, 1, true) ~= nil end
local function find(d, id) for _, r in ipairs(d.results) do if r.id == id then return r end end end
local function res(d, id) local r = find(d, id); return r and r.result or "none" end

-- D8 jump-target cancel: armed only, not piloted; ship must not move
do
  eq(res(run({ "D8" }, mk { jump = 0 }), "D8"), "SKIP", "D8 skip: no armed target")
  eq(res(run({ "D8" }, mk { piloted = true }), "D8"), "SKIP", "D8 skip: piloted")
  local e = mk {}
  eq(res(run({ "D8" }, e), "D8"), "PASS", "D8 pass")
  eq(e.jump, 0, "D8 target cleared")
  eq(res(run({ "D8" }, mk { jc_move = true }), "D8"), "FAIL", "D8 fail when ship moved")
end

-- D9 zero-fuel: needs invxfer (missing / not verified -> SKIP); full path returns the fuel
do
  local d = run({ "D9" }, mk { no_inv = true })
  eq(res(d, "D9"), "SKIP", "D9 skip without invxfer")
  eq(has(find(d, "D9").detail, "MSCore invxfer missing"), true, "D9 skip reason")
  eq(res(run({ "D9" }, mk { unverified = true }), "D9"), "SKIP", "D9 skip not verified live")
  local e = mk {}
  d = run({ "D9" }, e)
  eq(res(d, "D9"), "PASS", "D9 pass")
  eq(e.dock, 7, "D9 autopilot dock")
  eq(e.inv[1].Hydrogen, 10, "D9 hydrogen back in cargo")
  eq(e.inv[1].Deuterium, 5, "D9 deuterium back in cargo")
  eq(e.inv[3].Hydrogen or 0, 0, "D9 unit empty again")
  eq(has(find(d, "D9").detail, "manual-flight seen"), true, "D9 manual-flight observed")
  eq(#d.mismatch, 0, "D9 clean return: no restore mismatch")
  e = mk { cap = { [1] = { Hydrogen = 4 } } }
  d = run({ "D9" }, e)
  eq(res(d, "D9"), "PASS", "D9 partial return still PASS")
  eq(e.inv[1].Hydrogen, 4, "D9 partial: 4 back, cargo full")
  eq(e.inv[3].Hydrogen, 6, "D9 partial: 6 left in unit")
  local mv
  for _, m in ipairs(d.moved) do if m.item == "Hydrogen" then mv = m end end
  eq(mv and mv.left, 6, "D9 leftover listed in moved list")
  -- thruster fuel only: warp fuel in cargo is never moved
  e = mk { inv = { [1] = { Hydrogen = 10, ["Warp fuel"] = 100 }, [2] = {}, [3] = {} } }
  d = run({ "D9" }, e)
  eq(res(d, "D9"), "PASS", "D9 thruster-only pass")
  eq(e.inv[1]["Warp fuel"], 100, "D9 warp fuel stays in cargo")
  eq(e.inv[3]["Warp fuel"], nil, "D9 warp fuel never reaches the unit")
  -- deuterium in another store (no thruster row in cargo, fuel not empty) -> SKIP, not FAIL
  d = run({ "D9" }, mk { inv = { [1] = { ["Warp fuel"] = 100 }, [2] = {}, [3] = {} }, other_deu = 5 })
  eq(res(d, "D9"), "SKIP", "D9 SKIP without thruster row in cargo")
  eq(has(find(d, "D9").detail, "deuterium is not in cargo inv"), true, "D9 SKIP reason")
end

-- D10 refuel: fuel added is moved back to the unit; partial return when the unit is full
do
  local e = mk {}
  local d = run({ "D10" }, e)
  eq(res(d, "D10"), "PASS", "D10 pass")
  -- native return is whole-slot: the cargo and WarpDrive slots also hold base fuel, so the return is refused (never over-return)
  eq(e.inv[1].Hydrogen, 30, "D10 return refused: 10 base + 20 stay in cargo")
  eq(e.inv[2]["Warp fuel"], 200, "D10 warp return refused: base 100 stays, 100 stays in WarpDrive")
  eq(e.inv[3].Hydrogen or 0, 0, "D10 unit gets nothing back")
  local mv
  for _, m in ipairs(d.moved) do if m.item == "Hydrogen" then mv = m end end
  eq(mv and mv.left, 20, "D10 leftover listed")
  eq(has(mv and mv.note or "", "return skipped"), true, "D10 leftover note says why")
  local mh
  for _, x in ipairs(d.mismatch) do if x.item == "Hydrogen" then mh = x end end
  eq(mh ~= nil and mh.qty == 20 and mh.where == 1, true, "D10 leftover is a restore mismatch (20 H in cargo)")
  eq(res(d, "D10"), "PASS", "D10 leftover: step stays PASS")
  e = mk { cap = { [3] = { Hydrogen = 5 } } }
  d = run({ "D10" }, e)
  eq(e.inv[1].Hydrogen, 30, "D10 partial target: still refused, 20 stay in cargo")
  eq(res(run({ "D10" }, mk { tags = {} }), "D10"), "SKIP", "D10 skip without refuel dock")
end

-- E3 recall, E4 warp adjacent and back, E5 warp abort, E6 belt (miner only)
do
  eq(res(run({ "E3" }, mk {}), "E3"), "PASS", "E3 recall pass")
  local e = mk {}
  eq(res(run({ "E4" }, e), "E4"), "PASS", "E4 pass")
  eq(e.sector, "12", "E4 back in start sector")
  e = mk {}
  eq(res(run({ "E5" }, e), "E5"), "PASS", "E5 abort pass")
  eq(e.sector, "12", "E5 sector unchanged")
  eq(res(run({ "E5" }, mk { instant = true }), "E5"), "FAIL", "E5 fail when warp finished before abort")
  eq(res(run({ "E4" }, mk { adj = false }), "E4"), "SKIP", "E4 skip: no safe sector, reason returned")
  local lf = mk { adj_km = 1200 }   -- 24 items one way, 48 round trip
  lf.RUN = { fuel = { warp = "30" } }
  eq(res(run({ "E4" }, lf), "E4"), "SKIP", "E4 skip: warp fuel 30 < 2 x jump cost")
  lf = mk { adj_km = 1200 }
  lf.RUN = { fuel = { warp = "48" } }
  eq(res(run({ "E5" }, lf), "E5"), "PASS", "E5 pass: warp fuel 48 = 2 x 24")
  lf = mk { adj_km = 1200 }
  lf.RUN = { fuel = { warp = "10" } }
  eq(res(run({ "E5" }, lf), "E5"), "SKIP", "E5 skip: warp fuel 10 < 48")
  -- E6 applies Mine itself (resumed runs skip C1/C2) and the undo restores the original role
  do local eh = mk { role = "Haul" }; eh.RUN = { taken = true, role0 = "Haul" }
    eq(res(run({ "E6" }, eh), "E6"), "PASS", "E6 applies Mine itself on a Haul ship")
    eq(eh.roles["65281"], "Haul", "E6 temp Mine role restored") end
  do local en = mk { role = "None" }; en.RUN = { taken = true, role0 = "None" }
    en.apply_role = function(_, r) en.roles["65281"] = (r ~= "None") and r or nil end
    en.ship_row = function() return { role = en.roles["65281"] } end
    local d = run({ "E6" }, en)
    eq(res(d, "E6"), "PASS", "E6 role None: PASS"); eq(en.roles["65281"], nil, "E6 role None restored"); eq(d.restore_ok, true, "E6 role None: clean restore") end
  e = mk {}
  eq(res(run({ "E6" }, e), "E6"), "PASS", "E6 belt pass")
  eq(e.sector, "12", "E6 back to start sector")
end

-- F3 combat: spawn ok -> no fallback; spawn absent or failing -> warp to enemy sector, run there, warp back
do
  local d = run({ "F3.spawn", "F3.warp", "F3.engage", "F3.flee", "F3.ff" }, mk { doing = "Attacking", spawn = false })
  eq(res(d, "F3.spawn"), "SKIP", "F3 spawn hook absent: SKIP")
  eq(has(find(d, "F3.spawn").detail, "fallback"), true, "F3 skip says fallback")
  eq(res(d, "F3.warp"), "PASS", "F3 fallback warps to enemy sector")
  eq(res(d, "F3.engage"), "PASS", "F3 engage in enemy sector")
  eq(res(d, "F3.flee"), "PASS", "F3 flee")
  eq(res(d, "F3.ff"), "PASS", "F3 hold")
  local e = mk { doing = "Attacking", spawn = false }
  d = run({ "F3.spawn", "F3.warp", "F3.engage" }, e)
  eq(e.sector, "12", "F3 warped back to start sector")
  e = mk { doing = "Attacking", spawn = function() return false, "no dev cmd" end }
  d = run({ "F3.spawn", "F3.warp" }, e)
  eq(res(d, "F3.spawn"), "FAIL", "F3 spawn failed: FAIL row")
  eq(res(d, "F3.warp"), "PASS", "F3 spawn failed: fallback runs")
  e = mk { doing = "Attacking" }
  d = run({ "F3.spawn", "F3.warp", "F3.engage" }, e)
  eq(res(d, "F3.spawn"), "PASS", "F3 spawn ok")
  eq(res(d, "F3.warp"), "SKIP", "F3 no fallback when spawn ok")
  eq(res(d, "F3.engage"), "PASS", "F3 engage after spawn")
  eq(e.roles["65281"], "Mine", "F3 engage undo restores role")
end

-- F3 preflight guard: hull and shield must be full, else F3.warp is refused with a visible reason
do
  local e = mk { doing = "Attacking", spawn = false }; e.hull = "80/100"
  local d = run({ "F3.spawn", "F3.warp", "F3.engage" }, e)
  eq(res(d, "F3.warp"), "SKIP", "F3 guard: damaged hull refuses the warp")
  eq(has(find(d, "F3.warp").detail, "refused: hull 80/100"), true, "F3 guard: reason is visible")
  eq(e.sector, "12", "F3 guard: ship never left")
  e = mk { doing = "Attacking", spawn = false }; e.shield = "10/50"
  eq(has(find(run({ "F3.spawn", "F3.warp" }, e), "F3.warp").detail, "refused: shield 10/50"), true, "F3 guard: shield not full")
end

-- F3 hull watchdog: hull < 60% of max after the warp = emergency stop + warp back + step aborted, later F3 steps SKIP
do
  local e = mk { doing = "Attacking", spawn = false }
  local base = e.fleet.warp_to
  e.fleet.warp_to = function(ids, sec) base(ids, sec); if tostring(sec) == "33" then e.hull = "50/100" end end
  local d = run({ "F3.spawn", "F3.warp", "F3.engage", "F3.flee" }, e)
  eq(res(d, "F3.warp"), "FAIL", "F3 watchdog: warp step aborted")
  eq(has(find(d, "F3.warp").detail, "hull watchdog"), true, "F3 watchdog reason")
  eq(res(d, "F3.engage"), "SKIP", "F3 watchdog: engage skipped"); eq(res(d, "F3.flee"), "SKIP", "F3 watchdog: flee skipped")
  eq(e.stopped >= 1, true, "F3 watchdog: emergency stop sent")
  eq(e.sector, "12", "F3 watchdog: warped back to the start sector")
end

-- F3.engage undo uses the ORIGINAL role from the run-start snapshot, not the role read at act time
do
  local e = mk { doing = "Attacking", spawn = false, role = "Attack" }
  e.RUN = { taken = true, role0 = "Haul" }
  run({ "F3.spawn", "F3.warp", "F3.engage" }, e)
  eq(e.roles["65281"], "Haul", "F3 engage undo restores role0, not the Attack read at act")
end

-- F3.engage restore with role None: real apply_role(None) removes the FleetRoles entry (absent == None); must restore cleanly, no 'role not restored'
do
  local e = mk { doing = "Attacking", spawn = false, role = "Attack" }
  e.RUN = { taken = true, role0 = "None" }
  e.apply_role = function(_, r) e.roles["65281"] = (r ~= "None") and r or nil end
  local d = run({ "F3.spawn", "F3.warp", "F3.engage" }, e)
  eq(e.roles["65281"], nil, "F3 engage undo role None: entry removed")
  eq(d.restore_ok, true, "F3 engage undo role None: restore ok")
  eq(#(d.restore_notes or {}), 0, "F3 engage undo role None: no restore notes")
end

-- S5c F3.spawn honesty: PASS only on the 'PROBE spawn ... result=ok' log line; absent = 'sent, reply not seen' (FAIL, fallback runs)
e = mk { doing = "Attacking", spawn_line = false }
d = run({ "F3.spawn", "F3.warp" }, e)
eq(res(d, "F3.spawn"), "FAIL", "F3 reply absent: not PASS")
eq(has(find(d, "F3.spawn").detail, "sent, reply not seen"), true, "F3 reply absent: result text")
eq(res(d, "F3.warp"), "PASS", "F3 reply absent: fallback runs")
local seen = {}
for _, c in ipairs(e.sent) do seen[c] = true end
eq(seen["st:mark:begin"] and seen["st:mark:end"] and seen["st:log:test cmd: seq="] or false, true, "F3 ring begin, end and log probe sent")
e = mk { doing = "Attacking", spawn_line = "test cmd: seq=7 result: error: no enemy base" }
d = run({ "F3.spawn" }, e)
eq(res(d, "F3.spawn"), "FAIL", "F3 reply error: FAIL")
eq(has(find(d, "F3.spawn").detail, "result: error"), true, "F3 reply error: reply quoted")
e = mk { doing = "Attacking" }
d = run({ "F3.spawn" }, e)
eq(res(d, "F3.spawn"), "PASS", "F3 reply result=ok: PASS")
eq(has(find(d, "F3.spawn").detail, "result: ok"), true, "F3 PASS quotes the reply")
e = mk { doing = "Attacking", spawn_line = "test cmd: seq=7 result: ok" }   -- not the spawn reply: not accepted
d = run({ "F3.spawn" }, e)
eq(res(d, "F3.spawn"), "FAIL", "F3 non-spawn result line: not accepted")
eq(has(find(d, "F3.spawn").detail, "reply not seen"), true, "F3 non-spawn result line: reply not seen")

-- D8 covered by E5 (E5 passed in the same run, D8 runs after it); without E5 the check is not weakened
do
  local e = mk { jump = 0 }
  local d = run({ "E5", "D8" }, e)
  eq(res(d, "E5"), "PASS", "D8/E5: E5 passes")
  eq(res(d, "D8"), "PASS", "D8 covered by E5: PASS")
  eq(has(find(d, "D8").detail, "covered by E5"), true, "D8 covered note")
  eq(res(run({ "D8" }, mk { jump = 0 }), "D8"), "SKIP", "D8 without E5: still SKIP on no armed target")
  e = mk { instant = true, jump = 0 }   -- E5 FAILs (warp finished before abort): D8 not covered
  d = run({ "E5", "D8" }, e)
  eq(res(d, "E5"), "FAIL", "D8/E5 fail: E5 fails"); eq(res(d, "D8"), "SKIP", "D8 not covered when E5 failed")
end

-- F3.engage temp Attack group: row written with grp = ship id, tracked (touch), bytes restored in the undo
do
  local files, touched = {}, {}
  local PATH = "X:/FleetAttack.txt"
  local e = mk { doing = "Attacking", role = "Mine" }
  e.data_file = function(n) return "X:/" .. n end
  e.read_file = function(p) return files[p] end
  e.write_file = function(p, t) files[p] = t end
  files[PATH] = "7|current|30|closest|30|hold|1|0|return|0|0|0|7\n"
  local orig = files[PATH]
  e.fleet.attack_set = function(ids, v)
    files[PATH] = (files[PATH] or "") .. ids[1] .. "|" .. v.search .. "|30|closest|30|hold|1|0|return|0|0|0|" .. tostring(v.grp) .. "\n"
  end
  local seen_row
  local base_start = e.fleet.start
  e.fleet.start = function(i) seen_row = files[PATH]; base_start(i) end
  e.RUN = { taken = true, role0 = "Mine" }
  local d = run({ "F3.spawn", "F3.warp", "F3.engage" }, e)
  eq(res(d, "F3.engage"), "PASS", "F3 engage with temp attack group")
  eq(has(seen_row, "65281|current|30|closest|30|hold|1|0|return|0|0|0|65281"), true, "F3 engage wrote the attack row with grp = ship id")
  eq(files[PATH], orig, "F3 engage undo restores FleetAttack.txt bytes")
  eq(d.restore_ok, true, "F3 engage temp group: clean restore")
  -- no row written (attack_set no-op) = FAIL with the reason
  local e2 = mk { doing = "Attacking", role = "Mine" }
  local f2 = {}
  e2.data_file = function(n) return "X:/" .. n end
  e2.read_file = function(p) return f2[p] end
  e2.write_file = function(p, t) f2[p] = t end
  e2.fleet.attack_set = function() end
  local d2 = run({ "F3.spawn", "F3.warp", "F3.engage" }, e2)
  eq(res(d2, "F3.engage"), "FAIL", "F3 engage: no attack row = FAIL")
  eq(has(find(d2, "F3.engage").detail, "FleetAttack.txt row"), true, "F3 engage: reason names the missing row")
end

-- finding 8: F3.engage and E6 register FleetRoles.txt in 'Files touched' and byte-restore it
do
  local function has_path(list, p) for _, x in ipairs(list or {}) do if x == p then return true end end return false end
  local RP = "X:/FleetRoles.txt"
  local function hooked(role)
    local files = { [RP] = "7|Haul\n" }
    local e = mk { doing = "Attacking", role = role }
    e.data_file = function(n) return "X:/" .. n end
    e.read_file = function(p) return files[p] end
    e.write_file = function(p, t) files[p] = t end
    local base = e.apply_role
    e.apply_role = function(i, r) files[RP] = "65281|" .. r .. "\n"; base(i, r) end
    e.RUN = { taken = true, role0 = role }
    return e, files
  end
  local e, files = hooked("Haul")
  local d = run({ "F3.spawn", "F3.warp", "F3.engage" }, e)
  eq(res(d, "F3.engage"), "PASS", "F3 engage (roles tracked): PASS")
  eq(has_path(d.files, RP), true, "F3 engage: FleetRoles.txt in files touched")
  eq(files[RP], "7|Haul\n", "F3 engage: FleetRoles.txt bytes restored")
  e, files = hooked("Haul")
  d = run({ "E6" }, e)
  eq(res(d, "E6"), "PASS", "E6 (roles tracked): PASS")
  eq(has_path(d.files, RP), true, "E6: FleetRoles.txt in files touched")
  eq(files[RP], "7|Haul\n", "E6: FleetRoles.txt bytes restored")
end
"""

if __name__ == "__main__":
    try:
        T.run(BODY)
        src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mods", "FleetUI", "Scripts", "selftest_steps_risky.lua"), encoding="utf-8").read()
        for line in src.splitlines():
            code = line.split("--", 1)[0]
            assert "stop_all_ships" not in code, "stop_all_ships used in code: " + line
            assert "Inventory:AddItems" not in code, "Inventory:AddItems used in code: " + line
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
