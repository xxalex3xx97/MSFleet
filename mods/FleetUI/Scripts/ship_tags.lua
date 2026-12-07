-- Ship tags (FleetUI), DISPLAY-ONLY: 'Bob' -> 'Bob [MINER] [TITANIUM]' (role tag for every role, ore tag for Mine with an assigned ore). Written for ore and role, never read for decisions (engine uses names for nothing since 0.8.0). Tags go LAST; only Fleet's own tags are replaced/removed.
-- Ownership: FleetTags.txt '<ship id>|<orekey>' (read by mods/MSFleet/mb_fleettags.hpp). Any other ore tag in the name ('[NICKEL:100]', several ore tags, a tag differing from the entry) = user's: never touched. Exception: one exact tag + own entry = Fleet's (mb_logic.hpp fleet_tag_user_owned, 2026-11-24 deadlock fix).
-- 2026-11-28: FleetTags.txt can be lost. PoolAssign.txt (sid|orekey|dock, what Fleet last pool-assigned) restores a missing entry when the single exact tag equals that ore. Entries are dropped only after the tag was gone for GONE_MAX runs with a readable name; a save never writes fewer entries than were on disk unless a drop was deliberate (force).
-- No game names here: renames go through renamer.lua (MSCore).
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
local MC = dofile(SRC .. "mine_cfg.lua")
local T = { DATA = SRC .. "../../MSFleet/dlls/", own = {}, rown = {}, last = {}, pool = {}, gone = {}, nfile = 0, loaded = false, at = -1e9, PERIOD = 1, MAX = 3, GONE_MAX = 5 }

local KEYS, BY_LABEL = {}, {}
for _, t in ipairs(MC.TARGETS) do
  if t.item and t.id ~= "refuel" then KEYS[t.id] = true; BY_LABEL[t.label:lower()] = t.id end
end
local RT = { Mine = "MINER", Haul = "HAULER", Defend = "DEFENDER", Attack = "ATTACKER", Escort = "ESCORT", Clean = "CLEANER" }
T.RT = RT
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

local function strip(name, rt)
  local s = tostring(name):gsub("%s*%[%s*(%a+)%s*%]", function(w) if KEYS[w:lower()] or (rt and w:upper() == rt) then return "" end end)
  return (s:gsub("^%s+", ""):gsub("%s+$", ""))
end
-- new name or nil when unchanged
function T.desired(name, role, oreKey, opts)
  opts = opts or {}
  local on = opts.on ~= false
  local want = on and RT[role] or nil
  local base = strip(name, opts.rown)
  local new = base
  if want and not (not opts.rown and base:find("%[%s*" .. want .. "%s*%]")) then new = new .. " [" .. want .. "]" end
  if on and role == "Mine" and oreKey and KEYS[oreKey] then new = new .. " [" .. oreKey:upper() .. "]" end
  if new == name or base == "" then return nil end
  return new
end

-- config ui.tags false or tags_off.txt (Mods/FleetUI/) or gen.tags_in_names == false -> off. Cached 5 s (T.enabled_reset() after the cog writes FleetShips.json)
function T.enabled()
  local now = os.clock()
  if T.en_at and now - T.en_at < 5 then return T.en end
  T.en_at = now
  T.FC = T.FC or dofile(SRC .. "fleet_config.lua")
  if not T.FC.on("ui.tags", "../tags_off.txt") then T.en = false; return false end
  local ok, off = pcall(function()
    T.SC = T.SC or dofile(SRC .. "shipcfg.lua")
    return T.SC.get(T.SC.read(), "global", nil, "gen.tags_in_names") == false
  end)
  T.en = not (ok and off)
  return T.en
