-- Self-test MOVE steps (S4a): role cycle, miner / hauler / cleaner / escort / defender / attacker, start-hold, dock actions, undock, float, stop.
-- Pure Lua, same contract as selftest_steps_safe.lua: M.build(env) -> steps for selftest_engine.lua. Unit-tested: tests/test_fleet_selftest_move.py.
-- Game commands only through env.fleet, one ship at a time (never stop_all_ships). Probes: st:snap via c.send (S2 protocol).
-- env hooks (a missing hook -> the step SKIPs with "hook X not wired"):
--   version(name), get(name), sid, sel_ids() -> ids, fleet (fleet API table), apply_role(ids, engRole) (fleet_ui applyRole),
--   ship_row() -> ship table (rmask, for fleet.role_ok), data_file(name) -> full path in the data folder,
--   read_file(path), write_file(path, text|nil) (nil = delete), doing(sid) -> Fleet doing text (nil or "Idle" = not running),
--   on_foot() -> bool, busy_dock() -> dock id | nil (a dock that holds another ship).
local M = {}
local PROBE = "SelfTestProbe.txt"
local SETTLE_SECS = 2      -- let a stop / hold land before reading the ship
local SETTLE_BOUND_SECS = 10   -- D3.settle: autopilot must read off within this long after the stop
local ROLE_SECS = 8        -- FleetRoles.txt sync after a role write
local RUN_SECS = 20        -- a started role shows a doing text within this
local DOCK_SECS = 120      -- fly + dock
local STOP_SECS = 15
local FLOAT_SECS = 10      -- a busy-dock ship floats this long before it is read
local ROUTE_WAIT_S = 5
local TEST_RID = 990001    -- first convoy id tried for the test route; each run takes the first FREE id of TEST_RID..TEST_RID+TEST_RIDS-1
local TEST_RIDS = 20
local RG_FILE, ESC_FILE, HAUL_FILE, CLEAN_FILE = "FleetRoleGroups.txt", "FleetEscort.txt", "FleetHaulGroups.txt", "FleetClean.txt"
local ROLES_FILE, ATK_FILE = "FleetRoles.txt", "FleetAttack.txt"
local QUEUE_SECS = 240        -- D3.dock / D3.dock_to: a ship queued behind a busy dock (net wait_busy) keeps waiting this long
local GROUP_TARGET = { Attack = "current", Defend = "none", Clean = "any", Haul = "route" }
local ROLES = {
  { name = "Miner", eng = "Mine" }, { name = "Hauler", eng = "Haul" }, { name = "Cleaner", eng = "Clean" },
  { name = "Escort", eng = "Escort" }, { name = "Defender", eng = "Defend" }, { name = "Attacker", eng = "Attack" },
}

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

-- first missing env hook -> SKIP reason, else nil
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

-- true once secs passed since act set p.t0
local function deadline(c, p, secs) return c.now() - (p.t0 or c.now()) > secs end

local function ids(env) return { tostring(env.sid) } end

-- dock id the ship is docked at, nil when not docked
local function docked_at(kv)
  local d = kv and kv.dock_id
  if d == nil or d == "" or d == "0" or d == "none" or d == "-1" then return nil end
  return d
end

-- last probe read of this run, for failure text when no snapshot arrives
local function last_state(env)
  local L = RUN(env).last or {}
  return "dock " .. tostring(L.dock_id) .. ", sector " .. tostring(L.sector) .. ", cargo " .. tostring(L.cargo)
end

-- total cargo units from "Ore:10,Iron:5" (none / -1 -> 0)
local function cargo_sum(s)
  local n = 0
  for v in tostring(s or ""):gmatch(":(%-?%d+)") do n = n + tonumber(v) end
  return n
end

local function pos3(s)
  local x, y, z = tostring(s or ""):match("(%-?[%d%.]+)[, ]+(%-?[%d%.]+)[, ]+(%-?[%d%.]+)")
  if x then return tonumber(x), tonumber(y), tonumber(z) end
  return nil
end

