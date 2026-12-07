-- Self-test engine: pure state machine, no UE calls. Game access only through the step callbacks and env.
-- Unit-tested with lua.exe (tests/test_fleet_selftest_engine.py). Report text: selftest_report.lua.
local E = {}

E.STALL_SECS = 15   -- a tick gap longer than this (game paused/loading, timer starved) is NOT counted: the engine clock skips it, nothing aborts
E.SNAP_ID = "M0"    -- start snapshot step: re-run on a resume
E.SEND_GAP = 0.4
local PAST_RUN = { RESTORE = true, VERIFY = true, REPORT = true, DONE = true }

local Engine = {}
Engine.__index = Engine

-- env = { now, send(cmd), read, probe, files, report(data) }
-- steps = list of { id, name, risk ('S'|'M'|'R'), timeout, skip(ctx)->reason|nil, pre(ctx)->ok[,why],
--   act(ctx), observe(ctx)-> nil (wait) | true|false[,detail], undo(ctx)-> true | false[,why] | nil (wait) }
--   undo is polled while it returns nil: it must be idempotent (check the world before sending commands).
--   needs_ship=true on a step: its undo needs the live ship and is skipped (noted) once the ship is lost (ctx.lost()).
-- opts = { timeout=30, restore_timeout=30, restore_retries=3, header={{k,v},...},
--   preflight(ctx)/confirm(ctx) -> nil (wait) | true | false[,why], snapshot(ctx) -> table | nil[,why],
--   final(ctx) -> table, diff(snap, final) -> {lines}[, bad] (bad=true: restore failed), touch(path) (first touch of a file), alive(ctx) -> bool (false = ship lost),
--   ship (id text), report_path, block_ids = { M0=true, ... } (ids of steps that start a block),
--   resume_save(state) / resume_clear() (state: { report, ship, step, block, done = {{id,result},...}, time }),
--   resume = state read back: steps before its block (except M0) are not run, M0 is taken fresh, refused when ship differs / ship gone / block unknown }
function E.new(env, steps, opts)
  opts = opts or {}
  local all = steps or {}
  local self = setmetatable({ env = env, steps = all, all = all, opts = opts, st = "IDLE", now = 0, i = 0, prior = {},
    queue = {}, results = {}, undo = {}, restore_ok = true, restore_notes = {}, abort_detail = "", ship_lost = false }, Engine)
  local rs = opts.resume
  if rs then
    local at
    for k, s in ipairs(all) do if tostring(s.id) == tostring(rs.block) then at = k; break end end
    if not at then self.resume_refuse = "resume block " .. tostring(rs.block) .. " is not in this plan"
    elseif tostring(rs.ship) ~= tostring(opts.ship) then self.resume_refuse = "resume is for ship " .. tostring(rs.ship) .. ", not " .. tostring(opts.ship)
    else
      local keep, ids = {}, {}
      for k, s in ipairs(all) do
        ids[tostring(s.id)] = k
        if k >= at or tostring(s.id) == E.SNAP_ID then keep[#keep + 1] = s end
      end
      self.steps = keep
      for _, d in ipairs(rs.done or {}) do
        if (ids[tostring(d.id)] or math.huge) < at and tostring(d.id) ~= E.SNAP_ID then self.prior[#self.prior + 1] = d end
      end
    end
  end
  local s = self
  self.ctx = {
    moved = {}, files = {}, diff = {}, snap = {},
    now = function() return s.now end,
    lost = function() return s.ship_lost end,   -- true once alive() said the ship/world is gone (steps: return true from ship undos)
    send = function(cmd) s.queue[#s.queue + 1] = cmd end,
    touch = function(path)
      for _, p in ipairs(s.ctx.files) do if p == path then return end end
      s.ctx.files[#s.ctx.files + 1] = path
      if s.opts.touch then pcall(s.opts.touch, path) end   -- first touch: caller keeps the original bytes
    end,
  }
  return self
end

function Engine:state() return self.st, self.reason end

-- report data for the writer (finished=false -> INCOMPLETE marker)
function Engine:data(finished)
  local header = self.opts.header or {}
  local rs = self.opts.resume
  if rs then
    local c = { PASS = 0, FAIL = 0, SKIP = 0 }
    for _, d in ipairs(self.prior) do c[d.result] = (c[d.result] or 0) + 1 end
    header = { "Resumed run: restore target = state at resume start, not the original start",
      string.format("Resumed from report %s, steps already done: PASS %d FAIL %d SKIP %d", tostring(rs.report), c.PASS, c.FAIL, c.SKIP),
      table.unpack(header) }
  end
  return {
    finished = finished and true or false, header = header, results = self.results,
    abort = self.reason and (self.reason .. ": " .. self.abort_detail) or nil,
    restore_ok = self.restore_ok, ship_lost = self.ship_lost, restore_notes = self.restore_notes,
    moved = self.ctx.moved, files = self.ctx.files, diff = self.ctx.diff,
    mismatch = self.mismatch or E.mismatches(self.ctx.moved),
  }
end

-- first abort wins; ignored once restore has started
function Engine:_abort(reason, detail)
  if self.st == "ABORT" or PAST_RUN[self.st] then return end
  local nx = self.steps[self.i + 1]
  self.abort_step = self.cur and self.cur.id or (nx and tostring(nx.id))
  self.reason = reason
  self.abort_detail = detail or ""
  if self.cur then self:_done(self.cur, "ABORT", reason .. ": " .. self.abort_detail) end
  self.st = "ABORT"
end

-- user Stop button
function Engine:stop() self:_abort("stop", "stopped by user") end

-- call a step/opts callback; nil fn -> true; error -> ABORT(error) and nil (caller checks self.st)
function Engine:_call(f)
  if not f then return true end
  local ok, a, b = pcall(f, self.ctx)
  if not ok then self:_abort("error", tostring(a)); return nil end
  return a, b
end

-- step callback (skip/pre/act/observe): returns pcall's ok, value, why. An error there is that step's FAIL, not an abort.
function Engine:_try(f)
  if not f then return true end
  return pcall(f, self.ctx)
end

-- commands go out one at a time, >= SEND_GAP apart
function Engine:_pump()
  if #self.queue == 0 then return end
  if self.last_send and self.now - self.last_send < E.SEND_GAP then return end
  local cmd = table.remove(self.queue, 1)
  self.last_send = self.now
  local ok, err = pcall(self.env.send, cmd)
  if not ok then self:_abort("error", "send: " .. tostring(err)) end
end

function Engine:_done(c, result, detail)
  self.results[#self.results + 1] = { id = c.id, name = c.name, risk = c.risk, result = result,
    detail = detail or "", secs = self.now - c.t0 }
  self.cur = nil
end

function Engine:tick(now)
  if self.st == "DONE" then return self.st end
  now = tonumber(now) or self.now
  if self.last_tick then   -- engine clock: real gaps up to STALL_SECS, a longer gap (pause/loading) is skipped
    local dt = now - self.last_tick
    if dt < 0 or dt > E.STALL_SECS then self.skipped = (self.skipped or 0) + math.max(dt, 0); dt = 0 end
    self.now = self.now + dt
  else
    self.now = now
  end
  self.last_tick = now
  self:_pump()
  local st = self.st
  if st == "IDLE" then
    self.st = "PREFLIGHT"
    if self.resume_refuse then self:_abort("refused", self.resume_refuse)
    elseif self.opts.resume and self.opts.alive and not self:_call(self.opts.alive) and self.st == "PREFLIGHT" then
      self:_abort("refused", "ship is gone")
    end
  elseif st == "ABORT" then
    self.st = "RESTORE"
  elseif st == "PREFLIGHT" or st == "CONFIRM" then
    local f = self.opts.confirm
    if st == "PREFLIGHT" then f = self.opts.preflight end
    local ok, why = self:_call(f)
    if self.st == st then
      if ok == false then self:_abort("refused", tostring(why or "not allowed"))
      elseif ok then self.st = st == "PREFLIGHT" and "CONFIRM" or "SNAPSHOT" end
    end
  elseif st == "SNAPSHOT" then
    if self.opts.snapshot then
      local snap, why = self:_call(self.opts.snapshot)
      if self.st == st then
        if snap then self.ctx.snap = snap; self:_enter_run() else self:_abort("error", tostring(why or "snapshot failed")) end
      end
    else
      self:_enter_run()
    end
  elseif st == "RUN" then
    if self.opts.alive and not self:_call(self.opts.alive) and self.st == st then
      self.ship_lost = true
      self:_abort("world-lost", "ship destroyed or gone")
    end
    if self.st == "RUN" then self:_run() end
  elseif st == "RESTORE" then
    if not self.ship_lost and self.opts.alive and not self:_call(self.opts.alive) then self.ship_lost = true end
    self:_restore()
  elseif st == "VERIFY" then
    self:_verify()
  elseif st == "REPORT" then
    if self.env.report then
      local ok, err = pcall(self.env.report, self:data(true))
      if not ok then self.report_err = tostring(err) end
    end
    self.st = "DONE"
    if not self.reason and self.opts.resume_clear then pcall(self.opts.resume_clear) end   -- clean full finish: nothing to resume
  end
  self:_save()
  return self.st
end

function Engine:_enter_run()
  self.st, self.ran = "RUN", true
  if not self.opts.resume and self.opts.resume_clear then pcall(self.opts.resume_clear) end   -- a plain run drops an old resume file
end

-- block start id for step id: nearest block_ids step at or before it in the full plan
function Engine:_block_of(id)
  local at
  for k, s in ipairs(self.all) do if tostring(s.id) == tostring(id) then at = k; break end end
  local ids = self.opts.block_ids or {}
  for k = (at or 1), 1, -1 do
    local sid = tostring(self.all[k].id)
    if ids[sid] then return sid end
  end
  return E.SNAP_ID
end

-- resume state, written whenever (results, current step, abort reason) changes after the run began; a crash leaves the last one
function Engine:_save()
  local o = self.opts
  if not (o.resume_save and self.ran) or (self.st == "DONE" and not self.reason) then return end
  local nx = self.steps[self.i + 1]
  local step = self.abort_step or (self.cur and self.cur.id) or (nx and tostring(nx.id))
  if not step then return end
  local sig = #self.results .. "|" .. tostring(self.cur and self.cur.id) .. "|" .. tostring(self.reason)
  if sig == self.save_sig then return end
  self.save_sig = sig
  local done, seen = {}, {}
  for _, r in ipairs(self.results) do if r.result ~= "ABORT" then seen[tostring(r.id)] = true end end
  for _, d in ipairs(self.prior) do if not seen[tostring(d.id)] then done[#done + 1] = { id = d.id, result = d.result } end end
  for _, r in ipairs(self.results) do if r.result ~= "ABORT" then done[#done + 1] = { id = r.id, result = r.result } end end
  pcall(o.resume_save, { report = o.report_path, ship = o.ship, step = step, block = self:_block_of(step), done = done, time = os.time() })
end

-- error inside a step fn: that step FAILs with 'error: <msg>', its own undo (if pushed) runs before the next step
function Engine:_step_error(c, err)
  self:_done(c, "FAIL", "error: " .. tostring(err))
  if c.undo_pushed then self.unwind = self.undo[#self.undo] end
end

function Engine:_run()
  if self.unwind then
    local u = self.unwind
    if self:_undo_poll() then
      self.unwind = nil
      if u.gave then self:_abort("error", "undo of " .. u.id .. " failed") end
    end
    return
  end
  local c = self.cur
  if not c then
    local s = self.steps[self.i + 1]
    if not s then self.st = "RESTORE"; return end
    self.i = self.i + 1
    c = { s = s, id = tostring(s.id), name = tostring(s.name or s.id), risk = s.risk or "S", t0 = self.now,
      timeout = s.timeout or self.opts.timeout or 30 }
    self.cur = c
    if s.skip then
      local ok, why = self:_try(s.skip)
      if not ok then return self:_step_error(c, why) end
      if why then return self:_done(c, "SKIP", tostring(why)) end
    end
    if s.pre then
      local ok, pass, why = self:_try(s.pre)
      if not ok then return self:_step_error(c, pass) end
      if pass == false then return self:_done(c, "FAIL", tostring(why or "precondition not met")) end
    end
    -- pushed before act: a half-done act is still undone
    if s.undo then self.undo[#self.undo + 1] = { id = c.id, fn = s.undo, needs_ship = s.needs_ship }; c.undo_pushed = true end
    local ok, err = self:_try(s.act)
    if not ok then return self:_step_error(c, err) end
    return
  end
  if self.now - c.t0 > c.timeout then
    return self:_abort("timeout", string.format("%s timed out after %s s", c.id, c.timeout))
  end
  if #self.queue > 0 then return end
  if not c.s.observe then return self:_done(c, "PASS", "") end
  local ok, r, why = self:_try(c.s.observe)
  if not ok then return self:_step_error(c, r) end
  if r == nil then return end
  if r == "SKIP" then return self:_done(c, "SKIP", tostring(why or "")) end   -- observe may SKIP (string result), e.g. D9 no thruster row
  self:_done(c, r and "PASS" or "FAIL", tostring(why or ""))
end

-- restore: unwind one undo entry per tick, newest first
function Engine:_restore()
  if #self.undo == 0 then self.st = "VERIFY"; return end
  self:_undo_poll()
end

-- one poll of the newest undo entry; true once it is off the stack (done, or given up)
function Engine:_undo_poll()
  local u = self.undo[#self.undo]
  if not u then return true end
  if u.needs_ship and self.ship_lost then
    self.undo[#self.undo] = nil
    self.restore_ok = false
    self.restore_notes[#self.restore_notes + 1] = u.id .. ": skipped, ship lost"
    return true
  end
  u.t0 = u.t0 or self.now
  u.tries = u.tries or 0
  if self.now - u.t0 > (self.opts.restore_timeout or 30) then return self:_undo_fail(u, "timeout") end
  if #self.queue > 0 then return false end
  local ok, r, why = pcall(u.fn, self.ctx)
  if not ok then r, why = false, tostring(r) end
  if r == true then self.undo[#self.undo] = nil; return true end
  if r == false then return self:_undo_fail(u, tostring(why or "undo failed")) end
  return false
end

-- retries the entry; after the last try it is dropped, restore marked failed and noted
function Engine:_undo_fail(u, why)
  u.tries = u.tries + 1
  if u.tries < (self.opts.restore_retries or 3) then u.t0 = self.now; return false end
  self.undo[#self.undo] = nil
  self.restore_ok = false
  u.gave = true
  self.restore_notes[#self.restore_notes + 1] = u.id .. ": " .. why .. " (gave up after " .. u.tries .. " tries)"
  return true
end

function Engine:_verify()
  local ctx = self.ctx
  self.mismatch = E.mismatches(ctx.moved)   -- RESTORE MISMATCH entries recorded at VERIFY
  if self.opts.final then
    local ok, res, bad = pcall(function()
      ctx.final = self.opts.final(ctx) or {}
      if not self.opts.diff then return {} end
      return self.opts.diff(ctx.snap, ctx.final)
    end)
    ctx.diff = ok and res or { "verify failed: " .. tostring(res) }
    if not ok or bad then self.restore_ok = false end
  end
  self.st = "REPORT"
end

-- Items-moved return plan (pure). moved = { {item, qty, from, to}, ... } in the order moved.
-- free(inv, item) -> units inv can still take (nil = no limit / unknown).
-- One entry per moved item, newest first: back = qty returned to `dst` (= from), left = qty that did not fit (target full).
function E.plan_return(moved, free)
  local used, plan = {}, {}
  for i = #moved, 1, -1 do
    local m = moved[i]
    local key = tostring(m.from) .. "|" .. tostring(m.item)
    local room = free and free(m.from, m.item)
    if room then room = room - (used[key] or 0) end
    local back = room and math.max(0, math.min(m.qty, room)) or m.qty
    used[key] = (used[key] or 0) + back
    plan[#plan + 1] = { item = m.item, qty = m.qty, src = m.to, dst = m.from, back = back, left = m.qty - back }
  end
  return plan
end

-- Restore mismatches (pure): moved items still left where the test put them (left > 0), with where = the inventory holding them.
function E.mismatches(moved)
  local out = {}
  for _, m in ipairs(moved or {}) do
    if (m.left or 0) > 0 then out[#out + 1] = { item = m.item, qty = m.left, where = m.to, note = m.note or "" } end
  end
  return out
end

return E
