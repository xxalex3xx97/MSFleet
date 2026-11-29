-- Rename wrapper (FleetUI). No game names/offsets here: calls MSCore factory_native.rename_dock / rename_ship only.
-- R.dock(id,name), R.ship(id,name): direct call -> true | nil,reason ('MSCore too old' when the MSCore export is missing).
-- R.queue(kind,id,name): kind "dock"|"ship"; paced per target: >= GAP_SECS between sends to the same id, at most MAX_PER_TICK sends per tick (ExecuteInGameThread); a queued (kind,id) replaces the older queued name.
-- A ship rename whose call returns ok is acked at once: pending cleared, R.acked[id]=name (callers skip re-queueing that name; expires like pending).
-- R.pending[id]=name: optimistic; caller calls R.confirm(id,seenName) once docks.txt / FleetShips.txt shows it; expires after 25 s.
-- ponytail: pending is keyed by id only (dock and ship ids assumed disjoint); add kind to the key if they ever collide.
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
package.path = SRC .. "../../MSCore/Scripts/?.lua;" .. package.path
local TAG = "[FleetUI] "

local R = { pending = {}, pending_t = {}, acked = {}, acked_t = {}, last_t = {}, q = {}, q_by = {}, warned = {} }
R.PENDING_SECS = 25
R.GAP_SECS = 1
R.MAX_PER_TICK = 3

local function mscoreFn(name)
  local okM, MS = pcall(require, "mscore")
  local FN = (okM and type(MS) == "table" and MS.factory_native) or nil
  return FN and FN[name] or nil
end

local function call(kind, id, name)
  local f = mscoreFn(kind == "ship" and "rename_ship" or "rename_dock")
  if not f then return nil, "MSCore too old" end
  local ok, r, err = pcall(f, tonumber(id), name)
  if not ok then return nil, tostring(r) end
  if not r then return nil, tostring(err) end
  return true
end

function R.dock(id, name) return call("dock", id, name) end
function R.ship(id, name) return call("ship", id, name) end

function R.queue(kind, id, name)
  if kind ~= "dock" and kind ~= "ship" then return nil, "kind must be dock or ship" end
  local k = kind .. "|" .. tostring(id)
  local it = R.q_by[k]
  if it then it.name = name
  else
    it = { kind = kind, id = id, name = name, k = k }
    R.q_by[k] = it
    R.q[#R.q + 1] = it
  end
  R.pending[id] = name
  R.pending_t[id] = os.time()
  return true
end

function R.confirm(id, seenName)
  if R.pending[id] ~= nil and R.pending[id] == seenName then
    R.pending[id] = nil
    R.pending_t[id] = nil
    return true
  end
  if R.acked[id] ~= nil and R.acked[id] == seenName then R.acked[id] = nil; R.acked_t[id] = nil end   -- read-back caught up
  return false
end

function R.expire()
  local now = os.time()
  for id, t in pairs(R.pending_t) do
    if now - t >= R.PENDING_SECS then R.pending[id] = nil; R.pending_t[id] = nil end
  end
  for id, t in pairs(R.acked_t) do
    if now - t >= R.PENDING_SECS then R.acked[id] = nil; R.acked_t[id] = nil end
  end
end

-- per tick: send up to MAX_PER_TICK queued items whose id was not sent to within GAP_SECS (others stay queued)
function R.tick()
  R.expire()
  local now, sends, keep = os.time(), 0, {}
  for _, it in ipairs(R.q) do
    if sends < R.MAX_PER_TICK and now - (R.last_t[it.id] or -1e9) >= R.GAP_SECS then
      sends = sends + 1
      R.q_by[it.k] = nil
      R.last_t[it.id] = now
      local function send()
        local ok, why = call(it.kind, it.id, it.name)
        if not ok then
          R.pending[it.id] = nil
          R.pending_t[it.id] = nil
          if not R.warned[why] then R.warned[why] = true; print(TAG .. "rename " .. it.kind .. " id=" .. tostring(it.id) .. " failed: " .. tostring(why) .. "\n") end
        elseif it.kind == "ship" and R.pending[it.id] == it.name then
          R.pending[it.id] = nil; R.pending_t[it.id] = nil
          R.acked[it.id] = it.name; R.acked_t[it.id] = os.time()
        end
      end
      pcall(send)
    else keep[#keep + 1] = it end
  end
  R.q = keep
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
loopGT(R.GAP_SECS * 1000, function() R.tick() return false end)

return R
