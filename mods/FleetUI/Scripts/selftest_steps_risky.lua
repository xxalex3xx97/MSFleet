-- Self-test RISKY steps (S4b): jump-target cancel, zero-fuel manual flight + autopilot dock, refuel + return,
-- recall, warp to an adjacent safe sector, warp abort, warp to belt, combat (spawn_enemy, or warp to an enemy sector).
-- Every catalogue step is risk 'R' and carries describe= for the confirm panel. Pure Lua, same contract as selftest_steps_move.lua.
-- Unit-tested: tests/test_fleet_selftest_risky.py. Fleet commands: env.fleet only (per ship, never stop_all_ships);
-- probes: c.send (ctx.send). Never Inventory:AddItems: item moves go through the MSCore invxfer hooks only.
-- env hooks (a missing hook -> SKIP 'hook X not wired'; inventory hooks -> SKIP 'MSCore invxfer missing'):
--   version(name), get(name), sid, fleet, piloted() -> bool,
--   inv_ids(sid) -> {cargo_inv, warp_inv} (MSCore_ship_inv_ids; order ASSUMED, not verified live),
--   unit_inv() -> inv id of the Blueprint Unit (live 45002), inv_slots(inv) -> rows {slot, item, qty} (MSCore_inv_slots; shape ASSUMED),
--   inv_move(src, dst, slot, amount) -> bool (MSCore invxfer; amount = units, nil = whole slot; amount needed for partial returns), invxfer_verified() -> bool (absent/false -> SKIP 'not verified live'),
--   inv_free(inv, item) -> units | nil (optional, nil = no limit), plan_return(moved, free) (= selftest_engine E.plan_return),
--   doing(sid) -> Fleet doing text, apply_role(ids, engRole), dock_dist(sid, dock) -> metres | nil (optional),
--   spawn_enemy(sid) -> ok[, why] (dev command), enemy_sector() -> sector id with real enemies (SectorDanger rows) | nil,
--   adjacent_safe() -> adjacent sector id with SectorDanger None/Low | nil, belt_sector() -> belt sector id | nil.
local M = {}
local PROBE = "SelfTestProbe.txt"
local SETTLE_SECS = 2
local MOVE_GAP_SECS = 2    -- one item move per gap: the game applies a transfer asynchronously
local MAX_MOVES = 20
local DOCK_SECS = 120
local WARP_SECS = 120
local ABORT_AFTER = 3      -- warp abort is sent this long after the warp
local RET_SECS = 20        -- fuel return must read back within this
local ROLE_SECS = 8
local STOP_SECS = 15
local STOP_M = 20          -- D9: docked ship must stop within this distance of the dock (m, when measured)
local JUMP_M = 5           -- D8: ship must not move more than this (m)
local UU_PER_M = 100       -- UE units are cm (ASSUMED)
local ENGAGE_SECS = 60
local SPAWN_REPLY_SECS = 15   -- F3.spawn: wait this long for the 'test cmd: seq=<n> result:' reply before 'sent, reply not seen'
local HULL_MIN = 0.6           -- F3 hull watchdog: below this share of max hull = emergency stop + warp back + abort the step
local WATCH_GAP = 1            -- F3 hull watchdog: seconds between st:snap polls
local FUEL = { "fuel_hydrogen", "fuel_deuterium", "fuel_warp" }
local SHOW = { fuel_hydrogen = "Hydrogen", fuel_deuterium = "Deuterium", fuel_warp = "Warp fuel" }

local function parse(text)
  local kv = {}
  for line in (text or ""):gmatch("[^\n]+") do
    line = line:gsub("\r$", "")
    local k, v = line:match("^([%w_]+)=(.*)$")
    if k then kv[k] = v end
  end
  return kv
end

-- per-run state shared by the three step files (selftest_ui.lua resets env.RUN at start_request; M0 fills it before any step)
local function RUN(env) env.RUN = env.RUN or {}; return env.RUN end
local function lost(c) return c and c.lost and c.lost() end

local function on(v) return v == "1" or v == "true" end
local function off(v) return v == nil or v == "" or v == "0" or v == "false" or v == "none" end
local function idle(d) return d == nil or d == "" or tostring(d):lower() == "idle" end
local function num(v) return tonumber(v) end

local function need(env, ...)
  for _, n in ipairs({ ... }) do
    if env[n] == nil then return "hook " .. n .. " not wired" end
  end
  return nil
end

local function fleet_need(env, ...)
  if type(env.fleet) ~= "table" then return "fleet API missing" end
  for _, n in ipairs({ ... }) do
    if type(env.fleet[n]) ~= "function" then return "fleet." .. n .. " missing" end
  end
  return nil
end

local function inv_need(env)
  for _, n in ipairs({ "inv_ids", "inv_slots", "inv_move", "unit_inv", "plan_return" }) do
    if env[n] == nil then return "MSCore invxfer missing (hook " .. n .. ")" end
  end
  return nil
end

-- one probe round trip per call: nil while waiting; the parsed kv once the reply came (re-arms for the next call)
local function probe(env, c, p, cmd)
  if not p.asked then
    p.asked = true
    p.v0 = env.version(PROBE) or 0
    c.send(cmd)
    return nil
  end
  if (env.version(PROBE) or 0) <= p.v0 then return nil end
  p.asked = false
  local kv = parse(env.get(PROBE))
  if kv.hull then RUN(env).last = kv end
  if env.note_snap then env.note_snap(kv) end   -- hull<=0 = ship destroyed (engine alive check)
  return kv
