-- Duplicate ship names (FleetUI): ships sharing a base name get ' <n>' ('Prospector 1/2/3'). Pure N.base / N.plan; N.tick(provider, R) = ship_tags' throttle + renamer queue.
-- base = name minus '[..]' tags and trailing ' <digits>'. Unnumbered ship whose base is shared (>= 2 ships) -> lowest number unused for that base -> rename base..' '..n..(' '..trailing '[..]' tags of the name, if any; tags never dropped).
-- map[id] = { n, base } kept forever (FleetNames.txt 'id|n|base'). Name must equal base..' '..n to count as numbered; any other name is the user's and is never touched.
-- ponytail: a failed rename keeps its entry, so that ship stays bare until the user renames it; add a retry when that bites.
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
local UCS = dofile(SRC .. "uc_store.lua")   -- userConfig.json (section names)
local N = { DATA = SRC .. "../../MSFleet/dlls/", map = {}, loaded = false, at = -1e9, PERIOD = 1, MAX = 3 }

local function trim(s) return (s:gsub("^%s+", ""):gsub("%s+$", "")) end

function N.base(name)
  local s = trim(tostring(name):gsub("%[[^%]]*%]", ""))
  return trim((s:gsub("%s+%d+$", "")))
end

-- ships: { {id, name} } with readable names. map: id -> {n, base}, new entries written here. limit: max new numbers per call.
-- returns renames { {id, name} } (caller queues them).
-- trailing '[..]' tags of a name, in order ('Prospector 1 [TITANIUM]' -> '[TITANIUM]'); kept on the numbered name
function N.suffix(name)
  local s, parts = trim(tostring(name)), {}
  while true do
    local tag = s:match("(%[[^%]]*%])$")
    if not tag then break end
    table.insert(parts, 1, tag)
    s = trim(s:sub(1, #s - #tag))
  end
  return table.concat(parts, " ")
end

function N.plan(ships, map, limit)
  local count, used = {}, {}
  for _, s in ipairs(ships) do
    local b = N.base(s.name)
    count[b] = (count[b] or 0) + 1
  end
  for _, e in pairs(map) do
    used[e.base] = used[e.base] or {}
    used[e.base][e.n] = true
  end
  local order = {}
  for i, s in ipairs(ships) do order[i] = s end
  table.sort(order, function(a, b) return tonumber(a.id) < tonumber(b.id) end)
  local out = {}
  for _, s in ipairs(order) do
    local id, b = tostring(s.id), N.base(s.name)
    if #out >= (limit or math.huge) then break end
    if not map[id] and b ~= "" and count[b] >= 2 then
      used[b] = used[b] or {}
      local n = 1
      while used[b][n] do n = n + 1 end
      used[b][n] = true
      map[id] = { n = n, base = b }
      local tg = N.suffix(s.name)
      out[#out + 1] = { id = id, name = b .. " " .. n .. (tg ~= "" and " " .. tg or "") }
    end
  end
  return out
end

function N.load()
  N.loaded = true
  N.map = {}
  for line in UCS.read_text("FleetNames.txt"):gmatch("[^\n]+") do   -- section names of userConfig.json
    local id, n, b = line:gsub("\r$", ""):match("^(%d+)|(%d+)|(.+)$")
    if id then N.map[id] = { n = tonumber(n), base = b } end
  end
end

-- whole file via tmp + rename (same pattern as ship_tags T.save)
function N.save()
  local ids = {}
  for id in pairs(N.map) do ids[#ids + 1] = id end
  table.sort(ids, function(a, b) return tonumber(a) < tonumber(b) end)
  local rows = {}
  for _, id in ipairs(ids) do rows[#rows + 1] = id .. "|" .. N.map[id].n .. "|" .. N.map[id].base .. "\n" end
  return UCS.write_text("FleetNames.txt", table.concat(rows)) == true
end

-- ships: UI ship rows { id, name }. R = renamer. Unnamed (empty / id-only) rows are never judged.
function N.run(ships, R)
  if not N.loaded then N.load() end
  local live = {}
  for _, s in ipairs(ships) do
    local id, name = tostring(s.id), tostring(s.name or "")
    R.confirm(id, name)
    if name ~= "" and name ~= id then live[#live + 1] = { id = id, name = name } end
  end
  local out = N.plan(live, N.map, N.MAX)
  if #out > 0 then N.save() end   -- entries first, then the renames
  for _, r in ipairs(out) do R.queue("ship", r.id, r.name) end
  return #out
end

function N.tick(provider, R, now)
  now = now or os.clock()
  if now - N.at < N.PERIOD then return 0 end
  N.at = now
  local ok, ships = pcall(provider)
  if not ok or type(ships) ~= "table" then return 0 end
  return N.run(ships, R)
end

return N
