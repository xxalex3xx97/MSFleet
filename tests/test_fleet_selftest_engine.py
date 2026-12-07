import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
# lua.exe lookup: test_fleet_pager.find_lua reads MS_MODS_ROOT\tools\lua\lua.exe (this machine: F:\MainSequence)
os.environ.setdefault("MS_MODS_ROOT", r"F:\MainSequence")
import test_fleet_pager as T

BODY = r"""
local SE = dofile(SRC .. "selftest_engine.lua")
local SR = dofile(SRC .. "selftest_report.lua")
local CLK, log = 0, {}

local function env()
  local e = { sent = {}, reports = {}, files = {} }
  e.now = function() return CLK end
  e.read = function() end
  e.probe = function() end
  e.send = function(c) e.sent[#e.sent + 1] = { c = c, t = CLK } end
  e.report = function(d) e.reports[#e.reports + 1] = d end
  return e
end
local function S(id, o)
  o = o or {}
  return {
    id = id, name = "name " .. id, risk = o.risk or "S", timeout = o.timeout, skip = o.skip, pre = o.pre,
    act = o.act or function(c) log[#log + 1] = "act " .. id; if o.cmd then c.send(o.cmd) end end,
    observe = o.observe or function() return true, "ok " .. id end,
    undo = o.undo or function() log[#log + 1] = "undo " .. id; return true end,
  }
end
local function run(eng, dt, max)
  for _ = 1, max or 300 do
    CLK = CLK + (dt or 1)
    eng:tick(CLK)
    if eng:state() == "DONE" then return true end
  end
  return false
end
local function seq() local s = table.concat(log, ","); log = {}; return s end

-- pass: all PASS, undo newest first, report written once with finished=true
do
  local e = env()
  local eng = SE.new(e, { S("a"), S("b"), S("c") }, { header = { { "Mod", "1" } } })
  eq(run(eng, 1), true, "pass done")
  local st, rs = eng:state()
  eq(st, "DONE", "pass state"); eq(rs, nil, "pass no reason")
  eq(seq(), "act a,act b,act c,undo c,undo b,undo a", "pass undo reversed")
  local d = eng:data(true)
  eq(d.results[1].result, "PASS", "pass a"); eq(d.results[3].result, "PASS", "pass c"); eq(#d.results, 3, "pass count")
  eq(d.restore_ok, true, "pass restore ok")
  eq(#e.reports, 1, "report written once"); eq(e.reports[1].finished, true, "report finished")
end

-- fail: recorded FAIL with detail, run continues, no abort
do
  local eng = SE.new(env(), { S("a", { observe = function() return false, "bad" end }), S("b") })
  run(eng, 1)
  local d = eng:data(true)
  eq(d.results[1].result, "FAIL", "fail result"); eq(d.results[1].detail, "bad", "fail detail")
  eq(d.results[2].result, "PASS", "fail continues"); eq(select(2, eng:state()), nil, "fail no abort")
end

-- observe may return "SKIP", why: recorded SKIP with the reason, run continues
do
  local eng = SE.new(env(), { S("a", { observe = function() return "SKIP", "why" end }), S("b") })
  run(eng, 1)
  local d = eng:data(true)
  eq(d.results[1].result, "SKIP", "observe SKIP result"); eq(d.results[1].detail, "why", "observe SKIP detail")
  eq(d.results[2].result, "PASS", "observe SKIP continues")
end

-- skip (skip reason) and pre (precondition FAIL): no act for either
do
  seq()
  local eng = SE.new(env(), { S("a", { skip = function() return "no fuel" end }), S("b", { pre = function() return false, "not docked" end }) })
  run(eng, 1)
  local d = eng:data(true)
  eq(d.results[1].result, "SKIP", "skip result"); eq(d.results[1].detail, "no fuel", "skip reason")
  eq(d.results[2].result, "FAIL", "pre fail"); eq(d.results[2].detail, "not docked", "pre detail")
  eq(seq(), "", "skip and pre not acted")
end

-- timeout -> ABORT -> restore runs for every acted step, later steps not run
do
  local eng = SE.new(env(), { S("a"), S("b", { timeout = 5, observe = function() return nil end }), S("c") })
  run(eng, 1)
  local st, rs = eng:state()
  eq(st, "DONE", "timeout done"); eq(rs, "timeout", "timeout reason")
  local d = eng:data(true)
  eq(d.results[2].result, "ABORT", "timeout step aborted"); eq(#d.results, 2, "timeout c not run")
  eq(seq(), "act a,act b,undo b,undo a", "timeout restore order")
  eq(d.restore_ok, true, "timeout restore ok")
end

-- stop: abort 'stop' with 'stopped by user', restore unwinds
do
  local eng = SE.new(env(), { S("a"), S("b", { observe = function() return nil end }), S("c") })
  run(eng, 1, 10)
  eq(eng:state(), "RUN", "stop while running")
  eng:stop()
  run(eng, 1)
  local d = eng:data(true)
  eq(select(2, eng:state()), "stop", "stop reason")
  eq(d.results[2].result, "ABORT", "stop aborts step")
  eq(d.results[2].detail:find("stopped by user", 1, true) ~= nil, true, "stop detail")
  eq(seq(), "act a,act b,undo b,undo a", "stop restore")
end

-- error in act: that step FAILs ('error: <msg>'), its own undo runs before the next step, run continues, restore still runs
do
  local eng = SE.new(env(), { S("a"), S("b", { act = function() log[#log + 1] = "act b"; error("boom") end }), S("c") })
  eq(run(eng, 1), true, "error act done")
  eq(select(2, eng:state()), nil, "error act no abort reason")
  local d = eng:data(true)
  eq(d.results[2].result, "FAIL", "error act FAIL"); eq(d.results[2].detail:find("error: ", 1, true) == 1, true, "error act detail prefix")
  eq(d.results[2].detail:find("boom", 1, true) ~= nil, true, "error act detail msg")
  eq(d.results[3].result, "PASS", "error act later step runs")
  eq(seq(), "act a,act b,undo b,act c,undo c,undo a", "error act undo order")
  eq(d.restore_ok, true, "error act restore ok")
end

-- error in observe / skip / pre: each step FAILs, the run goes on; undo of a step whose act ran is run at once
do
  local eng = SE.new(env(), { S("a", { observe = function() error({}) end }), S("b", { skip = function() error("skipboom") end }),
    S("c", { pre = function() error("preboom") end }), S("d") })
  eq(run(eng, 1), true, "error all done")
  local d = eng:data(true)
  eq(d.results[1].result, "FAIL", "observe error FAIL"); eq(d.results[1].detail:find("error: ", 1, true) == 1, true, "observe error detail")
  eq(d.results[2].result, "FAIL", "skip error FAIL"); eq(d.results[2].detail:find("skipboom", 1, true) ~= nil, true, "skip error detail")
  eq(d.results[3].result, "FAIL", "pre error FAIL"); eq(d.results[4].result, "PASS", "after errors the run goes on")
  eq(seq(), "act a,undo a,act d,undo d", "error observe undo now, skip/pre none")
  eq(d.restore_ok, true, "error observe restore ok")
end

-- undo of a failed step that gives up -> ABORT(error), later restore still unwinds the rest
do
  local eng = SE.new(env(), { S("a"), S("b", { observe = function() error("x") end, undo = function() log[#log + 1] = "undo b"; return false, "stuck" end }), S("c") })
  run(eng, 1, 400)
  eq(select(2, eng:state()), "error", "unwind give-up aborts")
  eq(seq(), "act a,act b,undo b,undo b,undo b,undo a", "unwind give-up retries then restore continues")
  eq(eng:data(true).restore_ok, false, "unwind give-up restore failed")
end

-- undo is polled (nil = wait) and retried after false; succeeds -> restore ok
do
  local calls = 0
  local eng = SE.new(env(), { S("a", { undo = function()
    calls = calls + 1
    if calls == 1 then return nil end
    if calls == 2 then return false, "busy" end
    return true
  end }) })
  run(eng, 1)
  eq(calls, 3, "undo polled then retried"); eq(eng:data(true).restore_ok, true, "undo retry ok")
end

-- undo that never succeeds: restore FAILED with note, engine still DONE
do
  local eng = SE.new(env(), { S("a", { undo = function() return false, "stuck" end }) })
  run(eng, 1)
  local d = eng:data(true)
  eq(d.restore_ok, false, "restore fails"); eq(d.restore_notes[1]:find("stuck", 1, true) ~= nil, true, "restore note")
  eq(eng:state(), "DONE", "restore fail done")
end

-- preflight refused / confirm refused: nothing runs, restore empty
do
  seq()
  local eng = SE.new(env(), { S("a") }, { preflight = function() return false, "in combat" end })
  run(eng, 1)
  eq(select(2, eng:state()), "refused", "preflight reason")
  eq(eng:data(true).abort, "refused: in combat", "preflight abort text")
  eq(#eng:data(true).results, 0, "preflight no steps"); eq(seq(), "", "preflight nothing acted")
  local eng2 = SE.new(env(), { S("a") }, { confirm = function() return false, "no" end })
  run(eng2, 1)
  eq(select(2, eng2:state()), "refused", "confirm refused"); eq(seq(), "", "confirm nothing acted")
end

-- confirm waits (nil) until yes
do
  local n = 0
  local eng = SE.new(env(), { S("a") }, { confirm = function() n = n + 1; if n < 3 then return nil end; return true end })
  run(eng, 1)
  eq(n, 3, "confirm waits"); eq(eng:data(true).results[1].result, "PASS", "confirm then runs")
end

-- snapshot + final diff reach the report
do
  local eng = SE.new(env(), { S("a") }, {
    snapshot = function() return { fuel = 2 } end,
    final = function() return { fuel = 1 } end,
    diff = function(a, b) return { "fuel " .. a.fuel .. "->" .. b.fuel } end,
  })
  run(eng, 1)
  eq(eng:data(true).diff[1], "fuel 2->1", "diff line")
end

-- snapshot failure -> ABORT(error), no steps
do
  seq()
  local eng = SE.new(env(), { S("a") }, { snapshot = function() return nil, "no ship" end })
  run(eng, 1)
  eq(select(2, eng:state()), "error", "snapshot error"); eq(seq(), "", "snapshot error nothing acted")
end

-- world lost while running -> ABORT(world-lost), undo runs
do
  local ok = true
  local eng = SE.new(env(), { S("a", { observe = function() return nil end }) }, { alive = function() return ok end })
  run(eng, 1, 8)
  ok = false
  run(eng, 1)
  eq(select(2, eng:state()), "world-lost", "world lost reason"); eq(seq(), "act a,undo a", "world lost restore")
end

-- ship lost: alive false -> ship_lost, needs_ship undo skipped (noted, restore_ok false), file undo still runs, verdict SHIP DESTROYED
do
  seq()
  local ok = true
  local st = { S("a", { observe = function() return true end }),
    S("b", { observe = function() return nil end }) }
  st[2].needs_ship = true
  local eng = SE.new(env(), st, { alive = function() return ok end })
  run(eng, 1, 10)
  ok = false
  run(eng, 1)
  local d = eng:data(true)
  eq(d.ship_lost, true, "lost flag"); eq(select(2, eng:state()), "world-lost", "lost reason")
  eq(seq(), "act a,act b,undo a", "lost: ship undo skipped, file undo runs")
  eq(d.restore_ok, false, "lost: restore not ok"); eq(d.restore_notes[1], "b: skipped, ship lost", "lost note")
  local L = SR.lines(d)
  local v
  for _, l in ipairs(L) do if l:find("Restore verdict", 1, true) then v = l end end
  eq(v, "Restore verdict: SHIP DESTROYED (not restored)", "lost verdict")
  eq(eng.ctx.lost(), true, "ctx.lost")
end
-- alive false only after the run (during restore) also marks the ship lost
do
  seq()
  local n = 0
  local s1 = S("a"); s1.needs_ship = true
  local eng = SE.new(env(), { s1 }, { alive = function() n = n + 1; return n < 4 end })
  run(eng, 1)
  eq(eng:data(true).ship_lost, true, "restore-time loss flagged")
end
-- verify: diff returns (lines, bad=true) -> restore_ok false; touch hook gets each path once
do
  local touched = {}
  local eng = SE.new(env(), { S("a", { act = function(c) c.touch("f1"); c.touch("f1"); c.touch("f2") end }) },
    { touch = function(p) touched[#touched + 1] = p end, final = function() return {} end,
      diff = function() return { "file differed: f1" }, true end })
  run(eng, 1)
  local d = eng:data(true)
  eq(table.concat(touched, ","), "f1,f2", "touch hook once per path"); eq(d.restore_ok, false, "diff bad -> restore failed")
  eq(d.diff[1], "file differed: f1", "diff line kept")
  local ok2 = SE.new(env(), { S("a") }, { final = function() return {} end, diff = function() return {} end })
  run(ok2, 1)
  eq(ok2:data(true).restore_ok, true, "diff clean -> restore ok")
end

-- long tick gap (game paused/loading, hidden window): never aborts, the gap is not counted by step timeouts, restore completes
do
  local eng
  eng = SE.new(env(), { S("a", { timeout = 5, observe = function() if eng.skipped and eng.now > 8 then return true, "late" end end }) })
  for t = 1, 6 do eng:tick(t) end                           -- a is running, 1 s per tick
  eng:tick(60)                                              -- 54 s gap: skipped
  eq(select(2, eng:state()), nil, "gap: no abort reason")
  eq(eng:state() ~= "ABORT" and eng:state() ~= "RESTORE", true, "gap: still running")
  eq(eng.skipped, 54, "gap: skipped seconds counted aside")
  CLK = 60
  run(eng, 1)
  eq(eng:state(), "DONE", "gap done"); eq(eng:data(true).results[1].result, "PASS", "gap: step not timed out by the pause")
end

-- resume state: written per step (results/current step change), mid-run, kept on abort, deleted on clean finish
local function RS(id, risk) return S(id, { risk = risk }) end
local function plan() return { RS("M0"), RS("A1"), RS("A2"), RS("M0b"), RS("B1"), RS("B2"), RS("R0"), RS("C1") } end
local BI = { M0 = true, M0b = true, R0 = true }
do
  local saved, cleared = {}, 0
  local o = { ship = "7", report_path = "rep1.txt", block_ids = BI,
    resume_save = function(st) saved[#saved + 1] = st end, resume_clear = function() cleared = cleared + 1 end }
  local P = plan()
  P[5] = S("B1", { observe = function() return nil end, timeout = 3 })   -- B1 never finishes: timeout ABORT
  local eng = SE.new(env(), P, o)
  eq(run(eng, 1), true, "rs abort done")
  eq(cleared, 1, "rs plain run clears the old resume file at its start")
  local last = saved[#saved]
  eq(last.step, "B1", "rs aborted step"); eq(last.block, "M0b", "rs block start of the aborted step"); eq(last.ship, "7", "rs ship")
  eq(last.report, "rep1.txt", "rs report path")
  local ids = {}
  for _, d in ipairs(last.done) do ids[#ids + 1] = d.id .. ":" .. d.result end
  eq(table.concat(ids, ","), "M0:PASS,A1:PASS,A2:PASS,M0b:PASS", "rs done list excludes the aborted step")
  eq(type(last.time), "number", "rs time")
  eq(#saved >= 5, true, "rs written per step, not only at the end")
  eq(saved[1].step, "M0", "rs first write while the first step runs")
end
do   -- clean finish: nothing left (clear called, no write after DONE)
  local saved, cleared = {}, 0
  local eng = SE.new(env(), plan(), { ship = "7", block_ids = BI, resume_save = function(st) saved[#saved + 1] = st end,
    resume_clear = function() cleared = cleared + 1 end })
  run(eng, 1)
  eq(eng:state(), "DONE", "rs clean done"); eq(cleared, 2, "rs clean: cleared at start and at the end")
  local a = saved[#saved]
  eq(a.step ~= nil, true, "rs mid-run states were written")
  eq(#eng:data(true).results, 8, "rs clean ran all steps")
end
do   -- refused before the run: no resume file written
  local saved = {}
  local eng = SE.new(env(), plan(), { ship = "7", block_ids = BI, resume_save = function(st) saved[#saved + 1] = st end,
    preflight = function() return false, "no" end })
  run(eng, 1)
  eq(#saved, 0, "rs refused run writes nothing")
end

-- resume at the block start: earlier steps skipped, M0 re-run, header lines, prior counts
do
  log = {}
  local st = { report = "old.txt", ship = "7", step = "B1", block = "M0b",
    done = { { id = "M0", result = "PASS" }, { id = "A1", result = "PASS" }, { id = "A2", result = "FAIL" }, { id = "M0b", result = "SKIP" } } }
  local saved, cleared = {}, 0
  local eng = SE.new(env(), plan(), { ship = "7", block_ids = BI, resume = st,
    resume_save = function(x) saved[#saved + 1] = x end, resume_clear = function() cleared = cleared + 1 end,
    header = { { "Ship", "x" } } })
  eq(run(eng, 1), true, "rsm done")
  local ids = {}
  for _, r in ipairs(eng:data(true).results) do ids[#ids + 1] = r.id end
  eq(table.concat(ids, ","), "M0,M0b,B1,B2,R0,C1", "rsm: M0 fresh, A1/A2 not re-run, block start onwards")
  local acts = seq()
  eq(acts:find("act A1", 1, true) == nil and acts:find("act A2", 1, true) == nil, true, "rsm: skipped steps never acted")
  eq(acts:find("act M0,", 1, true) ~= nil, true, "rsm: fresh M0 start snapshot acted")
  eq(cleared, 1, "rsm: only the clean finish clears (resume start keeps the file)")
  local h = eng:data(true).header
  eq(h[1], "Resumed run: restore target = state at resume start, not the original start", "rsm header 1")
  eq(h[2], "Resumed from report old.txt, steps already done: PASS 1 FAIL 1 SKIP 0", "rsm header 2 (M0 and the block are re-run, not counted)")
  eq(h[3][1], "Ship", "rsm caller header kept")
  local L = SR.lines(eng:data(true))
  local f1, f2 = false, false
  for _, l in ipairs(L) do
    if l == h[1] then f1 = true end
    if l == h[2] then f2 = true end
  end
  eq(f1 and f2, true, "rsm report prints the two header lines")
end
do   -- aborted again inside the resumed block: new state keeps the earlier done entries
  log = {}
  local st = { report = "old.txt", ship = "7", step = "B1", block = "M0b",
    done = { { id = "M0", result = "PASS" }, { id = "A1", result = "PASS" }, { id = "A2", result = "FAIL" } } }
  local saved = {}
  local P = plan()
  P[6] = S("B2", { observe = function() return nil end, timeout = 3 })
  local eng = SE.new(env(), P, { ship = "7", block_ids = BI, resume = st, resume_save = function(x) saved[#saved + 1] = x end })
  run(eng, 1)
  local last, ids = saved[#saved], {}
  for _, d in ipairs(last.done) do ids[#ids + 1] = d.id .. ":" .. d.result end
  eq(last.step, "B2", "rsm2 aborted step"); eq(last.block, "M0b", "rsm2 block")
  eq(table.concat(ids, ","), "A1:PASS,A2:FAIL,M0:PASS,M0b:PASS,B1:PASS", "rsm2 earlier done kept, M0 fresh, aborted step not done")
end

-- resume refusals: other ship, ship gone, unknown block
do
  local function try(st, o)
    o = o or {}
    local eng = SE.new(env(), plan(), { ship = o.ship or "7", block_ids = BI, resume = st, alive = o.alive })
    run(eng, 1)
    return eng
  end
  local e1 = try({ ship = "8", step = "B1", block = "M0b", done = {} })
  eq(select(2, e1:state()), "refused", "rsr other ship refused"); eq(e1:data(true).abort:find("ship 8", 1, true) ~= nil, true, "rsr other ship text")
  eq(#e1:data(true).results, 0, "rsr other ship: nothing ran")
  local e2 = try({ ship = "7", step = "B1", block = "M0b", done = {} }, { alive = function() return false end })
  eq(select(2, e2:state()), "refused", "rsr ship gone refused"); eq(e2:data(true).abort:find("gone", 1, true) ~= nil, true, "rsr gone text")
  local e3 = try({ ship = "7", step = "Z", block = "Zblock", done = {} })
  eq(select(2, e3:state()), "refused", "rsr unknown block refused")
  eq((try({ ship = "7", step = "B1", block = "M0b", done = {} }, { alive = function() return true end }):state()), "DONE", "rsr same ship runs")
end

-- send pacing: one command per tick, >= 0.4 s apart, observe waits for the queue
do
  local e = env()
  local obsT
  local eng = SE.new(e, { { id = "p", name = "pace", risk = "S",
    act = function(c) c.send("c1"); c.send("c2"); c.send("c3") end,
    observe = function() obsT = CLK; return true, "" end } })
  run(eng, 0.1)
  eq(#e.sent, 3, "pace sent 3"); eq(e.sent[1].c .. e.sent[2].c .. e.sent[3].c, "c1c2c3", "pace order")
  local gap_ok = true
  for k = 2, #e.sent do if e.sent[k].t - e.sent[k - 1].t < SE.SEND_GAP - 1e-9 then gap_ok = false end end
  eq(gap_ok, true, "pace gap >= 0.4 s")
  eq(obsT >= e.sent[3].t, true, "observe waits for queue")
end

-- items moved return plan: newest first, unlimited target -> all back
do
  local moved = { { item = "Hydrogen", qty = 100, from = 1, to = 2 }, { item = "Hydrogen", qty = 50, from = 1, to = 3 } }
  local plan = SE.plan_return(moved, nil)
  eq(#plan, 2, "plan count"); eq(plan[1].qty, 50, "plan newest first"); eq(plan[1].src, 3, "plan src"); eq(plan[1].dst, 1, "plan dst")
  eq(plan[1].back, 50, "plan back unlimited"); eq(plan[2].left, 0, "plan no left")
end
-- target full: only 30 fits in inv 1; newest takes 30, the rest is listed as leftover
do
  local moved = { { item = "Hydrogen", qty = 100, from = 1, to = 2 }, { item = "Hydrogen", qty = 50, from = 1, to = 3 } }
  local plan = SE.plan_return(moved, function(inv, item) if inv == 1 then return 30 end end)
  eq(plan[1].back, 30, "full: newest back 30"); eq(plan[1].left, 20, "full: newest left 20")
  eq(plan[2].back, 0, "full: second nothing fits"); eq(plan[2].left, 100, "full: second all left")
  local total_left = plan[1].left + plan[2].left
  eq(total_left, 120, "full: leftover total")
end
-- other items / other target do not share room
do
  local moved = { { item = "Hydrogen", qty = 10, from = 1, to = 2 }, { item = "Warp fuel", qty = 10, from = 1, to = 2 } }
  local plan = SE.plan_return(moved, function(inv, item) return item == "Hydrogen" and 4 or 0 end)
  eq(plan[2].back, 4, "room per item (hydrogen)"); eq(plan[1].back, 0, "room per item (warp fuel none)")
end

-- restore mismatch: leftover recorded at VERIFY (PASS step stays PASS); clean return -> no mismatch
do
  local eng = SE.new(env(), { S("a", { act = function(c) c.moved[#c.moved + 1] = { item = "Hydrogen", qty = 20, from = 3, to = 1, left = 20, returned_ok = false, note = "return skipped" } end }) })
  run(eng, 1)
  local d = eng:data(true)
  eq(d.results[1].result, "PASS", "mismatch step still PASS")
  eq(#d.mismatch, 1, "mismatch one entry"); eq(d.mismatch[1].item, "Hydrogen", "mismatch item")
  eq(d.mismatch[1].qty, 20, "mismatch qty"); eq(d.mismatch[1].where, 1, "mismatch where"); eq(d.mismatch[1].note, "return skipped", "mismatch note")
  local eng2 = SE.new(env(), { S("a", { act = function(c) c.moved[#c.moved + 1] = { item = "Hydrogen", qty = 20, from = 3, to = 1, left = 0, returned_ok = true } end }) })
  run(eng2, 1)
  eq(#eng2:data(true).mismatch, 0, "clean return: no mismatch")
end

-- report: lines, summary, moved leftover, files, diff
do
  local data = { finished = false, header = { { "Mod", "1.2" } },
    results = { { id = "a", name = "Fuel", risk = "S", result = "PASS", detail = "ok", secs = 1.5 },
      { id = "b", name = "Move", risk = "M", result = "ABORT", detail = "timeout: b", secs = 5 } },
    abort = "timeout: b", restore_ok = true, restore_notes = {},
    moved = { { item = "Hydrogen", qty = 100, from = 1, to = 2, returned_ok = false, left = 20, note = "target full" } },
    files = { "a.json" }, diff = {} }
  local L = SR.lines(data)
  local function has(s) for _, l in ipairs(L) do if l == s then return true end end return false end
  eq(L[1]:find("INCOMPLETE", 1, true) ~= nil, true, "rep incomplete")
  eq(has("MSFleet self-test report"), true, "rep title")
  eq(has("Mod: 1.2"), true, "rep header")
  eq(has("Aborted: timeout: b"), true, "rep abort line")
  eq(has("[PASS] a Fuel (S, 1.5 s) ok"), true, "rep pass line")
  eq(has("[ABORT] b Move (M, 5.0 s) timeout: b"), true, "rep abort step line")
  eq(has("PASS 1 FAIL 0 SKIP 0 ABORT 1"), true, "rep summary")
  eq(has("Restore: OK"), true, "rep restore")
  eq(has("  Hydrogen x100  1 -> 2  left 20 not returned (target full)"), true, "rep moved leftover")
  eq(has("  a.json"), true, "rep files")
  eq(has("  no differences"), true, "rep no diff")
  eq(has("Restore mismatches:"), true, "rep mismatch section")
  local dm = { finished = true, results = {}, restore_ok = true, restore_notes = {}, moved = {}, files = {}, diff = {},
    mismatch = { { item = "Warp fuel", qty = 100, where = 2, note = "return skipped: slot holds more" } } }
  local LM = SR.lines(dm)
  local function hasM(s) for _, l in ipairs(LM) do if l == s then return true end end return false end
  eq(hasM("Restore verdict: restore incomplete"), true, "rep incomplete verdict")
  eq(hasM("  RESTORE MISMATCH Warp fuel x100 left in 2 (return skipped: slot holds more)"), true, "rep mismatch line")
  eq(hasM("Restore verdict: clean restore"), false, "rep not clean with mismatch")
  local LF = SR.lines({ finished = true, results = {}, restore_ok = false, restore_notes = {}, moved = {}, files = {}, diff = {},
    mismatch = dm.mismatch })
  local fail_v = false
  for _, l in ipairs(LF) do if l == "Restore verdict: restore failed" then fail_v = true end end
  eq(fail_v, true, "rep restore failed verdict wins")
  local n = 0
  eq(SR.write(function() n = n + 1 end, data), #L, "rep write count"); eq(n, #L, "rep write lines")
  local L2 = SR.lines({ finished = true, results = {}, restore_ok = false, restore_notes = { "a: stuck" },
    moved = { { item = "Water", qty = 5, from = 1, to = 2, returned_ok = true } }, files = {}, diff = { "fuel 2->1" } })
  eq(L2[1]:find("INCOMPLETE", 1, true) == nil, true, "rep finished no marker")
  eq(L2[1], "MSFleet self-test report", "rep finished first line")
  local function has2(s) for _, l in ipairs(L2) do if l == s then return true end end return false end
  eq(has2("Restore: FAILED"), true, "rep restore failed"); eq(has2("  - a: stuck"), true, "rep restore note")
  eq(has2("  Water x5  1 -> 2  returned ok"), true, "rep moved ok"); eq(has2("  fuel 2->1"), true, "rep diff line")
  eq(has2("PASS 0 FAIL 0 SKIP 0 ABORT 0"), true, "rep empty summary")
end
"""

if __name__ == "__main__":
    try:
        T.run(BODY)
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
