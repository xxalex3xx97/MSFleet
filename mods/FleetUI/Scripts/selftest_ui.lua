-- Self-test controller (S5a): wires selftest_engine + the three step files to the real APIs (fleet_stubs, MSFleet natives,
-- window api). Owns refuse checks, confirm text, run state, per-step report file, snapshot file and Restore now.
-- S5b binds the window widgets to the controller: start_request, confirm, cancel, stop, tick, status, restore_now.
-- deps = { fleet = fleet_stubs table, api = window api, M = fleet_ui module (selftest_api, OWNER_MINING) }
-- Unit-tested with lua.exe: tests/test_fleet_selftest_ui.py. Game access only through deps and MSFleet natives; nothing invented.
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
local SE = dofile(SRC .. "selftest_engine.lua")
local SR = dofile(SRC .. "selftest_report.lua")
local SS = dofile(SRC .. "selftest_steps_safe.lua")
local SM = dofile(SRC .. "selftest_steps_move.lua")
local SK = dofile(SRC .. "selftest_steps_risky.lua")

local M = {}
local PROBE = "SelfTestProbe.txt"
local SNAP = "SelfTestSnapshot.txt"
local DATA = SRC .. "../../MSFleet/dlls/"
local LOGS = SRC .. "../../MSFleet/logs/"
local RJ = dofile(SRC .. "rows_json.lua")
local BLOCK_IDS = { M0 = true, M0b = true, M0c = true, R0 = true }   -- steps that start a block (safe / dock / undock / risky): a resume restarts at one
local PROBE_DEAD_SECS = 10
-- every env hook the step files read (sid and fleet are set per run)
local HOOKS = { "version", "get", "sel_ids", "apply_role", "ship_row", "data_file", "read_file", "write_file", "doing", "on_foot",
  "busy_dock", "piloted", "inv_ids", "unit_inv", "inv_slots", "inv_move", "invxfer_verified", "plan_return", "enemy_sector",
  "adjacent_safe", "belt_sector", "spawn_enemy", "cfg_path", "cfg_get", "cfg_set", "dev_keys", "dev_get", "dev_set", "ini", "ini_path",
  "live_names", "live_cycle_names", "disk_has", "dump", "read_path", "state_names", "state_check", "logs_writable", "log_rows", "detail", "name_of", "rename",
  "name_file", "group_counts", "windows", "win_open", "win_close", "win_is_open", "combat_sections" }
local OPTIONAL = { dock_dist = true, inv_free = true }          -- steps run without them
local function chunk_km(a, b)   -- Sectors/ShipChunk 'sys,x,y,z': distance in km (1 chunk = 2.048 km), nil across systems
  if not a or not b or a[1] ~= b[1] then return nil end
  local dx, dy, dz = a[2] - b[2], a[3] - b[3], a[4] - b[4]
  return math.sqrt(dx * dx + dy * dy + dz * dz) * 2.048
end
local function safe_level(lvl) return lvl == 0 or lvl == 1 end   -- SectorDanger level None (0) or Low (1)
local ASSUMED = "ini keys (resource, amount, dock_hold_limit, flee_on_target); dock_job/autopilot off values (0, none); "
  .. "fleet.dock_to(ids, dock_id) signature; fleet.reasons() row shape; sector-scan done shape; dock-tag and docks row shapes; "
  .. "inv_ids order (cargo, WarpDrive); inv_slots row shape; fuel item names (Hydrogen, Deuterium, Warp fuel); 100 UU per m; "
  .. "st:jc jump_set; st:log:manual-flight; fleet.dock_auto target"
local STATE = { IDLE = "checking", PREFLIGHT = "checking", CONFIRM = "confirm", SNAPSHOT = "running", RUN = "running",
  ABORT = "restoring", RESTORE = "restoring", VERIFY = "restoring", REPORT = "restoring", DONE = "done" }

local function parse(text)
  local kv = {}
  for line in (text or ""):gmatch("[^\n]+") do
    line = line:gsub("\r$", "")
    local k, v = line:match("^([%w_]+)=(.*)$")
    if k then kv[k] = v end
  end
  return kv
end

local function join(t) if #t == 0 then return "none" end; return table.concat(t, ", ") end
local function hex(s) return (s:gsub(".", function(c) return string.format("%02x", c:byte()) end)) end
local function unhex(h) return (h:gsub("%x%x", function(x) return string.char(tonumber(x, 16)) end)) end
local function read(p)
  local fh = io.open(p, "rb")
  if not fh then return nil end
  local t = fh:read("*a")
  fh:close()
  return t
end
-- t == nil deletes the file; false = could not write
local function write(p, t, mode)
  if t == nil then os.remove(p); return true end
  local fh = io.open(p, mode or "wb")
  if not fh then return false end
  fh:write(t)
  fh:close()
  return true
end
local function nat(n) return rawget(_G, "MSFleetNative_" .. n) end

