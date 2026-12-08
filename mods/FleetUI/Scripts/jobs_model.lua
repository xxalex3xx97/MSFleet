-- Pure model for the Fleet tab: role-group select-all. No UE calls (unit-tested with lua.exe, tests/test_fleet_jobs.py).
local J = {}

-- ship status text (MiningStatus.txt simple status, NetShips wait text) -> one of 5 states; no clean mapping -> raw text
function J.state(status)
  local raw = tostring(status or ""):match("^%s*(.-)%s*$")
  local s = raw:lower()
  if s == "" or s == "-" or s == "idle" then return "Idle" end
  if s:find("waiting for dock", 1, true) then return "Waiting dock" end
  if s == "mining" then return "Mining" end
  if s == "traveling" or s == "travelling" then return "Travelling" end
  if s == "unloading" then return "Unloading" end
  return raw
end

-- ore tag as in ship names: '[TITANIUM]' (key from ship_tags.key_of_label when known)
function J.tag(ore, key) return "[" .. (key or tostring(ore):lower():gsub("%s", "")):upper() .. "]" end
-- state word of an engine status: text before the first ':' or '(' ; "" / "-" -> Idle
function J.word(st)
  st = tostring(st or ""):match("^%s*([^:(]-)%s*[:(]") or tostring(st or ""):match("^%s*(.-)%s*$")
  return (st == "" or st == "-") and "Idle" or st
end
-- ore key being handled, from a status text 'Unloading, left: waterice 2472 nickel 3' -> 'waterice'; nil when there is none
function J.handled_ore(status)
  return tostring(status or ""):lower():match("left:%s*(%a+)")
end
-- 'Doing now' for ONE ship: engine status (MiningStatus.txt col 3, or NetShips text) -> short plain text.
-- x = { handled = ore/fuel key being moved now (MiningStatusX col 13), purpose = unload|refuel|park|warp|undock|approach (col 14), detail = MiningStatus.txt col 4 'State: result' }
-- non-Mine roles keep their text; a Mine ship with a target shows its [ORE] tag; unloading another ore than the target -> '[TARGET] Unloading [HANDLED]'
function J.status_text(raw, target_key, role, assign, x)
  raw = tostring(raw or ""):match("^%s*(.-)%s*$")
  if role ~= "Mine" then return raw end
  x = x or {}
  local low, why, det = raw:lower(), x.purpose or "-", tostring(x.detail or ""):lower()
  local t = (assign and assign.ore and assign.ore ~= "") and J.tag(assign.ore, target_key) or nil
  local h = J.handled_ore(raw) or x.handled
  if h == "-" or h == "" then h = nil end
  local ht = h and J.tag(h, h) or nil
  local function w(word, tag) tag = tag or t; return tag and (word .. " " .. tag) or word end
  local base = low:gsub(",%s*left:.*$", "")
  if base == "" or base == "-" or base == "idle" then
    if det:find("no allowed ore", 1, true) then return "Idle: no allowed ore" end
    if det:find("pool rate", 1, true) then return "Idle: no rate/Auto" end
    if det:find("parked", 1, true) then return "Parked" end
    if det:find("no sector has the ore", 1, true) then
      local lst = tostring(x.detail or ""):match("%((rocks:[^)]*)%)")
      return "Idle: no ore" .. (lst and (" (" .. lst .. ")") or "")
    end
    if det:find("no ore", 1, true) then return "Idle: no ore" end
    return w("Idle")
  end
  if base == "mining" then
    if why == "undock" then return "Undocking" end
    return w(why == "approach" and "Approaching rock" or "Mining")
  end
  if base == "traveling" or base == "travelling" then
    if why == "unload" then return w("Traveling to unload") end
    if why == "refuel" then return "Traveling to refuel" end
    if why == "park" then return "Traveling to park" end
    if why == "warp" then return w("Traveling to sector") end
    return w("Traveling")
  end
  if base == "waiting" then
    if why == "refuel" then return "Waiting for dock to refuel" end
    if why == "park" then return "Waiting for dock to park" end
    return w("Waiting for dock")
  end
  if base == "unloading" then
    if why == "park" then return "Parked" end
    if ht and t and ht ~= t then return t .. " Unloading " .. ht end
    return w("Unloading", t or ht)
  end
  if base == "refueling" then return ht and ("Refueling " .. ht) or "Refueling" end
  if base == "collecting" then return w("Collecting ore") end
  if base == "error" then return "Error" end
  return w(J.word(raw))   -- NetShips text etc.: state word + target
end

-- Doing text of a Clean ship: detail = MiningStatus col 4 "<STATE>: cleaning <sector>" / "HALT: Clean done"; raw = simple state word. nil = not a cleaning text
function J.clean_text(raw, detail)
  local d = tostring(detail or "")
  local n = d:match("cleaning (.+)$")
  if n then return "Cleaning " .. n end
  if d:match("Clean done$") then return "Clean done" end
  if tostring(raw or ""):lower() == "collecting" then return "Cleaning" end
  return nil
end

-- role -> { ship ids } for the ships given
function J.role_ids(ships)
  local out = {}
  for _, s in ipairs(ships) do
    out[s.role] = out[s.role] or {}
    table.insert(out[s.role], s.id)
  end
  return out
end

-- role checkbox state: every ship of the role selected (an empty role is never "all")
function J.all_sel(ids, sel)
  if not ids or #ids == 0 then return false end
  for _, id in ipairs(ids) do if not sel[id] then return false end end
  return true
end

-- ids whose selection must change so that all (on) / none (off) of ids are selected
function J.to_change(ids, sel, on)
  local out = {}
  for _, id in ipairs(ids or {}) do if (sel[id] and true or false) ~= on then out[#out + 1] = id end end
  return out
end

return J
