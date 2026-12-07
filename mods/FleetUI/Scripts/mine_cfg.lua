-- Mine card config for the Fleet window: MiningBench.ini read/write, dock lists, bounds, start plan.
-- Plain module (no UE calls) so every function has a Python model in tests/test_fleet_ui.py. Fleet owns only the keys listed here.
local M = {}
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])")
M.DATA = SRC and (SRC .. "../../MSFleet/dlls/") or "ue4ss/Mods/MSFleet/dlls/"   -- same derivation as fleet_stubs.lua
M.INI = M.DATA .. "FleetSettings.ini"   -- Fleet's own settings file (was MiningBench.ini: that name belongs to the standalone mod; mb_config.hpp copies the old file once)
do   -- load probe (always on): shows which file Fleet reads and whether it can be opened
  local ok, fh = pcall(io.open, M.INI, "rb"); local rd = ok and fh ~= nil
  if rd then fh:close() end
  print("[FleetUI] FleetSettings path=" .. M.INI .. " readable=" .. tostring(rd))
end
M.MAXROWS = 40   -- cap of (ore,dock) rows in the lists
M.PAGE_N = 10    -- dock slots per page on the General card (= DOCK_N in add_role_pages.py, Bdr_RlMDockBg_1..10; each slot = fixed 52 px, 10 x 52 = panel height 520)

