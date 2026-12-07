-- Self-test SAFE steps (S3): catalogue rows A1-A8, B1-B3, C8, D1, D2, D6, D7, D11, E1, F2, G3-G6.
-- Pure Lua: game access only through env (wired by the window in S5) and env.fleet (the fleet API table).
-- Probe round trip (S2 protocol): c.send("st:...") -> MSFleetNative_version("SelfTestProbe.txt") bumps -> k=v parse of MSFleetNative_get.
-- Engine contract: selftest_engine.lua. Unit-tested with lua.exe: tests/test_fleet_selftest_safe.py.
-- env hooks (a missing hook -> the step SKIPs with "hook <name> not wired"):
--   version(name), get(name), sid, fleet, read_file(path), write_file(path, text|nil), cfg_path(sid), cfg_get(sid,key), cfg_set(sid,key,val),
--   ini() -> table, ini_path(), live_names(), disk_has(name), dump() -> path|nil, read_path(path), state_names(), state_check(name) -> ok, rows,
--   logs_writable(), log_rows(sid), detail() -> {id,speed,energy,items}|nil, name_of(sid), rename(sid,name), name_file(),
--   group_counts() -> list {header=,listed=}, windows() -> list, win_open(n), win_close(n), win_is_open(n),
--   dev_keys() -> list, dev_get(k), dev_set(k,v), combat_sections() -> list.
local M = {}
local PROBE = "SelfTestProbe.txt"
local DEAD_SECS = 5        -- a reply / refusal / window check may take this long before FAIL
local SETTLE_SECS = 2      -- E1: let the stop land before reading the ship
local COMBAT_SECTIONS = 8
local CYCLE_SECS = 10      -- A4: a cycle-published name must show a new version within this many seconds
local TEMP_NAME = "SelfTest tmp"
local CFG_KEY = "selftest_probe"
local BAD_DOCK = 999999    -- G3: a dock id that does not exist
local INI_KEYS = { "resource", "amount", "dock_hold_limit", "flee_on_target" }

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
-- every st:snap kv goes through here: hull<=0 is noticed by the engine alive check (env.note_snap), last kv kept for guards
local function seen(env, kv)
  if kv and kv.hull then RUN(env).last = kv end
  if kv and env.note_snap then env.note_snap(kv) end
  return kv
end

local function on(v) return v == "1" or v == "true" end
local function off(v) return v == nil or v == "" or v == "0" or v == "false" or v == "none" end
local function join(t) table.sort(t); return table.concat(t, ", ") end

-- one probe round trip: first call queues cmd and returns nil; later calls return the parsed kv once the version rose
local function ask(env, c, p, cmd)
  if p.kv then return p.kv end
  if not p.asked then
    p.asked = true
    p.v0 = env.version(PROBE) or 0
    c.send(cmd)
    return nil
  end
  if (env.version(PROBE) or 0) <= p.v0 then return nil end
  p.kv = seen(env, parse(env.get(PROBE)))
  return p.kv
end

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

-- true once DEAD_SECS passed since the first call with this p
local function late(c, p)
  p.t0 = p.t0 or c.now()
  return c.now() - p.t0 > DEAD_SECS
end

