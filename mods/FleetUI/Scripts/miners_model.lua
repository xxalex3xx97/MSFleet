-- Pure model for the Miners tab (Role page Mine card). No UE calls (unit-tested with lua.exe, tests/test_fleet_miners.py).
-- ctx for MM.jobs: info(ore label, dockId) -> { rate, auto, max } | nil; real(ore label, dockId) -> { rate, learned } | nil;
--   stats = fleet.pool_ships() map [sid string] -> list of { ore = key, dock, rate, n, secs };
--   key_of_label(label) -> ore key; ores = list of labels with an active pool row.
-- pins = fleet.pins_load() map [sid string] -> { ore = key, once = bool }; once=true is a one-shot move, once=false is sticky.
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
local J = dofile(SRC .. "jobs_model.lua")
local MM = {}

MM.WAIT_STUCK = 180      -- s waiting for a dock before the ship counts as stuck
local PCT_OK = 0.9       -- real >= 90% of target = ok
local PCT_OVER = 1.15    -- real > 115% of target = spare miners

local function low(s) return tostring(s or ""):lower() end
local function trim(s) return (tostring(s or "")):match("^%s*(.-)%s*$") end
-- bucket state from status_text: drops the trailing " [ORE]" tag; "waiting ..." / "... waiting for dock" = Waiting dock
-- (checked before Unloading so "Unload: waiting for dock X" stays Waiting, as J.state and the tests expect)
local function state_of(s)
  local t = trim((tostring(s.status_text or ""):gsub("%s*%[[^%]]*%]%s*$", "")))
  local l = t:lower()
  if l:find("^waiting") or l:find("waiting for dock", 1, true) then return "Waiting dock" end
  if l:find("^travel") then return "Travelling" end
  if l:find("^unload") then return "Unloading" end
  if l:find("^mining") then return "Mining" end
  return J.state(t)
end
MM.state_of = state_of
local function ore_cmp(x, y) local lx, ly = x:lower(), y:lower(); if lx ~= ly then return lx < ly end; return x < y end
local function id_less(a, b) local na, nb = tonumber(a), tonumber(b); if na and nb then return na < nb end; return tostring(a) < tostring(b) end

-- stuck reason or nil. Error always; HALT detail unless parked/nothing to unload/clean done; held ships (run "0") not stuck; waiting dock >= WAIT_STUCK
function MM.stuck(s)
  local st = state_of(s)
  if st == "Error" or low(s.status_text) == "error" then return "Error" end
  local d = trim(s.detail)
  if d:sub(1, 4) == "HALT" and not d:lower():find("parked", 1, true) and not d:find("Nothing to unload", 1, true) and not d:find("Clean done", 1, true) then return d end
  if s.run == "0" then return nil end
  if st == "Waiting dock" and (s.wait or 0) >= MM.WAIT_STUCK then return "Waiting dock too long" end
  return nil
end

local BUCKET = { Mining = true, Travelling = true, Unloading = true, ["Waiting dock"] = true }
function MM.bucket(s)
  if MM.stuck(s) then return "Stuck" end
  local st = state_of(s)
  if BUCKET[st] then return st end
  return "Other"
end

function MM.needs_restart(s) return MM.stuck(s) ~= nil or s.run == "0" end

-- seconds -> "m:ss"; nil / <= 0 -> "-"
function MM.trip_text(secs)
  if not secs or secs <= 0 then return "-" end
  return string.format("%d:%02d", math.floor(secs / 60), math.floor(secs % 60))
end

-- mean items/min of the ship's entries for this ore key (0 when none)
local function rate_for(stats, sid, key)
  local best = 0
  for _, e in ipairs(stats[tostring(sid)] or {}) do if e.ore == key and (e.rate or 0) > best then best = e.rate end end
  return best
end

local function sticky(pins, sid) local p = pins[tostring(sid)]; return p ~= nil and p.once == false end

