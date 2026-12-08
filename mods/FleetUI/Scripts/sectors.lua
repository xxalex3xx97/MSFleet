-- Sector list model for the Fleet window (pure Lua, no UE calls: Python model + lua.exe run in tests/test_fleet_ui.py).
-- Sectors row (engine, json rows via fleet.sectors): id|name|ores text|ore item ids comma-sep|sys,chx,chy,chz
local M = {}
local function trim(s) return ((s or ""):match("^%s*(.-)%s*$")) end

M.MINE_SPECIALS = { { id = "none", text = "(none - never warp)" }, { id = "auto", text = "AUTO - closest sector with the ore" } }
M.ATTACK_SPECIALS = { { id = "current", text = "Current sector (where the ship is)" }, { id = "whole", text = "Whole system (may warp to other sectors)" },
  { id = "center", text = "Around group center" }, { id = "hold", text = "Hold position (engage only what comes near)" } }
M.WARP_SPECIALS = { { id = "pinned", text = "Pinned sector (from the map)" } }
M.CLEAN_SPECIALS = { { id = "any", text = "Any sector (most floaters first)" } }

function M.parse(rows)
  local out = {}
  for _, r in ipairs(rows or {}) do
    local id = trim(r[1])
    if id ~= "" then
      local name = trim(r[2]); if name == "" then name = id end
      local ores = {}
      for o in (r[4] or ""):gmatch("[^,]+") do o = trim(o); if o ~= "" then ores[#ores + 1] = o end end
      local at = {}
      for n in (r[5] or ""):gmatch("[^,]+") do at[#at + 1] = tonumber(n) end
      local ok = #at == 4
      for i = 1, 4 do if at[i] == nil then ok = false end end
      -- rocks (col 6, optional): "ITEM_X=12,ITEM_Y=64+" (64+ = capped fallback count, exact otherwise); rk_known = field present and not "-" (the C++ side writes "-" while the rock registry is not usable)
      local rocks, rcap = {}, {}
      for k, n, p in (r[6] or ""):gmatch("([^,=]+)=(%d+)(%+?)") do rocks[k] = tonumber(n); rcap[k] = p == "+" end
      out[#out + 1] = { id = id, name = name, ores = ores, at = ok and at or nil, rocks = rocks, rcap = rcap, rk_known = r[6] ~= nil and r[6] ~= "-" }
    end
  end
  table.sort(out, function(a, b)
    local x, y = a.name:lower(), b.name:lower()
    if x ~= y then return x < y end
    return a.id < b.id
  end)
  return out
end

-- distance between two { sys, chx, chy, chz } chunk positions; '-' when unknown or in different systems
local function kmnum(at, me)
  if not at or not me or at[1] ~= me[1] then return nil end
  local dx, dy, dz = at[2] - me[2], at[3] - me[3], at[4] - me[4]
  return math.floor(math.sqrt(dx * dx + dy * dy + dz * dz) * 2.048 + 0.5)
end
function M.km(at, me)
  local k = kmnum(at, me)
  return k and (k .. " km") or "-"
end

local LEVEL_NAME = { [0] = "None", [1] = "Low", [2] = "Medium", [3] = "High" }

-- ctx (optional): { danger = M.rows-format rows, stations = { {name, sector}, ... }, ores = bool }.
-- Without ctx the old 3-col rows, ores and input order are kept. With ctx: specials first (order kept), then sectors by km asc (unknown last), name, id.
function M.options(secs, me, specials, ctx)
  local out = {}
  for _, s in ipairs(specials or {}) do out[#out + 1] = { id = s.id, text = s.text, cols = s.cols or { s.text }, special = true } end
  local danger, stations = {}, {}
  for _, d in ipairs(ctx and ctx.danger or {}) do danger[d.id] = d end
  for _, st in ipairs(ctx and ctx.stations or {}) do
    if st.sector then
      local list = stations[st.sector] or {}
      list[#list + 1] = st.name
      stations[st.sector] = list
    end
  end
  local sectors = {}
  for _, s in ipairs(secs or {}) do
    local k = kmnum(s.at, me)
    local o = { id = s.id, text = s.name .. " (" .. s.id .. ")", km_num = k, cols = { s.name, s.id, M.km(s.at, me) } }
    if ctx then
      local d = danger[s.id]
      local lvname = d and not d.unknown and LEVEL_NAME[d.level]
      o.risk = lvname and d.level or -1
      o.cols[4] = lvname and (d.count .. " " .. lvname) or "?"
      local sts = stations[tonumber(s.id)] or {}
      local n = #sts
      o.cols[5] = n == 0 and "" or n == 1 and ("1 station: " .. sts[1])
        or n == 2 and ("2 stations: " .. sts[1] .. ", " .. sts[2])
        or (n .. " stations: " .. sts[1] .. ", " .. sts[2] .. " +" .. (n - 2))
      if ctx.ores then
        -- ore strip: o.ores = item keys, o.orenum = count text per icon ("17,208", "64+", "?" when the rock registry is not usable), o.orehl = 1 when the first icon is the ship's ore (ctx.ore), o.none = usable registry and no rocks
        local keys, nums = {}, {}
        local function add(k, t) if #keys < 9 then keys[#keys + 1] = k; nums[#nums + 1] = t end end
        local function fmt(n) local t = tostring(n); local c; repeat t, c = t:gsub("^(%d+)(%d%d%d)", "%1,%2") until c == 0 return t end
        if ctx.ore and s.rk_known then
          add(ctx.ore, fmt(s.rocks[ctx.ore] or 0) .. (s.rcap[ctx.ore] and "+" or ""))
        elseif ctx.ore then
          for _, k in ipairs(s.ores) do if k == ctx.ore then add(k, "?") end end
        end
        if s.rk_known then
          local parts = {}
          for k, n in pairs(s.rocks) do if n > 0 and k ~= ctx.ore then parts[#parts + 1] = { k, n } end end
          table.sort(parts, function(a, b) if a[2] ~= b[2] then return a[2] > b[2] end return a[1] < b[1] end)
          for _, p in ipairs(parts) do add(p[1], fmt(p[2]) .. (s.rcap[p[1]] and "+" or "")) end
        else
          for _, k in ipairs(s.ores) do if k ~= ctx.ore then add(k, "?") end end
        end
        o.ores, o.orenum, o.orehl = keys, nums, (ctx.ore and keys[1] == ctx.ore) and 1 or nil
        o.none = s.rk_known and #keys == 0
      end
    else
      o.ores = s.ores
    end
    sectors[#sectors + 1] = o
  end
  if ctx then table.sort(sectors, function(a, b)
    if a.km_num ~= b.km_num then
      if a.km_num == nil then return false end
      if b.km_num == nil then return true end
      return a.km_num < b.km_num
    end
    local x, y = a.cols[1]:lower(), b.cols[1]:lower()
    if x ~= y then return x < y end
    return a.id < b.id
  end) end
  for _, o in ipairs(sectors) do out[#out + 1] = o end
  return out
end

local LABELS = { auto = "AUTO", current = "Current sector", adjacent = "Current sector", whole = "Whole system", center = "Around group center", pinned = "Pinned sector", any = "Any sector" }
function M.label(id, secs)
  if id == nil or id == "" or id == "none" then return "(none)" end
  if LABELS[id] then return LABELS[id] end
  for _, s in ipairs(secs or {}) do if s.id == id then return s.name .. " (" .. id .. ")" end end
  return id
end

-- Clutter rows (json, via fleet.clutter state_lines) -> { { id, count, at = {sys,chx,chy,chz}|nil } } (rows with a "!"/"#" id or a non-numeric count are skipped)
function M.clutter_parse(rows)
  local out = {}
  for _, r in ipairs(rows or {}) do
    local id, n = trim(r[1]), tonumber(r[2])
    if id ~= "" and id:sub(1, 1) ~= "!" and id:sub(1, 1) ~= "#" and n then
      local at = {}
      for v in (r[3] or ""):gmatch("[^,]+") do at[#at + 1] = tonumber(trim(v)) end
      local ok = #at == 4
      for i = 1, 4 do if at[i] == nil then ok = false end end
      out[#out + 1] = { id = id, count = n, at = ok and at or nil }
    end
  end
  return out
end

-- clutter rows + sectors (Sectors.txt parse) -> rows with count > 0: { id, name, count, at, km }, most floaters first, then name
function M.merge(secs, clut, me)
  local byid = {}
  for _, s in ipairs(secs or {}) do byid[s.id] = s end
  local out = {}
  for _, c in ipairs(clut or {}) do
    if c.count > 0 then
      local s = byid[c.id]
      local at = c.at or (s and s.at)
      out[#out + 1] = { id = c.id, name = s and s.name or ("Sector " .. c.id), count = c.count, at = at, km = M.km(at, me) }
    end
  end
  table.sort(out, function(a, b)
    if a.count ~= b.count then return a.count > b.count end
    local x, y = a.name:lower(), b.name:lower()
    if x ~= y then return x < y end
    return a.id < b.id
  end)
  return out
end

return M