function M.build(env)
  local SH = {}      -- per run: B1 snapshot, read by D11's skip
  local S = {}
  local function add(t) S[#S + 1] = t end
  local PROBE_HOOKS = function() return need(env, "version", "get") end

  do -- A1 config.json + kill switch
    local p = {}
    add { id = "A1", name = "config.json + kill switch", risk = "S", skip = PROBE_HOOKS,
      observe = function(c)
        local kv = ask(env, c, p, "st:probe:cfg"); if not kv then return nil end
        if not on(kv.config_exists) then return false, "config.json missing" end
        if kv.off_markers ~= "0" then return false, "leftover marker " .. tostring(kv.off_marker) end
        return true, "config.json present, no *_off.txt markers"
      end }
  end

  do -- A2 FleetSettings.ini vs effective config
    local p = {}
    add { id = "A2", name = "FleetSettings.ini vs effective config", risk = "S",
      skip = function() return need(env, "version", "get", "ini") end,
      observe = function(c)
        local kv = ask(env, c, p, "st:probe:cfg"); if not kv then return nil end
        local ini, bad = env.ini() or {}, {}
        for _, k in ipairs(INI_KEYS) do
          if tostring(ini[k]) ~= tostring(kv[k]) then bad[#bad + 1] = k .. " ini=" .. tostring(ini[k]) .. " eff=" .. tostring(kv[k]) end
        end
        if #bad > 0 then return false, join(bad) end
        return true, #INI_KEYS .. " values match"
      end }
  end

  do -- A3 per-ship settings: temp key, read back, byte-restore
    local p = {}
    add { id = "A3", name = "per-ship settings", risk = "S",
      skip = function() return need(env, "cfg_path", "cfg_set", "cfg_get", "read_file", "write_file", "sid") end,
      act = function(c)
        p.acted = true
        p.path = env.cfg_path(env.sid)
        p.orig = env.read_file(p.path)
        c.touch(p.path)
        env.cfg_set(env.sid, CFG_KEY, "1")
      end,
      observe = function()
        local v = env.cfg_get(env.sid, CFG_KEY)
        if v == "1" then return true, "temp key written and read back" end
        return false, "read back " .. tostring(v)
      end,
      undo = function()
        if not p.acted or not p.path then return true end
        if env.read_file(p.path) == p.orig then return true end
        if not p.wrote then env.write_file(p.path, p.orig); p.wrote = true end
        return nil
      end }
  end

  do -- A4 memory-only telemetry
    local p = {}
    add { id = "A4", name = "memory-only telemetry", risk = "S",
      skip = function() return need(env, "live_names", "live_cycle_names", "disk_has", "version", "get") end,
      observe = function(c)
        local live, cyc = env.live_names(), env.live_cycle_names()
        if not p.v0 then   -- first poll: remember the cycle versions, wait for the next publish
          p.v0, p.t0 = {}, c.now()
          for _, n in ipairs(cyc) do p.v0[n] = env.version(n) or 0 end
          return nil
        end
        local stuck, disk, pub, unpub = {}, {}, {}, {}
        for _, n in ipairs(cyc) do
          if env.get(n) == nil or (env.version(n) or 0) <= p.v0[n] then stuck[#stuck + 1] = n end
        end
        if #stuck > 0 and c.now() - p.t0 <= CYCLE_SECS then return nil end
        for _, n in ipairs(live) do
          if env.get(n) ~= nil then pub[#pub + 1] = n else unpub[#unpub + 1] = n end
          if env.disk_has(n) then disk[#disk + 1] = n end
        end
        -- a file already on disk at run start (M0 kept its bytes) and unchanged now is a stale leftover, not a write by this session
        local d0, stale = RUN(env).disk0, {}
        if d0 and env.data_file and env.read_file then
          local fresh = {}
          for _, n in ipairs(disk) do
            if d0[n] ~= nil and d0[n] == env.read_file(env.data_file(n)) then stale[#stale + 1] = n else fresh[#fresh + 1] = n end
          end
          disk = fresh
        end
        if #disk > 0 then return false, "on disk: " .. join(disk) end
        if #stuck > 0 then return false, "cycle names not publishing: " .. join(stuck) end
        local info = #unpub > 0 and ("; not published yet (event-driven): " .. join(unpub)) or ""
        if #stale > 0 then info = info .. "; stale on disk from before the session, delete in cleanup: " .. join(stale) end
        return true, #pub .. " names in memory, none on disk, " .. #cyc .. " cycle names rising" .. info
      end }
  end

  do -- A5 on-demand dump
    local p = {}
    add { id = "A5", name = "on-demand dump", risk = "S",
      skip = function() return need(env, "live_names", "get", "dump", "read_path") end,
      act = function() p.path = env.dump() or false end,
      observe = function()
        if p.path == nil then return nil end
        if not p.path then return false, "dump returned no file" end
        local text = env.read_path(p.path)
        if not text then return false, "dump file unreadable" end
        local miss, unpub = {}, {}
        for _, n in ipairs(env.live_names()) do
          if env.get(n) == nil then unpub[#unpub + 1] = n
          elseif not text:find(n, 1, true) then miss[#miss + 1] = n end
        end
        if #miss > 0 then return false, "no section for " .. join(miss) end
        local info = #unpub > 0 and ("; not published yet (event-driven): " .. join(unpub)) or ""
        return true, "file written, one section per published name" .. info
      end }
  end

  add { id = "A6", name = "state JSON files + legacy migration", risk = "S",
    skip = function() return need(env, "state_names", "state_check") end,
    observe = function()
      local bad, parts = {}, {}
      for _, n in ipairs(env.state_names()) do
        local ok, rows = env.state_check(n)
        if ok then parts[#parts + 1] = n .. "=" .. tostring(rows) else bad[#bad + 1] = n end
      end
      if #bad > 0 then return false, "does not parse: " .. join(bad) end
      return true, join(parts)
    end }

  add { id = "A7", name = "logs folder", risk = "S",
    skip = function() return need(env, "logs_writable", "log_rows", "sid") end,
    observe = function()
      if not env.logs_writable() then return false, "logs folder not writable" end
      local rows = env.log_rows(env.sid)   -- real hook: list of log rows (table); a number is accepted too
      local n = type(rows) == "table" and #rows or tonumber(rows) or 0
      -- a brand-new ship has no Fleet log rows before any action: info, not a failure
      if n <= 0 then return true, "logs folder writable; no log rows yet for ship " .. tostring(env.sid) .. " (info)" end
      return true, "logs folder writable; " .. n .. " rows for ship " .. tostring(env.sid)
    end }

  do -- A8 MSCore link and capabilities
    local p = {}
    add { id = "A8", name = "MSCore link and capabilities", risk = "S", skip = PROBE_HOOKS,
      observe = function(c)
        local kv = ask(env, c, p, "st:probe:caps"); if not kv then return nil end
        if not on(kv.ms_loaded) then return false, "MSCore not loaded: " .. tostring(kv.ms_why) end
        local miss = {}
        for _, k in ipairs({ "export_heal", "export_jump_cancel", "export_threat", "export_repair" }) do
          if not on(kv[k]) then miss[#miss + 1] = k end
        end
        if #miss > 0 then return false, "missing " .. join(miss) end
        return true, "api " .. tostring(kv.api) .. ", 4 exports present"
      end }
  end

  do -- B1 ship row telemetry (also feeds D11 through SH)
    local p = {}
    add { id = "B1", name = "ship row telemetry", risk = "S", skip = PROBE_HOOKS,
      observe = function(c)
        local kv = ask(env, c, p, "st:snap"); if not kv then return nil end
        SH.snap = kv
        local hc, hm = tostring(kv.hull or ""):match("^(%-?%d+)/(%-?%d+)$")
        local sc = tostring(kv.shield or ""):match("^(%-?%d+)/")
        local bad = {}
        if (tonumber(hc) or -1) < 0 then bad[#bad + 1] = "hull" end
        if (tonumber(sc) or -1) < 0 then bad[#bad + 1] = "shield" end
        -- st:snap cargo = the configured mining resource ("none"/empty = none set, not a read failure)
        if not kv.cargo or kv.cargo:find(":-1", 1, true) then bad[#bad + 1] = "cargo" end
        if (tonumber(kv.fuel_hydrogen) or -1) < 0 then bad[#bad + 1] = "fuel_hydrogen" end
        if #bad > 0 then return false, "unreadable: " .. join(bad) end
        local cg = (kv.cargo == "none" or kv.cargo == "") and "none (no mining resource set)" or kv.cargo
        return true, "hull " .. kv.hull .. ", shield " .. kv.shield .. ", cargo " .. cg .. ", fuel_hydrogen " .. kv.fuel_hydrogen
      end }
  end

  do -- B2 Details panel
    local p = {}
    add { id = "B2", name = "Details panel", risk = "S",
      skip = function() return fleet_need(env, "ship_detail") or need(env, "detail", "sid") end,
      act = function() env.fleet.ship_detail(env.sid) end,
      observe = function(c)
        local d = env.detail()
        if not d or tostring(d.id) ~= tostring(env.sid) then return nil end
        -- speed reads -1 on the first sample: judge from the second sample (>= 1 s later)
        p.t1 = p.t1 or c.now()
        if c.now() - p.t1 < 1 then return nil end
        local miss, info = {}, ""
        if d.items == nil then miss[#miss + 1] = "items" end
        if d.speed == nil or (tonumber(d.speed) or -1) < 0 then miss[#miss + 1] = "speed" end
        if #miss > 0 then return false, "missing " .. join(miss) end
        if d.energy == nil or (tonumber(d.energy) or -1) < 0 then info = "; power grid not readable" end
        return true, "id " .. tostring(d.id) .. " with speed, items" .. info
      end }
  end

  do -- B3 rename persistence, rename back (changes the name: undo restores it)
    local p = {}
    add { id = "B3", name = "rename persistence", risk = "S",
      skip = function() return need(env, "name_of", "rename", "sid") end,
      act = function(c)
        p.acted = true
        p.orig = env.name_of(env.sid)
        if env.name_file then c.touch(env.name_file()) end   -- optional: names live in the game, name_of read-back is the check
        env.rename(env.sid, TEMP_NAME)
      end,
      observe = function(c)
        local now = env.name_of(env.sid)
        if now == TEMP_NAME then return true, "renamed to '" .. TEMP_NAME .. "' and read back" end
        if late(c, p) then return false, "name reads '" .. tostring(now) .. "'" end
        return nil
      end,
      undo = function(c)
        if not p.acted or (c.lost and c.lost()) then return true end
        if (env.name_of(env.sid) or "") == (p.orig or "") then return true end
        if not p.sent then env.rename(env.sid, p.orig or ""); p.sent = true end
        return nil
      end }
  end

  add { id = "C8", name = "group header count", risk = "S",
    skip = function()
      if env.group_counts == nil then return "no source: group header counts are painted widgets, no grouping function readable from Lua (permanent SKIP)" end
      return nil
    end,
    observe = function()
      local bad, n = {}, 0
      for _, g in ipairs(env.group_counts() or {}) do
        n = n + 1
        if tonumber(g.header) ~= tonumber(g.listed) then
          bad[#bad + 1] = "header " .. tostring(g.header) .. " listed " .. tostring(g.listed)
        end
      end
      if #bad > 0 then return false, join(bad) end
      return true, n .. " group headers match the listed ships"
    end }

  add { id = "D1", name = "dock tags parse", risk = "S",
    skip = function() return fleet_need(env, "dock_tags", "docks") end,
    observe = function()
      local tags, docks = env.fleet.dock_tags(), env.fleet.docks()
      if type(tags) ~= "table" or type(docks) ~= "table" then return false, "dock_tags or docks did not return a table" end
      -- real shape: tags = tag key (ore key | misc | park | refuel) -> list of dock ids; docks = rows with .id
      local ids, bad, n = {}, {}, 0
      for _, r in ipairs(docks) do if type(r) == "table" then ids[tostring(r.id)] = true end end
      for key, list in pairs(tags) do
        if type(key) ~= "string" or key == "" then bad[#bad + 1] = tostring(key)
        elseif type(list) ~= "table" then bad[#bad + 1] = key .. " (not a list)"
        else
          for _, id in ipairs(list) do
            n = n + 1
            if not ids[tostring(id)] then bad[#bad + 1] = tostring(id) end
          end
        end
      end
      if #bad > 0 then return false, "tagged docks missing from the dock list: " .. join(bad) end
      return true, n .. " dock tag entries, all on docks in the list"
    end }

  add { id = "D2", name = "dock filters, queue and busy view", risk = "S",
    skip = function() return fleet_need(env, "dock_busy") end,
    observe = function()
      -- real shape: map dock id -> occupant ship id (string) or true when no occupant
      local busy = env.fleet.dock_busy()
      if type(busy) ~= "table" then return false, "dock_busy did not return a table" end
      local n = 0
      for k, occ in pairs(busy) do
        n = n + 1
        if tostring(k) == "" or (occ ~= true and type(occ) ~= "string") then return false, "busy row " .. tostring(k) .. " malformed" end
      end
      return true, n .. " busy dock rows well-formed"
    end }

  do -- D6 ghost-dock heal: healthy ship only; a real ghost is observed, never healed here
    local p1, p2 = {}, {}
    add { id = "D6", name = "ghost-dock heal (healthy only)", risk = "S", skip = PROBE_HOOKS,
      observe = function(c)
        local kv = ask(env, c, p1, "st:snap"); if not kv then return nil end
        if on(kv.ghost) then return true, "real ghost observed (dock " .. tostring(kv.dock_id) .. "), heal not sent" end
        local r = ask(env, c, p2, "st:heal"); if not r then return nil end
        if tostring(r.heal_r) ~= "0" then return false, "heal_r=" .. tostring(r.heal_r) .. " on a healthy ship" end
        return true, "healthy ship: heal_r 0 (clean or throttled), no change"
      end }
  end

  add { id = "D7", name = "actor/sim resync distances", risk = "S",
    skip = function() return "no natural ghost, cannot be forced safely" end }

  do -- D11 repair on refuel: needs a damaged hull (B1 snapshot). Repair itself is exercised by the refuel steps (S4b).
    local p = {}
    add { id = "D11", name = "repair on refuel", risk = "S",
      skip = function()
        local s = SH.snap
        if not s then return "no hull snapshot (B1 not run)" end
        local hc, hm = tostring(s.hull or ""):match("^(%-?%d+)/(%-?%d+)$")
        if (tonumber(hc) or -1) < 0 then return "hull unreadable" end
        if tonumber(hc) >= tonumber(hm) then return "hull not damaged" end
        return nil
      end,
      observe = function(c)
        local kv = ask(env, c, p, "st:probe:repair"); if not kv then return nil end
        local n = tonumber(kv.repair_need)
        if not n then return false, "repair_need unreadable" end
        return true, "damaged hull, repair_need " .. n
      end }
  end

  do -- E1 Stop (single ship): per-ship stop only (never stop_all_ships)
    local p = {}
    add { id = "E1", name = "Stop (single ship)", risk = "S",
      skip = function() return fleet_need(env, "emergency_stop") or PROBE_HOOKS() end,
      act = function(c)
        p.t0 = c.now()
        env.fleet.emergency_stop({ env.sid })
      end,
      observe = function(c)
        if c.now() - p.t0 < SETTLE_SECS then return nil end
        local kv = ask(env, c, p, "st:snap"); if not kv then return nil end
        if on(kv.autopilot) then return false, "autopilot still on" end
        if not off(kv.dock_job) then return false, "dock job " .. tostring(kv.dock_job) end
        return true, "autopilot off, no dock job"
      end }
  end

  do -- F2 sector scan + danger table (scan request = sectorId, so a sector with ores is picked, not the ship id)
    local p = {}
    add { id = "F2", name = "sector scan + danger table", risk = "S", timeout = 60,
      skip = function() return fleet_need(env, "sector_scan", "sector_scan_state", "sector_danger") or need(env, "belt_sector") end,
      pre = function() p.sec = env.belt_sector(); if p.sec then return true end; return false, "no sector with ores to scan" end,
      act = function() p.sent = env.fleet.sector_scan(p.sec) end,
      observe = function()
        if not p.sent then return false, "scan request not written" end
        local st = env.fleet.sector_scan_state()   -- real shape: { state = idle|scanning|done|fail, sector, seq, msg }
        if type(st) ~= "table" then return false, "sector_scan_state did not return a table" end
        if st.state == "fail" then return false, "scan failed: " .. tostring(st.msg) end
        if st.state ~= "done" or tostring(st.sector) ~= tostring(p.sec) then return nil end
        local rows = env.fleet.sector_danger()
        if type(rows) ~= "table" then return false, "sector_danger did not return a table" end
        return true, "scan of " .. tostring(p.sec) .. " done, " .. #rows .. " danger rows"
      end }
  end

  do -- G3 action refusal reasons: a bad dock id must add a reason row
    local p = {}
    add { id = "G3", name = "action refusal reasons", risk = "S", timeout = 15,
      skip = function()
        local r = fleet_need(env, "reasons", "dock_to")
        if r then return r end
        local R = RUN(env)
        if not R.taken then return "no start snapshot (M0 not run): a refused dock_to must never change fleet state" end
        -- product undocks before validating the dock id (PRODUCT BUG, S4): never run it on a docked ship
        if R.dock then return "ship docked at start (dock " .. tostring(R.dock) .. "): a bad dock id would undock it" end
        return nil
      end,
      act = function(c)
        p.before = #(env.fleet.reasons() or {})
        p.t0 = c.now()
        env.fleet.dock_to({ env.sid }, BAD_DOCK)
      end,
      observe = function(c)
        if #(env.fleet.reasons() or {}) > p.before then return true, "refusal reason row added" end
        if c.now() - p.t0 > DEAD_SECS then return false, "no reason row for dock " .. BAD_DOCK end
        return nil
      end }
  end

  do -- G4 FleetUI windows: open and close each one
    local p = {}
    add { id = "G4", name = "FleetUI windows", risk = "S",
      skip = function() return need(env, "windows", "win_open", "win_close", "win_is_open") end,
      observe = function(c)
        if not p.wins then
          p.wins = env.windows() or {}
          if #p.wins == 0 then return false, "no windows listed" end
          p.i, p.ph = 1, 0
        end
        if p.i > #p.wins then return true, #p.wins .. " windows opened and closed" end
        local w = p.wins[p.i]
        if p.ph == 0 then env.win_open(w); p.ph = 1; p.t = c.now(); return nil end
        if c.now() - p.t > DEAD_SECS then return false, w .. " did not open and close" end
        if p.ph == 1 then
          if env.win_is_open(w) then env.win_close(w); p.ph = 2 end
          return nil
        end
        if not env.win_is_open(w) then p.i = p.i + 1; p.ph = 0 end
        return nil
      end }
  end

  do -- G5 dev window toggle: flip one, ini must show it, restore the original value
    local p = {}
    add { id = "G5", name = "dev window toggles", risk = "S",
      skip = function()
        local r = need(env, "dev_keys", "dev_get", "dev_set", "ini", "ini_path")
        if r then return r end
        if #env.dev_keys() == 0 then return "no dev toggles" end
        return nil
      end,
      act = function(c)
        p.acted = true
        p.key = env.dev_keys()[1]
        p.orig = env.dev_get(p.key)
        p.new = not p.orig
        c.touch(env.ini_path())
        env.dev_set(p.key, p.new)
        p.t = c.now()
      end,
      observe = function(c)
        local got = (env.ini() or {})[p.key]
        if tostring(got) == tostring(p.new) then return true, p.key .. " = " .. tostring(p.new) .. " in the ini" end
        if c.now() - p.t > DEAD_SECS then return false, p.key .. " ini reads " .. tostring(got) end
        return nil
      end,
      undo = function()
        if not p.acted then return true end
        if env.dev_get(p.key) == p.orig then return true end
        if not p.sent then env.dev_set(p.key, p.orig); p.sent = true end
        return nil
      end }
  end

  add { id = "G6", name = "combat settings page", risk = "S",
    skip = function() return need(env, "combat_sections") end,
    observe = function()
      local n = #(env.combat_sections() or {})
      if n == COMBAT_SECTIONS then return true, n .. " sections painted" end
      return false, n .. " of " .. COMBAT_SECTIONS .. " sections painted"
    end }

  -- not run here: listed in the report so nothing is silently missing
  add { id = "G1", name = "autostart / role at load", risk = "S",
    skip = function() return "covered by C1 (role cycle); no separate step" end }
  add { id = "G2", name = "autostart on load", risk = "S",
    skip = function() return "needs a save reload" end }
  add { id = "F3.evade", name = "escort evade", risk = "S",
    skip = function() return "needs a second ship and an enemy, cannot be forced safely on one ship" end }

  return S
end

return M
