-- Sector danger config + SectorDanger.txt rows for the Fleet window.
-- Plain module (no UE calls) so tests/test_fleet_danger.py can run it under lua.exe.
-- Prefs: userConfig.json section "danger" (keys level miner haul clean escort; uc_store.lua). Missing key = defaults. The engine re-reads the same section every 2 s.
-- SectorDanger.txt (engine): id|name|count|level|age_s per sector.
local M = {}
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])")
M.DATA = SRC and (SRC .. "../../MSFleet/dlls/") or "ue4ss/Mods/MSFleet/dlls/"   -- same derivation as mine_cfg.lua
M.ROWS_FILE = M.DATA .. "SectorDanger.txt"

M.DEF = { level = 2, miner = 1, haul = 1, clean = 1, escort = 1 }
M.KEYS = { "level", "miner", "haul", "clean", "escort" }   -- serialize order
M.FLAGS = { miner = true, haul = true, clean = true, escort = true }

-- one table for the thresholds: id = danger level, text = selector label
M.levels = {
  { id = 1, text = "Low (1+ enemies)" },
  { id = 2, text = "Medium (5+)" },
  { id = 3, text = "High (15+)" },
}
M.COLOR = { [-1] = "grey", [0] = "grey", [1] = "yellow", [2] = "orange", [3] = "red" }

local function copy(t) local o = {}; for k, v in pairs(t) do o[k] = v end; return o end

-- text -> settings table. nil/empty -> defaults. Bad level -> 2, clamp 1..3. Bad flag -> 1. Unknown keys ignored.
function M.parse(text)
  local out = copy(M.DEF)
  if type(text) ~= "string" or text == "" then return out end
  for line in text:gmatch("[^\r\n]+") do
    local k, v = line:match("^%s*(%w+)%s*=%s*(.-)%s*$")
    if k == "level" then
      local n = tonumber(v)
      if n == nil then out.level = 2 else out.level = math.max(1, math.min(3, math.floor(n))) end
    elseif M.FLAGS[k] then
      out[k] = (v == "0") and 0 or 1
    end
  end
  return out
end

function M.serialize(t)
  local s = {}
  for _, k in ipairs(M.KEYS) do s[#s + 1] = k .. "=" .. tostring(t[k] == nil and M.DEF[k] or t[k]) end
  return table.concat(s, "\n") .. "\n"
end

local function UC() return dofile(SRC .. "uc_store.lua").get() end
function M.read()
  local uc, lines = UC(), {}
  for _, k in ipairs(M.KEYS) do local v = uc.get("danger", k, nil); if v ~= nil then lines[#lines + 1] = k .. "=" .. v end end
  return M.parse(table.concat(lines, "\n"))
end

-- true on success, false on any write failure (store not ready / read-only / write failed). Only keys that differ from the current value are written, to the CURRENT SAVE's override.
function M.write(t)
  local uc, cur = UC(), M.read()
  for _, k in ipairs(M.KEYS) do
    local v = t[k] == nil and M.DEF[k] or t[k]
    if v ~= cur[k] and not uc.set("danger", k, v, "world") then print("[FleetUI] danger write refused: uc.set danger." .. k .. "=" .. tostring(v) .. " (store not ready / read-only / write failed)\n"); return false end
  end
  return true
end

-- Per-ship override of the danger flag: combat.dg_avoid on the SHIP layer of the "ships" doc (set in the ship window; beats the flags above in the engine, precedence unchanged).
-- Shown per role page: only ship-layer values count; group/role/global layers are not counted and never cleared. A ship counts on the page of its role (roles = FleetRoles id->role;
-- no role entry = Miner; escort-file ships without a role entry count as Miner too). Ships no longer owned still count until cleared.
local OWN_KEY = "combat.dg_avoid"
local function SC() return dofile(SRC .. "shipcfg.lua") end
local function role_match(role, r) if role == "Miner" then return r == nil or r == "" or r == "Mine" end return r == role end

-- sorted ship ids (strings) with an own dg_avoid on this role's page
function M.own_ids(role, roles)
  local sc, out = SC(), {}
  local doc = sc.read()
  for id, L in pairs(doc.ship) do
    if type(L[OWN_KEY]) == "boolean" and role_match(role, (roles or {})[tostring(id)]) then out[#out + 1] = tostring(id) end
  end
  table.sort(out)
  return out
end

function M.own_text(n) return n == 1 and "1 ship has its own setting" or (n .. " ships have their own setting") end

-- Clear press: removes combat.dg_avoid from those ships' own layer only (other keys kept), written to the current save's override. true = ok (also when nothing to clear), false = write failed
function M.clear_own(role, roles)
  local sc = SC()
  local ids = M.own_ids(role, roles)
  if #ids == 0 then return true end
  local doc = sc.read()
  for _, id in ipairs(ids) do sc.set(doc, "ship", id, OWN_KEY, nil) end
  return sc.write(doc)
end

local function trim(s) return ((s or ""):match("^%s*(.-)%s*$")) end

-- engine writes the level as text (None/Low/Medium/High, unscanned '?'); numeric still accepted
local LEVEL_TEXT = { None = 0, Low = 1, Medium = 2, High = 3, ["?"] = -1 }

-- rows = rdlines output (arrays of fields). Malformed rows skipped. Known rows first: level desc, count desc, name asc.
-- Unknown sectors (engine writes count=-1, level '?') kept after them, name asc; the UI shows them as '?'.
function M.rows(lines)
  local out = {}
  for _, r in ipairs(lines or {}) do
    local id = trim(r[1])
    local lv = trim(r[4] or "")
    local count, level, age = tonumber(r[3] or ""), LEVEL_TEXT[lv] or tonumber(lv), tonumber(r[5] or "")
    if id ~= "" and count and level and age then
      local unknown = count == -1 and level == -1
      if unknown or (count >= 0 and level >= 0 and level <= 3) then
        out[#out + 1] = { id = id, name = trim(r[2]), count = math.floor(count), level = math.floor(level), age = age, unknown = unknown }
      end
    end
  end
  table.sort(out, function(a, b)
    if a.unknown ~= b.unknown then return b.unknown end
    if not a.unknown then
      if a.level ~= b.level then return a.level > b.level end
      if a.count ~= b.count then return a.count > b.count end
    end
    if a.name ~= b.name then return a.name < b.name end
    return a.id < b.id
  end)
  return out
end

return M
