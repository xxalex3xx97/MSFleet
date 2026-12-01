-- FleetShips.json codec + storage (per-ship settings). Plain module (no UE calls), model of mods/MSFleet/mb_shipcfg.hpp: same strict schema.
-- doc = { global = {key=scalar}, role = {name={key=scalar}}, group = {...}, ship = {["<id>"]={...}} }. Scalars: number, string, boolean. Absent = inherit.
-- Lua is the only writer; the engine reads on mtime change. Any decode problem = nil/empty doc = everything inherits.
local M = {}
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])")
M.DATA = SRC and (SRC .. "../../MSFleet/dlls/") or "ue4ss/Mods/MSFleet/dlls/"   -- same derivation as mine_cfg.lua
M.FILE = M.DATA .. "FleetShips.json"
M.PAGES = { "fuel", "move", "dock", "combat", "role", "gen" }
M.MAXBYTES = 1048576
local LAYERS = { "role", "group", "ship" }

function M.empty() return { global = {}, role = {}, group = {}, ship = {} } end

-- decode: strict, scalars only, fixed depth. Returns doc or nil on ANY problem.
function M.decode(text)
  if type(text) ~= "string" or #text > M.MAXBYTES then return nil end
  if text:sub(1, 3) == "\239\187\191" then text = text:sub(4) end
  local i, n = 1, #text
  local function ws() i = text:find("[^ \t\r\n]", i) or n + 1 end
  local function eat(c) ws(); if text:sub(i, i) == c then i = i + 1; return true end return false end
  local ESC = { ['"'] = '"', ["\\"] = "\\", ["/"] = "/", n = "\n", t = "\t", r = "\r" }
  local function str()
    ws(); if text:sub(i, i) ~= '"' then return nil end
    i = i + 1
    local o = {}
    while i <= n do
      local c = text:sub(i, i); i = i + 1
      if c == '"' then return table.concat(o) end
      if c == "\\" then
        local e = ESC[text:sub(i, i)]; i = i + 1
        if not e then return nil end
        o[#o + 1] = e
      elseif c:byte() < 0x20 then return nil
      else o[#o + 1] = c end
    end
    return nil
  end
  local NULL = {}
  local function val()   -- scalar or NULL, nil = error
    ws()
    local c = text:sub(i, i)
    if c == '"' then return str() end
    if text:sub(i, i + 3) == "true" then i = i + 4; return true end
    if text:sub(i, i + 4) == "false" then i = i + 5; return false end
    if text:sub(i, i + 3) == "null" then i = i + 4; return NULL end
    local m = text:match("^-?%d[%d%.eE%+%-]*", i)
    if not m then return nil end
    local d = tonumber(m)
    if not d or d ~= d or d == math.huge or d == -math.huge then return nil end
    i = i + #m
    return d
  end
  local function layer(L)
    if not eat("{") then return false end
    if eat("}") then return true end
    repeat
      local k = str(); if not k or not eat(":") then return false end
      local v = val(); if v == nil then return false end
      if v == NULL then L[k] = nil else L[k] = v end
    until not eat(",")
    return eat("}")
  end
  local function layers(M2)
    if not eat("{") then return false end
    if eat("}") then return true end
    repeat
      local k = str(); if not k or not eat(":") then return false end
      M2[k] = M2[k] or {}
      if not layer(M2[k]) then return false end
    until not eat(",")
    return eat("}")
  end
  local d = M.empty()
  if not eat("{") then return nil end
  if not eat("}") then
    repeat
      local k = str(); if not k or not eat(":") then return nil end
      if k == "global" then if not layer(d.global) then return nil end
      elseif k == "role" or k == "group" or k == "ship" then if not layers(d[k]) then return nil end
      elseif val() == nil then return nil end
    until not eat(",")
    if not eat("}") then return nil end
  end
  ws()
  if i <= n then return nil end
  return d
end

-- encode: order v,global,role,group,ship; sorted keys; one line + \n. nil on unsupported value / control char.
function M.encode(doc)
  if type(doc) ~= "table" then return nil end
  local bad = false
  local EN = { ['"'] = '\\"', ["\\"] = "\\\\", ["\n"] = "\\n", ["\t"] = "\\t", ["\r"] = "\\r" }
  local function q(s)
    if s:find("[\0-\8\11\12\14-\31]") then bad = true; return '""' end
    return '"' .. s:gsub('[%c"\\]', EN) .. '"'
  end
  local function sv(v)
    local t = type(v)
    if t == "boolean" then return tostring(v) end
    if t == "string" then return q(v) end
    if t == "number" and v == v and v ~= math.huge and v ~= -math.huge then return string.format("%.14g", v) end
    bad = true; return "0"
  end
  local function sorted(t) local ks = {}; for k in pairs(t) do ks[#ks + 1] = k end; table.sort(ks); return ks end
  local function layer(L)
    local p = {}
    for _, k in ipairs(sorted(L)) do p[#p + 1] = q(k) .. ":" .. sv(L[k]) end
    return "{" .. table.concat(p, ",") .. "}"
  end
  local parts = { '"v":1', '"global":' .. layer(doc.global or {}) }
  for _, name in ipairs(LAYERS) do
    local p, src = {}, doc[name] or {}
    for _, k in ipairs(sorted(src)) do if next(src[k]) then p[#p + 1] = q(k) .. ":" .. layer(src[k]) end end
    parts[#parts + 1] = '"' .. name .. '":{' .. table.concat(p, ",") .. "}"
  end
  if bad then return nil end
  return "{" .. table.concat(parts, ",") .. "}\n"
end

local function slurp(p) local f = io.open(p, "rb"); if not f then return nil end local d = f:read("*a"); f:close(); return d end
local function put(path, s)
  local fh = io.open(path, "wb")
  if not fh then return false end
  local ok = fh:write(s)
  fh:close()
  return ok ~= nil
end

-- read: doc, "ok" | "missing" | "corrupt". Missing/corrupt main file falls back to <file>.bak (left by a crash mid-write).
local corrupt = false
function M.read()
  local s = slurp(M.FILE)
  local d = s and M.decode(s)
  if d then corrupt = false; return d, "ok" end
  local b = slurp(M.FILE .. ".bak")
  local bd = b and M.decode(b)
  if bd then corrupt = false; return bd, "ok" end
  if s == nil then corrupt = false; return M.empty(), "missing" end
  corrupt = true
  return M.empty(), "corrupt"
end

-- write: tmp (verified) -> bak -> remove -> rename, same as mine_cfg.lua M.write. First write after a corrupt read keeps the bad file as .corrupt.
function M.write(doc)
  local s = M.encode(doc)
  if not s or #s > M.MAXBYTES then return false end
  local F, tmp, bak = M.FILE, M.FILE .. ".tmp", M.FILE .. ".bak"
  local function fail() os.remove(tmp); os.remove(bak); return false end
  if not put(tmp, s) or slurp(tmp) ~= s then return fail() end
  local old = slurp(F)
  if old == nil and os.rename(F, F) then return fail() end
  if corrupt and old ~= nil then put(F .. ".corrupt", old); corrupt = false end
  if old ~= nil and (not put(bak, old) or slurp(bak) ~= old) then return fail() end
  if old ~= nil and not os.remove(F) then return fail() end
  if os.rename(tmp, F) then os.remove(bak); return true end
  if put(F, s) then os.remove(tmp); os.remove(bak); return true end
  if old ~= nil then put(F, old) end
  os.remove(tmp)
  if old ~= nil and slurp(F) == old then os.remove(bak) end
  return false
end

-- helpers. scope = "global" (name ignored) | "role" | "group" | "ship" (name = role/group name or ship id).
local function lay(doc, scope, name, create)
  if scope == "global" then return doc.global end
  local t = doc[scope]; if not t then return nil end
  name = tostring(name)
  if not t[name] and create then t[name] = {} end
  return t[name]
end
function M.get(doc, scope, name, key) local L = lay(doc, scope, name); return L and L[key] end
-- set: v nil removes the key and prunes an emptied layer. Only number/string/boolean stored; anything else returns false.
function M.set(doc, scope, name, key, v)
  local t = type(v)
  if v ~= nil and t ~= "number" and t ~= "string" and t ~= "boolean" then return false end
  if v == nil then
    local L = lay(doc, scope, name)
    if L then L[key] = nil; if scope ~= "global" and not next(L) then doc[scope][tostring(name)] = nil end end
    return true
  end
  lay(doc, scope, name, true)[key] = v
  return true
end
-- count: number of keys of page ("fuel", ...) set on that ship's own layer (dot on the page button).
function M.count(doc, sid, page)
  local L, c, p = doc.ship[tostring(sid)], 0, page .. "."
  if L then for k in pairs(L) do if k:sub(1, #p) == p then c = c + 1 end end end
  return c
end
function M.reset_ship(doc, sid) doc.ship[tostring(sid)] = nil end

-- flag: bool key for ship sid: ship layer first, then global. nil = unset (inherit/default on).
local function flag(doc, sid, key)
  if sid ~= nil then local v = M.get(doc, "ship", sid, key); if type(v) == "boolean" then return v end end
  local g = M.get(doc, "global", nil, key); if type(g) == "boolean" then return g end
  return nil
end

-- drop_start: removes the "start" step of every ship whose gen.autostart_role is false (ship layer, then global) from a mine start plan. Missing key = keep.
function M.drop_start(doc, plan)
  local out = {}
  for _, e in ipairs(plan) do
    if not (e.kind == "start" and flag(doc, e.id, "gen.autostart_role") == false) then out[#out + 1] = e end
  end
  return out
end

-- role_start: what a role change starts for ship sid when gen.autostart_role is on (ship layer, then global; missing = on). "clean"=clean_go, "resume"=escort_on, nil=nothing (Mine: drop_start plan; Attack/Defend: role_set already sends escort_on).
function M.role_start(doc, role, sid)
  if flag(doc, sid, "gen.autostart_role") == false then return nil end
  if role == "Clean" then return "clean" end
  if role == "Escort" or role == "Haul" then return "resume" end
  return nil
end

return M
