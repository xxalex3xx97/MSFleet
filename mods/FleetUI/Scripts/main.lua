-- FleetUI: standalone fleet window (WBP_FleetWindow via fleet_win.lua). F5 = toggle, ESC / X = close.
-- Independent of the standalone Mining mod. Every bind is guarded.
local TAG = "[FleetUI] "
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
pcall(dofile, SRC .. "dock_filter.lua")
local okW, W = pcall(dofile, SRC .. "fleet_win.lua")
if not (okW and type(W) == "table") then
  print(TAG .. "ERR load fleet_win: " .. tostring(W) .. "\n")
  return
end

pcall(function() RegisterKeyBind(Key.F5, function() pcall(ExecuteInGameThread, W.toggle) end) end)
pcall(function()
  RegisterKeyBind(Key.ESCAPE, function()
    if W.isOpen() and not (W.popupActive and W.popupActive()) then pcall(ExecuteInGameThread, W.escape or W.close) end
  end)
end)

print(TAG .. "loaded. F5 = fleet window\n")
