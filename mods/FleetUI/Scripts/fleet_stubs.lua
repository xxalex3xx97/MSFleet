-- FleetUI fleet stubs: UI-only placeholders. Every command is a no-op that logs one line.
-- Real fleet logic comes later; keep the names/signatures stable for the window code.

local fleet = {}
local TAG = "[FleetUI] "

fleet.FLEET_DEMO = false

fleet.ROLES = {
  { name = "Mine",   key = "mine",   colour = "#42DA41" },
  { name = "Haul",   key = "haul",   colour = "#66CCDD" },
  { name = "Attack", key = "attack", colour = "#E24B4B" },
  { name = "Defend", key = "defend", colour = "#4B8FE2" },
  { name = "Clean",  key = "clean",  colour = "#C9A227" },
  { name = "Escort", key = "escort", colour = "#B07CE8" },
  { name = "None",   key = "none",   colour = "#999999" },
}

-- shallow table dump, nil -> "nil", never errors
local function fmt(v)
  if v == nil then return "nil" end
  if type(v) ~= "table" then return tostring(v) end
  local parts = {}
  for k, x in pairs(v) do
    parts[#parts + 1] = tostring(k) .. "=" .. (type(x) == "table" and "{...}" or tostring(x))
  end
  return "{" .. table.concat(parts, ",") .. "}"
end

local function stub(name, ...)
  local args = table.pack(...)
  local ok, s = pcall(function()
    local t = { "FLEET STUB", name }
    for i = 1, args.n do t[#t + 1] = fmt(args[i]) end
    return table.concat(t, " ")
  end)
  print(TAG .. (ok and s or ("FLEET STUB " .. tostring(name) .. " <log error>")) .. "\n")
end

-- engine data dir + command channel
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])")
local DATA = SRC and (SRC .. "../../MSFleet/dlls/") or "ue4ss/Mods/MSFleet/dlls/"
local LOGS = SRC and (SRC .. "../../MSFleet/logs/") or "ue4ss/Mods/MSFleet/logs/"
local seq = 0
local RJ = dofile(SRC .. "rows_json.lua")

