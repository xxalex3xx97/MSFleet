-- Dev: teleport the body to the spectator camera. Calls only the MSCore body API (game details live in MSCore).
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
package.path = SRC .. "../../MSCore/Scripts/?.lua;" .. package.path

local M = {}

function M.go()
  local okM, MS = pcall(require, "mscore")
  local api = (okM and type(MS) == "table") and MS.body or nil
  if not (api and api.teleport_body_to_camera) then return false, "MSCore too old (no body teleport)" end
  local okC, ok, b = pcall(api.teleport_body_to_camera)
  if not okC then return false, tostring(ok) end
  if ok == true then return true, "Body moved " .. tostring(b) .. " m" end
  return false, tostring(b)
end

return M