-- Operation fields. w = widget part (Edt_RlM<w> / Chk_RlM<w>), k = INI key, sc = ship ([ship.<id>]) or global (top level),
-- kind dist (value text "5km"/"2500m", bounds in METERS) | int | chk. unit = box unit (km/m scale for dist, label for int).
-- min/max/zero: mirror of SETTING_BOUNDS in mb_logic.hpp (zero = 0 means off). def = engine default as the Mining window shows it.
M.FIELDS = {
  { w = "Radius", k = "radius", sc = "ship", kind = "dist", unit = "km", def = "0", min = 100, max = 100000, zero = true },
  { w = "MiningDistance", k = "mining_distance", sc = "ship", kind = "dist", unit = "m", def = "50m", min = 1, max = 5000 },
  { w = "WarpRange", k = "warp_range", sc = "ship", kind = "dist", unit = "km", def = "50km", min = 1000, max = 100000, zero = true },
  { w = "MaxRadius", k = "max_radius", sc = "global", kind = "dist", unit = "km", def = "50km", min = 100, max = 100000, zero = true, hidden = true },
  { w = "IdleSeconds", k = "idle_seconds", sc = "global", gen = true, kind = "int", unit = "s", min = 30, max = 3600, zero = true },
  { w = "WaitSeconds", k = "wait_seconds", sc = "global", gen = true, kind = "int", unit = "s", def = "10", min = 0, max = 300 },
  { w = "DockHoldLimit", k = "dock_hold_limit", sc = "global", gen = true, kind = "int", unit = "s", def = "300", min = 30, max = 3600, zero = true },
  { w = "WarpTripKm", k = "warp_trip_km", sc = "global", gen = true, kind = "int", unit = "km", def = "5", min = 1, max = 100, zero = true },
  { w = "DockRetrySeconds", k = "dock_retry_seconds", sc = "global", gen = true, kind = "int", unit = "s", def = "10", min = 1, max = 300 },   -- mirror of SETTING_BOUNDS in mb_logic.hpp
  { w = "RefuelStallSeconds", k = "refuel_stall_seconds", sc = "global", gen = true, kind = "int", unit = "s", def = "60", min = 10, max = 600 },   -- mirror of SETTING_BOUNDS in mb_logic.hpp
  { w = "Belt", k = "belt_sector", sc = "ship", kind = "sel", def = "auto" },   -- text: auto | none | sector id (mb_logic.hpp belt; no SETTING_BOUNDS row)
  { w = "Enabled", k = "enabled", sc = "ship", kind = "chk", def = "1", hidden = true },
  { w = "Repeat", k = "repeat", sc = "ship", kind = "chk", def = "1", hidden = true },   -- Fleet miners repeat by default (Mining window default is 0)
}
for _, g in ipairs({ { "Deuterium", "deuterium", "0" }, { "Hydrogen", "hydrogen", "1" }, { "Warp", "warp", "1" } }) do
  M.FIELDS[#M.FIELDS + 1] = { w = "Fuel" .. g[1] .. "On", k = "fuel_" .. g[2] .. "_on", sc = "global", gen = true, kind = "chk", def = g[3] }
  M.FIELDS[#M.FIELDS + 1] = { w = "Fuel" .. g[1] .. "Threshold", k = "fuel_" .. g[2] .. "_threshold", sc = "global", gen = true, kind = "int", unit = "", def = "300", min = 0, max = 5000 }
  M.FIELDS[#M.FIELDS + 1] = { w = "Fuel" .. g[1] .. "Amount", k = "fuel_" .. g[2] .. "_amount", sc = "global", gen = true, kind = "int", unit = "", def = "300", min = 0, max = 5000 }
end
M.FIELDS[#M.FIELDS + 1] = { w = "Repair", k = "fleet_repair_on_refuel", sc = "global", kind = "chk", def = "0", gen = true }

-- dock targets. key = top-level INI key (comma list of dock ids); tag = key in the DockTags.txt map (mb_docktags.hpp); item = ore item (icon)
M.TARGETS = {
  { id = "titanium", label = "Titanium", key = "unload_docks_titanium", tag = "titanium", item = "ITEM_TitaniumOre" },
  { id = "nickel", label = "Nickel", key = "unload_docks_nickel", tag = "nickel", item = "ITEM_NickelOre" },
  { id = "cobalt", label = "Cobalt", key = "unload_docks_cobalt", tag = "cobalt", item = "ITEM_CobaltOre" },
  { id = "iridium", label = "Iridium", key = "unload_docks_iridium", tag = "iridium", item = "ITEM_IridiumOre" },
  { id = "waterice", label = "Water ice", key = "unload_docks_waterice", tag = "waterice", item = "ITEM_WaterIce" },
  { id = "silica", label = "Silica", key = "unload_docks_silica", tag = "silica", item = "ITEM_Silica" },
  { id = "graphite", label = "Graphite", key = "unload_docks_graphite", tag = "graphite", item = "ITEM_Graphite" },
  { id = "lonsdaleite", label = "Lonsdaleite", key = "unload_docks_lonsdaleite", tag = "lonsdaleite", item = "ITEM_Lonsdaleite" },
  { id = "strangematter", label = "Strange Matter Crystal", key = "unload_docks_strangematter", tag = "strangematter", item = "ITEM_StrangeMatterCrystal" },
  { id = "misc", label = "Misc", key = "unload_docks_misc", tag = "misc" },
  { id = "park", label = "Parking", key = "parking_docks", tag = "park" },
  { id = "refuel", label = "Refuel", key = "refuel_docks", tag = "refuel", item = "ITEM_HydrogenFuel" },
}
-- Parking/Refuel targets list every dock; ore and Misc targets hide docks tagged PARKING/REFUEL
function M.hides_special(tid) return tid ~= "park" and tid ~= "refuel" end
-- fuel item keys (same as the Mining window OPICONS and mb_logic.hpp FUEL_ITEM)
M.FUEL_ITEMS = { Hydrogen = "ITEM_HydrogenFuel", Warp = "ITEM_WarpFuel", Deuterium = "ITEM_EnrichedFuel" }
-- Settings modal key (global, top level): mirror of SETTING_BOUNDS {"fleet_repair_on_refuel", 0, 1} in mb_logic.hpp
M.REPAIR = { k = "fleet_repair_on_refuel", min = 0, max = 1 }
function M.get_repair(lines) return (tonumber(M.get(lines, nil)[M.REPAIR.k]) or 0) ~= 0 end
function M.set_repair(on) return M.save({ [M.REPAIR.k] = on and "1" or "0" }, {}, {}) end
-- per-role warp trip km (Escort page / group pages): same key as the General field but written per ship ([ship.<id>] wins over top level in the engine)
M.WARPKM = { k = "warp_trip_km", w = "WarpKm", sc = "ship", kind = "int", def = "5", min = 1, max = 100, zero = true }
function M.get_warpkm(id)   -- effective km for ship id (nil id = global value); 0 = never
  local lines = M.read()
  return tonumber(M.eff(M.WARPKM, id and M.get(lines, "ship." .. id) or nil, M.get(lines, nil))) or 5
end
function M.set_warpkm(ids, n) return M.save({}, { [M.WARPKM.k] = (M.from_input(M.WARPKM, n)) }, ids) end
function M.target(id) for _, t in ipairs(M.TARGETS) do if t.id == id then return t end end end

-- Ore dock pick mode (mirror of mb_logic.hpp SETTING_BOUNDS-style clamps: dock_mode 1..4 default 2; dock_mode_<orekey> 0..4, 0 = Global).
-- Both top level (global only in the engine). No UI binding yet. dock_mode_names[v] = label (0 = Global, 1 Queue, 2 Rotation, 3 Least supplied, 4 Manual).
M.DOCK_MODE = { k = "dock_mode", min = 1, max = 4, def = 2 }
M.DOCK_MODE_ORE = { min = 0, max = 4, def = 0 }
M.dock_mode_names = { [0] = "Global", "Queue", "Rotation", "Least supplied", "Manual" }
local function dock_clamp(v, lo, hi, def) local n = math.floor(tonumber(v) or def); return math.max(lo, math.min(hi, n)) end
-- effective raw value: ore nil = global (1..4), ore = per-ore override (0 = Global)
function M.get_dock_mode(lines, ore)
  local glob = M.get(lines, nil)
  if ore then return dock_clamp(glob["dock_mode_" .. ore], M.DOCK_MODE_ORE.min, M.DOCK_MODE_ORE.max, M.DOCK_MODE_ORE.def) end
  return dock_clamp(glob[M.DOCK_MODE.k], M.DOCK_MODE.min, M.DOCK_MODE.max, M.DOCK_MODE.def)
end
-- writes value v (global 1..4, per ore 0..4 with 0 = Global). Returns M.save result.
function M.set_dock_mode(ore, v)
  return M.save({ [ore and ("dock_mode_" .. ore) or M.DOCK_MODE.k] = tostring(v) }, {}, {})
end
-- writes the next value (wraps). Global 1..4, per ore 0..4 (0 = Global). Returns M.update result.
function M.cycle_dock_mode(ore)
  local lo, hi = M.DOCK_MODE.min, M.DOCK_MODE.max
  if ore then lo, hi = M.DOCK_MODE_ORE.min, M.DOCK_MODE_ORE.max end
  local cur = M.get_dock_mode(M.read(), ore)
  local nxt = cur + 1
  if nxt > hi then nxt = lo end
  return M.set_dock_mode(ore, nxt)
end
-- ore docks = the Docks tab ore cards (same MC.rows lists: DockTags tags + INI list). One entry per ore target with item (not Refuel)
-- that has >= 1 dock: { key, label, docks = { {id, name}, ... } }. known = docks.json id set (nil = keep all). Tagged docks always kept.
function M.ore_docks(glob, tags, names, known)
  local out = {}
  for _, t in ipairs(M.TARGETS) do
    if t.item and t.id ~= "refuel" then
      local seen, docks = {}, {}
      local function add(id, locked)
        id = tostring(id)
        if id == "" or seen[id] or (known and not locked and not known[id]) then return end
        seen[id] = true
        docks[#docks + 1] = { id = id, name = names[id] or ("Dock " .. id) }
      end
      for _, id in ipairs(tags[t.tag] or {}) do add(id, true) end
      for _, id in ipairs(M.id_list(glob[t.key])) do add(id, false) end
      if #docks > 0 then out[#out + 1] = { key = t.id, label = t.label, docks = docks } end
    end
  end
  return out
end
-- Manual dock picker options: Auto first, then the docks of ore key (or of every ore when key is nil, grouped by 'Label: ')
function M.dock_pick_opts(list, key)
  local o, seen = { { id = "auto", text = "Auto (no manual dock)" } }, {}
  for _, g in ipairs(list) do
    if not key or g.key == key then
      for _, d in ipairs(g.docks) do
        if not seen[d.id] then
          seen[d.id] = true
          o[#o + 1] = { id = d.id, text = (key and "" or (g.label .. ": ")) .. d.name .. " (" .. d.id .. ")" }
        end
      end
    end
  end
  return o
end

local function trim(s) return (s:match("^%s*(.-)%s*$")) end

-- ===== INI text <-> lines (CRLF/LF of the file is kept; the rest of the file is never reformatted) =====
function M.split_text(s)
  local eol = s:find("\r\n", 1, true) and "\r\n" or (s:find("\n", 1, true) and "\n" or "\r\n")
  local lines = {}
  for l in (s .. "\n"):gmatch("(.-)\n") do lines[#lines + 1] = (l:gsub("\r$", "")) end
  if lines[#lines] == "" then lines[#lines] = nil end
  return lines, eol
end
function M.join(lines, eol) return #lines > 0 and (table.concat(lines, eol) .. eol) or "" end
function M.read()
  local fh = io.open(M.INI, "rb")
  if not fh then return {}, "\r\n" end
  local s = fh:read("*a") or ""
  fh:close()
  return M.split_text(s)
end
local function put(path, s)
  local fh = io.open(path, "wb")
  if not fh then return false end
  local ok = fh:write(s)
  fh:close()
  return ok ~= nil
end
-- Replace sequence: new content to <ini>.tmp (verified by re-reading); the current target bytes are copied to <ini>.bak; then the target is
-- removed and the .tmp renamed over it. Rename fails -> direct write; that fails too -> the target is restored from the .bak and false is
-- returned. If the .bak copy or the remove fails nothing was changed. Success deletes .tmp and .bak. (A crash between remove and rename
-- leaves the .bak next to the missing target.)
function M.write(lines, eol)
  local s, tmp, bak = M.join(lines, eol), M.INI .. ".tmp", M.INI .. ".bak"
  local function slurp(p) local f = io.open(p, "rb"); if not f then return nil end local d = f:read("*a"); f:close(); return d end
  local function report(ok, why)   -- one line per write call (always on)
    if ok then print("[FleetUI] FleetSettings write ok path=" .. M.INI .. " bytes=" .. #s)
    else print("[FleetUI] FleetSettings write failed at " .. why .. " path=" .. M.INI) end
    return ok
  end
  local function fail(why) os.remove(tmp); os.remove(bak); return report(false, why) end
  if not put(tmp, s) or slurp(tmp) ~= s then return fail("tmp write/verify") end
  local old = slurp(M.INI)
  if old == nil and os.rename(M.INI, M.INI) then return fail("target unreadable") end   -- exists but unreadable (directory, locked): leave it alone
  if old ~= nil and (not put(bak, old) or slurp(bak) ~= old) then return fail("bak copy") end
  if old ~= nil and not os.remove(M.INI) then return fail("remove target") end
  if os.rename(tmp, M.INI) then os.remove(bak); return report(true) end
  print("[FleetUI] STEP FleetSettings.ini rename failed, writing directly\n")
  if put(M.INI, s) then os.remove(tmp); os.remove(bak); return report(true) end
  if old ~= nil then put(M.INI, old) end   -- total failure: put the original back (the .bak stays if even that fails)
  os.remove(tmp)
  if old ~= nil and slurp(M.INI) == old then os.remove(bak) end
  return report(false, "direct write (restore tried)")
end

-- section-aware INI: section nil = top level, else "ship.<id>"
local function header(l) return l:match("^%s*%[(.-)%]%s*$") end
local function range(lines, section)
  local s0 = 0
  if section then
    s0 = nil
    for i, l in ipairs(lines) do if header(l) == section then s0 = i break end end
    if not s0 then return nil end
  end
  local e0 = #lines + 1
  for i = s0 + 1, #lines do if header(lines[i]) then e0 = i break end end
  return s0, e0
end
function M.get(lines, section)
  local kv = {}
  local s0, e0 = range(lines, section)
  if not s0 then return kv end
  for i = s0 + 1, e0 - 1 do
    local k, v = lines[i]:match("^%s*([%w_]+)%s*=%s*(.-)%s*$")
    if k then kv[k] = v end
  end
  return kv
end
-- replace the key lines in place, insert missing keys after the last non-blank line of the section body (top level: before the
-- first [section]); a missing [ship.<id>] section is appended at the end. Other lines are never touched.
function M.patch(lines, section, vals, keys)
  local s0, e0 = range(lines, section)
  if not s0 then
    if #lines > 0 and trim(lines[#lines]) ~= "" then lines[#lines + 1] = "" end
    lines[#lines + 1] = "[" .. section .. "]"
    s0, e0 = #lines, #lines + 1
  end
  local done = {}
  for i = s0 + 1, e0 - 1 do
    local k = lines[i]:match("^%s*([%w_]+)%s*=")
    if k and vals[k] ~= nil then lines[i] = k .. "=" .. vals[k]; done[k] = true end
  end
  local ins = s0
  for i = s0 + 1, e0 - 1 do if trim(lines[i]) ~= "" then ins = i end end
  local add = {}
  for _, k in ipairs(keys) do if not done[k] and vals[k] ~= nil then add[#add + 1] = k .. "=" .. vals[k] end end
  for j = #add, 1, -1 do table.insert(lines, ins + 1, add[j]) end
  return lines
end
function M.keys(t) local o = {} for k in pairs(t) do o[#o + 1] = k end table.sort(o) return o end

-- read-modify-write: re-reads right before writing; fn(lines) == false = nothing to write.
-- Up to 3 tries when the write fails (file briefly locked).
function M.update(fn)
  for _ = 1, 3 do
    local lines, eol = M.read()
    if fn(lines) == false then return true end
    if M.write(lines, eol) then return true end
  end
  return false
end
-- global = top-level keys, ship = [ship.<id>] keys for every id, fill = fields written to a ship only when the ship has no own value
function M.save(global, ship, ids, fill)
  return M.update(function(lines)
    if next(global) then M.patch(lines, nil, global, M.keys(global)) end
    local glob = M.get(lines, nil)
    for _, id in ipairs(ids) do
      local sec, vals = M.get(lines, "ship." .. id), {}
      for k, v in pairs(ship) do vals[k] = v end
      for _, f in ipairs(fill or {}) do
        if vals[f.k] == nil and (sec[f.k] == nil or sec[f.k] == "") then vals[f.k] = M.eff(f, nil, glob) end
      end
      if next(vals) then M.patch(lines, "ship." .. id, vals, M.keys(vals)) end
    end
  end)
end
-- General tab save: vals -> top level, and the same keys are dropped from every [ship.*] section so the global value applies to all ships.
function M.save_general(vals)
  return M.update(function(lines)
    M.patch(lines, nil, vals, M.keys(vals))
    local in_ship, i = false, 1
    while i <= #lines do
      local h = header(lines[i])
      if h then in_ship = h:match("^ship%.") ~= nil end
      local k = in_ship and lines[i]:match("^%s*([%w_]+)%s*=")
      if k and vals[k] ~= nil then table.remove(lines, i) else i = i + 1 end
    end
  end)
end

-- ===== values =====
function M.fmt(x) return (string.format("%.3f", x):gsub("0+$", ""):gsub("%.$", "")) end
-- effective INI text: ship value (non-empty), else global, else the default
function M.eff(f, sec, glob)
  if f.sc == "ship" and sec and sec[f.k] ~= nil and sec[f.k] ~= "" then return sec[f.k] end
  local g = glob[f.k]
  return g or f.def or ""
end
-- INI text -> text for the box (number in the box unit; checks "1"/"0")
function M.display(f, raw)
  raw = raw or ""
  if f.kind == "sel" then return raw end
  if f.kind == "chk" then return raw == "1" and "1" or "0" end
  if raw == "" then return "" end
  if f.kind == "int" then local n = tonumber(raw); return n and string.format("%d", math.floor(n)) or "" end
  if f.kind == "dec" then local n = tonumber(raw); return n and string.format("%." .. (f.dp or 1) .. "f", n) or "" end   -- dp decimals, no floor
  local num, u = raw:lower():match("^(%d+%.?%d*)%s*(k?m?)%s*$")
  if not num then return "" end
  return M.fmt(tonumber(num) * (u == "km" and 1000 or 1) / (f.unit == "km" and 1000 or 1))
end
-- number typed in the box unit -> INI text (clamped to the bounds) and the number now shown
function M.from_input(f, n)
  if f.kind == "sel" then   -- text value, no clamp: auto | none | digits, anything else = default
    local v = tostring(n):match("^%s*(.-)%s*$"):lower()
    if v ~= "auto" and v ~= "none" and not v:match("^%d+$") then v = f.def end
    return v, v
  end
  local lo, hi = f.min or 0, f.max
  if f.kind == "int" then
    local v = math.floor(n + 0.5)
    if f.zero and v <= 0 then return "0", 0 end
    if v < lo then v = lo end
    if hi and v > hi then v = hi end
    return string.format("%d", v), v
  end
  if f.kind == "dec" then   -- decimal: clamp only, text with dp decimals (no rounding to a whole number)
    local v = math.max(lo, hi and math.min(n, hi) or n)
    local t = string.format("%." .. (f.dp or 1) .. "f", v)
    return t, tonumber(t)
  end
  local scale = f.unit == "km" and 1000 or 1
  local meters = n * scale
  if f.zero and meters <= 0 then return "0", 0 end
  if meters < lo then meters = lo end
  if meters > hi then meters = hi end
  local x = tonumber(string.format(f.unit == "km" and "%.3f" or "%.0f", meters / scale))
  return M.fmt(x) .. f.unit, x
end

-- ===== dock lists =====
function M.id_list(s)
  local out = {}
  for id in (s or ""):gmatch("[^,]+") do id = trim(id); if id ~= "" then out[#out + 1] = id end end
  return out
end
function M.id_join(list) return table.concat(list, ",") end
-- rows of the "Dock per ore" list: per target the docks TAGGED in their name first (locked, no Del), then the INI list.
-- tags = target tag -> dock ids (DockTags.txt), names = dock id -> text. Capped at MAXROWS.
-- known = set of dock ids from docks.json (nil = unknown: hide nothing). INI-listed rows of removed docks are hidden, never rewritten; tagged rows stay.
function M.rows(glob, tags, names, known)
  local out = {}
  for _, t in ipairs(M.TARGETS) do
    local seen = {}
    local function add(id, locked)
      if id == "" or seen[id] or #out >= M.MAXROWS then return end
      if known and not locked and not known[tostring(id)] then return end
      seen[id] = true
      out[#out + 1] = { target = t.id, label = t.label, item = t.item, dock = id, name = names[id] or ("Dock " .. id), locked = locked }
    end
    for _, id in ipairs(tags[t.tag] or {}) do add(id, true) end
    for _, id in ipairs(M.id_list(glob[t.key])) do add(id, false) end
  end
  return out
end
-- returns true, or false + reason ("already listed" | "list full" | "write failed")
function M.add_dock(tid, dock, tags, names)
  local t = M.target(tid)
  if not t then return false, "bad target" end
  local bad
  local ok = M.update(function(lines)
    local glob = M.get(lines, nil)
    local rows = M.rows(glob, tags or {}, names or {})
    for _, r in ipairs(rows) do if r.target == tid and r.dock == dock then bad = "already listed"; return false end end
    if #rows >= M.MAXROWS then bad = "list full"; return false end
    local list = M.id_list(glob[t.key])
    list[#list + 1] = dock
    M.patch(lines, nil, { [t.key] = M.id_join(list) }, { t.key })
  end)
  if bad then return false, bad end
  if ok then return true end
  return false, "write failed"
end
function M.del_dock(tid, dock)
  local t = M.target(tid)
  if not t then return false end
  local found
  local ok = M.update(function(lines)
    local out = {}
    for _, id in ipairs(M.id_list(M.get(lines, nil)[t.key])) do if id == dock then found = true else out[#out + 1] = id end end
    if not found then return false end
    M.patch(lines, nil, { [t.key] = M.id_join(out) }, { t.key })
  end)
  return ok and found == true
end

-- move every INI dock-list entry and pool row of dock `old` to dock `new` (new = nil: delete them). Pure on lines; returns false when nothing matched.
function M.dock_move(lines, old, new)
  old, new = tostring(old), new ~= nil and tostring(new) or nil
  local glob = M.get(lines, nil)
  local vals, keys = {}, {}
  for _, t in ipairs(M.TARGETS) do
    local out, seen, hit = {}, {}, false
    for _, id in ipairs(M.id_list(glob[t.key])) do
      if id == old then hit = true; id = new end
      if id and not seen[id] then seen[id] = true; out[#out + 1] = id end
    end
    if hit then vals[t.key] = M.id_join(out); keys[#keys + 1] = t.key end
  end
  local rows, out, changed = M.pool_parse(glob.pool_rows or ""), {}, false
  for _, r in ipairs(rows) do
    if tostring(r.dock) == old then
      changed = true
      if new and not M.pool_get(rows, r.ore, new) then r.dock = tonumber(new) or new; out[#out + 1] = r end
    else out[#out + 1] = r end
  end
  if changed then vals.pool_rows = M.pool_encode(out); keys[#keys + 1] = "pool_rows" end
  if #keys == 0 then return false end
  M.patch(lines, nil, vals, keys)
  return true
end
function M.dock_move_save(old, new) return M.update(function(lines) return M.dock_move(lines, old, new) end) end

-- ===== pool rows =====
-- INI key pool_rows (top level): "ore:dock:rate:auto:kind:ports:belt" rows joined by ";". Plain functions, no UE calls.
M.BELTS = { 60, 120, 180 }
M.KIND_TEXT = { [0] = "Detect", [1] = "Industrial", [2] = "Normal" }
local function okbelt(b) return (b == 60 or b == 120 or b == 180) and b or 180 end
function M.pool_parse(s)
  local rows = {}
  for item in (s or ""):gmatch("[^;]+") do
    local p = {}
    for f in (item .. ":"):gmatch("([^:]*):") do p[#p + 1] = trim(f) end
    local dock, rate, auto, kind, ports, belt = tonumber(p[2] or ""), tonumber(p[3] or ""), tonumber(p[4] or ""), tonumber(p[5] or ""), tonumber(p[6] or ""), tonumber(p[7] or "")
    if #p >= 7 and p[1] ~= "" and dock and dock > 0 and rate and auto and kind and ports and belt then
      rows[#rows + 1] = { ore = p[1], dock = math.floor(dock), rate = math.floor(rate), auto = math.floor(auto), kind = (kind == 1 or kind == 2) and kind or 0, ports = math.floor(ports), belt = okbelt(belt) }
    end
  end
  return rows
end
function M.pool_known(rows, known)   -- same filter for pool rows (known nil = keep all)
  if not known then return rows end
  local o = {}
  for _, r in ipairs(rows) do if known[tostring(r.dock)] then o[#o + 1] = r end end
  return o
end
function M.pool_encode(rows)
  local out = {}
  for _, r in ipairs(rows) do
    out[#out + 1] = table.concat({ r.ore, tostring(r.dock), tostring(r.rate), tostring(r.auto), tostring(r.kind), tostring(r.ports), tostring(r.belt) }, ":")
  end
  return table.concat(out, ";")
end
-- default of a dock with no stored row (C++ twin: pl_default_row in mb_pool.hpp)
M.POOL_DEFAULT = { rate = 0, auto = 1, kind = 0, ports = 0, belt = 180 }
function M.pool_default(ore, dock) local r = { ore = ore, dock = dock }; for k, v in pairs(M.POOL_DEFAULT) do r[k] = v end; return r end
-- stored row or the default (pool_get alone stays nil for a missing row: dock_move relies on that)
function M.pool_row(rows, ore, dock) return M.pool_get(rows, ore, dock) or M.pool_default(ore, dock) end
function M.pool_get(rows, ore, dock)
  for _, r in ipairs(rows) do if r.ore == ore and tostring(r.dock) == tostring(dock) then return r end end
end
function M.pool_kind_eff(kind, detected) return (kind == 1 or kind == 2) and kind or (detected == 1 and 1 or 2) end
function M.pool_port_cap(k) return k == 1 and 8 or 2 end
function M.pool_ports_eff(row, detected)
  local cap = M.pool_port_cap(M.pool_kind_eff(row.kind, detected))
  return row.ports > 0 and math.min(row.ports, cap) or cap
end
function M.pool_belt_eff(b) return okbelt(b) end
function M.pool_max(row, detected) return M.pool_ports_eff(row, detected) * M.pool_belt_eff(row.belt) end
function M.pool_clamp_rate(row, detected, n)
  if n <= 0 then return 0 end
  local mx = M.pool_max(row, detected)
  if n > mx then return mx end
  return n
end
-- set one field of the (ore, dock) row (created with defaults when missing), rate clamped to the row max. true/false.
function M.pool_set(ore, dock, field, value, detected)
  value = math.floor(value)
  return M.update(function(lines)
    local rows = M.pool_parse(M.get(lines, nil).pool_rows or "")
    local row = M.pool_get(rows, ore, dock)
    if not row then
      row = M.pool_default(ore, dock)
      rows[#rows + 1] = row
    end
    row[field] = value
    row.rate = M.pool_clamp_rate(row, detected, row.rate)   -- kind/ports/belt changes re-clamp the rate too
    M.patch(lines, nil, { pool_rows = M.pool_encode(rows) }, { "pool_rows" })
  end)
end
function M.pool_cycle_kind(k) return (k + 1) % 3 end
function M.pool_cycle_belt(b) return b == 60 and 120 or (b == 120 and 180 or 60) end
-- "MAX 1440/min | REAL 830/min"; learned == 0: "REAL ~830/min (est.)" (planner estimate), "REAL -" when rate 0; "-" also for nil/no ship
function M.pool_text(row, detected, real)
  local realTxt = "-"
  if real ~= nil and real.ships ~= 0 and real.rate > 0 then
    local n = string.format("%d", math.floor(real.rate)) .. "/min"
    realTxt = (real.learned or 0) > 0 and n or ("~" .. n .. " (est.)")
  end
  return "MAX " .. M.pool_max(row, detected) .. "/min | REAL " .. realTxt
end

-- Mine start: ship_enable per ship (step ms apart: MiningCmd.txt holds ONE line), then write the settings, then mine_start per ship.
function M.start_plan(ids, step)
  local plan, n = {}, #ids
  for i, id in ipairs(ids) do plan[#plan + 1] = { at = (i - 1) * step, kind = "enable", id = id } end
  plan[#plan + 1] = { at = n * step, kind = "write" }
  for i, id in ipairs(ids) do plan[#plan + 1] = { at = (n + i) * step, kind = "start", id = id } end
  return plan
end

return M
