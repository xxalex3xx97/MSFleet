-- user_config.lua: Lua side of userConfig.json (the single settings file; C++ side = mods/MSFleet/mb_ucore.hpp, same format and rules).
-- FILE: {"version":1,"global":{<section>:<value>},"worlds":{<key>:{<section>:<value>}},"imported":{...}}. Effective = world section, else global, else the caller's default.
-- KINDS: K keyed scalars (section = {key = "text"}; world overrides single keys; values are stored as strings)  R rows (array; world replaces whole)
--        T text blob (string)  N nested doc (any JSON; world replaces whole). A present-but-empty world section is a real override.
-- The legacy-file importer is C++ only: ready() stays false until the file has "imported" (opts.wait_import = false skips that wait).
-- WORLD KEY: MSCore.world.key() -> key, ready and MSCore.world.gen(). No MSCore (or no world API) = key "_default", ready. Not ready: reads use global, writes return false.
-- WRITES: read-modify-write of the file on every write (C++ writes it too), atomic (tmp then rename, target removed first: Windows rename does not replace).
-- API: init(opts) ready key gen get section text ini_text set set_section clear rename_new on_change poll. Plain module (no UE calls); tests/test_fleet_userconfig.py.
-- NOT wired into the UI yet (slice S3b). Plain Lua, dofile'd like the other FleetUI modules (global SRC = Scripts folder).
local M = {}

local J, S = nil, nil
local function log(msg) if S and S.log then S.log(msg) else print("[userconfig] " .. msg .. "\n") end end

local function stamp() return (S and S.stamp and S.stamp()) or os.date("%Y%m%d-%H%M%S") end

-- ---------------------------------------------------------------- files
local function read_file(p)
  local f = io.open(p, "rb")
  if not f then return nil end
  local s = f:read("a"); f:close()
  return s
end
local function exists(p) local f = io.open(p, "rb"); if f then f:close(); return true end; return false end
local function write_atomic(p, data)
  local tmp = p .. ".tmp"
  local f = io.open(tmp, "wb")
  if not f then return false end
  local ok = f:write(data); f:close()
  if not ok then os.remove(tmp); return false end
  os.remove(p)
  if not os.rename(tmp, p) then os.remove(tmp); return false end
  return true
end
local function unique(p)
  if not exists(p) then return p end
  for n = 1, 9999 do if not exists(p .. "." .. n) then return p .. "." .. n end end
  return p
end

local function empty_root() return { version = 1, global = {}, worlds = {} } end
local function deep(v)
  if type(v) ~= "table" or v == J.null then return v end
  local c = {}
  for k, x in pairs(v) do c[k] = deep(x) end
  return setmetatable(c, getmetatable(v))
end

-- ---------------------------------------------------------------- load
-- Reads S.path into S.root. Missing/blank = empty. Unparseable or wrong shape = copy to userConfig.<stamp>.bad (counter suffix, never overwrites) + empty.
-- version > 1 = readonly (logged once).
local function reload()
  S.root = empty_root(); S.readonly = false
  local txt = read_file(S.path)
  S.raw = txt
  if not txt or not txt:find("[^ \t\r\n]") then return end
  local v, err = J.decode(txt)
  local ok = v ~= nil and J.is_obj(v)
  if ok then
    ok = (v.global == nil or J.is_obj(v.global)) and (v.worlds == nil or J.is_obj(v.worlds))
      and (v.version == nil or type(v.version) == "number")
  end
  if not ok then
    local dir = S.path:match("^(.*[/\\])") or ""
    local bad = unique(dir .. "userConfig." .. stamp() .. ".bad")
    local f = io.open(bad, "wb")
    if f then f:write(txt); f:close() end
    log("userConfig.json corrupt (" .. tostring(err or "wrong shape") .. "), copied to " .. (bad:match("[^/\\]+$") or bad) .. ", using empty config")
    return
  end
  v.global = v.global or {}; v.worlds = v.worlds or {}
  if (v.version or 1) > 1 then
    S.readonly = true
    if not S.ver_logged then S.ver_logged = true; log("userConfig.json version " .. tostring(v.version) .. " is newer than 1: read-only") end
  else v.version = 1 end
  S.root = v
