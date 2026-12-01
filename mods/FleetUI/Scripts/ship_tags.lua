-- Ship ore tags (FleetUI): since 2026-12-01 Fleet NO LONGER writes '[KEY]' tags (names are display-only); it only strips its own old '[KEY]' tags ('Bob [TITANIUM]' -> 'Bob'). User-typed tags are never touched.
-- Ownership: FleetTags.txt '<ship id>|<orekey>' (read by mods/MSFleet/mb_fleettags.hpp). Any other ore tag in the name ('[NICKEL:100]', several ore tags, a tag differing from the entry) = user's: never touched. Exception: one exact tag + own entry = Fleet's (mb_logic.hpp fleet_tag_user_owned, 2026-11-24 deadlock fix).
-- 2026-11-28: FleetTags.txt can be lost. PoolAssign.txt (sid|orekey|dock, what Fleet last pool-assigned) restores a missing entry when the single exact tag equals that ore. Entries are dropped only after the tag was gone for GONE_MAX runs with a readable name; a save never writes fewer entries than were on disk unless a drop was deliberate (force).
-- No game names here: renames go through renamer.lua (MSCore).
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
local MC = dofile(SRC .. "mine_cfg.lua")
local T = { DATA = SRC .. "../../MSFleet/dlls/", own = {}, last = {}, pool = {}, gone = {}, nfile = 0, loaded = false, at = -1e9, PERIOD = 1, MAX = 3, GONE_MAX = 5 }

local KEYS, BY_LABEL = {}, {}
for _, t in ipairs(MC.TARGETS) do
  if t.item and t.id ~= "refuel" then KEYS[t.id] = true; BY_LABEL[t.label:lower()] = t.id end
end
function T.key_of_label(l) return BY_LABEL[tostring(l or ""):lower()] end

-- ore brackets of a name: list of { key, exact } ('[TITANIUM]' exact; '[NICKEL:100]' not)
function T.tags(name)
  local out = {}
  for body in tostring(name):gmatch("%[([^%]]*)%]") do
    local w, rest = body:match("^%s*([%a]+)%s*(.-)%s*$")
    w = w and w:lower()
    if w and KEYS[w] then out[#out + 1] = { key = w, exact = (rest == "") } end
  end
  return out
end

local function strip(name)   -- drop every exact known '[KEY]' (and the space before it)
  local s = tostring(name):gsub("%s*%[%s*(%a+)%s*%]", function(w) if KEYS[w:lower()] then return "" end end)
  return (s:gsub("^%s+", ""):gsub("%s+$", ""))
end

-- new name or nil when unchanged
function T.desired(name, role, oreKey)
  local base = strip(name)
  local new = (role == "Mine" and oreKey and KEYS[oreKey]) and (base .. " [" .. oreKey:upper() .. "]") or base
  if new == name or base == "" then return nil end
  return new
end

-- may Fleet touch this name? no ore tags, or only its own ones (entry / last tag it wrote)
function T.fleet_owned(id, name)
  local tags = T.tags(name)
  if T.own[id] and #tags == 1 and tags[1].exact then return true end   -- own entry: any single exact tag is Fleet's
  for _, g in ipairs(tags) do
    if not (g.exact and (g.key == T.own[id] or g.key == T.last[id])) then return false end
  end
  return true
end

-- ---- FleetTags.txt ----
function T.load()
  T.loaded = true
  local fh = io.open(T.DATA .. "FleetTags.txt", "r")
  if fh then
    for line in fh:lines() do
      local id, k = line:gsub("\r$", ""):match("^(%d+)|(%a+)$")
      if id and KEYS[k] then T.own[id] = k end
    end
    fh:close()
  end
  local n = 0
  for _ in pairs(T.own) do n = n + 1 end
  T.nfile = n
  -- PoolAssign.txt: sid|orekey|dock (last pool assignment Fleet made)
  local pa = io.open(T.DATA .. "PoolAssign.txt", "r")
  if pa then
    for line in pa:lines() do
      local id, k = line:gsub("\r$", ""):match("^(%d+)|(%a+)|%-?%d+$")
      if id and KEYS[k] then T.pool[id] = k end
    end
    pa:close()
  end
end
-- whole file via tmp + rename; Lua io only. Refuses to write fewer entries than were on disk unless force (a deliberate drop).
function T.save(force)
  local ids = {}
  for id in pairs(T.own) do ids[#ids + 1] = id end
  if #ids < T.nfile and not force then
    print("[FLEET] FleetTags save refused: " .. T.nfile .. " -> " .. #ids .. " entries\n")
    return false
  end
  table.sort(ids, function(a, b) return tonumber(a) < tonumber(b) end)
  local rows = {}
  for _, id in ipairs(ids) do rows[#rows + 1] = id .. "|" .. T.own[id] .. "\n" end
  local text, path = table.concat(rows), T.DATA .. "FleetTags.txt"
  local ok = pcall(function()
    local fh = assert(io.open(path .. ".tmp", "w")); fh:write(text); fh:close()
    local sw = pcall(function() os.remove(path); assert(os.rename(path .. ".tmp", path)) end)
    if not sw then local f2 = assert(io.open(path, "w")); f2:write(text); f2:close(); pcall(os.remove, path .. ".tmp") end
  end)
  if ok then T.nfile = #ids end
  return ok
end

-- ships: UI ship rows { id, name, role, assign = { ore } }. R = renamer. Throttled (PERIOD s); at most MAX renames queued per run.
function T.run(ships, R)
  if not T.loaded then T.load() end
  local n = 0
  for _, s in ipairs(ships) do
    local id, name = tostring(s.id), tostring(s.name or "")
    R.confirm(id, name)
    if R.pending[id] == nil then
      local readable = name ~= "" and name ~= id   -- empty name = not loaded yet: never judge it
      local tags = T.tags(name)
      local key = nil   -- 2026-12-01: ship names are display-only, Fleet no longer writes ore tags (allowed ores = FleetShips.json role.ores); it only strips its own old tags
      if readable and not T.own[id] and #tags == 1 and tags[1].exact and T.pool[id] == tags[1].key then
        T.own[id] = tags[1].key; T.save()   -- entry lost, but the pool says Fleet wrote this ore
        print("[FLEET] FleetTags restore id=" .. id .. " ore=" .. tags[1].key .. "\n")
      end
      -- our tag is gone and not wanted: drop the entry only after GONE_MAX runs in a row
      local gone = T.own[id] and readable and #tags == 0 and not key and not (s.role == "Mine" and not s.assign)
      if gone then
        T.gone[id] = (T.gone[id] or 0) + 1
        if T.gone[id] >= T.GONE_MAX then
          T.gone[id] = nil; T.own[id] = nil
          print("[FLEET] FleetTags drop id=" .. id .. " why=tag gone " .. T.GONE_MAX .. " runs\n")
          T.save(true)
        end
      else T.gone[id] = nil end
      if n < T.MAX and T.fleet_owned(id, name) then
        local new = T.desired(name, s.role, key)
        if new and (R.acked or {})[id] ~= new then
          if key then   -- entry first, save, then queue the rename
            local g = tags[1]; T.last[id] = g and g.key or T.last[id]
            T.own[id] = key
            T.save()
          end
          R.queue("ship", id, new); n = n + 1
        end
      end
    end
  end
  return n
end

function T.tick(provider, R, now)
  now = now or os.clock()
  if now - T.at < T.PERIOD then return 0 end
  T.at = now
  local ok, ships = pcall(provider)
  if not ok or type(ships) ~= "table" then return 0 end
  return T.run(ships, R)
end

return T