-- state file <name>: <name>.json rows (string columns named by cols) or the legacy <name>.txt (pipe lines, imported once by rows_json.load_state).
-- Returns field arrays in cols order, same shape as rdlines.
local function state_lines(name, cols)
  local J = dofile(SRC .. "rows_json.lua")
  local rows = J.load_state(DATA, name, function(text)
    local o = {}
    for line in (text .. "\n"):gmatch("([^\n]*)\n") do
      line = line:gsub("\r$", "")
      if line ~= "" then
        local r, i = {}, 0
        for f in (line .. "|"):gmatch("([^|]*)|") do i = i + 1; if cols[i] then r[cols[i]] = f end end
        o[#o + 1] = r
      end
    end
    return o
  end)
  local out = {}
  for i, r in ipairs(rows) do
    local p = {}
    for k, c in ipairs(cols) do p[k] = r[c] end
    out[i] = p
  end
  return out
end

-- CONFIG CHOKE POINT (userConfig.json): uc_store.lua maps a legacy config file name (FleetRoles.txt, FleetHaulRoute_3.txt ...) to its section.
-- read_cfg_text(name) / write_cfg_text(name, text) are the only way Lua reads/writes those names (rdlines, atomic_write and the raw readers below go through them): no legacy file is touched.
local UCS = dofile(SRC .. "uc_store.lua")
local read_cfg_text, write_cfg_text = UCS.read_text, UCS.write_text
fleet.read_cfg_text, fleet.write_cfg_text, fleet.cfg_section = read_cfg_text, write_cfg_text, UCS.section_of

local function rdlines(name, dir)
  if not dir and UCS.section_of(name) then   -- config name: pipe rows of the section text (same shape as RJ.read_lines)
    local rows = {}
    for line in (read_cfg_text(name) .. "\n"):gmatch("([^\n]*)\n") do
      line = line:gsub("\r$", "")
      if line ~= "" then
        local r = {}
        for f in (line .. "|"):gmatch("([^|]*)|") do r[#r + 1] = f end
        rows[#rows + 1] = r
      end
    end
    return rows
  end
  return RJ.read_lines((dir or DATA) .. name)
end

local function send(cmd, id)
  local base = os.time() * 1000
  seq = (base > seq) and base or (seq + 1)
  local fh, err = io.open(DATA .. "MiningCmd.txt", "w")
  if not fh then print(TAG .. "MiningCmd.txt open failed: " .. tostring(err) .. "\n"); return end
  fh:write(seq .. "|" .. tostring(id) .. "|" .. cmd .. "\n")
  fh:close()
end

local function idlist(ids)
  if type(ids) == "table" then return ids end
  return ids ~= nil and { ids } or {}
end

-- ONE engine command per id (the engine does the whole sequence), 400 ms apart. MiningCmd.txt holds one line, so a shared
-- queue clock keeps two calls in the same tick from overwriting each other: a new batch starts after the previous one.
local free_at = 0   -- ms (os.clock) when the channel is free again
-- the ONE paced writer: send_all and the self-test engine (fleet.send_paced) both come through here
local function paced(cmd, id)
  local now = os.clock() * 1000
  local at = (free_at > now) and free_at or now
  local d = math.floor(at - now)
  free_at = at + 400
  if d <= 0 then send(cmd, id) else ExecuteWithDelay(d, function() pcall(send, cmd, id) end) end
end
local function send_all(cmds, ids)
  for _, id in ipairs(idlist(ids)) do
    for _, c in ipairs(cmds) do paced(c, id) end
  end
end
fleet.send_paced = paced
function fleet.paced_idle() return free_at <= os.clock() * 1000 end   -- true once every queued paced command has been sent (self-test E2 drains it)

-- Mine apply: run a mine_cfg.start_plan (ship_enable ... write settings ... mine_start), each step at its delay (ms)
function fleet.mine_apply(plan, write)
  for _, e in ipairs(plan) do
    local function run()
      if e.kind == "write" then pcall(write) else pcall(send, e.kind == "enable" and "ship_enable" or "mine_start", e.id) end
    end
    if e.at == 0 then run() else ExecuteWithDelay(e.at, run) end
  end
end

function fleet.set_role(ids, role)
  if role == "Mine" or role == "Clean" then send_all({ "ship_enable" }, ids)
  else send_all({ "ship_disable" }, ids) end   -- every other role leaves engine Mine (engine ignores ships that never mined); Clean keeps the engine ship enabled (its sweep runs in the engine); Haul/Defend/Attack/Escort live in FleetRoles.txt / FleetEscort.txt
end
function fleet.recall(ids) send_all({ "do:recall" }, ids) end
local ROLE_STOP = { Escort = true, Attack = true, Defend = true, Haul = true, Clean = true }   -- role ships (plus anything in FleetEscort.txt) are stopped/started by role, not by mining
function fleet.hold(ids)   -- Stop: role ships stop_all (halts their role), Mine/None ships mine_stop
  local roles, esc = fleet.roles_load(), fleet.escort_load()
  local other, mine = {}, {}
  for _, id in ipairs(idlist(ids)) do
    if ROLE_STOP[roles[tostring(id)]] or esc[tostring(id)] then other[#other + 1] = id else mine[#mine + 1] = id end
  end
  if #mine > 0 then send_all({ "mine_stop" }, mine) end
  if #other > 0 then send_all({ "stop_all" }, other) end
end
-- Start: Clean ships start the sweep; Escort/Attack/Defend/Haul/escort-file ships resume their role (escort_on un-pauses); Mine/None ships mine_start
function fleet.start(ids)
  local roles, esc = fleet.roles_load(), fleet.escort_load()
  local mine, resume, clean = {}, {}, {}
  for _, id in ipairs(idlist(ids)) do
    local r = roles[tostring(id)]
    if r == "Clean" then clean[#clean + 1] = id
    elseif ROLE_STOP[r] or esc[tostring(id)] then resume[#resume + 1] = id
    else mine[#mine + 1] = id end
  end
  if #mine > 0 then send_all({ "do:mine_start" }, mine) end
  if #clean > 0 then fleet.clean_go(clean) end
  if #resume > 0 then fleet.escort_set(resume) end
end
-- roles not built yet: logged no-ops
function fleet.escort_add(...) stub("escort_add", ...) end
function fleet.escort_remove(...) stub("escort_remove", ...) end
function fleet.haul_set(...) stub("haul_set", ...) end
function fleet.escort_set(ids) send_all({ "escort_on" }, ids) end   -- engine re-reads FleetEscort.txt; this only un-pauses ships after an emergency stop
function fleet.dock(ids) send_all({ "do:dock_auto" }, ids) end
function fleet.undock(ids) send_all({ "do:undock" }, ids) end
function fleet.refuel(ids) send_all({ "do:dock_refuel" }, ids) end
-- same engine actions as the Mining window (one command per ship; the engine does stop_all + the rest)
function fleet.dock_auto(ids) send_all({ "do:dock_auto" }, ids) end
function fleet.dock_to(ids, dock_id) send_all({ "do:dock_to:" .. tostring(dock_id) }, ids) end
function fleet.dock_mining(ids) send_all({ "do:dock_mining" }, ids) end   -- Unload
function fleet.unload(ids) send_all({ "do:dock_mining" }, ids) end
function fleet.park(ids) send_all({ "do:park" }, ids) end
function fleet.collect(ids) send_all({ "collect_ore" }, ids) end
function fleet.clean_go(ids) send_all({ "clean_on" }, ids) end   -- engine clean_cmd: area from FleetClean.txt
function fleet.select_ship(...) stub("select_ship", ...) end
function fleet.unselect_all(...) stub("unselect_all", ...) end
function fleet.emergency_stop(ids) send_all({ "stop_all" }, ids) end

-- ChunkStats.txt (engine, 1 Hz when changed): "chunks|owners|ships" -> { chunks, owners, ships } ("-" = MSCore too old). nil when the file is missing.
function fleet.chunk_stats()
  local out
  pcall(function() local r = rdlines("ChunkStats.txt")[1]; if r then out = r end end)
  return out
end
-- Combat page "Refresh chunks": engine releases every chunk hold and re-sets them on its next ticks (chunkhold:refresh, mb_devcmd.hpp)
function fleet.chunk_refresh() send_all({ "chunkhold:refresh" }, { 0 }) end
function fleet.toggle_group(...) stub("toggle_group", ...) end
function fleet.pick_role(...) stub("pick_role", ...) end

-- ship Details panel: id 0 = off. Engine keeps the id and rewrites FleetShipDetail.txt about once a second (never re-sent: MiningCmd.txt holds one line)
function fleet.ship_detail(id) send_all({ "ship_detail" }, { id or 0 }) end

-- FleetShipDetail.txt: line 1 id|speed|energy_pct|hull|hullmax|shield|shieldmax|cargo_used|cargo_cap|lowpower|invsize (-1 = unknown), then name|amount|key per cargo item
function fleet.detail()
  local okr, rows = pcall(rdlines, "FleetShipDetail.txt")
  local row = okr and rows[1]
  if not row then return nil end
  local function v(i) local x = tonumber(row[i]); return (x and x >= 0) and x or nil end
  local d = { id = tostring(row[1]), speed = v(2), energy = v(3), hull = v(4), hullmax = v(5), shield = v(6), shieldmax = v(7),
    used = v(8), cap = v(9), lowpower = (row[10] == "1"), invsize = v(11), items = {} }
  for i = 2, #rows do
    local it = rows[i]
    d.items[#d.items + 1] = { name = it[1] or "", amount = tonumber(it[2]) or 0, key = it[3] }
  end
  return d
end

-- last n MiningLog.txt lines of one ship ("id|hh:mm:ss|text", oldest first in the file), newest first, as "hh:mm:ss text"
function fleet.log(id, n)
  local out = {}
  pcall(function()
    local rows, sid = rdlines("MiningLog.txt", LOGS), tostring(id)
    for i = #rows, 1, -1 do
      local q = rows[i]
      if #out >= n then break end
      if q[1] == sid then out[#out + 1] = (q[2] or "") .. " " .. table.concat(q, "|", 3) end
    end
  end)
  return out
end

-- docks state (engine mb_docks.hpp, json rows id|dock_name|objname|class|display|station id|station name|kind|stale; legacy docks.txt imported once by state_lines). Cols 6-9 optional; stale 1 = kept from memory, its station is not loaded.
function fleet.docks()
  local out = {}
  pcall(function()
    local function trim(x) return (x or ""):match("^%s*(.-)%s*$") end
    local fh = io.open(DATA .. "docks.json", "rb") or io.open(DATA .. "docks.txt", "rb")
    if not fh then return end   -- existence gate: an empty json file (no rows) still counts as known
    fh:close()
    for _, p in ipairs(state_lines("docks", { "id", "name", "obj", "class", "display", "sid", "sname", "kind", "stale" })) do
      local cls = p[4] or ""
      if p[1] and p[1] ~= "" and cls:find("Dock", 1, true) and not cls:find("Abandoned", 1, true) and not cls:find("NPC", 1, true) and not cls:find("ShipBlockDock", 1, true) then
        local name = trim(p[2]); if name == "" then name = trim(p[5]) end; if name == "" then name = trim(p[3]) end
        local sid, sname = trim(p[6]), trim(p[7])   -- optional columns 6/7: station id, station name
        if sid == "" or sid == "-1" then sid, sname = nil, nil elseif sname == "" then sname = "Station " .. sid end
        out[#out + 1] = { id = trim(p[1]), text = name .. " (" .. trim(p[1]) .. ")", sid = sid, station = sname, kind = tonumber(trim(p[8] or "")) or -1, stale = trim(p[9] or "") == "1" }
      end
    end
    table.sort(out, function(a, b) return a.text:lower() < b.text:lower() end)
  end)
  return out
end

-- stations.txt (engine mb_docks.hpp): id|name|live_dock_count|stale(0/1)|player(-1/0/1). Name empty -> 'Station <id>'. Missing file = {}.
function fleet.station_list()
  local out = {}
  pcall(function()
    local function trim(x) return (x or ""):match("^%s*(.-)%s*$") end
    for _, p in ipairs(state_lines("stations", { "id", "name", "docks", "stale", "player" })) do
      local id = trim(p[1])
      if id:match("^%d+$") then
        local name = trim(p[2]); if name == "" then name = "Station " .. id end
        out[#out + 1] = { id = id, name = name, docks = tonumber(trim(p[3])) or 0, stale = trim(p[4]) == "1", player = tonumber(trim(p[5])) or -1 }
      end
    end
  end)
  return out
end

-- Station picker list: a station is listed when player == 1, or it has a dock row, or (player unknown and it has docks).
-- NPC / abandoned stations (player 0 without a dock row) never appear. Dock rows win for the dock count (0 allowed); stale = ' (far)'.
function fleet.dock_stations()
  local cnt, st, out = {}, {}, {}
  for _, d in ipairs(fleet.docks()) do
    if d.sid then
      cnt[d.sid] = (cnt[d.sid] or 0) + 1
      if not st[d.sid] then st[d.sid] = { id = d.sid, name = d.station, docks = 0, stale = d.stale, player = -1 } end
    end
  end
  for _, s in ipairs(fleet.station_list()) do
    st[s.id] = { id = s.id, name = s.name, docks = s.docks, stale = s.stale, player = s.player }
  end
  for id, s in pairs(st) do
    if s.player == 1 or cnt[id] or (s.player == -1 and s.docks > 0) then
      out[#out + 1] = { id = id, name = s.name .. (s.stale and " (far)" or ""), docks = cnt[id] or 0, stale = s.stale, player = s.player }
    end
  end
  table.sort(out, function(a, b) local x, y = a.name:lower(), b.name:lower(); if x ~= y then return x < y end; return tonumber(a.id) < tonumber(b.id) end)
  return out
end

-- StationAnchors.txt: "id|name|ndocks|extent_m|sys,ch0,ch1,ch2|docklist|sector" -> { { id, name, docks (count), extent, at = {sys,ch0,ch1,ch2} | nil, dock_ids = {ints}, sector = int | nil } }, by name then id. Rows with a non-digit id are skipped. docklist (col 6, comma dock ids) optional; sector (col 7) optional, 0/missing = nil.
function fleet.stations()
  local out = {}
  pcall(function()
    local function trim(x) return (x or ""):match("^%s*(.-)%s*$") end
    for _, p in ipairs(state_lines("StationAnchors", { "id", "name", "ndocks", "extent", "at", "docks", "sector" })) do
      local id = trim(p[1])
      if id:match("^%d+$") then
        local at, v = nil, {}
        for x in (trim(p[5]) .. ","):gmatch("([^,]*),") do v[#v + 1] = tonumber(trim(x)) end
        if #v == 4 and v[1] and v[2] and v[3] and v[4] then at = { v[1], v[2], v[3], v[4] } end
        local dock_ids = {}
        for x in (trim(p[6]) .. ","):gmatch("([^,]*),") do local n = tonumber(trim(x)); if n then dock_ids[#dock_ids + 1] = math.floor(n) end end
        local sector = tonumber(trim(p[7])); if sector == 0 then sector = nil end
        out[#out + 1] = { id = id, name = trim(p[2]), docks = tonumber(trim(p[3])), extent = tonumber(trim(p[4])), at = at, dock_ids = dock_ids, sector = sector }
      end
    end
    table.sort(out, function(a, b)
      local x, y = a.name:lower(), b.name:lower()
      if x ~= y then return x < y end
      return tonumber(a.id) < tonumber(b.id)
    end)
  end)
  return out
end

-- DockTags.txt (engine mb_docktags.hpp): "<dock id>|<ore keys comma>|<misc 0/1>|<autofilter 0/1>|<park 0/1>|<refuel 0/1>|<fuel mask>".
-- column 7 (fuel mask) is routing only in the engine; not read here. Returns tag key (ore ini key | "misc" | "park" | "refuel") -> dock ids tagged in their NAME.
function fleet.dock_tags()
  local by = {}
  pcall(function()
    local function trim(x) return (x or ""):match("^%s*(.-)%s*$") end
    local function put(k, id) by[k] = by[k] or {}; by[k][#by[k] + 1] = id end
    for _, p in ipairs(state_lines("DockTags", { "id", "ores", "misc", "autof", "park", "refuel", "fuel" })) do
      local id = trim(p[1])
      if id ~= "" then
        if trim(p[5]) == "1" then put("park", id) end
        if trim(p[6]) == "1" then put("refuel", id) end
        if trim(p[3]) == "1" then put("misc", id)
        else for k in (p[2] or ""):gmatch("[^,]+") do put(trim(k), id) end end
      end
    end
  end)
  return by
end

-- PoolReal.txt (engine): "ore|dock|sum_rate|nships|learned" -> "ore:dock" -> { rate = n, ships = n }
function fleet.pool_real()
  local out = {}
  pcall(function()
    local function trim(x) return (x or ""):match("^%s*(.-)%s*$") end
    for _, p in ipairs(rdlines("PoolReal.txt")) do
      local ore, dock = trim(p[1]), trim(p[2])
      if ore ~= "" and dock ~= "" then out[ore .. ":" .. dock] = { rate = tonumber(trim(p[3])) or 0, ships = tonumber(trim(p[4])) or 0, learned = tonumber(trim(p[5])) or 0 } end
    end
  end)
  return out
end

-- PoolShips.txt (engine): "sid|ore|dock|mean|n|last|secs" -> sid -> list of { ore, dock, rate, n, secs }
function fleet.pool_ships()
  local out = {}
  pcall(function()
    for _, r in ipairs(rdlines("PoolShips.txt")) do
      local sid = r[1]
      if sid and sid ~= "" then
        out[sid] = out[sid] or {}
        out[sid][#out[sid] + 1] = { ore = r[2], dock = r[3], rate = tonumber(r[4]) or 0, n = tonumber(r[5]) or 0, secs = tonumber(r[7]) or 0 }
      end
    end
  end)
  return out
end

-- ShipFuel.txt (engine): "id|hydrogen+deuterium items|warp items" (-1 = unknown) -> id -> { fuel, warp } (nil = unknown)
function fleet.ship_fuel()
  local out = {}
  pcall(function()
    for _, r in ipairs(rdlines("ShipFuel.txt")) do
      local f, w = tonumber(r[2]), tonumber(r[3])
      out[r[1]] = { fuel = (f and f >= 0) and f or nil, warp = (w and w >= 0) and w or nil }
    end
  end)
  return out
end

-- FleetPoolPins.txt (written by pins_save): "sid|orekey|once(0/1)|seq" -> sid -> { ore, once, seq }; 3-field rows read as seq 0
-- sid as stored: integer-valued text -> integer (json number); any other text is kept as the string key (old behaviour)
local function pins_sid(s)
  local n = tonumber(s)
  local i = n and math.tointeger(n)
  if i and tostring(i) == s then return i end
  return s
end
function fleet.pins_load()
  local out = {}
  pcall(function()
    local rows = UCS.get().section("poolPins")   -- R section: array of { sid, ore, once, seq } (the importer converts the legacy FleetPoolPins file)
    for _, r in ipairs(type(rows) == "table" and rows or {}) do
      if (type(r.sid) == "number" or type(r.sid) == "string") and type(r.ore) == "string" and r.ore ~= "" then out[type(r.sid) == "number" and string.format("%d", r.sid) or r.sid] = { ore = r.ore, once = r.once == true, seq = tonumber(r.seq) or 0 } end
    end
  end)
  return out
end

-- DockBusy.txt (engine): "<dock id>|<occupant ship id>" -> dock id -> occupant id (truthy; true when no occupant)
function fleet.dock_busy()
  local busy = {}
  pcall(function()
    for _, p in ipairs(rdlines("DockBusy.txt")) do
      local id = (p[1] or ""):match("^%s*(.-)%s*$")
      local occ = (p[2] or ""):match("^%s*(.-)%s*$")
      if id ~= "" then busy[id] = occ ~= "" and occ or true end
    end
  end)
  return busy
end

-- Fleets = the game's fleets via MSCore's standalone mscore_fleets.lua (FleetUI runs in its own Lua state, so MSCore.fleets
-- is not visible here). Same package.path trick as fleet_win.lua. Missing module -> list {}, caps false, one STEP line.
local FL = dofile(SRC .. "fleets.lua")
local MSF
do
  package.path = (SRC:gsub("\\", "/")) .. "../../MSCore/Scripts/?.lua;" .. package.path
  local ok, m = pcall(require, "mscore_fleets")
  if ok and type(m) == "table" and type(m.list) == "function" then MSF = m
  else print(TAG .. "STEP MSCore fleets API missing: game fleets off\n") end
end

function fleet.fleets_list(force)   -- force = bypass MSCore's cache (re-read right after a write)
  local out = {}
  pcall(function()
    local raw = MSF and MSF.list(force)
    if type(raw) ~= "table" then return end
    local conv = {}
    for _, t in ipairs(raw) do
      if type(t) == "table" and t.id ~= nil then
        local ships = {}
        for _, s in ipairs(type(t.ships) == "table" and t.ships or {}) do ships[#ships + 1] = tostring(s) end
        conv[#conv + 1] = { id = tostring(t.id), name = t.name, ships = ships }
      end
    end
    out = FL.parse(conv)
  end)
  return out
end

function fleet.fleets_caps()
  local r, w = false, false
  pcall(function()
    r = MSF ~= nil and MSF.caps() == "ok"
    w = MSF ~= nil and MSF.write_caps ~= nil and MSF.write_caps() == "ok"
  end)
  return FL.caps({ read = r, write = w })
end

function fleet.fleet_of_ship(id)
  local r = {}
  pcall(function() local x = MSF and MSF.of_ship(tonumber(id) or id); if type(x) == "table" then r = x end end)
  return r
end

-- Game's own fleet UI via MSCore WBP (button handlers already run in the game thread). Return false,why, never throw.
local okW, WBP = pcall(require, "mscore_wbp")
if not okW then WBP = nil end
local function wcall(fn, ...)
  if not (WBP and type(WBP[fn]) == "function") then return false, "MSCore too old" end
  local ok, r, e = pcall(WBP[fn], ...)
  if not ok then return false, tostring(r) end
  if r == false then return false, e end
  return true
end
function fleet.fleet_open_window() return wcall("open_fleets_window") end
function fleet.fleet_open_assign(shipId) return wcall("open_fleet_assign", tonumber(shipId)) end
-- MSCore fleets probe arm (FleetTagInput capture). true only when the MSCore build has capture and it returned true.
function fleet.fleet_capture(on)
  local ok, r = pcall(function() return MSF and type(MSF.capture) == "function" and MSF.capture(on) end)
  return ok and r == true
end
-- real unassign, only when MSCore has one AND write caps are ok; false = caller uses the game's assign popup (interim)
function fleet.fleet_remove_ship(shipId, fleetId)
  local ok, r = pcall(function()
    if not (MSF and type(MSF.unassign) == "function" and type(MSF.write_caps) == "function" and MSF.write_caps() == "ok") then return false end
    return MSF.unassign(tonumber(fleetId) or fleetId, tonumber(shipId) or shipId) == true
  end)
  return ok and r == true
end
function fleet.fleet_assign_caps()
  if WBP and WBP.fleet_assign_caps then
    local ok, c = pcall(WBP.fleet_assign_caps)
    return ok and c or "off:error"
  end
  return "off:missing"
end

-- atomic text write into the DATA dir (tmp file then swap). Failure = STEP line, returns false
local function atomic_write(name, text)
  if UCS.section_of(name) then   -- config name: into the store (false = not ready / read-only / write failed)
    local okc = write_cfg_text(name, text)
    if not okc then print(TAG .. "STEP " .. name .. " save failed: userConfig.json not writable\n") end
    return okc
  end
  local ok, e = pcall(function()
    local path = DATA .. name
    local fh = assert(io.open(path .. ".tmp", "w"))
    fh:write(text); fh:close()
    local swapped = pcall(function() os.remove(path); assert(os.rename(path .. ".tmp", path)) end)
    if not swapped then
      local f2 = assert(io.open(path, "w"))
      f2:write(text); f2:close()
      pcall(os.remove, path .. ".tmp")
    end
  end)
  if not ok then print(TAG .. "STEP " .. name .. " save failed: " .. tostring(e) .. "\n") end
  return ok
end

-- FleetPoolPins.txt: map sid -> { ore, once, seq } -> "sid|ore|0/1|seq" rows, sid ascending (seq kept as is; engine switches when it changes)
function fleet.pins_save(map)
  local ids = {}
  for sid in pairs(map) do ids[#ids + 1] = tostring(sid) end
  table.sort(ids, function(a, b) local na, nb = tonumber(a), tonumber(b); if na and nb then return na < nb end; return a < b end)
  local rows = {}
  for _, sid in ipairs(ids) do
    local p = map[sid] or map[tonumber(sid)]
    rows[#rows + 1] = { sid = pins_sid(sid), ore = p.ore, once = p.once == true, seq = p.seq or 0 }
  end
  return UCS.get().set_section("poolPins", UCS.json().array(rows), "world")
end

-- route file per convoy: rid nil/0 = FleetHaulRoute.txt (legacy), else FleetHaulRoute_<rid>.txt
local function haul_file(rid)
  rid = tonumber(rid)
  if not rid or rid == 0 then return "FleetHaulRoute.txt" end
  return string.format("FleetHaulRoute_%d.txt", rid)
end

-- FleetHaulRoute.txt (haul_route.lua): one 'P|<repeat 1/0>' line + one 'S|...' line per step. Returns steps, repeat
function fleet.haul_route_load(rid)
  local steps, rep = {}, false
  pcall(function()
    local HR = dofile(SRC .. "haul_route.lua")
    steps, rep = HR.load_text(read_cfg_text(haul_file(rid)))
  end)
  return steps, rep
end

function fleet.haul_route_save(steps, rep, rid)
  local ok, e = pcall(function()
    local HR = dofile(SRC .. "haul_route.lua")
    return atomic_write(haul_file(rid), HR.save_text(steps, rep))
  end)
  if not ok then print(TAG .. "STEP FleetHaulRoute.txt save failed: " .. tostring(e) .. "\n") end
  return ok and e ~= false
end

-- FleetHaulGroups.txt (engine haul side): one "rid|spacing|rep 1/0|id,id" line per Haul group, leader = first id.
-- rep = repeat flag of that convoy's route file (the group has no rep setting)
function fleet.haul_groups_save(groups)
  local lines = {}
  for _, g in ipairs(groups or {}) do
    if g.role == "Haul" then
      local _, rep = fleet.haul_route_load(g.set.rid)
      local ids = {}
      for _, id in ipairs(g.ids) do ids[#ids + 1] = tostring(id) end
      lines[#lines + 1] = string.format("%s|%s|%d|%s", tostring(g.set.rid), tostring(g.set.sp), rep and 1 or 0, table.concat(ids, ","))
    end
  end
  local ok, e = pcall(function() return atomic_write("FleetHaulGroups.txt", table.concat(lines, "\n") .. (#lines > 0 and "\n" or "")) end)
  return ok and e ~= false
end

-- HaulState.txt (engine): rid|leg i/n|dock|leader id|text. Returns map keyed by rid as a string -> text
function fleet.haul_state()
  local map = {}
  for _, r in ipairs(rdlines("HaulState.txt")) do map[r[1]] = r[5] or "" end
  return map
end

-- Sectors state (engine, json rows; legacy Sectors.txt imported once): see sectors.lua. {} on any failure
function fleet.sectors()
  local out = {}
  pcall(function() out = dofile(SRC .. "sectors.lua").parse(state_lines("Sectors", { "id", "name", "ores", "ids", "at", "rocks" })) end)
  return out
end

-- ore item key of a mining ship (MiningStatusX col 9), nil when unknown or "-"
function fleet.mine_ore(id)
  local ore
  pcall(function()
    for _, r in ipairs(rdlines("MiningStatusX.txt")) do
      if r[1] == tostring(id) then if r[9] and r[9] ~= "-" and r[9] ~= "" then ore = r[9] end break end
    end
  end)
  return ore
end

-- self-test hooks (S5a2): LIVE names (memory only); state JSON on disk (missing file = absent, not a failure)
local SELFTEST_STATE = { "FleetPoolPins", "MiningPinned", "docks" }
function fleet.live_names() return RJ.LIVE_NAMES end
function fleet.live_cycle_names() return RJ.LIVE_CYCLE_NAMES end
function fleet.state_names() return SELFTEST_STATE end
function fleet.state_check(n)
  if n == "FleetPoolPins" then local r = UCS.get().section("poolPins"); return true, type(r) == "table" and #r or 0 end   -- pins live in userConfig.json now
  local fh = io.open(DATA .. n .. ".json", "rb")
  if not fh then return true, 0 end
  local text = fh:read("*a") or ""
  fh:close()
  local ok, rows = pcall(RJ.decode, text)
  if not ok or type(rows) ~= "table" then return false end
  return true, #rows
end

-- SectorDanger.txt (engine): id|name|count|level|age_s. Sorted rows (danger_cfg.lua); {} on any failure
function fleet.sector_danger()
  local out = {}
  pcall(function() out = dofile(SRC .. "danger_cfg.lua").rows(rdlines("SectorDanger.txt")) end)
  return out
end

-- Manual sector scan (sscan_cfg.lua): request file SectorScanReq.txt; true = written
local last_scan_seq = 0
function fleet.sector_scan(id)
  local ok, seq, wrote = pcall(function() return dofile(SRC .. "sscan_cfg.lua").write_req(id, last_scan_seq) end)
  if not ok then return false end
  last_scan_seq = seq
  return wrote and true or false
end

-- SectorScan.txt (engine): state table {state,sector,seq,msg}; idle table on any failure
function fleet.sector_scan_state()
  local out = { state = "idle", sector = "", seq = 0, msg = "" }
  pcall(function()
    local C = dofile(SRC .. "sscan_cfg.lua")
    local s = RJ.read_file(C.STATE_FILE)
    if not s then return end
    out = C.parse_state(s)
  end)
  return out
end

-- Clutter state (engine mb_belt.hpp, json rows id|count|at per sector; legacy Clutter.txt imported once). A row id "!off" or no file = unknown. Returns { rows = {...}, known = bool }
function fleet.clutter()
  local out = { rows = {}, known = false }
  pcall(function()
    if not (RJ.read_file(DATA .. "Clutter.json") or RJ.read_file(DATA .. "Clutter.txt")) then return end   -- existence gate: an empty json file (no rows) still counts as known
    local rows = state_lines("Clutter", { "id", "count", "at" })
    if rows[1] and rows[1][1] == "!off" then return end
    out = { rows = dofile(SRC .. "sectors.lua").clutter_parse(rows), known = true }
  end)
  return out
end

-- MiningPinned: json row {id} (C++ writes it). Legacy MiningPinned.txt: first field = pinned sector id, imported once. 0 = none
function fleet.pinned()
  local n = 0
  pcall(function()
    local J = dofile(SRC .. "rows_json.lua")
    local rows = J.load_state(DATA, "MiningPinned", function(text)
      local line = text:match("[^\r\n]+") or ""
      return { { id = tonumber(line:match("^([^|]*)")) or 0 } }
    end)
    n = tonumber(rows[1] and rows[1].id) or 0
  end)
  return n
end

-- ship chunk from MiningStatusX.txt column 10 'sys,x,y,z' -> {sys,x,y,z} | nil
function fleet.ship_chunk(id)
  local at
  pcall(function()   -- ShipChunk.txt (every fleet ship, written by the Fleet mod scan): id|sys,x,y,z
    local sid = tostring(id)
    for _, r in ipairs(rdlines("ShipChunk.txt")) do
      if r[1] == sid then
        local t = {}
        for n in (r[2] or ""):gmatch("[^,]+") do t[#t + 1] = tonumber(n) end
        if #t == 4 and t[1] and t[2] and t[3] and t[4] then at = t end
        break
      end
    end
  end)
  if at then return at end
  pcall(function()   -- fallback: mining ships only (MiningStatusX column 10)
    local sid = tostring(id)
    for _, r in ipairs(rdlines("MiningStatusX.txt")) do
      if r[1] == sid then
        local t = {}
        for n in (r[10] or ""):gmatch("[^,]+") do t[#t + 1] = tonumber(n) end
        if #t == 4 and t[1] and t[2] and t[3] and t[4] then at = t end
        break
      end
    end
  end)
  return at
end

-- engine command: warp the ship(s) to their belt sector
function fleet.warp_belt(ids) send_all({ "warp_belt" }, ids) end
-- warp to a sector id (sec = sector id string/number); abort stops pending/aiming warps only
function fleet.warp_to(ids, sec) send_all({ "do:warp_to:" .. tostring(sec) }, ids) end
function fleet.warp_abort(ids) send_all({ "warp_abort" }, ids) end

-- FleetReasons.txt (engine mb_actions.hpp): seq|sid|shipname|act|text, last 20 rows. Returns rows, oldest first
function fleet.reasons()
  local out = {}
  pcall(function()
    for _, r in ipairs(rdlines("FleetReasons.txt")) do
      out[#out + 1] = { seq = tonumber(r[1]), sid = r[2], name = r[3], act = r[4], text = r[5] }
    end
  end)
  return out
end

-- PilotedShip.txt (engine mb_escort.hpp esc_captain, written on change): piloted ship id, 0 = unknown
function fleet.piloted() local r = rdlines("PilotedShip.txt")[1]; return tonumber(r and r[1]) or 0 end

-- FleetRoles.txt: 'id|role' per line (Haul/Defend/Attack/Escort; the UI enforces it). Returns map id -> role
function fleet.roles_load()
  local out = {}
  pcall(function()
    for _, r in ipairs(rdlines("FleetRoles.txt")) do
      local id, role = (r[1] or ""):match("^%s*(.-)%s*$"), (r[2] or ""):match("^%s*(.-)%s*$")
      if id ~= "" and role ~= "" then out[id] = role end
    end
  end)
  return out
end

function fleet.roles_save(map)
  local ok, e = pcall(function()
    local ids = {}
    for id in pairs(map or {}) do ids[#ids + 1] = tostring(id) end
    table.sort(ids, function(a, b) local x, y = tonumber(a), tonumber(b); if x and y and x ~= y then return x < y end; return a < b end)
    local lines = {}
    for _, id in ipairs(ids) do lines[#lines + 1] = id .. "|" .. tostring(map[id]) end
    return atomic_write("FleetRoles.txt", table.concat(lines, "\n") .. (#lines > 0 and "\n" or ""))
  end)
  return ok and e ~= false
end

-- FleetEscort.txt: one ship id per line. Returns the set { [id] = true }
function fleet.escort_load()
  local out = {}
  pcall(function()
    for _, r in ipairs(rdlines("FleetEscort.txt")) do
      local id = (r[1] or ""):match("^%s*(.-)%s*$")
      if id ~= "" then out[id] = true end
    end
  end)
  return out
end

function fleet.escort_save(set)
  local ids = {}
  for id in pairs(set or {}) do ids[#ids + 1] = tostring(id) end
  table.sort(ids, function(a, b) local x, y = tonumber(a), tonumber(b); if x and y and x ~= y then return x < y end; return a < b end)
  return atomic_write("FleetEscort.txt", table.concat(ids, "\n") .. (#ids > 0 and "\n" or ""))
end

-- FleetEscort.txt as groups (escort_groups.lua). Reads raw text (rdlines would split on '|'); legacy id lines migrate in parse
function fleet.escort_load_groups()
  local out = {}
  pcall(function()
    local EG = dofile(SRC .. "escort_groups.lua")
    out = EG.parse(read_cfg_text("FleetEscort.txt"))
  end)
  return out
end

function fleet.escort_save_groups(groups)
  local ok, e = pcall(function()
    return atomic_write("FleetEscort.txt", dofile(SRC .. "escort_groups.lua").serialize(groups))
  end)
  return ok and e ~= false
end

-- FleetRoleGroups.txt as groups (role_groups.lua): one line per group "Role|target|k=v;k=v|id,id". Read raw (rdlines would split on the bar)
function fleet.rgroups_load()
  local out = {}
  pcall(function()
    out = dofile(SRC .. "role_groups.lua").parse(read_cfg_text("FleetRoleGroups.txt"))
  end)
  return out
end
function fleet.rgroups_save(groups)
  local ok, e = pcall(function() return atomic_write("FleetRoleGroups.txt", dofile(SRC .. "role_groups.lua").serialize(groups)) end)
  return ok and e ~= false
end
function fleet.in_group(id)
  id = tostring(id)
  for _, g in ipairs(fleet.rgroups_load() or {}) do for _, x in ipairs(g.ids) do if x == id then return true end end end
  return false
end
function fleet.attacker_ungrouped(id) return fleet.roles_load()[tostring(id)] == "Attack" and not fleet.in_group(id) end
-- true when role needs a group (Attack/Defend/Clean/Haul = FleetRoleGroups.txt, Escort = FleetEscort.txt groups) and ship id is in none
function fleet.group_missing(id, role)
  id = tostring(id)
  if role == "Attack" or role == "Defend" or role == "Clean" or role == "Haul" then return not fleet.in_group(id) end
  if role == "Escort" then
    for _, g in ipairs(fleet.escort_load_groups() or {}) do for _, x in ipairs(g.ids or {}) do if tostring(x) == id then return false end end end
    return true
  end
  return false
end
function fleet.ungrouped_role(id) local r = fleet.roles_load()[tostring(id)]; return fleet.group_missing(id, r) and r or nil end

-- FleetAttack.txt / FleetDefend.txt: one row per ship, columns {value key, default}. set merges only the keys present in v (km stay km), then un-pauses like escort
local ROLE_FILES = {
  attack = { "FleetAttack.txt", { { "search", "current" }, { "searchKm", 30 }, { "pick", "closest" }, { "flee", 30 }, { "idle", "hold" }, { "big", 1 }, { "mission", 0 }, { "after", "return" }, { "warp", 0 }, { "coop", 0 }, { "emer", 0 }, { "grp", 0 } } },
  defend = { "FleetDefend.txt", { { "anchor", "none" }, { "R", 15 }, { "giveup", 25 }, { "flee", 30 }, { "pick", "closest" }, { "return", 0 }, { "loiter", "hold" }, { "lkm", 0 }, { "grp", 0 } } },
  clean = { "FleetClean.txt", { { "area", "any" }, { "kinds", 7 }, { "grp", 0 } } },
}
local function role_rows(spec)
  local rows = {}
  pcall(function()
    for _, r in ipairs(rdlines(spec[1])) do
      local id = (r[1] or ""):match("^%s*(.-)%s*$")
      if id ~= "" then rows[#rows + 1] = { id = id, r = r } end
    end
  end)
  return rows
end
local function role_write(spec, rows)
  local lines = {}
  for _, e in ipairs(rows) do
    local c = { e.id }
    for i = 1, #spec[2] do c[#c + 1] = tostring(e.r[i + 1] or spec[2][i][2]) end
    lines[#lines + 1] = table.concat(c, "|")
  end
  return atomic_write(spec[1], table.concat(lines, "\n") .. (#lines > 0 and "\n" or ""))
end
local function role_set(which, ids, v)
  local spec = ROLE_FILES[which]
  pcall(function()
    local rows, byId = role_rows(spec), {}
    for _, e in ipairs(rows) do byId[e.id] = e end
    for _, id in ipairs(idlist(ids)) do
      id = tostring(id)
      if not byId[id] then byId[id] = { id = id, r = {} }; rows[#rows + 1] = byId[id] end
      for i, col in ipairs(spec[2]) do
        local x = (v or {})[col[1]]
        if x ~= nil then
          if type(x) == "boolean" then x = x and 1 or 0 end
          byId[id].r[i + 1] = tostring(x)
        end
      end
    end
    role_write(spec, rows)
  end)
  if which ~= "clean" then send_all({ "escort_on" }, ids) end
end
-- EmergencyState.txt (engine mb_attackrun.hpp em_write_state): first line E|open|assigned|text; "" when nothing is open
function fleet.emergency() local r = rdlines("EmergencyState.txt")[1]; if r and r[1] == "E" and (tonumber(r[2]) or 0) > 0 then return r[4] or "" end return "" end
function fleet.attack_set(ids, v) role_set("attack", ids, v) end
function fleet.defend_set(ids, v) role_set("defend", ids, v) end
function fleet.clean_set(ids, v) role_set("clean", ids, v) end   -- writes FleetClean.txt only; fleet.clean_go starts it
-- drop ids from both role files (role change / Mine)
function fleet.atk_clear(ids)
  pcall(function()
    local drop = {}
    for _, id in ipairs(idlist(ids)) do drop[tostring(id)] = true end
    for _, spec in pairs(ROLE_FILES) do
      local keep = {}
      for _, e in ipairs(role_rows(spec)) do if not drop[e.id] then keep[#keep + 1] = e end end
      role_write(spec, keep)
    end
  end)
end

local function demo_ships()
  return {
    { id = 1, name = "Medium Miner", role = "Mine", status_text = "Mining", cargo = 40, selected = false },
    { id = 2, name = "Miner 2", role = "Mine", status_text = "Mining", cargo = 75, selected = false },
    { id = 3, name = "Miner 3", role = "Mine", status_text = "Mining", cargo = 10, selected = false },
    { id = 4, name = "Hauler 1", role = "Haul", status_text = "Hauling", cargo = 60, selected = false },
    { id = 5, name = "Corvette A", role = "Escort", status_text = "Following you", hull = 100, shield = 80, selected = false },
    { id = 6, name = "Corvette B", role = "Defend", status_text = "Engaging enemy", hull = 65, shield = 30, selected = false },
    { id = 7, name = "Unassigned 1", role = "None", status_text = "Idle", hull = 100, shield = 100, selected = false },
  }
end

-- FleetShips.txt column 10 "<Ore label>:<dock id>:<dock name>" or "-" -> {ore, dockId, dockName} | nil (split on the first two ':' only)
local function parse_assign(v)
  v = (v or ""):match("^%s*(.-)%s*$")
  if v == "" or v == "-" then return nil end
  local ore, rest = v:match("^([^:]*):(.*)$")
  if not ore then return { ore = v, dockId = "", dockName = "" } end
  local id, name = rest:match("^([^:]*):(.*)$")
  if not id then return { ore = ore, dockId = rest, dockName = "" } end
  return { ore = ore, dockId = id, dockName = name }
end

-- NetShips.txt (engine mb_net.hpp, one row per ship the dock manager knows, bench or not):
-- 1 id|2 intent (unload|refuel|undock|pick|flee|park|none)|3 wanted docks|4 waits_dock id (0 = none)|5 blocked_by|6 wait age s|7 reason|8 hold s|9 hold limit|
-- 10 queue pos|11 ship name|12 waited dock name|13 blocked-by name|14 slot|15 prio|16 prio why|17 phase (none|flying|holding|cleared)
-- EscortState.txt (engine mb_escort.hpp, one row per listed escort ship, written on change):
-- 1 ship id|2 state (paused|moving|holding|waiting|refuelling|undocking|blocked|following|defending)|3 target ship id (0 = none)|4 detail (refuelling/blocked/following reason, may be empty)
-- -> Doing text for a ship that has no MiningStatus row, or nil (= Idle)
local function net_status(r)
  local function t(i) return (r[i] or ""):match("^%s*(.-)%s*$") end
  local intent, phase, waits = t(2), t(17), t(4)
  local word = (intent ~= "" and intent ~= "none") and (intent:sub(1, 1):upper() .. intent:sub(2)) or "Dock"
  if waits ~= "" and waits ~= "0" then
    local dn = t(12); if dn == "" then dn = waits end
    return word .. ": waiting for dock " .. dn
  end
  if phase ~= "" and phase ~= "none" then return word .. ": " .. phase end
  if intent ~= "" and intent ~= "none" then return word end
  return nil
end
fleet.net_status = net_status

-- standalone mining mod online? Fleet's own FleetStatus.txt (mine_blocked=1), refreshed by every real_ships poll
local blocked = false
function fleet.mine_blocked() return blocked end

-- RoleAvail.txt (engine mb_ships.hpp): id|mask|caps, bits per role; missing file/row = 7 (fail closed: Mine/Haul/Escort ok, Defend/Attack off)
local RBIT = { Mine = 1, Haul = 2, Escort = 4, Defend = 8, Attack = 16, Clean = 32 }
function fleet.role_ok(ship, role) return RBIT[role] == nil or ((ship.rmask or 7) & RBIT[role]) ~= 0 end

local function real_ships()
  blocked = false
  for _, r in ipairs(rdlines("FleetStatus.txt")) do if r[1] == "mine_blocked=1" then blocked = true end end
  local st, cg, net = {}, {}, {}
  local nw, rn = {}, {}   -- NetShips col 6 = wait age s; MiningStatusX col 2 = run flag ("0" = held)
  for _, r in ipairs(rdlines("NetShips.txt")) do net[r[1]] = net_status(r); nw[r[1]] = tonumber(r[6]) end
  for _, r in ipairs(rdlines("MiningStatus.txt")) do st[r[1]] = (r[3] or ""):match("^%s*(.-)%s*$") end
  local hd, pu, dt = {}, {}, {}   -- MiningStatusX col 13 = ore/fuel key moved now, col 14 = purpose; MiningStatus.txt col 4 = 'State: result'
  for _, r in ipairs(rdlines("MiningStatusX.txt")) do cg[r[1]] = tonumber(r[3]); rn[r[1]] = r[2]; if r[13] and r[13] ~= "-" and r[13] ~= "" then hd[r[1]] = r[13] end; pu[r[1]] = r[14] end
  for _, r in ipairs(rdlines("MiningStatus.txt")) do dt[r[1]] = r[4] end
  local es = {}
  for _, r in ipairs(rdlines("EscortState.txt")) do es[r[1]] = { state = r[2], tsid = r[3], detail = r[4] } end
  local dist = {}   -- ShipDist.txt (engine mb_escort.hpp): id|metres (-1 unknown, -2 other system), to the escort target or the captain
  for _, r in ipairs(rdlines("ShipDist.txt")) do dist[r[1]] = tonumber(r[2]) end
  local ra = {}
  for _, r in ipairs(rdlines("RoleAvail.txt")) do ra[r[1]] = tonumber(r[2]) end
  local at = {}   -- AttackState.txt (engine mb_attackrun.hpp): sid|A/D|STATE|note|detail
  for _, r in ipairs(rdlines("AttackState.txt")) do at[r[1]] = { kind = r[2], state = r[3], note = r[4] or "", detail = r[5] or "" } end
  local out = {}
  local function pc(v) v = tonumber(v); return (v and v >= 0) and v or nil end
  for _, r in ipairs(rdlines("FleetShips.txt")) do
    local caps = tonumber(r[3]) or 0
    local s = st[r[1]]
    out[#out + 1] = { id = r[1], name = r[2], caps = caps, can_mine = (caps % 2 == 1), owner = r[6] or "-",
      role = ((r[4] == "1" or r[5] == "1") and "Mine" or "None"),
      status_text = (s and s ~= "") and (s:sub(1, 1):upper() .. s:sub(2)) or net[r[1]] or "Idle",
      handled = hd[r[1]], purpose = pu[r[1]], detail = dt[r[1]], cargo = pc(r[9]) or cg[r[1]], hull = pc(r[7]), shield = pc(r[8]), assign = parse_assign(r[10]), wait = nw[r[1]], run = rn[r[1]], esc = es[r[1]], dist = dist[r[1]], rmask = ra[r[1]] or 7, rscan = (ra[r[1]] == nil), atk = at[r[1]] }
  end
  return out
end

function fleet.get_state()
  if not fleet.FLEET_DEMO then return { groups = {}, ships = real_ships() } end
  return { groups = {}, ships = demo_ships() }
end

return fleet