end

-- ---------------------------------------------------------------- world key
-- MSCore.world: the global MSCore when this Lua state has one, else the module FleetUI loaded with require("mscore") (fleet_win.lua keeps it as a module, not a global, so rawget(_G,"MSCore") alone is nil here and every save fell back to "_default")
local function find_world()
  local mc = rawget(_G, "MSCore")
  if type(mc) == "table" and type(mc.world) == "table" and mc.world.key then return mc.world end
  local pm = package and package.loaded and package.loaded["mscore"]
  if type(pm) == "table" and type(pm.world) == "table" and pm.world.key then return pm.world end
  return nil
end
local function world_state()   -- key, ready, gen
  if not S.world and not S.explicit then S.world = find_world() end   -- the module may load after the store: look again until found
  local w = S.world
  if not (w and w.key) then return "_default", true, 0 end
  local ok, k, r = pcall(w.key)
  local gen = 0
  if w.gen then local ok2, g = pcall(w.gen); if ok2 and type(g) == "number" then gen = g end end
  if not ok or type(k) ~= "string" or k == "" then return S.lastkey or "_default", false, gen end
  S.lastkey = k
  return k, r ~= false, gen
end

-- ---------------------------------------------------------------- API
-- opts: path (userConfig.json, required), world ({key=,gen=}, default MSCore.world when present), log(msg), stamp() -> text, json (codec), wait_import (default true)
function M.init(opts)
  J = opts.json or dofile((rawget(_G, "SRC") or "") .. "ucjson.lua")
  local w = opts.world
  local explicit = w ~= nil
  if w == nil then w = find_world() end
  S = { path = opts.path, world = w, explicit = explicit, log = opts.log, stamp = opts.stamp, wait_import = opts.wait_import ~= false, cbs = {} }
  reload()
  S.lk, S.lr, S.lg = world_state()
  return true
end

function M.key() local k = world_state(); return k end
function M.gen() local _, _, g = world_state(); return g end
function M.ready()
  if not S then return false end
  local _, r = world_state()
  if not r then return false end
  if S.wait_import and S.root.imported == nil then return false end
  return true
end
-- world used for reads: current key when the world is ready, else global only
local function rworld() local k, r = world_state(); return r and k or "" end

local function sec_of(root, world, sec)
  if world ~= "" then
    local w = root.worlds[world]
    if J.is_obj(w) and w[sec] ~= nil then return w[sec] end
  end
  return root.global[sec]
end
local function scalar(v)
  if type(v) == "string" then return v end
  if type(v) == "number" then return math.type(v) == "integer" and string.format("%d", v) or string.format("%.14g", v) end
  return nil
end

-- K value: world key, else global key, else default
function M.get(sec, key, default)
  if not S then return default end
  local function at(s) return J.is_obj(s) and scalar(s[key]) or nil end
  local w = rworld()
  local v
  if w ~= "" then local wo = S.root.worlds[w]; if J.is_obj(wo) then v = at(wo[sec]) end end
  if v == nil then v = at(S.root.global[sec]) end
  if v == nil then return default end
  return v
end
-- whole section value (R array / N doc / K object) or nil. Do not modify the returned table.
function M.section(sec)
  if not S then return nil end
  return sec_of(S.root, rworld(), sec)
end
-- T value: world text else global text else ""
function M.text(sec)
  local s = M.section(sec)
  return type(s) == "string" and s or ""