-- hooks with no real source in Lua: left nil on purpose, listed in C.unwired with the reason (nothing invented)
local NO_SOURCE = {
  name_file = "ship names are kept by the game (MSCore rename_ship), no file of ours to snapshot",
  group_counts = "group header counts are painted widgets, no read-back in Lua",
  combat_sections = "painted section count is widget state, no read-back in Lua",
  dev_keys = "no Fleet dev toggle stored in FleetSettings.ini (cog toggles and the combat page write other files)",
  dev_get = "same as dev_keys",
  dev_set = "same as dev_keys",
}

-- env hooks the steps read; unwired ones stay nil (the steps SKIP with "hook X not wired")
local function unwired_list(env)
  local out = {}
  if not nat("version") then out[#out + 1] = "MSFleetNative_version (game natives missing)" end
  for _, n in ipairs(HOOKS) do
    if env[n] == nil and not OPTIONAL[n] then
      out[#out + 1] = n .. (NO_SOURCE[n] and (" (no source: " .. NO_SOURCE[n] .. ")") or "")
    end
  end
  local OPT_REASON = { dock_dist = "ShipDist.txt is the distance to the captain/escort target, not to a dock",
    inv_free = "needs the MSCore M2 inventory read" }
  for _, n in ipairs({ "dock_dist", "inv_free" }) do
    if env[n] == nil then out[#out + 1] = n .. " (optional, SKIP: " .. OPT_REASON[n] .. ")" end
  end
  return out
end

function M.new(deps)
  local fleet, api = deps.fleet, deps.api
  local C = { deps = deps, pre = {}, cancelled = false, confirmed = false, snap_on = false, nres = 0, orig = {} }
  local RESUME = deps.resume_path or (LOGS .. "FleetSelfTestResume.json")

  local function sel() return deps.M.selftest_api.selIds() end
  local function row_of(id)
    for _, s in ipairs(fleet.get_state().ships) do
      if tostring(s.id) == tostring(id) then return s end
    end
    return nil
  end

  -- world ready = at least one ship listed (fleet_win.lua PW.readyAt rule); menu / no world = false
  local function world_ready() return #(fleet.get_state().ships or {}) > 0 end
  -- nearest OTHER sector (same system) to the current one (current = sector nearest the ship chunk) whose SectorDanger is None/Low;
  -- returns id, km | nil, reason
  local function adjacent_safe()
    local at = fleet.ship_chunk(C.sid)
    if not at then return nil, "ship chunk unknown" end
    local secs = fleet.sectors()
    local cur, near
    for _, s in ipairs(secs) do
      local d = s.at and chunk_km(s.at, at)
      if d and (not cur or d < cur.d) then cur = { s = s, d = d } end
    end
    if not cur then return nil, "current sector unknown" end
    local safe = {}
    for _, r in ipairs(fleet.sector_danger()) do
      if not r.unknown and safe_level(r.level) then safe[tostring(r.id)] = true end
    end
    for _, s in ipairs(secs) do
      local d = s.id ~= cur.s.id and safe[tostring(s.id)] and s.at and chunk_km(s.at, cur.s.at)
      if d and (not near or d < near.d) then near = { s = s, d = d } end
    end
    if not near then return nil, "no other sector with danger None/Low" end
    return tostring(near.s.id), near.d
  end

  -- the one env: every hook the step files read; sid is set per run
  local env = {}
  C.env = env
  env.version = function(n) local f = nat("version"); if not f then return nil end; local ok, v = pcall(f, n); return ok and v or nil end
  env.get = function(n) local f = nat("get"); if not f then return nil end; local ok, v = pcall(f, n); return ok and v or nil end
  env.fleet = fleet
  env.send = function(cmd) fleet.send_paced(cmd, C.sid or 0) end   -- the one paced channel (fleet_stubs)
  env.sel_ids = sel
  env.apply_role = function(ids, r) return deps.M.selftest_api.applyRole(ids, r) end
  env.ship_row = function() return row_of(C.sid) end
  env.data_file = function(n) return DATA .. n end
  -- userConfig.json: a legacy config file name under DATA reads/writes its store section (fleet.read_cfg_text / write_cfg_text), never the old file
  local function cfg_name(p) local n = type(p) == 'string' and p:sub(1, #DATA) == DATA and p:sub(#DATA + 1) or nil; return n and fleet.cfg_section and fleet.cfg_section(n) and n or nil end
  local function rd(p) local n = cfg_name(p); if n then return fleet.read_cfg_text(n) end; return read(p) end
  env.read_file = rd
  env.read_path = rd
  local function remember(p)   -- first write of a path in a run: keep the original for Restore now
    if C.snap_on and not C.orig[p] then
      local old = rd(p)
      C.orig[p] = { old = old }   -- original bytes (nil = file absent), diffed byte for byte at VERIFY
      write(DATA .. SNAP, "F|" .. p .. "|" .. (old and hex(old) or "-") .. "\n", "ab")
    end
  end
  env.write_file = function(p, t) remember(p); local n = cfg_name(p); if n then return fleet.write_cfg_text(n, t or "") end; return write(p, t) end
  C.remember = remember
  env.doing = function() local r = env.ship_row(); return r and r.status_text end
  env.piloted = function() return fleet.piloted() == tonumber(C.sid) end
  env.plan_return = SE.plan_return
  -- a dock occupied by the test ship itself does not count (D5 must not PASS on its own dock)
  env.busy_dock = function()
    for k, occ in pairs(fleet.dock_busy()) do if tostring(occ) ~= tostring(C.sid) then return k end end
  end
  -- combat fallback target: the sector with the FEWEST enemies (count > 0), High (level 3) only as the last resort;
  -- ties: lower level first. sector_danger rows are { id, count, level } with numeric level 0 None .. 3 High (danger_cfg.lua)
  env.enemy_sector = function()
    local best
    for _, r in ipairs(fleet.sector_danger()) do
      local id, lvl, cnt = r.id or r[1], tonumber(r.level or r[4]) or 0, tonumber(r.count or r[3]) or 0
      if id and cnt > 0 and not r.unknown then
        local hi = lvl >= 3 and 1 or 0
        if not best or hi < best.hi or (hi == best.hi and (cnt < best.cnt or (cnt == best.cnt and lvl < best.lvl))) then
          best = { id = tostring(id), hi = hi, cnt = cnt, lvl = lvl }
        end
      end
    end
    return best and best.id
  end
  env.disk_has = function(n) local fh = io.open(DATA .. n, "rb"); if fh then fh:close(); return true end; return false end
  env.detail = function() return fleet.detail() end
  env.log_rows = function(sid) return fleet.log(sid, 60) end
  env.name_of = function(sid) local r = row_of(sid); return r and r.name end
  env.logs_writable = function()
    local p = LOGS .. "selftest_write_probe.tmp"
    if not write(p, "x") then return false end
    os.remove(p)
    return true
  end
  -- invxfer bridge (MSCore API 33 via st:inv:* probes on the paced channel). Hooks are synchronous, so answers are cached:
  -- inv_pump (C.tick) sends one probe at a time and reads the reply when SelfTestProbe.txt's version moves.
  -- A hook that misses its cache returns nil and asks for the read; the steps wait on nil.
  local INV = { ids = nil, want_ids = false, slots = {}, want = {}, pend = nil, verified = false, err = nil }
  local function inv_rows(text)
    local rows = {}
    for line in (text or ""):gmatch("[^\n]+") do
      line = line:gsub("\r$", "")
      local s, it, q = line:match("^row=(%d+)\t([^\t]*)\t(%-?%d+)$")
      if s then rows[#rows + 1] = { slot = tonumber(s), item = it, qty = tonumber(q) } end
    end
    return rows
  end
  local function slog(msg) pcall(function() print("[FleetUI] SELFTEST " .. msg .. "\n") end) end
  -- ONE probe channel (SelfTestProbe.txt) for inv_pump and every st: step probe: serialised, one request in flight.
  -- The C++ reply does not echo its command, so a reply counts only when its seq is above the seq read just before the
  -- send AND it carries the key of that command (MARKS). Step probes poll env.version/env.get, which here show only
  -- replies to step-owned requests (PQ.sv/PQ.stext), so an inv reply never reaches a step and the reverse.
  -- ponytail: a timed-out (orphan) reply holds the next send until it lands, at most PROBE_DEAD_SECS more.
  local rawv, rawg = env.version, env.get
  local PQ = { q = {}, cur = nil, sv = 0, stext = "", orphan = nil }
  local MARKS = { { "st:snap", "hull" }, { "st:probe:cfg", "config_exists" }, { "st:probe:caps", "ms_loaded" },
    { "st:probe:repair", "repair_need" }, { "st:heal", "heal_r" }, { "st:jc", "jump_set" }, { "st:inv:ids", "ok" },
    { "st:inv:slots:", "rows" }, { "st:inv:move:", "ok" }, { "st:log:", "token" }, { "st:mark:", "mark" } }
  local function pq_mark(cmd)
    for _, m in ipairs(MARKS) do if cmd:sub(1, #m[1]) == m[1] then return m[2] end end
  end
  local function pq_seq(text) return tonumber(tostring(text or ""):match("^seq=(%d+)")) or 0 end
  local function pq_add(cmd, owner)
    local r = { cmd = cmd, owner = owner, mark = pq_mark(cmd), label = (cmd:gsub("^st:", "")) }
    PQ.q[#PQ.q + 1] = r
    return r
  end
  local function pq_pump()
    local r = PQ.cur
    if r then
      if (rawv(PROBE) or 0) ~= r.v0 then
        local text = rawg(PROBE) or ""
        local kv = parse(text)
        if pq_seq(text) > r.base and (not r.mark or kv[r.mark] ~= nil or kv.error ~= nil) then
          PQ.cur, r.done, r.text = nil, true, text
          if r.owner == "step" then PQ.sv, PQ.stext = PQ.sv + 1, text end
          return
        end
      end
      if os.clock() - r.t <= PROBE_DEAD_SECS then return end
      PQ.cur, r.dead = nil, true
      PQ.orphan = { v = rawv(PROBE) or 0, t = os.clock() }
      slog("probe " .. r.label .. " timeout")
      return
    end
    if PQ.orphan then
      if (rawv(PROBE) or 0) == PQ.orphan.v and os.clock() - PQ.orphan.t <= PROBE_DEAD_SECS then return end
      PQ.orphan = nil
    end
    local n = table.remove(PQ.q, 1)
    if not n then return end
    local text = rawg(PROBE) or ""
    n.base, n.v0, n.t = pq_seq(text), rawv(PROBE) or 0, os.clock()
    PQ.cur = n
    fleet.send_paced(n.cmd, C.sid or 0)
  end
  env.version = function(n) if n == PROBE then return PQ.sv end; return rawv(n) end
  env.get = function(n) if n == PROBE then return PQ.stext end; return rawg(n) end
  -- st: commands queue here (the engine's pacing feeds them); st:mark has no reader, so it does not move the step view
  env.send = function(cmd)
    if cmd:sub(1, 3) == "st:" then pq_add(cmd, cmd:sub(1, 8) == "st:mark:" and "mark" or "step"); return end
    fleet.send_paced(cmd, C.sid or 0)
  end
  local function inv_send(cmd, kind, key)
    INV.pend = pq_add(cmd, "inv")
    INV.pend.kind, INV.pend.key = kind, key
    slog("inv probe sent " .. cmd)
    pq_pump()
  end
  local function inv_pump()
    pq_pump()
    local p = INV.pend
    if p then
      if not (p.done or p.dead) then return end
      INV.pend = nil
      if p.dead then INV.err = "probe timeout"; slog("inv " .. tostring(p.kind) .. " not ok: probe timeout"); return end
      local text = p.text or ""
        local kv = parse(text)
        if p.kind == "ids" then
          local ok = kv.ok == "1"
          INV.ids = { sid = kv.sid, cargo = tonumber(kv.cargo) or 0, warp = tonumber(kv.warp) or 0, unit = tonumber(kv.unit) or 0, ok = ok }
          INV.err = (not ok) and (kv.why or kv.rc or "ids not read") or nil
          slog("inv ids reply sid=" .. tostring(kv.sid) .. " rc=" .. tostring(kv.rc) .. " cargo=" .. tostring(kv.cargo) .. " warp=" .. tostring(kv.warp) .. " unit=" .. tostring(kv.unit))
          if not ok then INV.verified = false end
          slog(ok and ("inv ids ok cargo=" .. INV.ids.cargo .. " warp=" .. INV.ids.warp .. " unit=" .. INV.ids.unit)
            or ("inv ids not ok: " .. tostring(INV.err)))
          -- prime the Blueprint Unit slot list so invxfer_verified is known before D9/D10
          if ok and INV.ids.unit > 0 and not INV.slots[tostring(INV.ids.unit)] then INV.want[tostring(INV.ids.unit)] = true end
        elseif p.kind == "slots" then
          local n = tonumber(kv.rows) or -1
          if n >= 0 then INV.slots[p.key] = { rows = inv_rows(text) } else INV.err = "slot list unreadable (" .. tostring(kv.why or n) .. ")" end
          slog("inv slots inv=" .. tostring(p.key) .. (n >= 0 and (" ok rows=" .. n) or (" not ok: " .. tostring(INV.err))))
          -- verified = the Blueprint Unit slot list read back after the ids read ok (a live self-check, not an assumption)
          if n >= 0 and INV.ids and INV.ids.ok and p.key == tostring(INV.ids.unit) then INV.verified = true end
        elseif p.kind == "move" then
          if kv.ok ~= "1" then INV.verified = false; INV.err = kv.err or kv.why or "move failed" end
        end
      return
    end
    if INV.want_ids and C.sid then
      INV.want_ids = false
      return inv_send("st:inv:ids", "ids")
    end
    local k = next(INV.want)
    if k then
      INV.want[k] = nil
      return inv_send("st:inv:slots:" .. k, "slots", k)
    end
  end
  env.invxfer_verified = function() return INV.verified end
  env.inv_ids = function(sid)
    if INV.ids and INV.ids.ok and INV.ids.sid == tostring(sid) then return { INV.ids.cargo, INV.ids.warp } end
    INV.want_ids = true
    return nil
  end
  env.unit_inv = function() return INV.ids and INV.ids.ok and INV.ids.unit or nil end
  env.inv_slots = function(inv)
    local s = INV.slots[tostring(inv)]
    if s then return s.rows end
    INV.want[tostring(inv)] = true
    return nil
  end
  env.inv_move = function(src, dst, slot, amount)
    -- returns true = sent; nil = busy (a move is in flight, ask again); false = refused (no ids, no such slot, amount)
    if INV.pend then return nil end
    if not (INV.ids and INV.ids.ok) then return false end
    local s = INV.slots[tostring(src)]
    local row
    for _, r in ipairs(s and s.rows or {}) do if r.slot == slot then row = r end end
    if not row then return false end
    -- native TRANSFER moves the whole slot (no amount field): an exact amount below the slot content is refused
    if amount ~= nil and tonumber(amount) < (row.qty or 0) then return false end
    INV.slots, INV.want = {}, {}   -- every cached slot list is stale after a move
    inv_send(("st:inv:move:%s:%s:%s:2"):format(tostring(src), tostring(dst), tostring(slot)), "move")
    return true
  end
  env.win_open = function(n) return api.subOpen ~= nil and api.subOpen(n) == true end
  env.win_close = function(n) if api.subClose then api.subClose(n) end end
  env.win_is_open = function(n) return api.subShown ~= nil and api.subShown(n) and true or false end
  -- S5a2 hooks: each reads a real source (deps.MC = mine_cfg, deps.SC = shipcfg, deps.R = renamer); the rest stay nil
  env.dump = function() local f = nat("dump"); if not f then return nil end; local ok, p = pcall(f); return ok and p or nil end
  env.live_names = function() return fleet.live_names() end
  env.live_cycle_names = function() return fleet.live_cycle_names() end
  env.windows = function() return api.subIds and api.subIds() or nil end
  env.spawn_enemy = function() env.send("spawn_enemy"); return true, "sent; the reply is only in the game log (PROBE spawn)" end
  env.belt_sector = function()
    for _, r in ipairs(fleet.sectors()) do if r.ores and r.ores ~= "" then return tostring(r.id) end end
  end
  env.on_foot = function() return fleet.piloted() == 0 and world_ready() end   -- PilotedShip 0 also means unknown; world-ready tells menu apart
  env.adjacent_safe = adjacent_safe
  env.state_names = function() return fleet.state_names() end
  env.state_check = function(n) return fleet.state_check(n) end
  env.ini = function() return deps.MC.get(deps.MC.read(), nil) end
  env.ini_path = function() return deps.MC.INI end
  env.cfg_path = function() return deps.SC.FILE end
  env.cfg_get = function(sid, key) return deps.SC.get(deps.SC.read(), "ship", sid, key) end
  env.cfg_set = function(sid, key, v)
    local doc = deps.SC.read()
    deps.SC.set(doc, "ship", sid, key, v)
    remember(deps.SC.FILE)
    return deps.SC.write(doc)
  end
  env.rename = function(sid, name) return deps.R.ship(sid, name) end

  C.unwired = unwired_list(env)   -- startup self-check

  local function build_steps()
    local steps, first = {}, nil
    env.RUN = {}   -- per-run shared state (M0 snapshot, original role): the three step files read env.RUN
    for _, mod in ipairs({ SS, SM, SK }) do
      for _, s in ipairs(mod.build(env)) do
        if s.id == "M0" then first = s else steps[#steps + 1] = s end
      end
    end
    if first then table.insert(steps, 1, first) end   -- M0 snapshot (dock, role, position, fuel) before ANY step
    return steps
  end

  -- polled probe round trip (S2 protocol): nil while waiting; kv when answered; dead after PROBE_DEAD_SECS without a reply
  local function ask(ctx, key, cmd)
    local p = C.pre[key] or {}
    C.pre[key] = p
    if p.kv then return p.kv end
    if not p.asked then
      p.asked, p.t0, p.v0 = true, os.clock(), env.version(PROBE) or 0
      ctx.send(cmd)
      return nil
    end
    if (env.version(PROBE) or 0) <= p.v0 then
      if os.clock() - p.t0 > PROBE_DEAD_SECS then p.dead = true end
      return nil
    end
    p.kv = parse(env.get(PROBE))
    return p.kv
  end

  -- live preflight (engine PREFLIGHT, polled): MSCore loaded, kill switch, not at a ShipBlockDock
  function C.preflight(ctx)
    local caps = ask(ctx, "caps", "st:probe:caps")
    if not caps then
      if C.pre.caps.dead then return false, "world not ready: no reply to st:probe:caps" end
      return nil
    end
    if caps.ms_loaded == "0" then return false, "MSCore is not loaded" end
    if caps.kill_switch == "1" then return false, "MSCore kill_switch=1" end
    local snap = ask(ctx, "snap", "st:snap")
    if not snap then
      if C.pre.snap.dead then return false, "world not ready: no reply to st:snap" end
      return nil
    end
    C.note_snap(snap)
    if not INV.ids and not INV.pend then INV.want_ids = true end   -- prime inv_pump (D9/D10 verified flag)
    if (snap.dock_obj or ""):find("ShipBlockDock", 1, true) then
      return false, "ship is docked at a ShipBlockDock (station block being rebuilt)"
    end
    return true
  end

  function C.running()
    local e = C.engine
    return e ~= nil and e:state() ~= "DONE"
  end

  function C.unfinished() return read(DATA .. SNAP) ~= nil end

  -- every st:snap kv a step reads goes through here (env.note_snap): hull 'cur/max' with cur <= 0 = ship destroyed
  function C.note_snap(kv)
    local hc = tostring(kv and kv.hull or ""):match("^(%-?%d+)/%-?%d+$")
    if hc then C.hull_cur = tonumber(hc) end
  end
  env.note_snap = C.note_snap

  function C.alive()
    if C.hull_cur and C.hull_cur <= 0 then return false end
    local t = os.clock()
    if not C.alive_t or t - C.alive_t > 1 then
      C.alive_t, C.alive_ok = t, row_of(C.sid) ~= nil   -- cached 1 s: ship_row reads files
    end
    return C.alive_ok
  end

  -- refuse reasons (empty = may start); checked on every start_request
  function C.refusals()
    local out, ids = {}, sel()
    if #ids ~= 1 then
      out[#out + 1] = "select exactly one ship in the Fleet window (" .. #ids .. " selected)"
      return out
    end
    local id = tostring(ids[1])
    local row = row_of(id)
    if not row then
      out[#out + 1] = "ship " .. id .. " is not in FleetShips.txt"
      return out
    end
    if fleet.piloted() == tonumber(id) then out[#out + 1] = "ship " .. id .. " is piloted (you are flying it)" end
    if tostring(row.owner) == tostring(deps.M.OWNER_MINING) then out[#out + 1] = "ship is owned by the standalone mining mod" end
    local em = fleet.emergency()
    if em ~= "" then out[#out + 1] = "emergency is open: " .. em end
    local st = ((row.status_text or "") .. " " .. (row.detail or "")):lower()
    if st:find("combat") or st:find("danger") or st:find("flee") then
      out[#out + 1] = "ship is in combat, danger or flee (" .. st .. ")"
    end
    if C.running() then out[#out + 1] = "a self-test is already running" end
    if C.unfinished() then out[#out + 1] = "unfinished snapshot from an earlier run: press Restore now first" end
    if not nat("version") then out[#out + 1] = "world not ready: MSFleet natives missing" end
    return out
  end

  function C.confirm_text(steps, row)
    local L = {}
    local function add(s) L[#L + 1] = s end
    local R, Mv, est = {}, {}, 0
    for _, s in ipairs(steps) do
      est = est + (s.timeout or 30)
      if s.risk == "R" then R[#R + 1] = "  - " .. tostring(s.describe or s.name or s.id)
      elseif s.risk == "M" then Mv[#Mv + 1] = "  - " .. tostring(s.name or s.id) end
    end
    add("Ship: " .. tostring(row.name) .. " (" .. tostring(C.sid) .. "), role " .. tostring(row.role)
      .. ". Sector and dock: read by the snapshot step, written to the report.")
    add("Risky steps (" .. #R .. "):")
    for _, l in ipairs(R) do add(l) end
    add("Movement steps (" .. #Mv .. "):")
    for _, l in ipairs(Mv) do add(l) end
    add("Items moved: fuel from the Blueprint Unit by real transfer and put back after; ship fuel may be emptied for the "
      .. "zero-fuel test. Every move is listed in the report.")
    add("Files rewritten and restored: role groups, escort groups, haul groups, test convoy route (deleted after), "
      .. "ship config keys. Restored byte for byte.")
    local IRR = { { "D8", "jump-target clear (D8)" }, { "D10", "station fuel used (D10)" },
      { "D3.unload", "real cargo unloaded (D3)" }, { "F3.spawn", "spawned enemy (F3)" } }
    local has_id, irr = {}, {}
    for _, s in ipairs(steps) do has_id[s.id] = true end
    for _, p in ipairs(IRR) do if has_id[p[1]] then irr[#irr + 1] = p[2] end end
    add("Irreversible effects: " .. (#irr > 0 and table.concat(irr, "; ") or "none in this plan")
      .. ". A floating ship stays where it ends (distance in report). Docked ships re-dock; start sector restored.")
    local fb = "Combat fallback: if spawn_enemy is unavailable, the ship warps to a sector with real enemies (SectorDanger), "
      .. "runs attack, defend, flee and emergency steps there, then warps back."
    if env.spawn_enemy == nil then fb = fb .. " spawn_enemy is not wired yet, so the fallback is what runs." end
    add(fb)
    add("Estimated time: up to " .. math.ceil(est / 60) .. " min (sum of step timeouts).")
    add("Restore plan: stop this ship, re-apply the start role, restore files, return moved items, re-dock at the start dock, "
      .. "return to the start sector. Stop runs the same ladder.")
    add("Not wired now (steps SKIP): " .. join(C.unwired))
    return table.concat(L, "\n")
  end

  -- Start: refuse checks, build steps, confirm text. Nothing is written to the game until confirm().
  -- resume file (engine writes it per step): nil when absent/unreadable
  function C.resume_state()
    local t = read(RESUME)
    local rows = t and RJ.decode(t)
    local r = rows and rows[1]
    if not (r and r.step and r.block and r.ship) then return nil end
    local done = {}
    for id, res in tostring(r.done or ""):gmatch("([^,:]+):(%u+)") do done[#done + 1] = { id = id, result = res } end
    return { report = r.report, ship = r.ship, step = r.step, block = r.block, done = done, time = tonumber(r.time) }
  end
  local function resume_save(st)
    local d = {}
    for _, x in ipairs(st.done) do d[#d + 1] = tostring(x.id) .. ":" .. tostring(x.result) end
    pcall(RJ.write_file, RESUME, RJ.encode({ { report = tostring(st.report or ""), ship = tostring(st.ship), step = tostring(st.step),
      block = tostring(st.block), done = table.concat(d, ","), time = st.time or 0 } }))
  end
  local function resume_clear() os.remove(RESUME) end
  C.resume_clear = resume_clear
  -- 'resume from <step> (ship <name>)', "" when there is nothing to resume
  function C.resume_label()
    local st = C.resume_state()
    if not st then return "" end
    local row = row_of(st.ship)
    return "resume from " .. st.step .. " (ship " .. tostring(row and row.name or st.ship) .. ")"
  end
  -- start a resumed run: same refuse checks, then ship must be the saved one and still exist
  function C.resume_request()
    local st = C.resume_state()
    if not st then return { ok = false, why = { "nothing to resume" } } end
    if not row_of(st.ship) then return { ok = false, why = { "ship " .. st.ship .. " is gone" } } end
    return C.start_request(st)
  end

  function C.start_request(resume)
    local why = C.refusals()
    if #why > 0 then return { ok = false, why = why } end
    local id = sel()[1]
    if resume and tostring(resume.ship) ~= tostring(id) then
      return { ok = false, why = { "resume is for ship " .. tostring(resume.ship) .. ", selected " .. tostring(id) } }
    end
    local row = row_of(id)
    C.sid = tostring(id)
    env.sid = C.sid
    C.report = LOGS .. "FleetSelfTest-" .. os.date("%Y%m%d-%H%M%S") .. ".txt"
    C.confirmed, C.pre, C.nres, C.orig, C.cancelled = false, {}, 0, {}, false
    C.hull_cur, C.alive_t = nil, nil
    -- fresh invxfer reads per run (a stale ids cache from an earlier run/ship blocked re-priming); an in-flight probe is kept
    INV.ids, INV.slots, INV.want, INV.verified, INV.err, INV.want_ids = nil, {}, {}, false, nil, false
    local invstate = setmetatable({}, { __tostring = function()   -- evaluated when the report is written
      local n = 0
      for _ in pairs(INV.slots) do n = n + 1 end
      return "inv ids " .. (INV.ids and (INV.ids.ok and "read ok" or "NOT ok") or "not read yet")
        .. "; slots " .. (n > 0 and ("read ok (" .. n .. " list)") or "not read")
        .. "; verified " .. tostring(INV.verified) .. (INV.err and ("; last error: " .. tostring(INV.err)) or "")
    end })
    local steps = build_steps()
    local header = {
      { "Ship", tostring(row.name) .. " (" .. C.sid .. ")" }, { "Role at start", tostring(row.role) },
      { "Started", os.date("%Y-%m-%d %H:%M:%S") }, { "Unwired hooks", join(C.unwired) },
      { "Verify on first live run", ASSUMED }, { "invxfer", invstate },
    }
    C.steps = steps
    env.report = function(d) C.write_report(d) end   -- engine REPORT: finished report
    C.engine = SE.new(env, steps, {
      timeout = 30, restore_timeout = 30, restore_retries = 3, header = header,
      ship = C.sid, report_path = C.report, block_ids = BLOCK_IDS, resume = resume, resume_save = resume_save, resume_clear = resume_clear,
      preflight = function(ctx) return C.preflight(ctx) end,
      confirm = function() if C.confirmed then return true end end,
      snapshot = function() return { row = row_of(C.sid) } end,
      alive = function() return C.alive() end,
      final = function() return { row = row_of(C.sid) } end,
      touch = function(p) C.remember(p) end,   -- original bytes kept at the first touch, even when the product writes the file
      diff = function(snap, fin)
        local a, b, out, bad = snap and snap.row, fin and fin.row, {}, false
        -- files: byte for byte against the originals; a leftover is rewritten and reported
        local paths = {}
        for p in pairs(C.orig) do paths[#paths + 1] = p end
        table.sort(paths)
        for _, p in ipairs(paths) do
          local old, cur = C.orig[p].old, read(p)
          if cur ~= old then
            bad = true
            local fixed = write(p, old) and read(p) == old
            out[#out + 1] = "file differed: " .. p .. " (" .. (cur and #cur or "absent") .. " bytes, expected " .. (old and #old or "absent")
              .. "), " .. (fixed and "rewritten from the snapshot" or "REWRITE FAILED")
          end
        end
        if not b then out[#out + 1] = "ship gone at the end"; return out, bad end
        if a and a.role ~= b.role then out[#out + 1] = "role: " .. tostring(a.role) .. " -> " .. tostring(b.role) end
        if a and a.name ~= b.name then out[#out + 1] = "name: " .. tostring(a.name) .. " -> " .. tostring(b.name) end
        return out, bad
      end,
    })
    local body = C.confirm_text(C.engine.steps, row)
    if resume then
      body = "Resume from " .. resume.step .. " (block start " .. resume.block .. "): earlier steps are not re-run. "
        .. "Restore target = state at resume start, not the original start.\n" .. body
    end
    return { ok = true, title = (resume and ("Resume self-test from " .. resume.step .. " on ") or "Run self-test on ") .. tostring(row.name) .. " (" .. C.sid .. ")",
      body = body, unwired = C.unwired, steps = #C.engine.steps }
  end

  function C.write_report(d)
    local fh = io.open(C.report, "w")
    if not fh then C.report_err = C.report; return false end   -- shown in status().progress
    SR.write(function(l) fh:write(l, "\n") end, d)
    fh:close()
    C.report_err = nil
    return true
  end

  function C.confirm()
    local e = C.engine
    if not e or e:state() ~= "CONFIRM" then return false, "nothing waiting for confirm" end
    C.confirmed, C.snap_on = true, true
    write(DATA .. SNAP, "RUN|" .. C.sid .. "\n")   -- snapshot file: Restore now works from here on
    return true
  end

  function C.cancel()
    local e = C.engine
    if not e then return false, "nothing to cancel" end
    local st = e:state()
    if st ~= "IDLE" and st ~= "PREFLIGHT" and st ~= "CONFIRM" then return false, "running: use stop()" end
    C.engine, C.cancelled = nil, true   -- nothing was changed yet
    return true
  end

  function C.stop()
    if not C.running() then return false end
    C.engine:stop()
    return true
  end

  -- Restore now: replays the snapshot file (originals of every written file), only when no run is active
  function C.restore_now()
    if C.running() then return false, "a run is active: use stop()" end
    local txt = read(DATA .. SNAP)
    if not txt then return false, "no snapshot" end
    local bad, n = {}, 0
    for line in txt:gmatch("[^\n]+") do
      local path, h = line:match("^F|([^|]*)|(.*)$")
      if path then
        n = n + 1
        local old = (h ~= "-") and unhex(h) or nil
        if not write(path, old) then bad[#bad + 1] = path end
      end
    end
    if #bad > 0 then return false, "could not restore: " .. table.concat(bad, ", ") end
    write(DATA .. SNAP, nil)
    C.snap_on = false
    return true, n .. " file(s) restored"
  end

  function C.finish()
    local e = C.engine
    C.snap_on = false
    if e.restore_ok then write(DATA .. SNAP, nil) end   -- failed restore keeps the snapshot: Restore now
  end

  -- called from the always-on game-thread timer (fleet_ui M.init), window open or not
  function C.tick()
    inv_pump()
    local e = C.engine
    if not e or e:state() == "DONE" then return end
    e:tick(os.clock())
    if #e.results ~= C.nres then
      C.nres = #e.results
      if e:state() ~= "DONE" then C.write_report(e:data(false)) end   -- per step, INCOMPLETE marker
    end
    if e:state() == "DONE" then C.finish() end
  end

  function C.status()
    local e, st, progress, summary = C.engine, "idle", "", ""
    if C.cancelled then st = "cancelled" end
    if e then
      st = STATE[e:state()] or e:state()
      if e.cur then progress = "step " .. e.cur.id .. ": " .. e.cur.name end
      if e:state() == "DONE" then
        progress = "finished"
        if not e.restore_ok then st = "restore failed" end
      end
      if e.reason then   -- refusal/abort reason stays visible while restoring and after
        progress = (e:state() == "DONE" and "finished: " or "") .. e.reason .. ": " .. (e.abort_detail or "")
      end
      local c = { PASS = 0, FAIL = 0, SKIP = 0, ABORT = 0 }
      for _, r in ipairs(e.results) do c[r.result] = (c[r.result] or 0) + 1 end
      summary = string.format("PASS %d FAIL %d SKIP %d ABORT %d", c.PASS, c.FAIL, c.SKIP, c.ABORT)
      if e.ship_lost then summary = summary .. " | SHIP DESTROYED (not restored)" end
      if e.restore_ok and #SE.mismatches(e.ctx.moved) > 0 then summary = summary .. " | restore incomplete" end
    end
    if C.report_err then
      local m = "report write failed: " .. C.report_err
      progress = progress ~= "" and (progress .. " | " .. m) or m
    end
    local unfinished = C.unfinished()
    return { state = st, progress = progress, summary = summary, report = C.report, unwired = C.unwired,
      unfinished = unfinished, restore_now = unfinished and not C.running() or false }
  end

  return C
end

return M