end
function T.enabled_reset() T.en_at = nil end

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
  local J = dofile(SRC .. "rows_json.lua")
  local rows = J.load_state(T.DATA, "FleetTags", function(text)
    local o = {}
    for line in text:gmatch("[^\n]+") do
      local id, k = line:gsub("\r$", ""):match("^(%d+)|(%a+)$")
      if id then o[#o + 1] = { id = tonumber(id), ore = k } end
    end
    return o
  end)
  for _, r in ipairs(rows) do
    if type(r.id) == "number" and KEYS[r.ore] then T.own[string.format("%d", r.id)] = r.ore end
  end
  local n = 0
  for _ in pairs(T.own) do n = n + 1 end
  T.nfile = n
  T.rload()
  -- PoolAssign.txt: sid|orekey|dock (last pool assignment Fleet made)
  local prow = J.load_state(T.DATA, "PoolAssign", function(text)
    local o = {}
    for line in text:gmatch("[^\n]+") do
      local id, k, d = line:gsub("\r$", ""):match("^(%d+)|(%a+)|(%-?%d+)$")
      if id then o[#o + 1] = { ship = tonumber(id), ore = k, dock = tonumber(d) } end
    end
    return o
  end)
  for _, r in ipairs(prow) do
    if type(r.ship) == "number" and KEYS[r.ore] then T.pool[string.format("%d", r.ship)] = r.ore end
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
  local J = dofile(SRC .. "rows_json.lua")
  local rows = {}
  for _, id in ipairs(ids) do rows[#rows + 1] = { id = tonumber(id), ore = T.own[id] } end
  local ok = pcall(J.write_file, T.DATA .. "FleetTags.json", J.encode(rows))
  if ok then T.nfile = #ids end
  return ok
end

-- FleetRoleTags.txt '<id>|<ROLETAG>': which role tag Fleet wrote (display-only; lets us strip it later)
function T.rload()
  local fh = io.open(T.DATA .. "FleetRoleTags.txt", "r")
  if not fh then return end
  for line in fh:lines() do
    local id, t = line:gsub("\r$", ""):match("^(%d+)|(%u+)$")
    if id then T.rown[id] = t end
  end
  fh:close()
end
function T.rsave()
  local ids = {}
  for id in pairs(T.rown) do ids[#ids + 1] = id end
  table.sort(ids, function(a, b) return tonumber(a) < tonumber(b) end)
  local rows = {}
  for _, id in ipairs(ids) do rows[#rows + 1] = id .. "|" .. T.rown[id] .. "\n" end
  local text, path = table.concat(rows), T.DATA .. "FleetRoleTags.txt"
  return pcall(function()
    local fh = assert(io.open(path .. ".tmp", "w")); fh:write(text); fh:close()
    local sw = pcall(function() os.remove(path); assert(os.rename(path .. ".tmp", path)) end)
    if not sw then local f2 = assert(io.open(path, "w")); f2:write(text); f2:close(); pcall(os.remove, path .. ".tmp") end
  end)
end

-- ships: UI ship rows { id, name, role, assign = { ore } }. R = renamer. Throttled (PERIOD s); at most MAX renames queued per run.
function T.run(ships, R, on)
  local on_ = on ~= false
  if not T.loaded then T.load() end
  local n = 0
  for _, s in ipairs(ships) do
    local id, name = tostring(s.id), tostring(s.name or "")
    R.confirm(id, name)
    if R.pending[id] == nil then
      local readable = name ~= "" and name ~= id   -- empty name = not loaded yet: never judge it
      local tags = T.tags(name)
      local key = on_ and s.role == "Mine" and s.assign and T.key_of_label(s.assign.ore) or nil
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
      local want = on_ and RT[s.role] or nil
      if n < T.MAX and T.fleet_owned(id, name) then
        local new = T.desired(name, s.role, key, { on = on_, rown = T.rown[id] })
        if new and (R.acked or {})[id] ~= new then
          if key then   -- entry first, save, then queue the rename
            local g = tags[1]; T.last[id] = g and g.key or T.last[id]
            T.own[id] = key
            T.save()
          end
          if want and T.rown[id] ~= want then T.rown[id] = want; T.rsave() end
          R.queue("ship", id, new); n = n + 1
        end
      end
      local rt = T.rown[id]
      if rt and readable and not want and not name:find("%[%s*" .. rt .. "%s*%]") then T.rown[id] = nil; T.rsave() end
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
  return T.run(ships, R, T.enabled())
end

return T
