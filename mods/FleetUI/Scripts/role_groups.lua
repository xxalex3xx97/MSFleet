-- Role groups (pure, no engine). FleetRoleGroups.txt: "Role|target|k=v;k=v|id,id"; Role = Attack | Defend | Clean.
local RG = {}
local DEF = {
  Attack = { target = "current", set = { km = 30, pick = "closest", fight = 0, flee = 30, idle = "hold", warp = 0, coop = 0, emer = 0 } },
  Defend = { target = "none",  set = { R = 15, giveup = 25, fight = 0, flee = 30, pick = "closest", ret = 0, loiter = "hold", lkm = 0 } },
  Clean  = { target = "any",   set = { ores = 1, shards = 1, cores = 1 } },
  Haul   = { target = "route", set = { sp = 150, rid = 0 } },
}
RG.ROLES = { "Attack", "Defend", "Clean", "Haul" }
local function trim(s) return (tostring(s or ""):match("^%s*(.-)%s*$")) end
function RG.new(role) local d = DEF[role]; if not d then return nil end; local s = {}; for k, v in pairs(d.set) do s[k] = v end; return { role = role, target = d.target, set = s, ids = {} } end

local function idLess(a, b)
  local x, y = tonumber(a), tonumber(b)
  if x and y and x ~= y then return x < y end
  return a < b
end

-- unknown role / empty target / bad line = skipped. Known keys only; an id seen twice stays in the first group
function RG.parse(text)
  local groups, seen = {}, {}
  for line in (tostring(text or "") .. "\n"):gmatch("(.-)\r?\n") do
    line = trim(line)
    local role, target, kv, ids = line:match("^([^|]*)|([^|]*)|([^|]*)|([^|]*)$")
    role, target = trim(role), trim(target)
    local g = DEF[role] and target ~= "" and RG.new(role)
    if g then
      g.target = target
      for k, v in kv:gmatch("([^;=]+)=([^;]*)") do
        k = trim(k)
        if DEF[role].set[k] ~= nil or (k == "warpkm" and role ~= "Haul") then g.set[k] = tonumber(trim(v)) or trim(v) end
      end
      for id in ids:gmatch("[^,%s]+") do
        if not seen[id] then seen[id] = true; g.ids[#g.ids + 1] = id end
      end
      groups[#groups + 1] = g
    end
  end
  return groups
end

function RG.serialize(groups)
  local lines = {}
  for _, g in ipairs(groups or {}) do
    local keys, kv = {}, {}
    for k in pairs(g.set) do keys[#keys + 1] = k end
    table.sort(keys)
    for _, k in ipairs(keys) do kv[#kv + 1] = k .. "=" .. tostring(g.set[k]) end
    local ids = {}
    for _, id in ipairs(g.ids) do ids[#ids + 1] = tostring(id) end
    table.sort(ids, idLess)
    lines[#lines + 1] = string.format("%s|%s|%s|%s", tostring(g.role), tostring(g.target), table.concat(kv, ";"), table.concat(ids, ","))
  end
  return table.concat(lines, "\n") .. (#lines > 0 and "\n" or "")
end

-- flat index of the group holding id, or nil
function RG.groupOf(groups, id)
  id = tostring(id)
  for i, g in ipairs(groups) do
    for _, x in ipairs(g.ids) do if x == id then return i end end
  end
  return nil
end

function RG.remove(groups, id)
  id = tostring(id)
  for _, g in ipairs(groups) do
    for i = #g.ids, 1, -1 do if g.ids[i] == id then table.remove(g.ids, i) end end
  end
end

function RG.add(groups, idx, id)
  id = tostring(id)
  if not groups[idx] then return end
  RG.remove(groups, id)
  local ids = groups[idx].ids
  ids[#ids + 1] = id
end

-- removes group idx, returns its ids
function RG.del(groups, idx)
  local g = table.remove(groups, idx)
  return g and g.ids or {}
end

-- groups of one role as { g = group, i = flat index }
function RG.ofRole(groups, role)
  local out = {}
  for i, g in ipairs(groups) do if g.role == role then out[#out + 1] = { g = g, i = i } end end
  return out
end

-- row text: "Group n: <target text>, k ships". secs = Sectors list (sector ids, "sector:<id>" allowed); stations = { {id,name} } for "station:<id>"
function RG.label(i, g, secs, stations, cnt)
  local t = tostring(g.target)
  local sid = t:match("^sector:(.+)$") or t
  for _, s in ipairs(secs or {}) do if s.id == sid then t = s.name .. " (" .. sid .. ")" end end
  local stid = t:match("^station:(%d+)")
  if stid then for _, st in ipairs(stations or {}) do if tostring(st.id) == stid then t = st.name end end end
  local n = cnt or #g.ids
  if g.role == "Haul" then return string.format("Convoy %d: route %s, %d %s", i, tostring(g.set.rid), n, n == 1 and "ship" or "ships") end
  return string.format("Group %d: %s, %d %s", i, t, n, n == 1 and "ship" or "ships")
end

function RG.lowId(g) local m = 0; for _, id in ipairs(g.ids or {}) do local n = tonumber(id); if n and (m == 0 or n < m) then m = n end end; return m end

-- settings -> the per-ship file values (fleet_stubs attack_set / defend_set / clean_set)
function RG.vals(g)
  local s = g.set
  local flee = (s.fight == 1 or s.fight == true) and 0 or s.flee
  if g.role == "Attack" then
    local sec = tostring(g.target):match("^%d+$") ~= nil   -- numeric target = sector mission (always warps)
    return { search = g.target, searchKm = s.km, pick = s.pick, flee = flee, idle = s.idle, warp = (sec and 1 or s.warp), mission = sec and 1 or 0, after = "return", coop = (s.coop == 1 or s.coop == true) and 1 or 0, emer = (s.emer == 1 or s.emer == true) and 1 or 0, grp = RG.lowId(g) }
  end
  if g.role == "Defend" then return { anchor = g.target, R = s.R, giveup = s.giveup, flee = flee, pick = s.pick, ["return"] = s.ret, loiter = s.loiter, lkm = s.lkm, grp = RG.lowId(g) } end
  if g.role == "Haul" then return { route = s.rid, spacing = s.sp } end
  return { area = g.target, kinds = ((s.ores == 0) and 0 or 1) + ((s.shards == 0) and 0 or 2) + ((s.cores == 0) and 0 or 4), grp = RG.lowId(g) }
end

return RG
