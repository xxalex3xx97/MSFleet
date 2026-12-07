-- [AUTO-FILTER] applier (FleetUI, independent of the standalone Mining mod).
-- Fleet C++ writes DockFilter.txt "<dock id>|<ITEM_x>" (docks tagged [AUTO-FILTER] + an ore, never [MISC]).
-- Several lines per dock = several ores (file order): slot k gets items[k % n]. Each dock's item list is applied ONCE via MSCore factory_native.set_dock_filter(id, slot, item, 0) on every slot (overrides the old filter); a changed list applies again.
-- ponytail: the slot count is unknown here (BPO_Dock 2, BPO_Dock_2 8): tries slots 0..7 and stops at the first refusal. Ask MSCore for the slot count and drop the cap.
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
local DATA = SRC .. "../../MSFleet/dlls/"
local TAG = "[FleetUI] "
package.path = SRC .. "../../MSCore/Scripts/?.lua;" .. package.path

local DF = { done = {}, logged = {}, mscore = nil, warned = false }
local DF_SLOTS = 8
local J = dofile(SRC .. "rows_json.lua")
local function dfApply()
  if not (J.read_file(DATA .. "DockFilter.json") or J.read_file(DATA .. "DockFilter.txt")) then return end
  local rows = J.load_state(DATA, "DockFilter", function(text)
    local o = {}
    for line in text:gmatch("[^\r\n]+") do
      local id, item = line:match("^%s*(%d+)|(%S+)%s*$")
      if id then o[#o + 1] = { id = id, item = item } end
    end
    return o
  end)
  local lists, want = {}, {}
  for _, r in ipairs(rows) do
    local id, item = r.id, r.item
    if not lists[id] then lists[id] = {} end
    table.insert(lists[id], item)
  end
  for id, l in pairs(lists) do want[id] = table.concat(l, ",") end
  for id in pairs(DF.done) do if not want[id] then DF.done[id] = nil end end
  local pending = false
  for id, item in pairs(want) do if DF.done[id] ~= item then pending = true end end
  if not pending then return end
  if DF.mscore == nil then
    local okM, MS = pcall(require, "mscore")
    DF.mscore = (okM and type(MS) == "table") and MS or false
  end
  local FN = DF.mscore and DF.mscore.factory_native
  if not (FN and FN.set_dock_filter) then
    if not DF.warned then DF.warned = true; print(TAG .. "MSCore too old (needs 0.8.8): [AUTO-FILTER] docks are not filtered\n") end
    return
  end
  for id, item in pairs(want) do
    if DF.done[id] ~= item then
      local n, why = 0, nil
      local items = lists[id]
      for ix = 0, DF_SLOTS - 1 do
        -- several ores: slot k = items[k % n] (every slot filled, every ore covered); one ore = all slots
        local okc, r, err = pcall(FN.set_dock_filter, tonumber(id), ix, items[ix % #items + 1], 0)
        if okc and r then n = n + 1 else why = tostring(okc and err or r); break end
      end
      if n > 0 then DF.done[id] = item end
      local key = id .. "|" .. item .. "|" .. n
      if not DF.logged[key] then DF.logged[key] = true; print(TAG .. "auto-filter dock=" .. id .. " item=" .. item .. " slots set=" .. n .. (why and (" stopped: " .. why) or "") .. "\n") end
    end
  end
end
-- game-thread loop (UE4SS async-thread loops run their Lua INSIDE this Lua state: crash 2026-11-23). Copy of fleet_win.lua M.loopGT; fn returns true = stop.
local function loopGT(ms, fn)
    if LoopInGameThreadWithDelay and CancelDelayedAction then
        local h
        local okL, res = pcall(LoopInGameThreadWithDelay, ms, function()
            local okf, stop = pcall(fn)
            if okf and stop then pcall(CancelDelayedAction, h) end
        end)
        if okL then h = res; return end
    end
    local function tick()
        local okf, stop = pcall(fn)
        if okf and stop then return end
        pcall(ExecuteWithDelay, ms, function() pcall(ExecuteInGameThread, tick) end)
    end
    pcall(ExecuteWithDelay, ms, function() pcall(ExecuteInGameThread, tick) end)
end
loopGT(5000, function() pcall(dfApply) return false end)
