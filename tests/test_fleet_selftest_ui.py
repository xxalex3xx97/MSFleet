import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
# lua.exe lookup: test_fleet_pager.find_lua reads MS_MODS_ROOT\tools\lua\lua.exe (this machine: F:\MainSequence)
os.environ.setdefault("MS_MODS_ROOT", r"F:\MainSequence")
import test_fleet_pager as T

BODY = r"""
local ST = dofile(SRC .. "selftest_ui.lua")
local function has(list, s) for _, v in ipairs(list) do if tostring(v):find(s, 1, true) then return true end end return false end

-- fake fleet / api / fleet_ui module; o overrides the ship, selection and fleet state
local function mk(o)
  o = o or {}
  local sel = o.sel or { "65281" }
  local F = { sent = {}, ships = o.ships or { { id = "65281", name = "Dozer", role = "Mine", owner = "-", status_text = "Idle", rmask = 63 } },
    pil = o.pil or 0, em = o.em or "", busy = {}, danger = {} }
  F.send_paced = function(c, id) F.sent[#F.sent + 1] = tostring(id) .. "|" .. c end
  F.get_state = function() return { groups = {}, ships = F.ships } end
  F.piloted = function() return F.pil end
  F.emergency = function() return F.em end
  F.dock_busy = function() return F.busy end
  F.sector_danger = function() return F.danger end
  F.detail = function() return nil end
  F.log = function() return {} end
  F.sectors = function() return o.sectors or {} end
  F.live_names = function() return { "A.txt", "B.json" } end
  local Mx = { OWNER_MINING = "Mining", selftest_api = { selIds = function() return sel end, applyRole = function() end } }
  local api = { subOpen = function() return true end, subClose = function() end, subShown = function() return false end, ok = function() return true end, subIds = function() return { "dev", "fleet" } end }
  return ST.new({ fleet = F, api = api, M = Mx, resume_path = o.resume_path }), F
end

-- hook wiring, no natives: natives listed unwired, nil-returning inventory hooks, invxfer false
MSFleetNative_version = nil; MSFleetNative_get = nil
local C, F = mk()
eq(has(C.unwired, "MSFleetNative_version"), true, "natives missing listed")
eq(has(C.unwired, "on_foot"), false, "on_foot wired (S5c): not in the unwired list")
eq(has(C.unwired, "adjacent_safe"), false, "adjacent_safe wired (S5c): not in the unwired list")
eq(has(C.unwired, "spawn_enemy"), false, "spawn_enemy wired (dev command on the paced channel)")
eq(has(C.unwired, "inv_ids"), false, "inv_ids wired (st:inv bridge)")
eq(has(C.unwired, "sel_ids"), false, "sel_ids wired")
eq(has(C.unwired, "apply_role"), false, "apply_role wired")
eq(has(C.unwired, "dock_dist (optional, SKIP: "), true, "optional dock_dist listed with its SKIP reason")
local E = C.env
for _, n in ipairs({ "version", "get", "sel_ids", "apply_role", "ship_row", "data_file", "read_file", "write_file", "doing",
  "busy_dock", "piloted", "plan_return", "enemy_sector", "disk_has", "detail", "log_rows", "name_of", "logs_writable",
  "invxfer_verified", "inv_ids", "inv_slots", "inv_move", "unit_inv", "win_open", "win_close", "win_is_open", "send", "fleet" }) do
  eq(E[n] ~= nil, true, "wired " .. n)
end
eq(E.invxfer_verified(), false, "invxfer not verified")
eq(E.inv_ids(), nil, "inv_ids returns nil")
eq(#E.plan_return({}, nil), 0, "plan_return empty")
eq(E.ship_row() == nil, true, "ship_row nil before a run")
C.sid = "65281"; eq(E.ship_row().name, "Dozer", "ship_row by sid")
eq(E.name_of("65281"), "Dozer", "name_of")

-- S5a2 hooks with a real source
C.sid = "65281"
eq(E.spawn_enemy("65281"), true, "spawn_enemy returns sent")
eq(F.sent[#F.sent], "65281|spawn_enemy", "spawn_enemy goes on the paced channel")
eq(mk({ sectors = { { id = "7", name = "B", ores = "Iron" }, { id = "8", name = "C", ores = "" } } }).env.belt_sector(), "7", "belt_sector: first sector with ores")
eq(mk({ sectors = { { id = "8", name = "C", ores = "" } } }).env.belt_sector() == nil, true, "belt_sector: none without ores")
eq(has(E.windows(), "dev"), true, "windows from api.subIds")
eq(has(E.live_names(), "B.json"), true, "live_names from the fleet")
MSFleetNative_dump = function() return "X:/FleetDump.txt" end
eq(mk().env.dump(), "X:/FleetDump.txt", "dump returns the native path")
MSFleetNative_dump = nil

-- natives present: version wired
MSFleetNative_version = function() return 3 end
MSFleetNative_get = function() return "x=1\n" end
local C2 = mk()
eq(has(C2.unwired, "MSFleetNative_version"), false, "natives present not listed")
eq(C2.env.version("other.txt"), 3, "version wired (other files pass through)")
eq(C2.env.get("other.txt"), "x=1\n", "get wired (other files pass through)")
eq(C2.env.version("SelfTestProbe.txt"), 0, "probe view: step replies only (none yet)")

-- refuse reasons
local C3 = mk({ sel = {} }); local r = C3.start_request()
eq(r.ok, false, "none selected refused"); eq(has(r.why, "exactly one"), true, "none selected text")
eq(has(mk({ sel = { "1", "2" } }).start_request().why, "exactly one"), true, "two selected")
eq(has(mk({ sel = { "9" } }).start_request().why, "not in FleetShips"), true, "not in FleetShips")
eq(has(mk({ pil = 65281 }).start_request().why, "piloted"), true, "piloted")
eq(has(mk({ em = "flee now" }).start_request().why, "emergency is open"), true, "emergency")
eq(has(mk({ ships = { { id = "65281", name = "Dozer", role = "Mine", owner = "Mining", status_text = "Idle" } } }).start_request().why, "mining mod"), true, "owned by mining mod")
eq(has(mk({ ships = { { id = "65281", name = "Dozer", role = "Mine", owner = "-", status_text = "In combat" } } }).start_request().why, "combat"), true, "combat")

-- confirm text and the header
local C4 = mk()
local r4 = C4.start_request()
eq(r4.ok, true, "start ok")
eq(r4.title, "Run self-test on Dozer (65281)", "title ship name and id")
eq(r4.steps > 0, true, "steps built")
for _, k in ipairs({ "Risky steps", "Movement steps", "Items moved", "Irreversible effects", "Combat fallback", "Estimated time", "Restore plan", "Not wired now" }) do
  eq(has({ r4.body }, k), true, "confirm text " .. k)
end
local hdr = C4.engine.opts.header
local unw, ver = nil, nil
for _, kv in ipairs(hdr) do if kv[1] == "Unwired hooks" then unw = kv[2] end; if kv[1] == "Verify on first live run" then ver = kv[2] end end
eq(has({ unw }, "name_file"), true, "report header lists unwired hooks")
eq(has({ ver }, "fleet.dock_auto target"), true, "report header lists assumed names")
-- S5a2: only the documented no-source hooks and the M2 hooks stay unwired
local ALLOWED = { name_file = 1, group_counts = 1, combat_sections = 1, dev_keys = 1,
  dev_get = 1, dev_set = 1, dock_dist = 1, inv_free = 1 }
for _, u in ipairs(C4.unwired) do
  eq(ALLOWED[u:match("^(%S+)")] ~= nil, true, "unexpected unwired hook: " .. u)
end
for nm in pairs(ALLOWED) do eq(has(C4.unwired, nm), true, "documented unwired: " .. nm) end
eq(#C4.unwired, 8, "unwired count = 6 no-source + 2 optional (SKIP); M2 inv hooks wired")
eq(C4.env.invxfer_verified(), false, "invxfer not verified before a live st:inv ok")
eq(C4.status().state, "checking", "state before first tick")
-- restore mismatch on the window summary: leftover -> 'restore incomplete'; clean return -> no suffix
C4.engine.ctx.moved = { { item = "Hydrogen", qty = 20, from = 3, to = 1, left = 20, returned_ok = false, note = "return skipped" } }
eq(C4.status().summary:find("| restore incomplete", 1, true) ~= nil, true, "summary restore incomplete on leftover")
C4.engine.ctx.moved = { { item = "Hydrogen", qty = 20, from = 3, to = 1, left = 0, returned_ok = true } }
eq(C4.status().summary:find("restore incomplete", 1, true) == nil, true, "summary clean when returned")
C4.engine.ctx.moved = {}
eq(C4.cancel(), true, "cancel before confirm")
eq(C4.status().state, "cancelled", "cancelled state")
eq(C4.confirm(), false, "confirm after cancel refused")

-- live preflight: polled probes, refusal on MSCore not loaded and on a ShipBlockDock
local ver_n, txt = 0, ""
MSFleetNative_version = function() return ver_n end
MSFleetNative_get = function() return txt end
local C5 = mk()
local ctx = { sent = {} }
-- preflight asks go through the shared probe queue: send = env.send (queues), tick = dispatch/match
local function fwd(C, c) return function(s) c.sent[#c.sent + 1] = s; C.env.send(s) end end
ctx.send = fwd(C5, ctx)
eq(C5.preflight(ctx), nil, "waiting for caps reply")
eq(ctx.sent[1], "st:probe:caps", "caps probe sent")
pcall(C5.tick)   -- dispatched (base = seq of the old text)
ver_n = 1; txt = "seq=1\nms_loaded=0\n"
pcall(C5.tick)   -- reply matched
local ok5, why5 = C5.preflight(ctx)
eq(ok5, false, "ms_loaded=0 refused"); eq(why5, "MSCore is not loaded", "ms_loaded text")

local C6 = mk()
local ctx6 = { sent = {} }
ctx6.send = fwd(C6, ctx6)
ver_n = 5; txt = "seq=5\nms_loaded=1\n"
C6.preflight(ctx6)
pcall(C6.tick)
ver_n = 6; txt = "seq=6\nms_loaded=1\n"
pcall(C6.tick)
eq(C6.preflight(ctx6), nil, "snap probe sent")
eq(ctx6.sent[2], "st:snap", "snap probe sent")
pcall(C6.tick)
ver_n = 7; txt = "seq=7\nhull=1/1\ndock_obj=ShipBlockDock_3\n"
pcall(C6.tick)
local ok6, why6 = C6.preflight(ctx6)
eq(ok6, false, "ShipBlockDock refused"); eq(has({ why6 }, "ShipBlockDock"), true, "ShipBlockDock text")
MSFleetNative_version = nil; MSFleetNative_get = nil

-- item 4: preflight primes inv_pump (ids), the ids reply with a unit primes its slot list -> invxfer_verified before D9/D10
do
  local V, TX = 20, ""
  MSFleetNative_version = function() return V end
  MSFleetNative_get = function() return TX end
  local C9, F9 = mk()
  assert(C9.start_request().ok == true, 'start_request refused')
  local c9 = { sent = {} }
  c9.send = fwd(C9, c9)
  -- the engine (started above) also drives preflight through the same queue: each round serves one new reply
  local n0 = #F9.sent
  local pf, seq = nil, 1
  for _ = 1, 12 do
    seq = seq + 1; V = V + 1; TX = ("seq=%d\nms_loaded=1\nhull=1/1\ndock_obj=none\n"):format(seq)
    pf = C9.preflight(c9); pcall(C9.tick)
    if pf == true then break end
  end
  eq(pf, true, "preflight ok")
  -- one reply per tick (the engine's own preflight/snap requests may still be in the queue ahead of ids)
  local function serve(fn, n)
    for _ = 1, n do seq = seq + 1; V = V + 1; TX = fn(seq); pcall(C9.tick) end
  end
  local function generic(s) return ("seq=%d\nms_loaded=1\nhull=1/1\ndock_obj=none\n"):format(s) end
  local function sent_at(from, s) for i = from, #F9.sent do if F9.sent[i] == s then return i end end end
  for _ = 1, 12 do serve(generic, 1); if sent_at(n0 + 1, "65281|st:inv:ids") then break end end
  eq(sent_at(n0 + 1, "65281|st:inv:ids") ~= nil, true, "preflight primed: st:inv:ids sent")
  serve(function(s) return ("seq=%d\nok=1\nsid=65281\ncargo=1\nwarp=2\nunit=3\n"):format(s) end, 1)   -- ids reply
  eq(sent_at(n0 + 1, "65281|st:inv:slots:3") ~= nil, false, "slot list not requested before the tick that reads ids")
  pcall(C9.tick)
  eq(sent_at(n0 + 1, "65281|st:inv:slots:3") ~= nil, true, "ids ok + unit>0: unit slot list requested")
  eq(C9.env.invxfer_verified(), false, "not verified before the slot list reads back")
  serve(function(s) return ("seq=%d\nrows=0\n"):format(s) end, 1)
  pcall(C9.tick)
  eq(C9.env.invxfer_verified(), true, "verified after ids + unit slots read")
end
MSFleetNative_version = nil; MSFleetNative_get = nil

-- shared probe channel: one request in flight; a step reply never reads as inv and an inv reply never reads as a step
do
  local V, TX = 0, "seq=0\n"
  MSFleetNative_version = function() return V end
  MSFleetNative_get = function() return TX end
  local CQ, FQ = mk()
  CQ.sid = "65281"
  local sc = { sent = {} }; sc.send = fwd(CQ, sc)
  CQ.env.inv_ids("65281"); pcall(CQ.tick)
  eq(FQ.sent[#FQ.sent], "65281|st:inv:ids", "interleave: inv ids in flight")
  sc.send("st:snap"); pcall(CQ.tick)
  eq(#FQ.sent, 1, "interleave: step probe waits behind the in-flight inv probe")
  V = 1; TX = "seq=1\nhull=1/1\n"; pcall(CQ.tick)   -- step-shaped reply while inv is pending
  eq(CQ.env.version("SelfTestProbe.txt"), 0, "interleave: step-shaped reply is not read as the inv reply")
  V = 2; TX = "seq=2\nok=1\nsid=65281\ncargo=1\nwarp=2\nunit=3\n"; pcall(CQ.tick)   -- ids reply; unit slot list queued behind the step probe
  eq(CQ.env.inv_ids("65281")[2], 2, "interleave: ids cached from its own reply")
  pcall(CQ.tick)
  eq(FQ.sent[#FQ.sent], "65281|st:snap", "interleave: queued step probe goes out next")
  V = 3; TX = "seq=3\nhull=5/10\n"; pcall(CQ.tick)
  eq(CQ.env.version("SelfTestProbe.txt"), 1, "interleave: step view bumps for its own reply")
  eq(CQ.env.get("SelfTestProbe.txt"), "seq=3\nhull=5/10\n", "interleave: step view text is its own reply")
  pcall(CQ.tick)
  eq(FQ.sent[#FQ.sent], "65281|st:inv:slots:3", "interleave: inv slot list still requested after step probes")
  V = 4; TX = "seq=4\nrows=0\n"; pcall(CQ.tick); pcall(CQ.tick)
  eq(CQ.env.invxfer_verified(), true, "interleave: inv priming completes while step probes are sent")
end
MSFleetNative_version = nil; MSFleetNative_get = nil

-- per-probe timeout: logged, the probe is dropped, the next send waits for the late reply (no cross-read)
do
  local V, TX = 0, "seq=0\n"
  MSFleetNative_version = function() return V end
  MSFleetNative_get = function() return TX end
  local CT, FT = mk()
  CT.sid = "65281"
  local realclock, realprint = os.clock, print
  local T, out = 0, {}
  os.clock = function() return T end
  print = function(s) out[#out + 1] = tostring(s) end
  local ok_t, err_t = pcall(function()
    CT.env.inv_ids("65281"); pcall(CT.tick)
    T = 11; pcall(CT.tick)
    CT.env.send("st:snap"); pcall(CT.tick)
    eq(#FT.sent, 1, "timeout: next probe held while the orphan reply is pending")
    V = 1; TX = "seq=1\nhull=1/1\n"; pcall(CT.tick)
    eq(FT.sent[#FT.sent], "65281|st:snap", "timeout: next probe goes out once the orphan reply landed")
    V = 2; TX = "seq=2\nhull=2/2\n"; pcall(CT.tick)
    eq(CT.env.version("SelfTestProbe.txt"), 1, "timeout: step view bumps for its own reply only")
  end)
  os.clock, print = realclock, realprint
  assert(ok_t, err_t)
  eq(has(out, "SELFTEST probe inv:ids timeout"), true, "timeout: log line '[FleetUI] SELFTEST probe <kind> timeout'")
  eq(has(out, "SELFTEST inv ids not ok: probe timeout") or has(out, "not ok: probe timeout"), true, "timeout: inv line kept")
  MSFleetNative_version = nil; MSFleetNative_get = nil
end

-- kill switch: caps kill_switch=1 refuses the preflight with the reason; the reason stays in the window progress
do
  local vn, tx = 0, ""
  MSFleetNative_version = function() return vn end
  MSFleetNative_get = function() return tx end
  local C8 = mk()
  local ctx8 = { sent = {} }
  ctx8.send = fwd(C8, ctx8)
  eq(C8.preflight(ctx8), nil, "kill: caps probe sent")
  pcall(C8.tick)
  vn = 1; tx = "seq=1\nms_loaded=1\nkill_switch=1\n"
  pcall(C8.tick)
  local ok8, why8 = C8.preflight(ctx8)
  eq(ok8, false, "kill_switch=1 refused"); eq(why8, "MSCore kill_switch=1", "kill_switch reason")
  local C9 = mk(); eq(C9.start_request().ok, true, "start ok with natives present")
  C9.engine:_abort("refused", "MSCore kill_switch=1")
  eq(has({ C9.status().progress }, "refused: MSCore kill_switch=1"), true, "kill reason in status progress")
  MSFleetNative_version = nil; MSFleetNative_get = nil
end

-- busy_dock never returns the test ship's own dock (occupant = sid)
do
  local C10, Fx = mk()
  C10.sid = "65281"
  local own = { ["5"] = "65281" }
  Fx.dock_busy = function() return own end
  eq(C10.env.busy_dock() == nil, true, "busy_dock: own dock excluded")
  Fx.dock_busy = function() return { ["5"] = "65281", ["6"] = "70000" } end
  eq(C10.env.busy_dock(), "6", "busy_dock: other ship's dock")
end

-- report write failure is shown in status progress (no folder created)
do
  local C11 = mk()
  C11.report = "C:/no_such_dir_selftest_probe/r.txt"
  eq(C11.write_report({}), false, "report write fails on a missing folder")
  eq(has({ C11.status().progress }, "report write failed: C:/no_such_dir_selftest_probe/r.txt"), true, "report write failure shown")
end

-- enemy_sector (F3.warp target): fewest enemies first, prefer low level, High only as the last resort; numeric levels (0 None .. 3 High)
do
  local Cx, F = mk({})
  F.danger = { { id = "2229", count = 3, level = 3 }, { id = "2217", count = 5, level = 2 }, { id = "2153", count = 9, level = 1 }, { id = "9", count = 0, level = 1 } }
  eq(Cx.env.enemy_sector(), "2217", "enemy_sector: High is last even with the lowest count; then lowest count")
  F.danger = { { id = "2229", count = 3, level = 3 }, { id = "2230", count = 7, level = 3 } }
  eq(Cx.env.enemy_sector(), "2229", "enemy_sector: only High left = the lowest count High")
  F.danger = { { id = "9", count = 0, level = 1 }, { id = "8", count = 4, level = 0, unknown = true } }
  eq(Cx.env.enemy_sector() == nil, true, "enemy_sector: none without a counted sector")
end

-- the M0 snapshot step leads the plan (before any other step, G3 included)
do
  local Cx = mk({})
  eq(C4.steps[1].id, "M0", "M0 is the first step")
end

-- irreversible list follows the plan (D8, D10, D3 unload, F3 spawn all in the full plan), no 'none planned'
eq(has({ r4.body }, "jump-target clear (D8)"), true, "irreversible D8")
eq(has({ r4.body }, "station fuel used (D10)"), true, "irreversible D10")
eq(has({ r4.body }, "real cargo unloaded (D3)"), true, "irreversible D3")
eq(has({ r4.body }, "spawned enemy (F3)"), true, "irreversible F3")
eq(has({ r4.body }, "none planned"), false, "no 'none planned' wording")

-- restore verification: byte-for-byte file diff (touch keeps originals), hull<=0 = ship lost
do
  MSFleetNative_version = function() return 0 end; MSFleetNative_get = function() return "" end
  local C13 = mk()
  local rq = C13.start_request()
  eq(rq.ok, true, "verify: start_request ok")
  C13.snap_on = true
  local tmp = os.tmpname()
  local fh = io.open(tmp, "wb"); fh:write("orig"); fh:close()
  C13.engine.opts.touch(tmp)                       -- engine first-touch hook keeps the original bytes
  fh = io.open(tmp, "wb"); fh:write("orig+probe"); fh:close()
  local row = { row = { role = "Mine", name = "Dozer" } }
  local lines, bad = C13.engine.opts.diff(row, row)
  eq(bad, true, "verify: changed file flagged"); eq(has(lines, "file differed: " .. tmp), true, "verify: diff line names the file")
  fh = io.open(tmp, "rb"); local back = fh:read("*a"); fh:close()
  eq(back, "orig", "verify: file rewritten from the snapshot")
  lines, bad = C13.engine.opts.diff(row, row)
  eq(bad, false, "verify: identical files = no differences"); eq(#lines, 0, "verify: no lines when identical")
  os.remove(tmp)
  eq(C13.alive(), true, "alive: row present")
  C13.note_snap({ hull = "161/200" }); eq(C13.alive(), true, "alive: hull 161")
  C13.note_snap({ hull = "0/200" }); eq(C13.alive(), false, "alive: hull 0 = ship lost")
  MSFleetNative_version = nil; MSFleetNative_get = nil
end

-- single channel: env.send is fleet.send_paced (the one paced writer)
do
  local C12, F12 = mk()
  C12.sid = "65281"
  local n12 = #F12.sent
  C12.env.send("st:probe:caps")
  eq(#F12.sent, n12, "st: probe queued, not written yet")
  pcall(C12.tick)
  eq(F12.sent[#F12.sent], "65281|st:probe:caps", "st: probe leaves through fleet.send_paced")
end

-- channel: the real fleet_stubs writer. send_all and send_paced share one 400 ms clock, no overwrite
local VT = 0
local realopen, realclock, realdelay = io.open, os.clock, rawget(_G, "ExecuteWithDelay")
local writes, pend = {}, {}
os.clock = function() return VT / 1000 end
ExecuteWithDelay = function(ms, fn) pend[#pend + 1] = { due = VT + ms, fn = fn } end
io.open = function(p, mode)
  if p:find("MiningCmd.txt", 1, true) and mode == "w" then
    local buf = {}
    return { write = function(_, s) buf[#buf + 1] = s end, close = function() writes[#writes + 1] = { t = VT, s = table.concat(buf) } end }
  end
  return realopen(p, mode)
end
local FS = dofile(SRC .. "fleet_stubs.lua")
FS.recall({ 1, 2 })
FS.send_paced("eng", 3)
VT = 100
FS.emergency_stop({ 4 })
local function run_to(t)
  while true do
    table.sort(pend, function(a, b) return a.due < b.due end)
    local p = pend[1]
    if not p or p.due > t then break end
    table.remove(pend, 1)
    VT = p.due
    p.fn()
  end
  VT = t
end
run_to(3000)
io.open, os.clock, ExecuteWithDelay = realopen, realclock, realdelay
eq(#writes, 4, "four writes, none lost")
local want = { { "1", "do:recall", 0 }, { "2", "do:recall", 400 }, { "3", "eng", 800 }, { "4", "stop_all", 1200 } }
for i, w in ipairs(want) do
  local id, cmd = (writes[i] and writes[i].s or ""):match("^%d+|(.-)|(.-)\n?$")
  eq(id, w[1], "write " .. i .. " id"); eq(cmd, w[2], "write " .. i .. " cmd"); eq(writes[i].t, w[3], "write " .. i .. " at 400 ms spacing")
end

-- S5c on_foot: no piloted ship AND world ready (ships listed); piloted or no world = not on foot
local C6, F6 = mk { pil = 0 }
eq(C6.env.on_foot(), true, "on_foot: no piloted ship, world ready")
F6.pil = 65281
eq(C6.env.on_foot(), false, "on_foot: piloted ship = not on foot")
local C7 = mk { pil = 0, ships = {} }
eq(C7.env.on_foot(), false, "on_foot: no world (no ships) = not on foot")

-- S5c adjacent_safe: nearest OTHER sector within 50 km of the current one (the sector nearest the ship), must be None/Low
local SEC = { { id = "10", name = "A", ores = {}, at = { 1, 0, 0, 0 } }, { id = "11", name = "B", ores = {}, at = { 1, 10, 0, 0 } },
  { id = "12", name = "C", ores = {}, at = { 1, 100, 0, 0 } } }
local function adj(danger, chunk, secs)
  local Cx, Fx = mk { sectors = secs or SEC }
  Fx.ship_chunk = function() return chunk or { 1, 1, 0, 0 } end
  Fx.danger = danger or {}
  return Cx.env.adjacent_safe()
end
eq(adj({ { id = "11", level = 0, count = 0, age = 5 } }), "11", "adjacent_safe: nearest other (20.5 km) None = safe")
eq(adj({ { id = "11", level = 1, count = 2, age = 5 } }), "11", "adjacent_safe: Low = safe")
eq(adj({ { id = "11", level = 2, count = 3, age = 5 } }), nil, "adjacent_safe: Medium = refused (dangerous)")
eq(adj({ { id = "11", level = 3, count = 3, age = 5 } }), nil, "adjacent_safe: High = refused (dangerous)")
eq(adj({ { id = "11", level = 0, count = 0, age = 5, unknown = true } }), nil, "adjacent_safe: unknown danger = refused")
eq(adj({}), nil, "adjacent_safe: no danger row = refused")
eq(adj({ { id = "11", level = 0, count = 0, age = 5 } }, nil, { SEC[1], SEC[3] }), nil, "adjacent_safe: far sector without a danger row = nil")
eq(adj({ { id = "12", level = 1, count = 0, age = 5 } }, nil, { SEC[1], SEC[3] }), "12", "adjacent_safe: no range limit (204.8 km) = id")
eq(select(2, adj({ { id = "12", level = 1, count = 0, age = 5 } }, nil, { SEC[1], SEC[3] })), 204.8, "adjacent_safe: km returned")
eq(adj({ { id = "11", level = 2, count = 3, age = 5 }, { id = "12", level = 0, count = 0, age = 5 } }), "12", "adjacent_safe: nearest is Medium, picks the farther None sector")
eq(select(2, adj({ { id = "11", level = 3, count = 3, age = 5 } })), "no other sector with danger None/Low", "adjacent_safe: reason when none")
eq(adj({ { id = "11", level = 0, count = 0, age = 5 } }, { 2, 1, 0, 0 }), nil, "adjacent_safe: ship in another system = nil")

-- S1: resume helpers (file read/label/request) and the engine tick independent of any window
do
  local RJ = dofile(SRC .. "rows_json.lua")
  MSFleetNative_version = function() return 0 end; MSFleetNative_get = function() return "" end
  local RP = os.tmpname()
  os.remove(RP)
  local function put(r) local fh = io.open(RP, "wb"); fh:write(RJ.encode({ r })); fh:close() end
  local R0 = mk({ resume_path = RP })
  eq(R0.resume_state(), nil, "resume: no file = nil"); eq(R0.resume_label(), "", "resume: no file = empty label")
  eq(R0.resume_request().ok, false, "resume: nothing to resume refused")
  put({ report = "r.txt", ship = "65281", step = "D3.refuel", block = "M0b", done = "M0:PASS,A1:FAIL,A2:SKIP", time = 5 })
  local st = R0.resume_state()
  eq(st.step, "D3.refuel", "resume: step read"); eq(st.block, "M0b", "resume: block read"); eq(#st.done, 3, "resume: done list read")
  eq(st.done[2].id .. st.done[2].result, "A1FAIL", "resume: done entry")
  eq(R0.resume_label(), "resume from D3.refuel (ship Dozer)", "resume: label")
  -- other ship / ship gone
  put({ report = "r.txt", ship = "999", step = "D3.refuel", block = "M0b", done = "", time = 5 })
  local r9 = R0.resume_request()
  eq(r9.ok, false, "resume: ship gone refused"); eq(r9.why[1]:find("gone", 1, true) ~= nil, true, "resume: gone text")
  local R2 = mk({ resume_path = RP, ships = { { id = "65281", name = "Dozer", role = "Mine", owner = "-", status_text = "Idle" },
    { id = "999", name = "Other", role = "Mine", owner = "-", status_text = "Idle" } } })
  local r8 = R2.resume_request()
  eq(r8.ok, false, "resume: other ship refused"); eq(r8.why[1]:find("resume is for ship 999", 1, true) ~= nil, true, "resume: other ship text")
  -- real resume start: steps before the block dropped, M0 kept, text, state file written by the engine hook
  put({ report = "r.txt", ship = "65281", step = "B1", block = "M0b", done = "M0:PASS,A1:PASS", time = 5 })
  local R3 = mk({ resume_path = RP })
  local full = R3.start_request()
  eq(full.ok, true, "resume: plain start ok"); local nfull = full.steps
  os.remove(RP)
  put({ report = "r.txt", ship = "65281", step = "B1", block = "M0b", done = "M0:PASS,A1:PASS", time = 5 })
  local R4 = mk({ resume_path = RP })
  local rq = R4.resume_request()
  eq(rq.ok, true, "resume: request ok"); eq(rq.steps < nfull, true, "resume: fewer steps than a full run")
  eq(rq.title:find("Resume self-test from B1", 1, true) ~= nil, true, "resume: title"); eq(rq.body:find("Resume from B1", 1, true) == 1, true, "resume: body text")
  eq(R4.engine.steps[1].id, "M0", "resume: M0 first"); eq(R4.engine.steps[2].id, "M0b", "resume: block start second")
  local hd = R4.engine:data(false).header
  eq(hd[1], "Resumed run: restore target = state at resume start, not the original start", "resume: header 1")
  -- hidden window: tick runs with mainOpen false (the always-on timer calls C.tick, no window involved)
  eq(R4.engine:state(), "IDLE", "tick: idle before"); R4.tick(); R4.tick()
  eq(R4.engine:state() ~= "IDLE", true, "tick: engine advances without any window")
  -- engine save hook writes the file, clear hook deletes it
  R4.engine.opts.resume_save({ report = "n.txt", ship = "65281", step = "C1", block = "M0", done = { { id = "A1", result = "PASS" } }, time = 1 })
  eq(R4.resume_state().step, "C1", "resume: engine hook writes the file"); eq(#R4.resume_state().done, 1, "resume: done written")
  R4.engine.opts.resume_clear()
  eq(R4.resume_state(), nil, "resume: clear hook deletes the file")
end

-- dev_win resume widgets: binding, label painting, refusal, missing widgets tolerated (old pak)
do
  local function devwin(widgets, sel)
    local binds, vis, txt = {}, {}, {}
    local objs = {}
    for _, n in ipairs(widgets) do objs[n] = { SetVisibility = function(_, v) vis[n] = v end } end
    local f = function(n) return objs[n] end
    local calls = { start = 0, resume = 0, confirm = 0 }
    local S = { state = "idle", lbl = sel.lbl, req = sel.req }
    local UIx = { text = function(o, t) for n, ob in pairs(objs) do if ob == o then txt[n] = t end end end,
      sub_find = function() end, bindCombat = function() end, paintCombat = function() end,
      bind_button = function(_, n, fn) binds[n] = fn end,
      selftest = { status = function() return { state = S.state } end, resume_label = function() return S.lbl end,
        start_request = function() calls.start = calls.start + 1; S.state = "confirm"; return { ok = true, title = "Run T", body = "b" } end,
        resume_request = function() calls.resume = calls.resume + 1; if S.req.ok then S.state = "confirm" end; return S.req end,
        confirm = function() calls.confirm = calls.confirm + 1; return true end, cancel = function() return true end, stop = function() end, restore_now = function() return true, "x" end } }
    local api = { subShown = function() return true end, subFind = function() return f end, ok = function() return true end, paintScope = function(fn) end }
    local D = dofile(SRC .. "dev_win.lua")({ UI = UIx, api = api, M = {} })
    D.bind(f)
    return D, binds, vis, txt, calls, S
  end
  local W = { "Btn_StSelfTest", "Btn_StSelfResume", "Txt_StSelfResume", "Pnl_StSelfConfirm", "Txt_StSelfConfTitle", "Txt_StSelfConfBody", "Txt_StSelfShip", "Txt_StSelfProg", "Txt_StSelfSum", "Txt_StSelfPath", "Btn_StSelfStop", "Btn_StSelfRestore" }
  local D, binds, vis, txt, calls, S = devwin(W, { lbl = "resume from C1 (ship Dozer)", req = { ok = true, title = "Resume self-test from C1 on Dozer (65281)", body = "Resume from C1" } })
  eq(type(binds.Btn_StSelfResume), "function", "devwin: resume button bound")
  D.selfPaint()
  eq(txt.Txt_StSelfResume, "resume from C1 (ship Dozer)", "devwin: label painted"); eq(vis.Btn_StSelfResume, 0, "devwin: button visible with label")
  binds.Btn_StSelfResume(); D.selfPaint()
  eq(calls.resume, 1, "devwin: click calls resume_request"); eq(calls.start, 0, "devwin: plain start not called")
  eq(txt.Txt_StSelfConfTitle, "Resume self-test from C1 on Dozer (65281)", "devwin: confirm title from resume_request"); eq(vis.Pnl_StSelfConfirm, 0, "devwin: confirm panel shown")
  -- plain Run unchanged
  S.state = "idle"; binds.Btn_StSelfTest(); eq(calls.start, 1, "devwin: Run still start_request")
  -- empty label hides the button
  local D2, b2, v2, t2 = devwin(W, { lbl = "", req = { ok = false, why = { "nothing to resume" } } })
  D2.selfPaint(); eq(v2.Btn_StSelfResume, 1, "devwin: button collapsed when label empty"); eq(t2.Txt_StSelfResume, "", "devwin: empty label painted empty")
  -- refusal shown via the Run refusal path
  local D3, b3, v3, t3 = devwin(W, { lbl = "resume from C1 (ship Dozer)", req = { ok = false, why = { "ship 65281 is gone" } } })
  D3.selfPaint(); b3.Btn_StSelfResume(); D3.selfPaint()
  eq(t3.Txt_StSelfSum, "Refused: ship 65281 is gone", "devwin: refusal shown"); eq(v3.Pnl_StSelfConfirm, 1, "devwin: no confirm on refusal")
  -- old pak: resume widgets missing, nothing errors
  local old = {}; for _, n in ipairs(W) do if not n:find("Resume") then old[#old + 1] = n end end
  local D4, b4 = devwin(old, { lbl = "resume from C1 (ship Dozer)", req = { ok = true, title = "t", body = "b" } })
  D4.selfPaint(); b4.Btn_StSelfResume(); D4.selfPaint(); eq(true, true, "devwin: missing widgets tolerated")
end
"""

