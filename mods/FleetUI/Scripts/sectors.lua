-- Sector list model for the Fleet window (pure Lua, no UE calls: Python model + lua.exe run in tests/test_fleet_ui.py).
-- Sectors.txt row (engine): id|name|ores text|ore item ids comma-sep|sys,chx,chy,chz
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
      out[#out + 1] = { id = id, name = name, ores = ores, at = ok and at or nil }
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
function M.km(at, me)
  if not at or not me or at[1] ~= me[1] then return "-" end
  local dx, dy, dz = at[2] - me[2], at[3] - me[3], at[4] - me[4]
  return math.floor(math.sqrt(dx * dx + dy * dy + dz * dz) * 2.048 + 0.5) .. " km"
end

function M.options(secs, me, specials)
  local out = {}
  for _, s in ipairs(specials or {}) do out[#out + 1] = { id = s.id, text = s.text, cols = { s.text }, special = true } end
  for _, s in ipairs(secs or {}) do
    out[#out + 1] = { id = s.id, text = s.name .. " (" .. s.id .. ")", cols = { s.name, s.id, M.km(s.at, me) }, ores = s.ores }
  end
  return out
end

local LABELS = { auto = "AUTO", current = "Current sector", adjacent = "Current sector", whole = "Whole system", center = "Around group center", pinned = "Pinned sector", any = "Any sector" }
function M.label(id, secs)
  if id == nil or id == "" or id == "none" then return "(none)" end
  if LABELS[id] then return LABELS[id] end
  for _, s in ipairs(secs or {}) do if s.id == id then return s.name .. " (" .. id .. ")" end end
  return id
end

-- Clutter.txt rows -> { { id, count, at = {sys,chx,chy,chz}|nil } } (rows with a "!"/"#" id or a non-numeric count are skipped)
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