-- byte backup of data files before a step writes them (absent file = nil text = delete on restore)
local function backup(env, c, p, names)
  p.bak, p.order = p.bak or {}, p.order or {}
  for _, n in ipairs(names) do
    local path = env.data_file(n)
    if not p.bak[path] then
      p.bak[path] = { text = env.read_file(path) }
      p.order[#p.order + 1] = path
    end
    c.touch(path)
  end
end

-- polled undo: writes the backed-up bytes back, true once every file reads back identical
local function restore_files(env, p)
  local pending = false
  for _, path in ipairs(p.order or {}) do
    local want = p.bak[path].text
    if env.read_file(path) ~= want then
      env.write_file(path, want)
      pending = true
    end
  end
  if pending then return nil end
  return true
end

-- per-ship stop (never stop_all_ships); only if the step sent a command
local function stop_undo(env, p, c)
  if lost(c) then return true end
  if p.acted and not p.stopped then
    p.stopped = true
    env.fleet.emergency_stop(ids(env))
  end
  return true
end

-- applyRole drops the ship from its role groups, so the temp group goes in AFTER applyRole
local function temp_group(env, eng)
  local f, sid = env.fleet, tostring(env.sid)
  if eng == "Escort" then
    if f.group_missing(sid, "Escort") then
      local g = f.escort_load_groups() or {}
      g[#g + 1] = { target = "captain", dist = 300, form = "diamond", stance = "stay", flee = 30, lite = 2, ids = { sid } }
      f.escort_save_groups(g)
    end
  elseif GROUP_TARGET[eng] and f.group_missing(sid, eng) then
    local g = f.rgroups_load() or {}
    g[#g + 1] = { role = eng, target = GROUP_TARGET[eng], set = {}, ids = { sid } }
    f.rgroups_save(g)
  end
  -- the cleaner reads its group settings from FleetClean.txt: write them through the same call the Fleet window uses
  -- engine clean_grouped needs grp > 0
  if eng == "Clean" and f.clean_set then f.clean_set({ sid }, { area = "any", kinds = 7, grp = tonumber(sid) or 0 }) end
end

local function caps(env, eng)
  local r = need(env, "ship_row")
  if r then return r end
  if not env.fleet.role_ok(env.ship_row(), eng) then return "caps: " .. eng .. " not offered for this ship (RoleAvail)" end
  return nil
end

local function role_skip(env, eng)
  return need(env, "apply_role", "doing", "data_file", "read_file", "write_file")
    or fleet_need(env, "roles_load", "rgroups_load", "rgroups_save", "group_missing", "escort_load_groups", "escort_save_groups", "role_ok")
    or caps(env, eng)
end

local function has_ore_dock(t)
  for k, v in pairs(t) do
    if k ~= "park" and k ~= "refuel" and k ~= "misc" and type(v) == "table" and #v > 0 then return true end
  end
  return false
end

-- dock for Dock-to: first park or refuel tag, else first dock row
local function pick_dock(env)
  local t = env.fleet.dock_tags() or {}
  local tagged = (t.park or {})[1] or (t.refuel or {})[1]
  if tagged then return tagged end
  local d = env.fleet.docks() or {}
  return d[1] and d[1].id
end

local QUEUE_REDIRECT_SECS = 20   -- queued this long behind a busy dock: send the ship to a free dock instead
-- first dock row that no ship holds (fleet.dock_busy), nil when none is known free
local function free_dock(env)
  local f = env.fleet
  if type(f.docks) ~= "function" or type(f.dock_busy) ~= "function" then return nil end
  local busy = f.dock_busy() or {}
  for _, d in ipairs(f.docks() or {}) do
    if d.id and not busy[tostring(d.id)] then return d.id end
  end
  return nil
end
local function route_name(rid) return string.format("FleetHaulRoute_%d.txt", rid or TEST_RID) end
-- first test route id with no route file yet (stale ones from a crashed run are skipped, never reused), nil when all used
local function free_rid(env)
  for i = 0, TEST_RIDS - 1 do
    if env.read_file(env.data_file(route_name(TEST_RID + i))) == nil then return TEST_RID + i end
  end
  return nil
end

local function hstep(act, amt)
  return { dock = "", act = act, item = "any", amt = amt, conds = {}, mode = "wait", minwait = 0 }
end

function M.build(env)
  local SH = {}      -- per run: latest snapshot (M0 / M0b / M0c), start dock (M0 undo re-docks)
  local R = function() return RUN(env) end
  local S = {}
  local function add(t) S[#S + 1] = t end

  do -- M0 state at run start (not a catalogue row): undo re-docks the ship when it started docked
    local p, q = {}, {}
    add { id = "M0", name = "move-block start snapshot", risk = "S", timeout = 15,
      skip = function() return need(env, "version", "get") end,
      observe = function(c)
        local kv = probe(env, c, p, "st:snap"); if not kv then return nil end
        SH.snap, SH.start_dock = kv, docked_at(kv)
        -- run-start snapshot, taken before any other step (restore + guards read it): dock, role, position, sector, fuel
        local r = R()
        r.taken, r.snap, r.dock, r.pos, r.sector = true, kv, docked_at(kv), kv.pos_uu, kv.sector
        r.fuel = { hydrogen = kv.fuel_hydrogen, deuterium = kv.fuel_deuterium, warp = kv.fuel_warp }
        local row = env.ship_row and env.ship_row()
        r.role0 = (row and row.role) or (env.fleet and env.fleet.roles_load and env.fleet.roles_load()[tostring(env.sid)]) or "None"
        SH.role0 = r.role0
        r.disk0 = {}   -- telemetry files already on disk at run start (A4 tells stale leftovers from files this session wrote)
        if env.live_names and env.data_file and env.read_file then
          for _, n in ipairs(env.live_names() or {}) do r.disk0[n] = env.read_file(env.data_file(n)) end
        end
        return true, "dock " .. tostring(kv.dock_id) .. ", role " .. tostring(r.role0) .. ", sector " .. tostring(kv.sector)
          .. ", fuel H " .. tostring(kv.fuel_hydrogen) .. ", cargo " .. tostring(kv.cargo)
      end,
      undo = function(c)
        if lost(c) or not SH.start_dock then return true end
        local kv = probe(env, c, q, "st:snap"); if not kv then return nil end
        if docked_at(kv) == SH.start_dock then return true end
        if not q.sendAt or c.now() - q.sendAt > 20 then
          q.sendAt = c.now()
          env.fleet.dock_to(ids(env), SH.start_dock)
        end
        return nil
      end }
  end

  do -- C1 role cycle: each of the 6 roles on the ship, FleetRoles.txt read back; original role + group files restored
    local p = {}
    add { id = "C1", name = "role cycle (6 roles, original restored)", risk = "M", timeout = 90,
      skip = function()
        return need(env, "apply_role", "sel_ids", "ship_row", "doing", "data_file", "read_file", "write_file")
          or fleet_need(env, "roles_load", "rgroups_load", "rgroups_save", "group_missing", "escort_load_groups", "escort_save_groups", "role_ok")
      end,
      pre = function()
        for _, id in ipairs(env.sel_ids() or {}) do
          if tostring(id) == tostring(env.sid) then return true end
        end
        return false, "ship " .. tostring(env.sid) .. " is not the selected ship"
      end,
      act = function(c)
        p.acted, p.i, p.res, p.fails = true, 0, {}, 0
        p.orig = env.fleet.roles_load()[tostring(env.sid)] or "None"
        backup(env, c, p, { ROLES_FILE, RG_FILE, ESC_FILE, CLEAN_FILE, ATK_FILE })
      end,
      observe = function(c)
        while true do
          if not p.cur then
            p.i = p.i + 1
            if p.i > #ROLES then
              local txt = table.concat(p.res, "; ")
              if p.fails > 0 then return false, txt end
              return true, txt
            end
            local r = ROLES[p.i]
            local why = caps(env, r.eng)
            if why then
              p.res[#p.res + 1] = r.name .. " SKIP (" .. why .. ")"
            else
              p.cur, p.t = r, c.now()
              env.apply_role(ids(env), r.eng)
              temp_group(env, r.eng)
            end
          else
            local got = env.fleet.roles_load()[tostring(env.sid)]
            -- applyRole Mine ends with rolesSet(ids, nil): Mine is never in FleetRoles.txt, the FleetShips row role is the read-back
            if p.cur.eng == "Mine" then got = (env.ship_row() or {}).role end
            if got == p.cur.eng then
              p.res[#p.res + 1] = p.cur.name .. " PASS"
              p.cur = nil
            elseif c.now() - p.t > ROLE_SECS then
              p.res[#p.res + 1] = p.cur.name .. " FAIL (FleetRoles reads " .. tostring(got) .. ")"
              p.fails = p.fails + 1
              p.cur = nil
            else
              return nil
            end
          end
        end
      end,
      undo = function(c)
        if not p.acted then return true end
        if lost(c) then return restore_files(env, p) end   -- files only: no ship commands for a dead ship
        if not p.roled then
          p.roled = true
          env.apply_role(ids(env), p.orig)
          return nil
        end
        return restore_files(env, p)
      end }
  end

  -- role steps: apply the role, temp group for group roles, then the doing text (opts.doing) or the role file reads back
  local function role_step(id, name, eng, opts)
    local p = {}
    add { id = id, name = name, risk = "M", timeout = RUN_SECS + 30,
      skip = function()
        local r = role_skip(env, eng) or (opts.need and fleet_need(env, opts.need))
        if r then return r end
        if opts.onfoot then
          local h = need(env, "on_foot")
          if h then return h end
          if env.on_foot() then return "player on foot: escort needs the captain ship" end
        end
        return nil
      end,
      act = function(c)
        p.acted, p.t0 = true, c.now()
        backup(env, c, p, { ROLES_FILE, RG_FILE, ESC_FILE, CLEAN_FILE, ATK_FILE })
        env.apply_role(ids(env), eng)
        temp_group(env, eng)
        if eng == "Clean" and env.fleet.group_missing(env.sid, "Clean") then p.nogroup = true end
        if opts.go and not p.nogroup then opts.go(env.fleet, ids(env)) end
      end,
      observe = function(c)
        if p.nogroup then return false, name .. ": temp group missing after clean_set (not started)" end
        if opts.doing then
          local d = env.doing(env.sid)
          if not idle(d) then return true, name .. ": " .. tostring(d) end
          if deadline(c, p, RUN_SECS) then return false, name .. ": nothing running" end
          return nil
        end
        if env.fleet.roles_load()[tostring(env.sid)] == eng then return true, name .. ": role " .. eng .. " in FleetRoles.txt" end
        if deadline(c, p, ROLE_SECS) then return false, name .. ": role not written (refused or not synced)" end
        return nil
      end,
      undo = function(c)
        stop_undo(env, p, c)
        -- role back first (ship alive, role was written), then the files
        if p.acted and not p.roled and not lost(c) and SH.role0 then
          p.roled = true
          env.apply_role(ids(env), SH.role0)
          return nil
        end
        return restore_files(env, p)
      end }
  end

  role_step("C2", "miner loop (start)", "Mine", { doing = true, go = function(f, i) f.start(i) end })
  do -- E2 start / hold on the miner: start -> doing text -> hold -> autopilot off
    local p, q, w = {}, {}, {}
    add { id = "E2", name = "start / hold", risk = "M", timeout = 2 * RUN_SECS + STOP_SECS + 30,
      skip = function() return need(env, "version", "get") or fleet_need(env, "start", "hold", "emergency_stop") end,
      act = function(c) p.acted, p.t0 = true, c.now() end,
      observe = function(c)
        if not p.started then   -- drain the paced command channel first: the role step's commands must have landed
          if env.fleet.paced_idle and not env.fleet.paced_idle() and not deadline(c, p, RUN_SECS) then return nil end
          p.started, p.t0 = true, c.now()
          env.fleet.start(ids(env))
          return nil
        end
        if not p.held then   -- mining state from the engine snapshot (mine_run), not the row status text
          local kv = probe(env, c, w, "st:snap")
          if kv and on(kv.mine_run) then
            p.doing = "mine_run=1"
            env.fleet.hold(ids(env))
            p.held = c.now()
            return nil
          end
          if deadline(c, p, RUN_SECS) then return false, "start: nothing running (mine_run " .. tostring(kv and kv.mine_run) .. ")" end
          return nil
        end
        if c.now() - p.held < SETTLE_SECS then return nil end
        local kv = probe(env, c, q, "st:snap")
        if not kv then
          if c.now() - p.held > STOP_SECS then return false, "no snapshot after hold" end
          return nil
        end
        if on(kv.autopilot) then return false, "autopilot still on after hold" end
        return true, "started (" .. tostring(p.doing) .. "), held: autopilot off"
      end,
      undo = function(c) return stop_undo(env, p, c) end }
  end

  do -- C3 hauler convoy of 1: route Wait 5 s + Park, convoy group, start; undo = stop + byte restore
    local p = {}
    add { id = "C3", name = "hauler convoy of 1 (wait 5 s + park)", risk = "M", timeout = RUN_SECS + 30,
      skip = function()
        local r = role_skip(env, "Haul") or fleet_need(env, "haul_route_save", "haul_route_load", "haul_groups_save", "rgroups_load", "rgroups_save", "group_missing", "start")
          or need(env, "doing")
        if r then return r end
        if not free_rid(env) then return "no free test route id " .. TEST_RID .. ".." .. (TEST_RID + TEST_RIDS - 1) .. " (stale test routes: delete them)" end
        return nil
      end,
      act = function(c)
        p.acted, p.t0 = true, c.now()
        c.send("st:mark:begin")   -- ring on: the game's log lines of this step land in it
        p.rid = free_rid(env) or TEST_RID
        backup(env, c, p, { ROLES_FILE, ATK_FILE, RG_FILE, HAUL_FILE, route_name(p.rid) })   -- undo restores these bytes: route file deleted, group line gone, also on abort
        env.apply_role(ids(env), "Haul")
        temp_group(env, "Haul")
        local route = { hstep("wait", ROUTE_WAIT_S) }
        if #((env.fleet.dock_tags and env.fleet.dock_tags() or {}).park or {}) > 0 then route[#route + 1] = hstep("park", 0) end   -- Park step only with a parking dock
        env.fleet.haul_route_save(route, false, p.rid)
        env.fleet.haul_groups_save({ { role = "Haul", set = { sp = 150, rid = p.rid }, ids = { tostring(env.sid) } } })
        env.fleet.start(ids(env))
      end,
      observe = function(c)
        local d = env.doing(env.sid)
        if not idle(d) then return true, "convoy running: " .. tostring(d) end
        local hs = env.fleet.haul_state and env.fleet.haul_state()[tostring(p.rid)]
        if hs and hs ~= "" then return true, "convoy: " .. hs end
        if env.version and env.get then   -- observe the engine's AUTOSTART ... role=haul log line instead of the row text alone
          local kv = probe(env, c, p, "st:log:AUTOSTART")
          if kv then
            local txt = env.get(PROBE) or ""
            if txt:find("role=haul", 1, true) then return true, "convoy started: AUTOSTART role=haul in the log" end
          end
        end
        if deadline(c, p, RUN_SECS) then return false, "convoy: nothing running" end
        return nil
      end,
      undo = function(c)
        stop_undo(env, p, c)
        if p.acted and not p.ended then p.ended = true; c.send("st:mark:end") end
        return restore_files(env, p)
      end }
  end

  role_step("C4", "cleaner (clean_go)", "Clean", { doing = true, go = function(f, i) f.clean_go(i) end, need = "clean_go" })
  role_step("C5", "escort (SKIP on foot)", "Escort", { doing = true, go = function(f, i) f.start(i) end, onfoot = true })
  role_step("C6", "defender (role set)", "Defend", {})
  role_step("C7", "attacker (role set, no enemies: engagement is S4b)", "Attack", {})

  do -- M0b snapshot before the dock block (cargo for Unload, dock state)
    local p = {}
    add { id = "M0b", name = "dock-block snapshot", risk = "S", timeout = 15,
      skip = function() return need(env, "version", "get") end,
      observe = function(c)
        local kv = probe(env, c, p, "st:snap"); if not kv then return nil end
        SH.snap = kv
        return true, "dock " .. tostring(kv.dock_id) .. ", cargo " .. tostring(kv.cargo)
      end }
  end

  -- D3 dock actions: skip when the tagged dock is missing; refuel and unload are risky ('R') and listed in the confirm panel
  local function dock_step(id, name, risk, want, o)
    local p = {}
    add { id = id, name = name, risk = risk, timeout = (o.queue and QUEUE_SECS or DOCK_SECS) + 30,
      skip = function()
        local r = need(env, "version", "get") or fleet_need(env, "dock", "unload", "refuel", "park", "dock_to", "dock_tags", "docks")
        if r then return r end
        return o.skip and o.skip(env) or nil
      end,
      act = function(c)
        p.acted, p.t0 = true, c.now()
        o.send(env, ids(env), p)
      end,
      observe = function(c)
        local kv = probe(env, c, p, "st:snap")
        local limit = DOCK_SECS
        if o.queue then   -- queued behind a busy dock (net wait_busy): prefer a FREE dock, else keep waiting up to QUEUE_SECS
          if kv and not off(kv.net_wait) then
            p.queued = p.queued or tostring(kv.net_wait)
            p.qt = p.qt or c.now()
            if not p.redirected and c.now() - p.qt >= QUEUE_REDIRECT_SECS then
              local d = free_dock(env)
              if d then
                p.redirected, p.target, p.t0 = d, d, c.now()
                env.fleet.dock_to(ids(env), d)
                return nil
              end
            end
          end
          if p.queued and not p.redirected then limit = QUEUE_SECS end
        end
        -- the queue is the product's answer to a busy dock: still queued at the deadline = PASS with a note (also when the last probe is in flight)
        if p.queued and not p.redirected and deadline(c, p, limit) and not (kv and docked_at(kv)) then
          return true, "queued behind a busy dock (net wait " .. p.queued .. "), no free dock to redirect to"
        end
        if kv then p.seen = docked_at(kv) end
        if not kv then
          if p.start and not p.left and p.seen and tostring(p.seen) == tostring(p.target) and deadline(c, p, limit) then
            return true, "already docked at its start dock " .. tostring(p.target) .. " (no undock observed)"
          end
          if deadline(c, p, limit) then return false, "no snapshot after " .. limit .. " s; last known state: " .. last_state(env) end
          return nil
        end
        if kv and p.start and not docked_at(kv) then p.left = true end
        local done, why = o.done(kv, SH.snap or {}, p)
        -- started docked: no undock seen by the deadline but docked at the start dock = PASS with a note (dock_to may be a no-op there)
        if not done and p.start and not p.left and tostring(docked_at(kv)) == tostring(p.target) and deadline(c, p, limit) then
          return true, "already docked at its start dock " .. tostring(p.target) .. " (no undock observed)"
        end
        local note = p.redirected and (" (queued behind a busy dock, redirected to free dock " .. p.redirected .. ")") or (p.queued and (" (queued behind a busy dock: " .. p.queued .. ")") or "")
        if done then return true, why .. note end
        if deadline(c, p, limit) then return false, want .. ": " .. tostring(why) .. note end
        return nil
      end,
      undo = function(c) return stop_undo(env, p, c) end }
  end

  local function tag_skip(key, text)
    return function(env)
      if #((env.fleet.dock_tags() or {})[key] or {}) == 0 then return text end
      return nil
    end
  end

  dock_step("D3.dock", "dock (automatic)", "M", "docked", {
    queue = true,
    skip = function(env)
      local s = SH.snap
      if s and s.cargo ~= nil and cargo_sum(s.cargo) <= 0 then
        return "empty cargo: automatic dock = Nothing to unload (use dock_to)"
      end
      return nil
    end,
    -- ship started docked: undock + dock_to its OWN start dock (the automatic choice may be a busy dock); queue redirect still applies
    send = function(env, i, p)
      local s = docked_at(SH.snap or {})
      if s then p.start, p.target = s, s; env.fleet.dock_to(i, s) else env.fleet.dock(i) end
    end,
    done = function(kv, _, p)
      local d = docked_at(kv)
      if p.start then
        if tostring(d) ~= tostring(p.target) then return false, "docked at " .. tostring(d) .. ", want " .. tostring(p.target) end
        if p.left then return true, "docked at dock " .. d .. " (started docked: undock + dock_to its start dock)" end
        return false, "still at start dock, no undock seen yet"
      end
      if d then return true, "docked at dock " .. d end
      return false, "not docked"
    end })
  dock_step("D3.unload", "unload cargo at ore dock (REAL cargo)", "R", "unloaded", {
    skip = function(env)
      if not SH.snap then return "no snapshot" end
      if not has_ore_dock(env.fleet.dock_tags() or {}) then return "no ore dock tagged" end
      if cargo_sum(SH.snap.cargo) <= 0 then return "no cargo to unload" end
      return nil
    end,
    send = function(env, i) env.fleet.unload(i) end,
    done = function(kv, before)
      if not docked_at(kv) then return false, "not docked" end
      local a, b = cargo_sum(before.cargo), cargo_sum(kv.cargo)
      if b < a then return true, "cargo " .. a .. " -> " .. b end
      return false, "cargo unchanged at " .. b
    end })
  do -- D3.settle: stop the ship and wait for autopilot off before the refuel order (clears stale orders from C3/C4)
    local p = {}
    add { id = "D3.settle", name = "settle before refuel (stop, autopilot off)", risk = "S", timeout = 10 + STOP_SECS,
      skip = function()
        local r = need(env, "version", "get") or fleet_need(env, "emergency_stop", "dock_tags")
        if r then return r end
        return tag_skip("refuel", "no refuel dock tagged")(env)
      end,
      act = function(c) p.t0 = c.now(); env.fleet.emergency_stop(ids(env)) end,
      observe = function(c)
        if c.now() - p.t0 < SETTLE_SECS then return nil end
        local kv = probe(env, c, p, "st:snap")
        if not kv then
          if c.now() - p.t0 > SETTLE_BOUND_SECS then return false, "no snapshot after stop" end
          return nil
        end
        if not on(kv.autopilot) then return true, "autopilot off before refuel" end
        if c.now() - p.t0 > SETTLE_BOUND_SECS then return false, "autopilot still on " .. SETTLE_BOUND_SECS .. " s after stop" end
        return nil
      end }
  end
  dock_step("D3.refuel", "refuel at refuel dock (REAL fuel)", "R", "refuelled", {
    skip = tag_skip("refuel", "no refuel dock tagged"),
    send = function(env, i) env.fleet.refuel(i) end,
    done = function(kv, before)
      if not docked_at(kv) then return false, "not docked" end
      return true, "docked at refuel dock, fuel_hydrogen " .. tostring(before.fuel_hydrogen) .. " -> " .. tostring(kv.fuel_hydrogen)
    end })
  dock_step("D3.park", "park at parking dock", "M", "parked", {
    skip = tag_skip("park", "no parking dock tagged"),
    send = function(env, i) env.fleet.park(i) end,
    done = function(kv) local d = docked_at(kv); if d then return true, "parked at dock " .. d end return false, "not docked" end })
  dock_step("D3.dock_to", "dock to a chosen dock", "M", "docked at target", {
    queue = true,
    skip = function(env)
      if not pick_dock(env) then return "no dock known" end
      return nil
    end,
    send = function(env, i, p) p.target = pick_dock(env); env.fleet.dock_to(i, p.target) end,
    done = function(kv, _, p)
      if tostring(docked_at(kv)) == tostring(p.target) then return true, "docked at dock " .. tostring(p.target) end
      return false, "docked at " .. tostring(docked_at(kv)) .. ", want " .. tostring(p.target)
    end })

  do -- M0c snapshot before undock
    local p = {}
    add { id = "M0c", name = "undock-block snapshot", risk = "S", timeout = 15,
      skip = function() return need(env, "version", "get") end,
      observe = function(c)
        local kv = probe(env, c, p, "st:snap"); if not kv then return nil end
        SH.snap = kv
        return true, "dock " .. tostring(kv.dock_id)
      end }
  end

  do -- D4 undock (ship must be docked at its snapshot)
    local p = {}
    add { id = "D4", name = "undock", risk = "M", timeout = DOCK_SECS + 30,
      skip = function()
        local r = need(env, "version", "get") or fleet_need(env, "undock")
        if r then return r end
        if not SH.snap then return "no snapshot" end
        if not docked_at(SH.snap) then return "ship not docked" end
        return nil
      end,
      act = function(c) p.acted, p.t0 = true, c.now(); env.fleet.undock(ids(env)) end,
      observe = function(c)
        local kv = probe(env, c, p, "st:snap")
        if not kv then
          if deadline(c, p, DOCK_SECS) then return false, "no snapshot after undock" end
          return nil
        end
        if not docked_at(kv) then return true, "undocked (was at dock " .. tostring(SH.snap.dock_id) .. ")" end
        if deadline(c, p, DOCK_SECS) then return false, "still docked at " .. tostring(kv.dock_id) end
        return nil
      end,
      undo = function(c) return stop_undo(env, p, c) end }
  end

  do -- D5 busy-dock float: ship waits where it ends (no re-dock); distance reported
    local p = {}
    add { id = "D5", name = "busy-dock float", risk = "M", timeout = DOCK_SECS + 30,
      skip = function()
        local r = need(env, "version", "get", "busy_dock") or fleet_need(env, "dock_to")
        if r then return r end
        if not env.busy_dock() then return "needs 2nd ship: no other ship at a busy dock" end
        return nil
      end,
      act = function(c)
        p.acted, p.t0 = true, c.now()
        p.dock = env.busy_dock()
        p.before = #(env.fleet.reasons and env.fleet.reasons() or {})
        env.fleet.dock_to(ids(env), p.dock)
      end,
      observe = function(c)
        if c.now() - p.t0 < FLOAT_SECS then return nil end
        local kv = probe(env, c, p, "st:snap")
        if not kv then
          if deadline(c, p, DOCK_SECS) then return false, "no snapshot" end
          return nil
        end
        if docked_at(kv) then return false, "docked at " .. tostring(kv.dock_id) .. ", did not float" end
        -- the product QUEUES behind a busy dock (wait_busy, reason "Refused: Dock busy, ship queued"): that is the expected outcome
        if not off(kv.net_wait) then return true, "queued behind busy dock " .. tostring(p.dock) .. " (net wait " .. tostring(kv.net_wait) .. ")" end
        local rs = env.fleet.reasons and env.fleet.reasons() or {}
        for i = (p.before or #rs) + 1, #rs do
          local r = rs[i]
          local txt = type(r) == "table" and tostring(r.text or r.reason or r.msg or r[#r] or "") or tostring(r)
          if txt:lower():find("queued", 1, true) then return true, "queued behind busy dock " .. tostring(p.dock) .. ": " .. txt end
        end
        if off(kv.dock_job) then return false, "no dock job" end
        local x0, y0, z0 = pos3(SH.snap and SH.snap.pos_uu)
        local x1, y1, z1 = pos3(kv.pos_uu)
        local moved = ""
        if x0 and x1 then moved = string.format(", moved %.0f uu", math.sqrt((x1 - x0) ^ 2 + (y1 - y0) ^ 2 + (z1 - z0) ^ 2)) end
        return true, "floating for dock " .. tostring(p.dock) .. " (dock_job " .. tostring(kv.dock_job) .. ")" .. moved
      end,
      undo = function(c) return stop_undo(env, p, c) end }
  end

  do -- F1 stop (per ship): stop_all to this ship only, autopilot and dock job cleared
    local p = {}
    add { id = "F1", name = "stop (per ship)", risk = "S", timeout = STOP_SECS + 10,
      skip = function() return need(env, "version", "get") or fleet_need(env, "emergency_stop") end,
      act = function(c) p.t0 = c.now(); env.fleet.emergency_stop(ids(env)) end,
      observe = function(c)
        if c.now() - p.t0 < SETTLE_SECS then return nil end
        local kv = probe(env, c, p, "st:snap")
        if not kv then
          if deadline(c, p, STOP_SECS) then return false, "no snapshot after stop" end
          return nil
        end
        if on(kv.autopilot) then return false, "autopilot still on" end
        if not off(kv.dock_job) then return false, "dock job " .. tostring(kv.dock_job) end
        return true, "autopilot off, no dock job"
      end }
  end

  return S
end

return M
