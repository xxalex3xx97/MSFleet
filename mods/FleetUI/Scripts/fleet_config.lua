-- Fleet switches from Mods/MSFleet/config.json (flat keys, read by mb_fleetcfg.hpp on the C++ side too).
-- A feature is off when config says false OR its old marker file exists (marker paths relative to Scripts/).
-- Users: fleet_win.lua (hook, modal, subwin, debug), fleet_ui.lua (debug), ship_tags.lua (tags).
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
local CFG = SRC .. "../../MSFleet/config.json"
local C = {}

local function text()
  local f = io.open(CFG, "r")
  if not f then return "" end
  local s = f:read("*a") or ""
  f:close()
  return s
end

local function marker(rel)
  local f = io.open(SRC .. rel, "r")
  if f then f:close(); return true end
  return false
end

-- boolean value of key; def when the key is missing or not true/false
function C.flag(key, def)
  local v = text():match('"' .. (key:gsub("%p", "%%%0")) .. '"%s*:%s*(%a+)')
  if v == "true" then return true elseif v == "false" then return false end
  return def
end

-- on = config key not false AND no marker file (rel paths) present
function C.on(key, ...)
  if not C.flag(key, true) then return false end
  for _, rel in ipairs({ ... }) do if marker(rel) then return false end end
  return true
end

-- crash-hunt journal: config debug_probes true OR marker file
function C.debug()
  return C.flag("debug_probes", false) or marker("../../MSFleet/dlls/debug_probes.txt")
end

-- set of sub-window ids listed in subwin_ids_off
function C.ids_off()
  local set = {}
  local arr = text():match('"subwin_ids_off"%s*:%s*%[(.-)%]') or ""
  for id in arr:gmatch('"([^"]*)"') do set[id] = true end
  return set
end

return C
