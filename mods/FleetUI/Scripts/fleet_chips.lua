-- Pure helpers for fleet pills, filter chips and fleet name checks. No game access.
local FC = {}

-- first name cut at 14 chars (13 + ellipsis), more = count-1
function FC.pills(names)
  if type(names) ~= "table" or #names == 0 then return nil, 0 end
  local t = tostring(names[1])
  if #t > 14 then t = t:sub(1, 13) .. "…" end
  return t, #names > 1 and (#names - 1) or 0
end

local function w(text, charW) return #text * charW + 22 end

-- chips = { {kind='all'|'none'|'fleet'|'more', text, id, active}... }, k = hidden fleet count
-- filter = nil | {kind='fleet'|'none', id=}
function FC.chips(fleets, counts, filter, avail, charW, max)
  fleets = fleets or {}
  if #fleets == 0 then return {}, 0 end
  counts = counts or {}
  max = max or 10
  local fid = filter and filter.kind == "fleet" and filter.id or nil
  local list = {}
  for i, f in ipairs(fleets) do
    list[i] = { kind = "fleet", id = f.id, text = string.format("%s (%d)", f.name, counts[f.id] or 0), active = (f.id == fid) }
  end
  local used = w("All ships", charW) + w("No fleet", charW) + w("+" .. #list, charW)
  local shown, n = {}, 0
  for i, c in ipairs(list) do
    local cw = w(c.text, charW)
    if n < max and used + cw <= avail then
      shown[#shown + 1] = i; used = used + cw; n = n + 1
    else break end
  end
  -- active fleet always visible: swap in for the last shown chip
  if fid then
    local at; for i, c in ipairs(list) do if c.active then at = i end end
    local vis = false
    for _, i in ipairs(shown) do if i == at then vis = true end end
    if at and not vis then
      if #shown > 0 then shown[#shown] = at else shown[1] = at end
    end
  end
  local out = { { kind = "all", text = "All ships", active = filter == nil } }
  for _, i in ipairs(shown) do out[#out + 1] = list[i] end
  out[#out + 1] = { kind = "none", text = "No fleet", active = filter ~= nil and filter.kind == "none" }
  local k = #list - #shown
  if k > 0 then out[#out + 1] = { kind = "more", text = "+" .. k } end
  return out, k
end

-- clicking the active chip clears; one filter only
function FC.toggle(cur, kind, id)
  if kind == nil or kind == "all" then return nil end
  if cur and cur.kind == kind and (kind == "none" or cur.id == id) then return nil end
  return { kind = kind, id = id }
end

function FC.rename_check(fleets, id, new)
  local s = tostring(new or ""):gsub("%c", " ")
  s = s:match("^%s*(.-)%s*$")
  if s == "" then return false, "empty" end
  for _, f in ipairs(fleets or {}) do
    if f.id ~= id and f.name == s then return false, "duplicate" end
  end
  return true, s
end

function FC.next_name(fleets)
  local used = {}
  for _, f in ipairs(fleets or {}) do used[f.name] = true end
  local n = 1
  while used["Fleet " .. n] do n = n + 1 end
  return "Fleet " .. n
end

return FC