if __name__ == "__main__":
    try:
        T.run(BODY)
        base = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
        def rd(p):
            return open(os.path.join(base, p), encoding="utf-8").read()
        assert "UI.selftest" in rd("mods/FleetUI/Scripts/dev_win.lua"), "dev_win status paint missing"
        assert "UI.selftest.tick" not in rd("mods/FleetUI/Scripts/dev_win.lua"), "engine tick must not live in the dev window"
        assert "UI.selftest.tick" in rd("mods/FleetUI/Scripts/fleet_ui.lua") and "api.loopGT" in rd("mods/FleetUI/Scripts/fleet_ui.lua"), "always-on engine timer missing"
        assert "loopGT = M.loopGT" in rd("mods/FleetUI/Scripts/fleet_win.lua"), "api.loopGT not exposed"
        must = [l for l in rd("mods/FleetUI/Scripts/dev_win.lua").splitlines() if "must =" in l]
        assert must and "selftest" not in must[0], "selftest must not be added to must"
        assert "selftest_ui.lua" in rd("mods/FleetUI/Scripts/fleet_ui.lua"), "fleet_ui does not create the controller"
        assert "test_fleet_selftest_ui" in rd("tests/run.ps1"), "run.ps1 line missing"
        # single channel: no selftest file writes MiningCmd.txt itself (all commands go through fleet_stubs paced writer)
        import glob
        for f in glob.glob(os.path.join(base, "mods", "FleetUI", "Scripts", "selftest_*.lua")):
            assert "MiningCmd" not in rd(os.path.relpath(f, base)), "raw MiningCmd writer in " + os.path.basename(f)
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