end

-- "cur/max" -> cur, max (numbers) or nil
local function frac(s)
  local a, b = tostring(s or ""):match("^(%-?[%d%.]+)/(%-?[%d%.]+)$")
  return tonumber(a), tonumber(b)
end

-- full hull and shield in kv? -> true | false, reason
local function full_health(kv)
  if not kv then return false, "no ship snapshot yet" end
  local hc, hm = frac(kv.hull)
  local sc, sm = frac(kv.shield)
  if not hc or not hm or hm <= 0 or hc < hm then return false, "hull " .. tostring(kv.hull) .. " is not full" end
  if not sc or not sm or sc < sm then return false, "shield " .. tostring(kv.shield) .. " is not full" end
  return true
end

-- hull watchdog poll (about 1 s): true + reason when hull < HULL_MIN of max (or <= 0), else false
local function hull_low(env, c, w)
  if not w.asked and w.t and c.now() - w.t < WATCH_GAP then return false end
  local kv = probe(env, c, w, "st:snap")
  if not kv then return false end
  w.t = c.now()
  local hc, hm = frac(kv.hull)
  if hc and hm and hm > 0 and hc < HULL_MIN * hm then return true, "hull " .. kv.hull .. " below " .. math.floor(HULL_MIN * 100) .. "%" end
  return false
end

local function ids(env) return { tostring(env.sid) } end

-- the last 'log=... test cmd: seq=<n> result: ...' line of the st:log reply text (parse() keeps one log= per key only)
local function spawn_line(txt)
  local found
  for l in txt:gmatch("[^\r\n]+") do
    local m = l:match("^log=(.*)$")
    if m and not found and m:find("test cmd: seq=", 1, true) and (m:find("result: ok spawn", 1, true) or m:find("result: error", 1, true)) then found = m end
  end
  return found
end

local function docked_at(kv)
  local d = kv and kv.dock_id
  if d == nil or d == "" or d == "0" or d == "none" or d == "-1" then return nil end
  return d
end

local function pos3(s)
  local x, y, z = tostring(s or ""):match("(%-?[%d%.]+)[, ]+(%-?[%d%.]+)[, ]+(%-?[%d%.]+)")
  if x then return { tonumber(x), tonumber(y), tonumber(z) } end
  return nil
end

-- metres between two {x,y,z} (UU), nil when either is unknown
local function dist_m(a, b)
  if not a or not b then return nil end
  local dx, dy, dz = a[1] - b[1], a[2] - b[2], a[3] - b[3]
  return math.sqrt(dx * dx + dy * dy + dz * dz) / UU_PER_M
end

local function fuel_of(kv)
  return { fuel_hydrogen = num(kv.fuel_hydrogen) or 0, fuel_deuterium = num(kv.fuel_deuterium) or 0, fuel_warp = num(kv.fuel_warp) or 0 }
end

local function fuel_matches(kv, want)
  for f, v in pairs(want) do
    local got = num(kv[f])
    if not got or math.abs(got - v) > 0.5 then return false end
  end
  return true
end

local function field_of(item)
  local s = tostring(item or ""):lower()
  if s:find("hydrogen", 1, true) then return "fuel_hydrogen" end
  if s:find("deuterium", 1, true) then return "fuel_deuterium" end
  if s:find("warp", 1, true) then return "fuel_warp" end
  return nil
end

-- first fuel row with qty > 0 (any fuel when item is nil), else the row of that item
local function find_row(rows, item)
  local f = item and field_of(item)
  for _, r in ipairs(rows or {}) do
    if field_of(r.item) and (item == nil or field_of(r.item) == f) and (num(r.qty) or 0) > 0 then return r end
  end
  return nil
end

-- ship cargo inv (first id), WarpDrive inv (second id), set of the ship's inv ids
local function ship_invs(env)
  local t = env.inv_ids(env.sid)
  if t == nil then return nil end   -- ids not read back yet (the hook answers nil on a cache miss)
  local set = {}
  for _, v in ipairs(t) do set[tostring(v)] = true end
  return t[1], t[2], set
end

-- fuel the ship should read back after the return: base, plus what stayed in the ship, minus what left it
local function expect_fuel(p)
  local want = {}
  for f, v in pairs(p.base) do want[f] = v end
  for _, m in ipairs(p.mv) do
    local f = field_of(m.item)
    if f then
      if p.ship[tostring(m.to)] then want[f] = want[f] + (m.left or 0) end
      if p.ship[tostring(m.from)] then want[f] = want[f] - (m.left or 0) end
    end
  end
  return want
end

-- fuel this test moved into inventory inv (sum over the forward moves of that fuel; matched by fuel field, not item name)
local function test_in(p, inv, item)
  local n, f = 0, field_of(item)
  if not f then return 0 end
  for _, m in ipairs(p.mv) do
    if tostring(m.to) == tostring(inv) and field_of(m.item) == f then n = n + (m.qty or 0) end
  end
  return n
end

