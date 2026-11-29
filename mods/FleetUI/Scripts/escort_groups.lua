-- Escort groups (pure, no engine). FleetEscort.txt: one line per group "target|dist|form|id,id[|stance|recall|flee|lite]"; target = "captain" or a ship id.
-- Legacy file: one bare id per line -> merged into the first group (created as captain/default if none).
local EG = {}
EG.DEFAULT_DIST = 300 -- same value as ESC_DIST_DEF in fleet_ui.lua
EG.DEFAULT_FORM = "diamond"

local function trim(s) return (tostring(s or ""):match("^%s*(.-)%s*$")) end

function EG.new(target, dist, form)
  return { target = target or "captain", dist = dist or EG.DEFAULT_DIST, form = form or EG.DEFAULT_FORM, stance = "stay", flee = 30, lite = 2, ids = {} }
end

function EG.groupOf(groups, id)
  id = tostring(id)
  for i, g in ipairs(groups) do
    for _, x in ipairs(g.ids) do if x == id then return i end end
  end
  return nil
end

function EG.remove(groups, id)
  id = tostring(id)
  for _, g in ipairs(groups) do
    for i = #g.ids, 1, -1 do if g.ids[i] == id then table.remove(g.ids, i) end end
  end
end

function EG.add(groups, idx, id)
  id = tostring(id)
  if not groups[idx] then return end
  EG.remove(groups, id)
  local ids = groups[idx].ids
  ids[#ids + 1] = id
end

function EG.del(groups, idx)
  local g = table.remove(groups, idx)
  return g and g.ids or {}
end

function EG.parse(text)
  local groups, seen, legacy = {}, {}, {}
  for line in (tostring(text or "") .. "\n"):gmatch("(.-)\r?\n") do
    line = trim(line)
    if line ~= "" then
      local g
      if not line:find("|", 1, true) then
        if line:match("^[%w_%-]+$") then legacy[#legacy + 1] = line end
      else
        local t, d, f, ids, rest = line:match("^([^|]*)|([^|]*)|([^|]*)|([^|]*)(.*)$")
        if t and trim(t) ~= "" and tonumber(d) then
          g = EG.new(trim(t), tonumber(d), trim(f) ~= "" and trim(f) or EG.DEFAULT_FORM)
          local f = {}   -- optional fields after the ids: stance | recall | flee
          for p in (rest:sub(2) .. "|"):gmatch("([^|]*)|") do f[#f + 1] = trim(p) end
          g.stance = f[1] == "break" and "break" or "stay"
          g.recall = tonumber(f[2])
          g.flee = math.max(0, math.min(100, math.floor(tonumber(f[3]) or 30)))
          g.lite = math.max(0, math.min(10, math.floor(tonumber(f[4]) or 2)))
          for id in ids:gmatch("[^,%s]+") do
            if not seen[id] then seen[id] = true; g.ids[#g.ids + 1] = id end
          end
          groups[#groups + 1] = g
        end
      end
    end
  end
  if #legacy > 0 then
    if not groups[1] then groups[1] = EG.new() end
    for _, id in ipairs(legacy) do
      if not seen[id] then seen[id] = true; local ids = groups[1].ids; ids[#ids + 1] = id end
    end
  end
  return groups
end

local function idLess(a, b)
  local x, y = tonumber(a), tonumber(b)
  if x and y and x ~= y then return x < y end
  return a < b
end

function EG.serialize(groups)
  local lines = {}
  for _, g in ipairs(groups or {}) do
    local ids = {}
    for _, id in ipairs(g.ids) do ids[#ids + 1] = tostring(id) end
    table.sort(ids, idLess)
    local tail = ""   -- 6th recall, 7th flee, 8th lite: written only when not default
    if (g.recall and g.recall ~= 0) or (g.flee ~= nil and g.flee ~= 30) or (g.lite ~= nil and g.lite ~= 2) then
      tail = "|" .. (g.recall and g.recall ~= 0 and tostring(g.recall) or "") .. "|" .. tostring(g.flee or 30) .. ((g.lite ~= nil and g.lite ~= 2) and ("|" .. tostring(g.lite)) or "")
    end
    lines[#lines + 1] = string.format("%s|%s|%s|%s|%s%s", tostring(g.target), tostring(g.dist), tostring(g.form), table.concat(ids, ","), tostring(g.stance or "stay"), tail)
  end
  return table.concat(lines, "\n") .. (#lines > 0 and "\n" or "")
end

-- nameFn(shipId) -> display name of the target ship
function EG.label(i, g, nameFn)
  local who = g.target == "captain" and "You (Captain)" or tostring(nameFn and nameFn(g.target) or g.target)
  local n = #g.ids
  return string.format("Group %d: follows %s, %d %s", i, who, n, n == 1 and "ship" or "ships")
end

-- free-ships rule. role None/Defend/Attack/Escort only (never Mine/Haul/other).
-- inGroup = ship is in some escort group (not the selected one). escState = EscortState state ("" = unknown).
-- a grouped ship is offered only when its escort is not running: state "paused" (parked/stopped) or "" (no state = idle).
local OFFER_ROLE = { None = true, Defend = true, Attack = true, Escort = true }
function EG.offer(role, inGroup, escState)
  if not OFFER_ROLE[role or "None"] then return false end
  if not inGroup then return true end
  return escState == nil or escState == "" or escState == "paused"
end

return EG
