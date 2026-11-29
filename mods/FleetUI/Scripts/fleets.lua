-- Pure helpers for the game's fleets as delivered by MSCore.fleets.list()/caps(). No game access.
local FL = {}

-- raw = list of {id,name,ships}; skips entries without id/name; ids -> strings; ship ids deduped, order kept
function FL.parse(raw)
  local out = {}
  if type(raw) ~= "table" then return out end
  for _, r in ipairs(raw) do
    if type(r) == "table" and r.id ~= nil and r.name ~= nil and type(r.id) ~= "table" and type(r.name) ~= "table" then
      local ships, seen = {}, {}
      if type(r.ships) == "table" then
        for _, s in ipairs(r.ships) do
          if type(s) ~= "table" and s ~= nil then
            s = tostring(s)
            if not seen[s] then seen[s] = true; ships[#ships + 1] = s end
          end
        end
      end
      out[#out + 1] = { id = tostring(r.id), name = tostring(r.name), ships = ships }
    end
  end
  return out
end

-- shipId -> { fleet index... }
function FL.by_ship(fleets)
  local m = {}
  for i, f in ipairs(fleets or {}) do
    for _, s in ipairs(f.ships or {}) do
      local t = m[s]; if not t then t = {}; m[s] = t end
      t[#t + 1] = i
    end
  end
  return m
end

function FL.caps(raw)
  if type(raw) ~= "table" then return { read = false, write = false } end
  return { read = raw.read == true, write = raw.write == true }
end

-- one string for change detection
function FL.sig(fleets)
  local p = {}
  for _, f in ipairs(fleets or {}) do
    p[#p + 1] = tostring(f.id) .. "|" .. tostring(f.name) .. "|" .. table.concat(f.ships or {}, ",")
  end
  return table.concat(p, ";")
end

return FL