-- polled undo: plan the return (E.plan_return, newest first), move one slot per poll, then wait for the fuel to read back.
-- The move is whole-slot (TRANSFER, no amount): a slot holding more of the item than this test moved there is NOT moved
-- (it would return other fuel), the step says so.
local function return_undo(env, c, p, q)
  if #p.mv == 0 or lost(c) then return true end
  if not p.planned then
    p.planned, p.t, p.ri = true, c.now(), 0
    p.plan = env.plan_return(p.mv, env.inv_free)
    for j, e in ipairs(p.plan) do
      local m = p.mv[#p.mv - j + 1]
      m.left, m.returned_ok = e.left, false
    end
  end
  if p.ri < #p.plan then
    local j = p.ri + 1
    local e = p.plan[j]
    local m = p.mv[#p.mv - j + 1]
    local rows = {}
    if e.back > 0 then
      rows = env.inv_slots(e.src)
      if rows == nil then return nil end   -- slot list not read back yet (hook answers nil on a cache miss)
    end
    if e.back == 0 then
      m.note = "target full"
    else
      local row = find_row(rows, e.item)
      if not row then
        m.left, m.note = m.qty, "return move failed"
      elseif (num(row.qty) or 0) > test_in(p, e.src, e.item) then
        m.left, m.note = m.qty, "return skipped: slot holds more than this test moved (whole-slot move would return other fuel)"
      else
        local sent = env.inv_move(e.src, e.dst, row.slot)
        if sent == nil then return nil end   -- move busy: same slot again on the next poll (p.ri not advanced)
        if sent == false then m.left, m.note = m.qty, "return move failed"
        else m.returned_ok = e.left == 0 end
      end
    end
    p.ri = j
    if e.left > 0 and not m.note then m.note = "partial: target full" end
    return nil
  end
  p.expect = p.expect or expect_fuel(p)
  local kv = probe(env, c, q, "st:snap")
  if not kv then return nil end
  if fuel_matches(kv, p.expect) then return true end
  if c.now() - p.t > RET_SECS then
    return false, string.format("fuel not back: want H %s D %s W %s", tostring(p.expect.fuel_hydrogen),
      tostring(p.expect.fuel_deuterium), tostring(p.expect.fuel_warp))
  end
  return nil
end

-- start sector, set by the R0 snapshot of the current run
local start_sector

-- polled undo for warps: back to the start sector (re-sent every 20 s until read back)
-- warp fuel check: 1 warp fuel item = 50 km (mb_belt.hpp), jump cost = ceil(km/50), the test needs 2x (out and back).
-- fuel = run-start snapshot (RUN.fuel.warp); unknown fuel = no skip
local function warp_fuel_skip(env, km)
  local have, km = tonumber((RUN(env).fuel or {}).warp), tonumber(km)
  if not have or not km then return nil end
  local need = 2 * math.ceil(km / 50)
  if have < need then return ("warp fuel %d < %d (2 x jump cost of %.0f km)"):format(have, need, km) end
  return nil
end

local function warp_undo(env, c, p, q)
  if not p.acted or not start_sector or lost(c) then return true end
  local kv = probe(env, c, q, "st:snap")
  if not kv then return nil end
  if tostring(kv.sector) == start_sector then return true end
  if not p.backT or c.now() - p.backT > 20 then
    p.backT = c.now()
    env.fleet.warp_to(ids(env), start_sector)
  end
  return nil
end

-- watchdog trip: emergency stop, warp back to the start sector, drop the combat flags so the later F3 steps SKIP; the step FAILs
local function abort_combat(env, c, SH, why)
  SH.combat_ready, SH.engaged, SH.spawn_ok = false, false, false
  if not lost(c) then
    env.fleet.emergency_stop(ids(env))
    if start_sector then env.fleet.warp_to(ids(env), start_sector) end
  end
  return false, "hull watchdog: " .. tostring(why) .. ": emergency stop + warp back to sector " .. tostring(start_sector) .. ", step aborted"
end

-- polled role restore to the ORIGINAL role (run-start snapshot, never the role read at act time: C7 had left Attack on the ship)
-- true once read back (absent FleetRoles entry == None; FleetShips role counts too), nil while waiting, false,why on timeout
local function role_back(env, c, p, SH)
  local orig = SH.role0 or RUN(env).role0 or p.orig
  if not orig or not p.acted then return true end
  if not p.roled then p.roled, p.t2 = true, c.now(); env.apply_role(ids(env), orig); return nil end
  local row = env.ship_row()
  if (env.fleet.roles_load()[tostring(env.sid)] or "None") == orig or (row and (row.role or "None") == orig) then return true end
  if c.now() - p.t2 > ROLE_SECS then return false, "role not restored" end
  return nil
end

-- FleetAttack.txt byte tracking for a step that writes it (needs env data hooks; absent hooks = nothing tracked)
local ATK_FILE = "FleetAttack.txt"
local ROLES_FILE = "FleetRoles.txt"
local function atk_backup(env, c, p, names)   -- names: files to back up + touch (default FleetAttack.txt); same scheme as C1 backup()
  if not (env.data_file and env.read_file and env.write_file) then return end
  p.bak, p.order = p.bak or {}, p.order or {}
  for _, n in ipairs(names or { ATK_FILE }) do
    local path = env.data_file(n)
    if not p.bak[path] then p.bak[path] = { text = env.read_file(path) }; p.order[#p.order + 1] = path end
    if c.touch then c.touch(path) end
  end
end
-- polled: true once every backed-up file reads back as its bytes (absent file = nil text = deleted)
local function atk_restore(env, p)
  local pending = false
  for _, path in ipairs(p.order or {}) do
    if env.read_file(path) ~= p.bak[path].text then env.write_file(path, p.bak[path].text); pending = true end
  end
  if pending then return nil end
  return true
end
-- attack group column of the ship's FleetAttack.txt row (id|search|searchKm|pick|flee|idle|big|mission|after|warp|coop|emer|grp), nil when no row/no hooks
local function atk_grp(env)
  if not (env.data_file and env.read_file) then return nil end
  for line in (env.read_file(env.data_file(ATK_FILE)) or ""):gmatch("[^\r\n]+") do
    local f = {}
    for x in (line .. "|"):gmatch("([^|]*)|") do f[#f + 1] = x end
    if f[1] == tostring(env.sid) then return tonumber(f[13]) or 0 end
  end
  return nil
end

function M.build(env)
  local SH = {}     -- per run: R0 snapshot, combat flags
  start_sector = nil
  local S = {}
  local function add(t) S[#S + 1] = t end

  do -- R0 start snapshot (internal read, not a catalogue row)
    local p = {}
    add { id = "R0", name = "risky start snapshot", risk = "S", timeout = 15,
      skip = function() return need(env, "version", "get") end,
      observe = function(c)
        local kv = probe(env, c, p, "st:snap"); if not kv then return nil end
        SH.snap = kv
        SH.start_pos = pos3(kv.pos_uu)
        start_sector = tostring(kv.sector)
        local r0 = RUN(env)
        if r0.taken then start_sector = tostring(r0.sector or kv.sector) end   -- M0 ran first: its sector is the run start
        SH.role0 = r0.role0
        return true, "sector " .. tostring(kv.sector) .. ", jump_set " .. tostring(kv.jump_set)
      end }
  end

  do -- D9 zero-fuel: move all thruster fuel to the unit, wait for manual-flight, autopilot dock, then move it back
    local p, q = { mv = {}, ship = {}, base = {} }, {}
    add { id = "D9", name = "zero-fuel: manual flight, then autopilot dock", risk = "R", timeout = DOCK_SECS + 120,
      describe = "moves ALL thruster fuel (hydrogen, deuterium) from the ship cargo into the Blueprint Unit (real transfer), waits for the manual-flight log line, runs autopilot dock, then moves the fuel back. Run after D4 (undock).",
      skip = function()
        local r = need(env, "version", "get") or inv_need(env) or fleet_need(env, "dock_auto", "emergency_stop")
        if r then return r end
        if not (env.invxfer_verified and env.invxfer_verified()) then return "not verified live" end
        if SH.snap and docked_at(SH.snap) then return "ship docked: undock first (D4)" end
        return nil
      end,
      undo = function(c) return return_undo(env, c, p, q) end,
      observe = function(c)
        if not p.stage then
          local kv = probe(env, c, q, "st:snap"); if not kv then return nil end
          p.base = fuel_of(kv)
          local cargo, warp, ship = ship_invs(env)
          p.unit = env.unit_inv()
          if not (cargo and p.unit) then return nil end   -- inv ids not read back yet
          p.cargo, p.warp, p.ship = cargo, warp, ship
          p.stage, p.t = "move", c.now()
          return nil
        end
        if p.stage == "move" then
          if p.fail then return false, p.fail end
          if p.last and c.now() - p.last < MOVE_GAP_SECS then return nil end
          local rows = env.inv_slots(p.cargo)
          if rows == nil then return nil end   -- slot list not read back yet (the move is still in flight)
          local row = find_row(rows, "Hydrogen") or find_row(rows, "Deuterium")   -- thruster fuel only, never warp fuel
          if not row then p.nothr = true end
          if not row or #p.mv >= MAX_MOVES then p.stage, p.t = "empty", c.now(); return nil end
          local m = { item = row.item, qty = num(row.qty) or 0, from = p.cargo, to = p.unit, slot = row.slot }
          c.moved[#c.moved + 1] = m
          p.mv[#p.mv + 1] = m
          p.last = c.now()
          if not env.inv_move(p.cargo, p.unit, row.slot) then p.fail = "inv_move failed (slot " .. tostring(row.slot) .. ")" end
          return nil
        end
        if p.stage == "empty" then
          local kv = probe(env, c, q, "st:snap"); if not kv then return nil end
          local f = fuel_of(kv)
          if f.fuel_hydrogen == 0 and f.fuel_deuterium == 0 then p.stage, p.t = "manual", c.now(); return nil end
          if c.now() - p.t > STOP_SECS then
            if p.nothr then return "SKIP", "deuterium is not in cargo inv: cannot empty thruster fuel" end
            return false, "thruster fuel not empty: H " .. f.fuel_hydrogen .. " D " .. f.fuel_deuterium
          end
          return nil
        end
        if p.stage == "manual" then
          local kv = probe(env, c, q, "st:log:manual-flight"); if not kv then return nil end
          if kv.log then
            p.manual = kv.log
            env.fleet.dock_auto(ids(env))
            p.stage, p.t = "dock", c.now()
            return nil
          end
          if c.now() - p.t > STOP_SECS then return false, "no manual-flight log line after emptying fuel" end
          return nil
        end
        local kv = probe(env, c, q, "st:snap"); if not kv then return nil end
        local d = docked_at(kv)
        if not d then
          if c.now() - p.t > DOCK_SECS then return false, "not docked after " .. DOCK_SECS .. " s" end
          return nil
        end
        local dd = env.dock_dist and env.dock_dist(env.sid, d)
        if dd and dd > STOP_M then return false, string.format("stopped %.1f m from dock %s", dd, d) end
        return true, "manual-flight seen, docked at " .. d .. ", " .. (dd and string.format("stop %.1f m", dd) or "stop distance not measured (hook dock_dist not wired)")
      end }
  end

  do -- D10 refuel at the refuel dock; the fuel it adds is recorded and moved back at undo, as capacity allows
    local p, q = { mv = {}, ship = {}, base = {} }, {}
    add { id = "D10", name = "refuel (warp fuel into the WarpDrive)", risk = "R", timeout = DOCK_SECS + 60,
      describe = "docks at the refuel dock and refuels: hydrogen/deuterium into cargo, warp fuel into the WarpDrive. At the end the fuel added is moved back to the unit as capacity allows; leftovers are listed.",
      skip = function()
        local r = need(env, "version", "get") or inv_need(env) or fleet_need(env, "refuel", "dock_tags")
        if r then return r end
        if not (env.invxfer_verified and env.invxfer_verified()) then return "not verified live" end
        if not ((env.fleet.dock_tags() or {}).refuel or {})[1] then return "no refuel dock tagged" end
        return nil
      end,
      undo = function(c) return return_undo(env, c, p, q) end,
      observe = function(c)
        local kv = probe(env, c, q, "st:snap"); if not kv then return nil end
        if not p.stage then
          p.base = fuel_of(kv)
          local cargo, warp, ship = ship_invs(env)
          p.unit = env.unit_inv()
          if not (cargo and p.unit) then return nil end   -- inv ids not read back yet
          p.cargo, p.warp, p.ship = cargo, warp, ship
          p.stage, p.t = "refuel", c.now()
          env.fleet.refuel(ids(env))
          return nil
        end
        local now_f = fuel_of(kv)
        local rose = false
        for _, f in ipairs(FUEL) do if now_f[f] > p.base[f] then rose = true end end
        if not rose then
          if c.now() - p.t > DOCK_SECS then return false, "no fuel rise after refuel" end
          return nil
        end
        if not p.rt then p.rt = c.now(); return nil end
        if c.now() - p.rt < SETTLE_SECS then return nil end
        local parts = {}
        for _, f in ipairs(FUEL) do
          local d = now_f[f] - p.base[f]
          if d > 0 then
            local m = { item = SHOW[f], qty = d, from = p.unit, to = (f == "fuel_warp") and p.warp or p.cargo }
            c.moved[#c.moved + 1] = m
            p.mv[#p.mv + 1] = m
          end
          parts[#parts + 1] = SHOW[f] .. " " .. tostring(p.base[f]) .. " -> " .. tostring(now_f[f])
        end
        return true, table.concat(parts, ", ") .. "; " .. #p.mv .. " item line(s) to return at undo"
      end }
  end

  do -- E3 recall to me: autopilot off, sector unchanged
    local p = {}
    add { id = "E3", name = "recall to me", risk = "R", timeout = WARP_SECS,
      describe = "recalls the ship to the player. Ship stays where it ends; nothing is undone.",
      skip = function() return need(env, "version", "get") or fleet_need(env, "recall") end,
      act = function(c) p.t = c.now(); env.fleet.recall(ids(env)) end,
      observe = function(c)
        if c.now() - p.t < SETTLE_SECS then return nil end
        local kv = probe(env, c, p, "st:snap"); if not kv then return nil end
        if tostring(kv.sector) ~= start_sector then return false, "sector changed to " .. tostring(kv.sector) end
        if on(kv.autopilot) then
          if c.now() - p.t > WARP_SECS then return false, "autopilot still on after " .. WARP_SECS .. " s" end
          return nil
        end
        return true, "recalled: autopilot off, sector " .. tostring(kv.sector)
      end }
  end

  do -- E4 warp to an adjacent safe sector and back
    local p, q = { target = nil }, {}
    add { id = "E4", name = "warp to adjacent safe sector and back", risk = "R", timeout = 2 * WARP_SECS + 30,
      describe = "warps the ship to an adjacent sector with SectorDanger None/Low, then warps it back to the start sector.",
      skip = function()
        local r = need(env, "version", "get", "adjacent_safe") or fleet_need(env, "warp_to")
        if r then return r end
        local why
        p.target, why = env.adjacent_safe()
        if not p.target then return why or "no other None/Low sector" end
        return warp_fuel_skip(env, why)
      end,
      undo = function(c) return warp_undo(env, c, p, q) end,
      act = function(c) p.acted, p.stage, p.t = true, "out", c.now(); env.fleet.warp_to(ids(env), p.target) end,
      observe = function(c)
        local kv = probe(env, c, q, "st:snap"); if not kv then return nil end
        if p.stage == "out" then
          if tostring(kv.sector) == tostring(p.target) then
            p.stage, p.t = "back", c.now()
            env.fleet.warp_to(ids(env), start_sector)
            return nil
          end
          if c.now() - p.t > WARP_SECS then return false, "no warp to sector " .. tostring(p.target) end
          return nil
        end
        if tostring(kv.sector) == start_sector then return true, "sector " .. start_sector .. " -> " .. tostring(p.target) .. " -> back" end
        if c.now() - p.t > 2 * WARP_SECS then return false, "no warp back to sector " .. start_sector end
        return nil
      end }
  end

  do -- E5 warp abort: sector unchanged, jump target cleared
    local p, q = { target = nil }, {}
    add { id = "E5", name = "warp abort (jump cancel on cancel)", risk = "R", timeout = WARP_SECS,
      describe = "starts a warp to an adjacent safe sector, then aborts it. Expect: sector unchanged, jump target cleared. Undo: back to the start sector if it moved.",
      skip = function()
        local r = need(env, "version", "get", "adjacent_safe") or fleet_need(env, "warp_to", "warp_abort")
        if r then return r end
        local why
        p.target, why = env.adjacent_safe()
        if not p.target then return why or "no other None/Low sector" end
        return warp_fuel_skip(env, why)
      end,
      undo = function(c) return warp_undo(env, c, p, q) end,
      act = function(c) p.acted, p.t = true, c.now(); env.fleet.warp_to(ids(env), p.target) end,
      observe = function(c)
        if not p.aborted then
          if c.now() - p.t < ABORT_AFTER then return nil end
          env.fleet.warp_abort(ids(env))
          p.aborted = c.now()
          return nil
        end
        if c.now() - p.aborted < SETTLE_SECS then return nil end
        local kv = probe(env, c, q, "st:snap"); if not kv then return nil end
        if tostring(kv.sector) ~= start_sector then return false, "sector changed to " .. tostring(kv.sector) .. " (warp finished before abort)" end
        if on(kv.jump_set) then return false, "jump target still armed after abort" end
        SH.e5_pass = true
        return true, "abort: sector unchanged, jump target cleared"
      end }
  end

  do -- D8 jump-target cancel: after E5: only when a target was armed at the snapshot (E5 passed = covered by E5)
    local p, q = {}, {}
    add { id = "D8", name = "jump-target cancel", risk = "R", timeout = 40,
      describe = "clears the armed jump target (st:jc). The ship must not move more than 5 m. Irreversible: there is no undo.",
      skip = function()
        local r = need(env, "version", "get", "piloted")
        if r then return r end
        if not SH.snap then return "no start snapshot" end
        p.covered = SH.e5_pass
        if p.covered then return nil end   -- E5 passed in this run: its abort already proved the jump cancel
        if not on(SH.snap.jump_set) then return "no armed jump target at snapshot" end
        if on(SH.snap.charging) then return "ship is charging a jump" end
        if env.piloted() then return "ship is piloted by the player" end
        return nil
      end,
      observe = function(c)
        if p.covered then return true, "covered by E5 (abort cleared the target)" end
        if not p.sent then
          local kv = probe(env, c, p, "st:jc"); if not kv then return nil end
          p.sent, p.t, p.jc = true, c.now(), kv
          p.base = pos3((RUN(env).last or SH.snap).pos_uu)   -- E4/E5 may have moved the ship since the start snapshot
          return nil
        end
        if c.now() - p.t < SETTLE_SECS then return nil end
        local kv = probe(env, c, q, "st:snap"); if not kv then return nil end
        local m = dist_m(p.base, pos3(kv.pos_uu))
        if on(kv.jump_set) then return false, "jump target still armed" end
        if m and m > JUMP_M then return false, string.format("ship moved %.1f m", m) end
        return true, "target cleared (sent " .. tostring(p.jc.sent) .. "), moved " .. (m and string.format("%.1f m", m) or "? m (no position)")
      end }
  end

  do -- E6 warp to the belt: miners only, needs a belt sector other than the start sector
    local p, q = { target = nil }, {}
    add { id = "E6", name = "warp to belt (miner)", risk = "R", timeout = 2 * WARP_SECS + 30,
      describe = "warps a miner to the asteroid belt sector, then warps it back. Partly tested: the belt arrival is checked, not the mining after it.",
      skip = function()
        local r = need(env, "version", "get", "belt_sector", "ship_row") or fleet_need(env, "warp_belt")
        if r then return r end
        if not env.apply_role then return "hook apply_role not wired (E6 needs role Mine)" end
        p.target = env.belt_sector()
        if not p.target then return "no belt sector" end
        if tostring(p.target) == start_sector then return "ship already in the belt sector" end
        return nil
      end,
      undo = function(c)
        local r, why = warp_undo(env, c, p, q)
        if r ~= true then return r, why end
        if not p.roleset then return true end
        if lost(c) then return atk_restore(env, p) end
        local r2, why2 = role_back(env, c, p, SH)   -- temp Mine role: back to the original
        if r2 == nil then return nil end
        if atk_restore(env, p) == nil then return nil end   -- FleetRoles.txt bytes back
        return r2, why2
      end,
      act = function(c)
        p.acted, p.t = true, c.now()
        local cur = (env.ship_row() or {}).role
        if cur ~= "Mine" then   -- resumed runs skip C1/C2: E6 applies Mine itself (temp role, undo restores)
          p.roleset, p.orig, p.stage = true, cur or "None", "role"
          atk_backup(env, c, p, { ROLES_FILE })
          env.apply_role(ids(env), "Mine")
        else
          p.stage = "out"; env.fleet.warp_belt(ids(env))
        end
      end,
      observe = function(c)
        if p.stage == "role" then
          if (env.ship_row() or {}).role == "Mine" then p.stage, p.t = "out", c.now(); env.fleet.warp_belt(ids(env)); return nil end
          if c.now() - p.t > ROLE_SECS then return false, "Mine role not applied (ship role " .. tostring((env.ship_row() or {}).role) .. ")" end
          return nil
        end
        local kv = probe(env, c, q, "st:snap"); if not kv then return nil end
        if p.stage == "out" then
          if tostring(kv.sector) == tostring(p.target) then
            p.stage, p.t = "back", c.now()
            env.fleet.warp_to(ids(env), start_sector)
            return nil
          end
          if c.now() - p.t > WARP_SECS then return false, "no warp to belt sector " .. tostring(p.target) end
          return nil
        end
        if tostring(kv.sector) == start_sector then return true, "belt " .. tostring(p.target) .. " reached, back to " .. start_sector end
        if c.now() - p.t > 2 * WARP_SECS then return false, "no warp back from the belt" end
        return nil
      end }
  end

  -- F3 combat. F3.spawn: practice enemy by dev command. If that is unavailable or fails, F3.warp moves the ship to a
  -- sector with real enemies (fallback) and the engage / flee / hold steps run there. Undo of F3.warp warps back.
  do
    local p, q = {}, {}
    add { id = "F3.spawn", name = "practice enemy (spawn_enemy)", risk = "R", timeout = 60,
      describe = "spawns one practice enemy next to the ship with the dev command. It cannot be removed afterwards. If spawn is unavailable or fails, the ship is warped to a sector with real enemies instead.",
      skip = function()
        SH.spawn_ok = false
        local r = need(env, "spawn_enemy")
        if r then return r .. ": fallback path" end
        return nil
      end,
      act = function(c)
        p.t = c.now()
        c.send("st:mark:begin")   -- ring on: the game's 'test cmd: seq=<n> result:' line lands in it
        local ok, a, b = pcall(env.spawn_enemy, env.sid)
        if not ok then p.ok, p.why = false, tostring(a) else p.ok, p.why = a and true or false, b end
      end,
      observe = function(c)
        if c.now() - p.t < SETTLE_SECS then return nil end
        if not p.ended then p.ended = true; c.send("st:mark:end") end
        if not p.ok then SH.spawn_ok = false; return false, "spawn failed (" .. tostring(p.why or "no reason") .. "): fallback path" end
        -- engine observe is PASS/FAIL only (no SKIP from observe), so an unseen reply is FAIL, never PASS; the fallback runs
        local kv = probe(env, c, q, "st:log:test cmd: seq=")
        if not kv then
          if c.now() - p.t > SPAWN_REPLY_SECS then SH.spawn_ok = false; return false, "sent, reply not seen: fallback path" end
          return nil
        end
        local line = spawn_line(env.get(PROBE) or "")
        if not line then
          q.asked = false   -- no reply line yet: ask again until SPAWN_REPLY_SECS
          if c.now() - p.t > SPAWN_REPLY_SECS then SH.spawn_ok = false; return false, "sent, reply not seen: fallback path" end
          return nil
        end
        local res = line:match("result:%s*(.-)%s*$") or ""
        if res:lower():find("^ok") then SH.spawn_ok = true; return true, line end
        SH.spawn_ok = false   -- error* (e.g. 'no enemy base') or anything else: the fallback path runs at once
        return false, "spawn reply: " .. line .. ": fallback path"
      end }
  end

  do
    local p, q, w = { target = nil }, {}, {}
    add { id = "F3.warp", name = "fallback: warp to a sector with real enemies", risk = "R", timeout = WARP_SECS + 30, needs_ship = true,
      describe = "only when spawn is unavailable or failed: warps the ship to a sector with real enemies (SectorDanger rows), runs the combat steps there, then warps back.",
      skip = function()
        if SH.spawn_ok then return "spawn_enemy worked: fallback not needed" end
        local r = need(env, "version", "get", "enemy_sector") or fleet_need(env, "warp_to")
        if r then return r end
        -- preflight guard: the enemy sector can kill the ship, so hull and shield must be full (last st:snap read of this run)
        local ok, why = full_health(RUN(env).last or SH.snap)
        if not ok then return "refused: " .. why .. " (combat fallback needs full hull and shield)" end
        p.target = env.enemy_sector()
        if not p.target then return "no sector with real enemies" end
        return nil
      end,
      undo = function(c) return warp_undo(env, c, p, q) end,
      act = function(c) p.acted, p.t = true, c.now(); env.fleet.warp_to(ids(env), p.target) end,
      observe = function(c)
        local low, why = hull_low(env, c, w)
        if low then return abort_combat(env, c, SH, why) end
        local kv = probe(env, c, q, "st:snap"); if not kv then return nil end
        if tostring(kv.sector) == tostring(p.target) then
          SH.combat_ready, SH.enemy_sector = true, tostring(p.target)
          return true, "warped to enemy sector " .. tostring(p.target)
        end
        if c.now() - p.t > WARP_SECS then return false, "no warp to enemy sector " .. tostring(p.target) end
        return nil
      end }
  end

  do -- F3.engage: Attacker role + start, waits for a doing text
    local p, w = {}, {}
    add { id = "F3.engage", name = "engage (Attacker role, start)", risk = "R", timeout = ENGAGE_SECS + 30, needs_ship = true,
      describe = "sets the ship to Attacker and starts it against the enemy. The ship may take fire. Undo: emergency stop, role back to the original.",
      skip = function()
        if not (SH.spawn_ok or SH.combat_ready) then return "no enemies: spawn failed and no enemy sector" end
        return need(env, "version", "get", "doing", "apply_role") or fleet_need(env, "start", "roles_load", "emergency_stop")
      end,
      undo = function(c)
        if lost(c) then return atk_restore(env, p) end   -- ship destroyed: no commands, files only
        if p.acted and not p.stopped then p.stopped = true; env.fleet.emergency_stop(ids(env)) end
        local r, why = role_back(env, c, p, SH)
        if r == nil then return nil end
        if atk_restore(env, p) == nil then return nil end   -- temp attack group row: bytes back (polled read-back)
        return r, why
      end,
      act = function(c)
        p.acted, p.t = true, c.now()
        p.orig = env.fleet.roles_load()[tostring(env.sid)] or "None"
        atk_backup(env, c, p, { ROLES_FILE, ATK_FILE, "FleetRoleGroups.txt" })
        env.apply_role(ids(env), "Attack")
        -- applyRole drops the ship from its groups: the temp attack group goes in AFTER it (same call the Fleet window uses; grp = ship id, as in the C4 clean fix)
        if env.fleet.attack_set then env.fleet.attack_set(ids(env), { search = "current", grp = tonumber(env.sid) or 0 }) end
        -- temp Attack group row in FleetRoleGroups.txt (same as move's temp_group); undo restores the file bytes
        if env.fleet.group_missing and env.fleet.group_missing(tostring(env.sid), "Attack") then
          local g = env.fleet.rgroups_load() or {}
          g[#g + 1] = { role = "Attack", target = "current", set = {}, ids = { tostring(env.sid) } }
          env.fleet.rgroups_save(g)
        end
        env.fleet.start(ids(env))
      end,
      observe = function(c)
        local low, why = hull_low(env, c, w)
        if low then return abort_combat(env, c, SH, why) end
        if not w.t then return nil end   -- wait for the first watchdog snapshot (sector check below needs it)
        if not p.checked then   -- enemy must be in the ship's sector, attack group must exist
          p.checked = true
          local sec = (RUN(env).last or {}).sector
          if SH.enemy_sector and sec and tostring(sec) ~= tostring(SH.enemy_sector) then return false, "ship in sector " .. tostring(sec) .. ", enemies in " .. tostring(SH.enemy_sector) end
          if env.fleet.attack_set and env.data_file then
            local g = atk_grp(env)
            if g == nil then return false, "no FleetAttack.txt row for the ship" end
            if g <= 0 then return false, "no attack group (grp 0) in the ship's FleetAttack.txt row" end
          end
        end
        local d = env.doing(env.sid)
        if not idle(d) then SH.engaged = true; return true, "engaged: " .. tostring(d) end
        if c.now() - p.t > ENGAGE_SECS then return false, "no engagement (doing Idle) after " .. ENGAGE_SECS .. " s" end
        return nil
      end }
  end

  do -- F3.flee: emergency stop while engaged
    local p = {}
    add { id = "F3.flee", name = "flee / emergency stop while engaged", risk = "R", timeout = STOP_SECS + 15,
      describe = "emergency stop on the engaged ship. Expect: autopilot off, no dock job.",
      skip = function()
        if not SH.engaged then return "no engagement to stop" end
        return need(env, "version", "get") or fleet_need(env, "emergency_stop")
      end,
      act = function(c) p.t = c.now(); env.fleet.emergency_stop(ids(env)) end,
      observe = function(c)
        if c.now() - p.t < SETTLE_SECS then return nil end
        local kv = probe(env, c, p, "st:snap"); if not kv then return nil end
        if on(kv.autopilot) then return false, "autopilot still on" end
        if not off(kv.dock_job) then return false, "dock job " .. tostring(kv.dock_job) end
        return true, "emergency stop: autopilot off, no dock job"
      end }
  end

  do -- F3.ff: hold command while the enemy is in the sector
    local p = {}
    add { id = "F3.ff", name = "friendly-fire hold (hold with enemy in sector)", risk = "R", timeout = STOP_SECS + 15,
      describe = "holds the ship with the enemy in the sector. Only one ship: the friendly-fire check itself is NOT measured.",
      skip = function()
        if not SH.engaged then return "no engagement to hold" end
        return need(env, "version", "get") or fleet_need(env, "hold")
      end,
      act = function(c) p.t = c.now(); env.fleet.hold(ids(env)) end,
      observe = function(c)
        if c.now() - p.t < SETTLE_SECS then return nil end
        local kv = probe(env, c, p, "st:snap"); if not kv then return nil end
        if on(kv.autopilot) then return false, "autopilot still on after hold" end
        return true, "held: autopilot off (friendly-fire not measured: no second ship)"
      end }
  end

  return S
end

return M
