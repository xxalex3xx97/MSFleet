-- Dock model for the Fleet docks window: dock name tags <-> structured spec, grouped/paged list rows. Plain module (no UE calls).
-- Mirrors dock_tag_parse in mods/MSFleet/mb_logic.hpp (tag text is upper-cased, space/_/- stripped; ICE = WATERICE).
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
local MC = dofile(SRC .. "mine_cfg.lua")
local LU = dofile(SRC .. "listutil.lua")
local D = {}

local function norm(s) return (s:upper():gsub("[ _%-\t]", "")) end

-- ore key (target id) <- normalised tag; ore targets = those with an item except refuel
local ORE, ORE_TAG = {}, {}
for _, t in ipairs(MC.TARGETS) do
  if t.item and t.id ~= "refuel" then ORE[#ORE + 1] = t.id; ORE_TAG[norm(t.tag)] = t.id end
end
ORE_TAG.ICE = "waterice"
local FUEL = { HYDROGEN = "H", DEUTERIUM = "D", WARP = "W" }
local FUEL_ORDER = { { "H", "HYDROGEN" }, { "D", "DEUTERIUM" }, { "W", "WARP" } }
local KNOWN = { MISC = true, PARKING = true, REFUEL = true, AUTOFILTER = true }

local function known(w) return KNOWN[w] or FUEL[w] or ORE_TAG[w] end

function D.parse(name)
  local t = { ores = {}, misc = false, park = false, refuel = false, fuel = { H = false, D = false, W = false }, autof = false }
  local seen = {}
  for body in tostring(name or ""):gmatch("%[(.-)%]") do
    local w = norm(body)
    if w == "MISC" then t.misc = true
    elseif w == "PARKING" then t.park = true
    elseif w == "AUTOFILTER" then t.autof = true
    elseif w == "REFUEL" then t.refuel = true
    elseif FUEL[w] then t.fuel[FUEL[w]] = true
    elseif ORE_TAG[w] and not seen[ORE_TAG[w]] then seen[ORE_TAG[w]] = true; t.ores[#t.ores + 1] = ORE_TAG[w] end
  end
  return t
end

function D.kind(t)
  if t.park then return "park" end
  if t.refuel then return "fuel" end
  if #t.ores > 0 then return "ore" end
  return "misc"
end

-- new name with the tags of spec (see header order), or nil when unchanged
function D.apply(name, spec)
  name = tostring(name or "")
  local tags = {}
  if spec.park then tags[1] = "[PARKING]"
  elseif spec.refuel then
    tags[1] = "[REFUEL]"
    for _, f in ipairs(FUEL_ORDER) do if spec.fuel and spec.fuel[f[1]] then tags[#tags + 1] = "[" .. f[2] .. "]" end end
  elseif spec.misc then tags[1] = "[MISC]"
  elseif spec.ore and #spec.ore > 0 then
    local seen = {}
    for _, k in ipairs(spec.ore) do
      local tg = MC.target(k)
      if tg and tg.item and k ~= "refuel" and not seen[k] then seen[k] = true; tags[#tags + 1] = "[" .. tg.tag:upper() .. "]" end
    end
    if spec.autof and #tags > 0 then tags[#tags + 1] = "[AUTO-FILTER]" end
  end
  -- split name at the first known tag; drop every known tag (and the spaces after it)
  local before, rest, pos, first = "", {}, 1, nil
  while true do
    local s, e, body = name:find("%[(.-)%]", pos)
    if not s then rest[#rest + 1] = name:sub(pos); break end
    if known(norm(body)) then
      if not first then first = s; before = name:sub(1, s - 1) else rest[#rest + 1] = name:sub(pos, s - 1) end
      if first == s then rest = {} end
      local _, e2 = name:find("^%s*", e + 1)
      pos = e2 + 1
    else
      rest[#rest + 1] = name:sub(pos, e)
      pos = e + 1
    end
  end
  if not first then before = ""; rest = { name } end
  local tail = (table.concat(rest):gsub("%s+$", ""))
  local out
  if #tags == 0 then out = (before .. tail):match("^%s*(.-)%s*$")
  else
    out = before .. table.concat(tags, " ")
    if tail ~= "" then out = out .. " " .. tail end
    if not first and name ~= "" then out = table.concat(tags, " ") .. " " .. name end
  end
  if out == name then return nil end
  return out
end

-- ===== edit panel (pure) =====
-- st = { ore = { [id]=true }, misc, park, refuel, fuel = {H,D,W}, autof }: the checkbox state of the panel
local function nofuel() return { H = false, D = false, W = false } end
local function reset(st) st.ore, st.misc, st.park, st.refuel, st.fuel = {}, false, false, false, nofuel() end
function D.edit_from(name)
  local t = D.parse(name)
  local st = {}
  reset(st)
  local k = D.kind(t)
  if k == "park" then st.park = true
  elseif k == "fuel" then st.refuel = true; for f in pairs(st.fuel) do st.fuel[f] = t.fuel[f] end
  elseif k == "ore" then for _, o in ipairs(t.ores) do st.ore[o] = true end; st.autof = t.autof
  elseif t.misc then st.misc = true end   -- WARP-only docks show as plain Misc (no tags ticked)
  st.autof = st.autof or false
  return st
end
-- one click on a checkbox. keys: "ore:<id>", "misc", "park", "refuel", "H", "D", "W", "autof".
-- ore/misc/park/refuel exclusive; H/D only with REFUEL; WARP ticks REFUEL; AUTO-FILTER only with an ore.
function D.edit_toggle(st, key)
  if key:sub(1, 4) == "ore:" then
    local o = key:sub(5)
    if st.ore[o] then st.ore[o] = nil
    else st.misc, st.park, st.refuel, st.fuel = false, false, false, nofuel(); st.ore[o] = true end
  elseif key == "misc" or key == "park" or key == "refuel" then
    local was = st[key]
    reset(st)
    if not was then st[key] = true end
  elseif key == "H" or key == "D" then
    if st.refuel then st.fuel[key] = not st.fuel[key] end
  elseif key == "W" then
    if st.fuel.W then st.fuel.W = false
    else reset(st); st.refuel = true; st.fuel.W = true end
  elseif key == "autof" then
    if next(st.ore) then st.autof = not st.autof end
  end
  if not next(st.ore) then st.autof = false end
  return st
end
-- spec for D.apply; ore ids in target order
function D.edit_spec(st)
  local ore = {}
  for _, k in ipairs(ORE) do if st.ore[k] then ore[#ore + 1] = k end end
  return { ore = ore, misc = st.misc, park = st.park, refuel = st.refuel, fuel = st.fuel, autof = st.autof }
end
function D.edit_preview(name, st) return D.apply(name, D.edit_spec(st)) or name end
-- AUTO-FILTER checkbox on a list row: new name with the tag flipped, nil when the dock has no ore tag
function D.toggle_autof(name)
  local t = D.parse(name)
  if D.kind(t) ~= "ore" then return nil end
  return D.apply(name, { ore = t.ores, autof = not t.autof })
end

local GROUPS = { { "ore", "Ore" }, { "fuel", "Fuel" }, { "misc", "Misc" }, { "park", "Parking" } }

-- docks: list of { name=..., ... } -> ordered { {h=title} | {d=dock} }, one entry per dock
function D.lines(docks)
  local by = { ore = {}, fuel = {}, misc = {}, park = {} }
  for _, d in ipairs(docks) do local k = d.kind or D.kind(D.parse(d.name)); by[k][#by[k] + 1] = d end
  local out = {}
  for _, g in ipairs(GROUPS) do
    if #by[g[1]] > 0 then
      out[#out + 1] = { h = g[2] }
      for _, d in ipairs(by[g[1]]) do out[#out + 1] = { d = d } end
    end
  end
  return out
end

-- cards: docks -> ordered headers { h, key, n, ore, docks, folded } + dock rows { d, key } (none when folded).
-- ore docks grouped by ore (ORE order, ore = d.cfg.target or first ore tag), then Fuel, Misc, Parking. fold = { [key]=true }.
function D.cards(docks, fold)
  fold = fold or {}
  local byore, by = {}, { fuel = {}, misc = {}, park = {} }
  for _, o in ipairs(ORE) do byore[o] = {} end
  for _, d in ipairs(docks) do
    local k = d.kind or D.kind(D.parse(d.name))
    if k == "ore" then
      local o = (d.cfg and d.cfg.target) or D.parse(d.name).ores[1]
      local g = byore[o] or by.misc   -- ore dock with no ore group falls back to Misc
      g[#g + 1] = d
    else
      local g = by[k] or by.misc
      g[#g + 1] = d
    end
  end
  local out = {}
  local function emit(key, title, list, ore)
    if #list == 0 then return end
    local folded = fold[key] == true
    out[#out + 1] = { h = title, key = key, n = #list, folded = folded, ore = ore, docks = list }
    if not folded then for _, d in ipairs(list) do out[#out + 1] = { d = d, key = key } end end
  end
  for _, o in ipairs(ORE) do emit("dock:" .. o, MC.target(o).label, byore[o], o) end
  emit("dock:fuel", "Fuel", by.fuel)
  emit("dock:misc", "Misc", by.misc)
  emit("dock:park", "Parking", by.park)
  return out
end

-- pages of at most n rows (n >= 2): { {a=,b=,rows={...}} }. A page starting mid-group gets a first row {h="<title> (continued)"}; a page never ends on a header (listutil.pages).
function D.pages(lines, n)
  local rows = {}
  for i, l in ipairs(lines) do rows[i] = { k = l.h and "hdr" or "item" } end
  local out, i, total = {}, 1, #lines
  if total == 0 then return { { a = 1, b = 0, rows = {} } } end
  while i <= total do
    local mid = lines[i].d ~= nil
    local size = mid and math.max(1, n - 1) or n
    local sub = {}
    for j = i, total do sub[#sub + 1] = rows[j] end
    local b = i + LU.pages(sub, size)[1].b - 1
    local pr = {}
    if mid then
      local hdr
      for j = i, 1, -1 do if lines[j].h then hdr = lines[j]; break end end
      pr[1] = { h = hdr.h .. " (continued)", key = hdr.key, n = hdr.n, ore = hdr.ore, docks = hdr.docks, folded = false }
    end
    for j = i, b do pr[#pr + 1] = lines[j] end
    out[#out + 1] = { a = i, b = b, rows = pr }
    i = b + 1
  end
  return out
end

-- 'grey' (no rate, auto off) | 'green' (real >= rate) | 'orange'
function D.state(rate, auto, real)
  rate = tonumber(rate) or 0
  if rate == 0 and not auto then return "grey" end
  if (tonumber(real) or 0) >= rate then return "green" end
  return "orange"
end

-- station of a dock: its own station id (d.sid > 0), else the station whose dock_ids list has it, else nil.
-- stations: fleet.stations() rows { id, dock_ids = {ints} }. Ids returned as strings.
function D.station_of(d, stations)
  local sid = tonumber(d.sid)
  if sid and sid > 0 then return tostring(sid) end
  for _, st in ipairs(stations or {}) do
    for _, x in ipairs(st.dock_ids or {}) do
      if tostring(x) == tostring(d.id) then return tostring(st.id) end
    end
  end
  return nil
end

-- Station selector filter: sel nil/'all' -> every dock; 'none' -> docks without a station; else the docks of station id sel.
function D.by_station(docks, sel, stations)
  if sel == nil or sel == "all" then return docks end
  local out = {}
  for _, d in ipairs(docks) do
    local st = D.station_of(d, stations)
    if (sel == "none" and st == nil) or (sel ~= "none" and st == tostring(sel)) then out[#out + 1] = d end
  end
  return out
end

return D