-- one row per ore label (Mine ships with an assignment + labels from ctx.ores), sorted by ore name
function MM.jobs(ships, ctx)
  local by, labels = {}, {}
  local function add(l) if not by[l] then by[l] = {}; labels[#labels + 1] = l end end
  for _, s in ipairs(ships) do
    if s.role == "Mine" and s.assign and (s.assign.ore or "") ~= "" then add(s.assign.ore); by[s.assign.ore][#by[s.assign.ore] + 1] = s end
  end
  for _, l in ipairs(ctx.ores or {}) do add(l) end
  table.sort(labels, ore_cmp)
  local out = {}
  for _, ore in ipairs(labels) do
    local list = by[ore]
    local job = { ore = ore, key = ctx.key_of_label(ore) or ore, count = #list, ids = {}, docks = {}, queue = 0, qwait = 0, auto = false, level = "auto" }
    local seen, tsum, rsum, tgot, rgot = {}, 0, 0, false, false
    local tsec, tn, isum, inn = 0, 0, 0, 0
    for _, s in ipairs(list) do
      job.ids[#job.ids + 1] = s.id
      local a = s.assign
      local did = tostring(a.dockId or "")
      if not seen[did] then
        seen[did] = true
        local info = ctx.info(ore, a.dockId)
        if info then
          if info.auto then job.auto = true elseif (info.rate or 0) > 0 then tsum = tsum + info.rate; tgot = true end
        end
        local real = ctx.real(ore, a.dockId)
        if real and (real.learned or 0) > 0 then rsum = rsum + (real.rate or 0); rgot = true end
        local nm = (a.dockName and a.dockName ~= "") and a.dockName or did
        if nm ~= "" then job.docks[#job.docks + 1] = nm end
      end
      if MM.bucket(s) == "Waiting dock" then
        job.queue = job.queue + 1
        if (s.wait or 0) > job.qwait then job.qwait = s.wait end
      end
      for _, e in ipairs((ctx.stats or {})[tostring(s.id)] or {}) do
        if e.ore == job.key then
          if (e.secs or 0) > 0 then tsec = tsec + e.secs; tn = tn + 1 end
          if (e.n or 0) > 0 then isum = isum + (e.rate or 0); inn = inn + 1 end
        end
      end
    end
    if tgot then job.target = tsum end
    if rgot then job.real = rsum end
    if tn > 0 then job.trip = tsec / tn end
    if inn > 0 then job.ipm = math.floor(isum / inn + 0.5) end
    if job.target then
      job.pct = job.real and (math.floor(job.real / job.target * 100) - 100) or nil
      job.level = ((job.real or 0) >= PCT_OK * job.target) and "ok" or "low"
    end
    out[#out + 1] = job
  end
  return out
end

-- counts over Mine ships (one bucket each; idle = Other with state Idle) + manual-target jobs real/target, auto-ore real apart
function MM.summary(ships, jobs)
  local r = { mining = 0, travelling = 0, unloading = 0, waiting = 0, stuck = 0, other = 0, idle = 0, total = 0, auto_total = 0, target = 0 }
  local map = { Mining = "mining", Travelling = "travelling", Unloading = "unloading", ["Waiting dock"] = "waiting", Stuck = "stuck", Other = "other" }
  for _, s in ipairs(ships) do
    if s.role == "Mine" then
      local b = MM.bucket(s)
      r[map[b]] = r[map[b]] + 1
      if b == "Other" and state_of(s) == "Idle" then r.idle = r.idle + 1 end
    end
  end
  for _, j in ipairs(jobs) do
    if j.target then r.total = r.total + (j.real or 0); r.target = r.target + j.target
    else r.auto_total = r.auto_total + (j.real or 0) end
  end
  return r
end

-- filter chips: "all", "problems", then up to 6 ore labels (sorted)
function MM.chips(ships)
  local seen, labels = {}, {}
  for _, s in ipairs(ships) do
    local o = s.role == "Mine" and s.assign and s.assign.ore
    if o and o ~= "" and not seen[o] then seen[o] = true; labels[#labels + 1] = o end
  end
  table.sort(labels, ore_cmp)
  local out = { "all", "problems" }
  for i = 1, math.min(#labels, 6) do out[#out + 1] = labels[i] end
  return out
end

-- f: "all" | "problems" (Stuck) | ore label. Returns a new list sorted by name
function MM.filter(ships, f)
  local out = {}
  for _, s in ipairs(ships) do
    local keep
    if f == nil or f == "all" then keep = true
    elseif f == "problems" then keep = MM.bucket(s) == "Stuck"
    else keep = s.assign ~= nil and low(s.assign.ore) == low(f) end
    if keep then out[#out + 1] = s end
  end
  table.sort(out, function(a, b)
    local la, lb = low(a.name), low(b.name)
    if la ~= lb then return la < lb end
    return id_less(a.id, b.id)
  end)
  return out
end

local function better(c, b)
  if b == nil then return true end
  if c.over ~= b.over then return c.over end
  if c.count ~= b.count then return c.count > b.count end
  if c.rate ~= b.rate then return c.rate > b.rate end
  if low(c.name) ~= low(b.name) then return low(c.name) < low(b.name) end
  return id_less(c.id, b.id)
end

-- ship to move onto ore_key: from another ore whose job is spare (auto or real > 115%) first, then ok jobs; never low jobs,
-- never Unloading, never sticky pins, never a ship already in `used`, donor ore keeps >= 1 ship. Returns id | nil
function MM.pick_donor(ore_key, ships, pins, jobs, used, stats, key_of_label)
  used = used or {}
  local jk, rem = {}, {}
  for _, j in ipairs(jobs) do jk[j.key] = j end
  for _, s in ipairs(ships) do
    if s.role == "Mine" and s.assign and (s.assign.ore or "") ~= "" and not used[tostring(s.id)] and not s.jolly then rem[s.assign.ore] = (rem[s.assign.ore] or 0) + 1 end
  end
  local best
  for _, s in ipairs(ships) do
    local a = s.assign
    if s.role == "Mine" and a and (a.ore or "") ~= "" and not used[tostring(s.id)] and MM.bucket(s) ~= "Unloading" and not s.jolly then
      local dkey = key_of_label(a.ore) or a.ore
      local p = pins[tostring(s.id)]
      local pinned_other = p ~= nil and p.once == false and p.ore ~= ore_key
      local dj = jk[dkey]
      if dkey ~= ore_key and not pinned_other and (rem[a.ore] or 0) >= 2 and not (dj and dj.level == "low") then
        local over = (dj ~= nil and dj.level == "auto") or (dj ~= nil and dj.target ~= nil and dj.real ~= nil and dj.real / dj.target > PCT_OVER)
        local c = { id = s.id, name = s.name or "", over = over and true or false, count = rem[a.ore], rate = rate_for(stats, s.id, ore_key) }
        if better(c, best) then best = c end
      end
    end
  end
  return best and best.id or nil
end

-- candidate order for forced moves: group asc (1 = spare ore), count desc, rate loss asc, name, id
local function cand_better(c, b)
  if b == nil then return true end
  if (c.jolly and true or false) ~= (b.jolly and true or false) then return not c.jolly end   -- non-Jolly first
  if (c.group or 0) ~= (b.group or 0) then return (c.group or 0) < (b.group or 0) end
  if (c.count or 0) ~= (b.count or 0) then return (c.count or 0) > (b.count or 0) end
  if c.loss ~= b.loss then return c.loss < b.loss end
  if low(c.name) ~= low(b.name) then return low(c.name) < low(b.name) end
  return id_less(c.id, b.id)
end

-- forced + on to_key (no donor-keeps-one, no never-low rule). Donor order: spare ore (auto or real > PCT_OVER) first, then the
-- ore with most ships (even low), then lowest rate loss, name, id. Skips Unloading, sticky (manual) and `used` ships.
-- Jolly ships are a last resort: pass 2 takes one only when pass 1 finds no other candidate.
-- The donor ore may drop to 0 (note). Returns id, from_key, note, jolly | nil, reason
function MM.pick_forced(to_key, ships, pins, jobs, stats, key_of_label, used)
  used = used or {}
  local jk, rem = {}, {}
  for _, j in ipairs(jobs) do jk[j.key] = j end
  local others, manual = 0, 0
  for _, s in ipairs(ships) do
    local a = s.assign
    if s.role == "Mine" and a and (a.ore or "") ~= "" and not used[tostring(s.id)] then
      rem[a.ore] = (rem[a.ore] or 0) + 1
      if (key_of_label(a.ore) or a.ore) ~= to_key then
        others = others + 1
        if sticky(pins, s.id) then manual = manual + 1 end
      end
    end
  end
  local function scan(allow_jolly)
    local best
    for _, s in ipairs(ships) do
      local a = s.assign
      if s.role == "Mine" and a and (a.ore or "") ~= "" and not used[tostring(s.id)] and MM.bucket(s) ~= "Unloading" and not sticky(pins, s.id) and (allow_jolly or not s.jolly) then
        local dkey = key_of_label(a.ore) or a.ore
        if dkey ~= to_key then
          local dj = jk[dkey]
          local spare = dj ~= nil and (dj.level == "auto" or (dj.target ~= nil and dj.real ~= nil and dj.real / dj.target > PCT_OVER))
          local c = { id = s.id, name = s.name or "", group = spare and 1 or 2, count = rem[a.ore], key = dkey, ore = a.ore, jolly = s.jolly == true,
            loss = rate_for(stats, s.id, dkey) - rate_for(stats, s.id, to_key) }
          if cand_better(c, best) then best = c end
        end
      end
    end
    return best
  end
  local best = scan(false) or scan(true)
  if not best then
    if others == 0 then return nil, "No miner to spare: no other miner" end
    if manual == others then return nil, "No miner to spare: all other miners are manually assigned" end
    return nil, "No miner to spare"
  end
  local note = rem[best.ore] == 1 and (best.ore .. " now has 0 miners") or nil
  return best.id, best.key, note, best.jolly
end

-- one more miner on ore_key (forced, see pick_forced). Returns id, nil, from_key, note, jolly | nil, msg
function MM.plus(ore_key, ships, pins, jobs, stats, key_of_label)
  local id, from, note, jolly = MM.pick_forced(ore_key, ships, pins, jobs, stats, key_of_label, nil)
  if not id then return nil, from end -- on failure pick_forced returns nil, reason
  return id, nil, from, note, jolly
end

-- one miner off ore_key. Cancels a pending one-shot pin of ore_key first (returns id, nil). Else moves the ship with the lowest
-- rate loss (not Unloading, not sticky) to the ore with the fewest miners vs its target (count / (target/ipm); count when no
-- target). Returns id, to_key | nil, msg
function MM.minus(ore_key, ships, pins, jobs, stats, key_of_label)
  local pend
  for sid, p in pairs(pins) do
    if p.once and p.ore == ore_key and (pend == nil or id_less(sid, pend)) then pend = sid end
  end
  if pend then return pend, nil end
  local target, tratio
  for _, j in ipairs(jobs) do
    if j.key ~= ore_key then
      local ideal = (j.target and j.ipm and j.ipm > 0) and j.target / j.ipm or nil
      local ratio = ideal and j.count / ideal or j.count
      if tratio == nil or ratio < tratio then target, tratio = j, ratio end
    end
  end
  if not target then return nil, nil, "No other ore to move to" end
  local function scan(allow_jolly)
    local best
    for _, s in ipairs(ships) do
      local a = s.assign
      if s.role == "Mine" and a and (a.ore or "") ~= "" and (key_of_label(a.ore) or a.ore) == ore_key and MM.bucket(s) ~= "Unloading" and not sticky(pins, s.id) and (allow_jolly or not s.jolly) then
        local c = { id = s.id, name = s.name or "", jolly = s.jolly == true, loss = rate_for(stats, s.id, ore_key) - rate_for(stats, s.id, target.key) }
        if cand_better(c, best) then best = c end
      end
    end
    return best
  end
  local best = scan(false) or scan(true)   -- Jolly ships last resort
  if not best then return nil, nil, "No miner on this ore" end
  return best.id, target.key, nil
end

-- Rebalance step 1 (unchanged rules): one move per low job (neediest first). Returns list { {id, key}, ... }, msg
function MM.rebalance_low(ships, pins, jobs, stats, key_of_label)
  local needy = {}
  for _, j in ipairs(jobs) do if j.level == "low" then needy[#needy + 1] = j end end
  if #needy == 0 then return {}, "No low job" end
  table.sort(needy, function(a, b)
    local pa, pb = a.pct or -100, b.pct or -100
    if pa ~= pb then return pa < pb end
    return ore_cmp(a.ore, b.ore)
  end)
  local used, moves = {}, {}
  for _, j in ipairs(needy) do
    local id = MM.pick_donor(j.key, ships, pins, jobs, used, stats, key_of_label)
    if id then used[tostring(id)] = true; moves[#moves + 1] = { id = id, key = j.key } end
  end
  if #moves == 0 then return {}, "No miner to spare" end
  return moves, "Moving " .. #moves .. " ships at the next trip end"
end

-- Rebalance (always a full redistribute). Quota per dock ore: round(N * target / sum targets) when rate targets
-- exist, else even split (remainder to the first ores in name order); >= 1 per ore in ores_with_docks (nil = ores of jobs).
-- Sticky (manual) ships stay and count toward their ore; Unloading ships may move (engine finishes the unload first).
-- Ships already on their quota ore never move. Surplus ships with the lowest rate loss move first to deficit ores.
-- Returns list { {id, key, name}, ... }, msg  (msg always states the distribution, e.g. "Rebalanced: Nickel 2, Silica 1 (2 moves): Ann (#1) -> Nickel")
function MM.redistribute(ships, pins, jobs, stats, key_of_label, ores_with_docks)
  local jk = {}
  for _, j in ipairs(jobs) do jk[j.key] = j end
  local ores = {}
  for _, k in ipairs(ores_with_docks or (function() local o = {}; for _, j in ipairs(jobs) do o[#o + 1] = j.key end; return o end)()) do ores[#ores + 1] = k end
  local lab = {}   -- key -> label (job rows first, then ships' ores)
  for _, s in ipairs(ships) do if s.role == "Mine" and s.assign and (s.assign.ore or "") ~= "" then lab[key_of_label(s.assign.ore) or s.assign.ore] = s.assign.ore end end
  local function lbl(k) return jk[k] and jk[k].ore or lab[k] or k end
  table.sort(ores, function(a, b) return ore_cmp(lbl(a), lbl(b)) end)
  local N, cur, movable = 0, {}, {}
  for _, s in ipairs(ships) do
    local a = s.assign
    if s.role == "Mine" and a and (a.ore or "") ~= "" and not s.jolly then   -- Jolly ships: not in N / quotas, never moved here
      N = N + 1
      local k = key_of_label(a.ore) or a.ore
      cur[k] = (cur[k] or 0) + 1
      if not sticky(pins, s.id) then movable[#movable + 1] = { id = s.id, name = s.name or "", key = k } end
    end
  end
  local sum = 0
  for _, k in ipairs(ores) do sum = sum + (jk[k] and jk[k].target or 0) end
  local quota = {}
  for i, k in ipairs(ores) do
    local q
    if sum > 0 then q = math.floor(N * (jk[k] and jk[k].target or 0) / sum + 0.5)
    else q = math.floor(N / #ores) + ((i <= N % #ores) and 1 or 0) end
    quota[k] = math.max(q, 1)
  end
  local deficit = {}
  for i, k in ipairs(ores) do
    if (cur[k] or 0) < quota[k] then deficit[#deficit + 1] = { key = k, idx = i } end
  end
  table.sort(deficit, function(a, b)
    local da, db = quota[a.key] - (cur[a.key] or 0), quota[b.key] - (cur[b.key] or 0)
    if da ~= db then return da > db end
    return a.idx < b.idx
  end)
  local used, moves = {}, {}
  for _, d in ipairs(deficit) do
    while (cur[d.key] or 0) < quota[d.key] do
      local best
      for _, m in ipairs(movable) do
        if not used[tostring(m.id)] and m.key ~= d.key and (cur[m.key] or 0) > (quota[m.key] or 0) then
          local c = { id = m.id, name = m.name, loss = rate_for(stats, m.id, m.key) - rate_for(stats, m.id, d.key) }
          if cand_better(c, best) then c.key = m.key; best = c end
        end
      end
      if not best then break end
      used[tostring(best.id)] = true
      cur[best.key] = cur[best.key] - 1
      cur[d.key] = (cur[d.key] or 0) + 1
      moves[#moves + 1] = { id = best.id, key = d.key, name = best.name }
    end
  end
  -- message: distribution per ore (name order), move count, first 3 moved ships, short text when miners < ores
  local parts = {}
  for _, k in ipairs(ores) do parts[#parts + 1] = lbl(k) .. " " .. (cur[k] or 0) end
  local msg = "Rebalanced: " .. (#parts > 0 and table.concat(parts, ", ") or "no ores with docks") .. " (" .. #moves .. " moves)"
  if #moves > 0 then
    local shown = {}
    for i = 1, math.min(#moves, 3) do
      local mv = moves[i]
      shown[#shown + 1] = string.format("%s (#%s) -> %s", mv.name ~= "" and mv.name or "?", tostring(mv.id), lbl(mv.key))
    end
    msg = msg .. ": " .. table.concat(shown, ", ") .. (#moves > 3 and (", +" .. (#moves - 3) .. " more") or "")
  end
  if N < #ores then msg = msg .. ". Not enough miners: " .. N .. " miners for " .. #ores .. " ores with docks" end
  return moves, msg
end

-- Rebalance button: always a full redistribute (rebalance_low is kept for callers that want only the low-job step)
function MM.rebalance(ships, pins, jobs, stats, key_of_label, ores_with_docks)
  return MM.redistribute(ships, pins, jobs, stats, key_of_label, ores_with_docks)
end

-- drop one-shot pins that are done (ship already on the pin ore) and pins of ships that no longer exist. Returns new map
function MM.sweep(pins, ships, key_of_label)
  local by = {}
  for _, s in ipairs(ships) do by[tostring(s.id)] = s end
  local out = {}
  for sid, p in pairs(pins) do
    local s = by[tostring(sid)]
    local keep = s ~= nil
    if keep and p.once and s.assign and (s.assign.ore or "") ~= "" and (key_of_label(s.assign.ore) or s.assign.ore) == p.ore then keep = false end
    if keep then out[sid] = p end
  end
  return out
end

return MM
