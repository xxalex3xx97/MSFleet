-- uc_store.lua: the ONE shared userConfig.json instance for every FleetUI module (global MSF_UC) + the choke point for legacy config names.
-- Section names = mods/MSFleet/mb_ucore.hpp (ini iniShips danger ui ships roles roleGroups escort attack defend clean haulGroups haulRoute haulRoute_<rid> roleTags names tags poolPins).
-- read_text/write_text: a legacy file name (FleetRoles.txt ...) -> its T section; text in = text out, so the old parsers/serializers stay unchanged. Writes go to the CURRENT SAVE (scope world).
-- Plain module (no UE calls). Tests call init(path, { wait_import = false }) to point the store at a temp file.
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
local M = {}
M.DEFAULT_INI = dofile(SRC .. "default_ini.lua")
M.PATH = SRC .. "../../MSFleet/userConfig.json"   -- beside config.json (DATA = ../../MSFleet/dlls/)

M.SEC = {
  ["FleetRoles.txt"] = "roles", ["FleetRoleGroups.txt"] = "roleGroups", ["FleetEscort.txt"] = "escort", ["FleetAttack.txt"] = "attack",
  ["FleetDefend.txt"] = "defend", ["FleetClean.txt"] = "clean", ["FleetHaulGroups.txt"] = "haulGroups", ["FleetHaulRoute.txt"] = "haulRoute",
  ["FleetRoleTags.txt"] = "roleTags", ["FleetNames.txt"] = "names",
}
-- legacy name -> section | nil (not a config file)
function M.section_of(name)
  local s = M.SEC[name]
  if s then return s end
  local rid = tostring(name):match("^FleetHaulRoute_(%d+)%.txt$")
  return rid and ("haulRoute_" .. rid) or nil
end

local J
function M.json() J = J or dofile(SRC .. "ucjson.lua"); return J end

function M.init(path, opts)
  opts = opts or {}
  local uc = dofile(SRC .. "user_config.lua")
  uc.init({ path = path or M.PATH, json = M.json(), world = opts.world, wait_import = opts.wait_import, stamp = opts.stamp,
            log = opts.log or function(s) print("[FleetUI] userConfig: " .. s .. "\n") end })
  rawset(_G, "MSF_UC", uc)
  return uc
end
function M.get() return rawget(_G, "MSF_UC") or M.init() end

-- the choke point. name = legacy file name. read_text -> "" when empty/unknown section; write_text -> true/false (false = not ready, read-only store or write failed)
function M.read_text(name)
  local sec = M.section_of(name)
  return sec and M.get().text(sec) or ""
end
function M.write_text(name, text)
  local sec = M.section_of(name)
  if not sec then return false end
  return M.get().set_section(sec, text, "world")
end
return M