end
-- INI text for the existing FleetSettings.ini parser: base (the default INI text, passed by the caller; "" if none), then global ini keys, then world ini keys, then [ship.<id>] sections.
-- ponytail: the default INI lives in C++ (mb_ucore.hpp DEFAULT_INI); the Lua side does not copy it, so the caller supplies the base.
function M.ini_text(base)
  if not S then return base or "" end
  local o = { base or "" }
  local function clean(v) return (v:gsub("[\r\n]", " ")) end
  local function keys(s)
    if not J.is_obj(s) then return end
    local ks = {}
    for k in pairs(s) do if scalar(s[k]) then ks[#ks + 1] = k end end
    table.sort(ks)
    for _, k in ipairs(ks) do o[#o + 1] = k .. "=" .. clean(scalar(s[k])) .. "\n" end
  end
  keys(S.root.global.ini)
  local w = rworld()
  if w ~= "" and J.is_obj(S.root.worlds[w]) then keys(S.root.worlds[w].ini) end
  local ships = sec_of(S.root, w, "iniShips")
  if J.is_obj(ships) then
    local ids = {}
    for id in pairs(ships) do ids[#ids + 1] = tostring(id) end
    table.sort(ids)
    for _, id in ipairs(ids) do o[#o + 1] = "[ship." .. id .. "]\n"; keys(ships[id]) end
  end
  return table.concat(o)
end

-- reload, run fn(root) -> bool, write atomically, read back and compare. false = not ready, readonly, fn refused or write failed (file unchanged).
local function mutate(fn)
  if not M.ready() then return false end
  reload()
  if S.readonly then return false end
  local r = deep(S.root)
  if fn(r) == false then return false end
  local data = J.encode(r)
  if not write_atomic(S.path, data) then log("userConfig.json write failed"); return false end
  if read_file(S.path) ~= data then log("userConfig.json verify failed"); return false end
  S.root = r; S.raw = data
  return true
end
local function target(r, scope)
  local w = (scope == "global") and "" or world_state()
  if w == "" then
    if not J.is_obj(r.global) then r.global = {} end
    return r.global, ""
  end
  if not J.is_obj(r.worlds[w]) then r.worlds[w] = {} end
  return r.worlds[w], w
end

-- set one K key. scope "world" (default, current save) or "global". Value stored as a string.
function M.set(sec, key, value, scope)
  return mutate(function(r)
    local t = target(r, scope)
    if not J.is_obj(t[sec]) then t[sec] = {} end
    t[sec][key] = tostring(value)
  end)
end
-- set a whole section (R array, T string, N doc, or a K object). A world section replaces the global one as a whole.
function M.set_section(sec, value, scope)
  return mutate(function(r) local t = target(r, scope); t[sec] = deep(value) end)
end
-- remove one K key (key given) or the whole section (key nil). An emptied K section is dropped; a world left without sections is dropped.
function M.clear(sec, key, scope)
  return mutate(function(r)
    local t, w = target(r, scope)
    if key ~= nil then
      if J.is_obj(t[sec]) then t[sec][key] = nil; if next(t[sec]) == nil then t[sec] = nil end end
    else t[sec] = nil end
    if w ~= "" and next(t) == nil then r.worlds[w] = nil end
  end)
end
-- first save of a new game: worlds._new -> worlds.<newkey> (replaces an existing entry). Same rules as mb_ucore.hpp uc_rename_new.
function M.rename_new(newkey)
  if newkey == nil or newkey == "" or newkey == "_new" then return false end
  local note
  local ok = mutate(function(r)
    local v = r.worlds._new
    if v == nil then return false end
    if r.worlds[newkey] ~= nil then note = "userConfig world '" .. newkey .. "' replaced by the new game's settings (_new)" end
    r.worlds._new = nil; r.worlds[newkey] = v
  end)
  if ok and note then log(note) end
  return ok
end

-- fn(key, gen) is called by poll() when the world key / generation / file content changed
function M.on_change(fn) if S then S.cbs[#S.cbs + 1] = fn end end
-- call about every 2 s: picks up file changes made by C++ and world key changes, then fires the callbacks
function M.poll()
  if not S then return false end
  local changed = false
  local k, r, g = world_state()
  if k ~= S.lk or r ~= S.lr or g ~= S.lg then S.lk, S.lr, S.lg = k, r, g; changed = true end
  if read_file(S.path) ~= S.raw then reload(); changed = true end
  if changed then for _, fn in ipairs(S.cbs) do pcall(fn, k, g) end end
  return changed
end

return M
