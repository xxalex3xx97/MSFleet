import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_fleet_pager as T

BODY = r"""
local MM = dofile(SRC .. "miners_model.lua")
local function kl(l) return (l or ""):lower() end
local function sh(id, name, st, ore, did, dn, extra)
  local s = { id = id, name = name, role = "Mine", status_text = st, assign = ore and { ore = ore, dockId = did or "", dockName = dn or "" } or nil }
  for k, v in pairs(extra or {}) do s[k] = v end
  return s
end
local STATS = {
  ["1"] = { { ore = "titanium", dock = "5", rate = 40, n = 3, secs = 200 }, { ore = "titanium", dock = "5", rate = 0, n = 0, secs = 0 } },
  ["2"] = { { ore = "titanium", dock = "5", rate = 60, n = 2, secs = 100 }, { ore = "nickel", dock = "7", rate = 30, n = 2, secs = 0 } },
}
local RATES = { ["Titanium:5"] = 100, ["Titanium:9"] = 50 }
local REAL = { ["Titanium:5"] = { rate = 90.4, learned = 3 }, ["Titanium:9"] = { rate = 50, learned = 0 } }
local function mkctx(info, real, ores)
  return { info = info or function() return nil end, real = real or function() return nil end, stats = STATS, key_of_label = kl, ores = ores or {} }
end
local function rate_info(ore, d) local r = RATES[ore .. ":" .. tostring(d)]; return r and { rate = r, auto = false } or nil end
local function real_of(ore, d) return REAL[ore .. ":" .. tostring(d)] end

-- stuck / bucket / restart
eq(MM.stuck(sh("1", "A", "Error")), "Error", "error")
eq(MM.stuck(sh("1", "A", "Mining", nil, nil, nil, { detail = "HALT: Dock lost" })), "HALT: Dock lost", "halt detail stuck")
eq(MM.stuck(sh("1", "A", "Idle", nil, nil, nil, { detail = "HALT: parked at dock, waiting for instruction" })), nil, "parked not stuck")
eq(MM.stuck(sh("1", "A", "Idle", nil, nil, nil, { detail = "HALT: Nothing to unload" })), nil, "nothing to unload not stuck")
eq(MM.stuck(sh("1", "A", "Unload: waiting for dock Bay 2", "Titanium", "5", "", { wait = 200 })), "Waiting dock too long", "wait 200 stuck")
eq(MM.stuck(sh("1", "A", "Unload: waiting for dock Bay 2", "Titanium", "5", "", { wait = 100 })), nil, "wait 100 not stuck")
local held = sh("1", "A", "Unload: waiting for dock Bay 2", "Titanium", "5", "", { wait = 200, run = "0" })
eq(MM.stuck(held), nil, "held not stuck"); eq(MM.needs_restart(held), true, "held needs restart")
eq(MM.stuck(sh("1", "A", "Error", nil, nil, nil, { run = "0" })), "Error", "held error still stuck")
eq(MM.needs_restart(sh("1", "A", "Idle")), false, "idle no restart")
eq(MM.bucket(sh("1", "A", "Mining")), "Mining", "bucket mining")
eq(MM.bucket(sh("1", "A", "Traveling")), "Travelling", "bucket travelling")
eq(MM.bucket(sh("1", "A", "Idle")), "Other", "bucket other")
eq(MM.bucket(sh("1", "A", "Error")), "Stuck", "bucket stuck")
eq(MM.bucket(sh("1", "A", "Waiting")), "Waiting dock", "raw waiting")
eq(MM.bucket(sh("1", "A", "Unloading")), "Unloading", "unloading")
eq(MM.bucket(sh("1", "A", "Idle [NICKEL]")), "Other", "idle tag")
eq(MM.state_of(sh("1", "A", "Mining [NICKEL]")), "Mining", "tag stripped")
eq(MM.stuck(sh("1", "A", "Waiting", "Titanium", "5", "", { wait = 200 })), "Waiting dock too long", "raw waiting stuck")
eq(MM.trip_text(200), "3:20", "trip 3:20"); eq(MM.trip_text(nil), "-", "trip nil"); eq(MM.trip_text(0), "-", "trip zero")

-- jobs: Titanium (docks 5 + 9), Nickel (no pool row), Copper (ctx.ores only)
local ZED = sh("1", "Zed", "Mining", "Titanium", "5", "Bay A")
local ALPHA = sh("2", "alpha", "Traveling", "Titanium", "5", "Bay A")
local BOB = sh("3", "Bob", "Idle", "Nickel", "7", "")
local CY = sh("4", "Cy", "Unload: waiting for dock X", "Titanium", "9", "Bay B", { wait = 10 })
local Q = sh("6", "Q", "Waiting for dock 9", "Titanium", "9", "Bay B", { wait = 200 })
local HAUL = sh("7", "Hauler", "Mining", "Titanium", "5", "Bay A", { role = "Haul" })
local MS = { ZED, ALPHA, BOB, CY, Q }
local jobs = MM.jobs(MS, mkctx(rate_info, real_of, { "Copper" }))
eq(#jobs, 3, "job rows")
eq(jobs[1].ore, "Copper", "copper first"); eq(jobs[1].count, 0, "copper no ships"); eq(jobs[1].level, "auto", "copper auto")
eq(jobs[2].ore, "Nickel", "nickel second"); eq(jobs[2].level, "auto", "nickel auto"); eq(jobs[2].docks[1], "7", "dock id fallback")
local tj = jobs[3]
eq(tj.count, 4, "titanium count"); eq(tj.target, 150, "target sum"); eq(tj.real, 90.4, "real sum learned only")
eq(tj.pct, -40, "pct"); eq(tj.level, "low", "low"); eq(tj.queue, 1, "queue waiting only"); eq(tj.qwait, 10, "qwait")
eq(tj.trip, 150, "trip mean"); eq(tj.ipm, 50, "ipm mean"); eq(#tj.docks, 2, "two docks")
eq(tj.docks[1], "Bay A", "dock name"); local jobs_all = MM.jobs(MS, mkctx(rate_info, real_of))
eq(#jobs_all, 2, "no ctx.ores no empty row")
-- ok level and auto level
local j_ok = MM.jobs({ ZED }, mkctx(rate_info, function(o, d) if o == "Titanium" and tostring(d) == "5" then return { rate = 95, learned = 1 } end end))
eq(j_ok[1].level, "ok", "ok level"); eq(j_ok[1].pct, -5, "ok pct")
local XI = sh("8", "Xi", "Mining", "Copper", "3", "Bay D")
local j_auto = MM.jobs({ XI }, mkctx(function() return { rate = 0, auto = true, max = 1440 } end))
eq(j_auto[1].auto, true, "auto flag"); eq(j_auto[1].target, nil, "auto no target"); eq(j_auto[1].level, "auto", "auto level")

-- summary
local sm = MM.summary(MS, jobs)
eq(sm.mining, 1, "sum mining"); eq(sm.travelling, 1, "sum travelling"); eq(sm.waiting, 1, "sum waiting")
eq(sm.stuck, 1, "sum stuck"); eq(sm.other, 1, "sum other"); eq(sm.unloading, 0, "sum unloading")
eq(sm.total, 90.4, "sum total"); eq(sm.target, 150, "sum target")
eq(sm.idle, 1, "sum idle")
local sa = MM.summary({}, { { ore = "Copper", real = 77, count = 1, ids = {}, docks = {}, queue = 0, qwait = 0 } })
eq(sa.auto_total, 77, "auto-only real goes to auto_total"); eq(sa.total, 0, "auto-only not in total"); eq(sa.target, 0, "auto-only no target")

-- chips: all, problems, labels sorted, cap 6
local ch = MM.chips(MS)
eq(#ch, 4, "chips count"); eq(ch[1], "all", "chip all"); eq(ch[2], "problems", "chip problems"); eq(ch[3], "Nickel", "chip nickel"); eq(ch[4], "Titanium", "chip titanium")
local many = {}
for i = 1, 7 do many[#many + 1] = sh(tostring(i), "M" .. i, "Mining", "Ore" .. i, "1", "") end
eq(#MM.chips(many), 8, "chips cap 6 labels")

-- filter
eq(#MM.filter(MS, "all"), 5, "filter all")
local fp = MM.filter(MS, "problems")
eq(#fp, 1, "filter problems count"); eq(fp[1].name, "Q", "filter problems ship")
local ft = MM.filter(MS, "titanium")
eq(#ft, 4, "filter ore count"); eq(ft[1].name, "alpha", "filter sorted by name")

-- sweep: once pin done -> drop; once pin on other ore -> keep; sticky -> keep; vanished ship -> drop
local sw = MM.sweep({ ["1"] = { ore = "titanium", once = true }, ["2"] = { ore = "copper", once = true }, ["3"] = { ore = "titanium", once = false }, ["9"] = { ore = "titanium", once = true } }, MS, kl)
eq(sw["1"], nil, "sweep done pin"); eq(sw["9"], nil, "sweep vanished"); eq(sw["2"].ore, "copper", "sweep keeps pending")
eq(sw["3"].once, false, "sweep keeps sticky")

-- plus / minus / rebalance: Ann(1) + Ben(2) Titanium, Cal(3) Nickel, Eve(5) Copper
local ANN = sh("1", "Ann", "Mining", "Titanium", "5", "Bay A")
local BEN = sh("2", "Ben", "Mining", "Titanium", "5", "Bay A")
local CAL = sh("3", "Cal", "Mining", "Nickel", "7", "Bay C")
local EVE = sh("5", "Eve", "Mining", "Copper", "3", "Bay D")
local function pk(ships, info, pins)
  local j = MM.jobs(ships, mkctx(info))
  return j, pins or {}
end
local pj = pk({ ANN, BEN, CAL })
-- forced plus: both Titanium ships sit on an auto ore (spare); BEN has the lower rate loss to nickel (60-30 < 40-0)
eq(MM.plus("nickel", { ANN, BEN, CAL }, {}, pj, STATS, kl), "2", "plus: spare ore, lowest rate loss")
local _, pmsg, pfrom, pnote = MM.plus("nickel", { ANN, BEN, CAL }, {}, pj, STATS, kl)
eq(pmsg, nil, "plus returns no msg on success"); eq(pfrom, "titanium", "plus returns from key"); eq(pnote, nil, "plus: titanium keeps 1 ship")
local BEN_U = sh("2", "Ben", "Unloading", "Titanium", "5", "Bay A")
local pj2 = pk({ ANN, BEN_U, CAL })
eq(MM.plus("nickel", { ANN, BEN_U, CAL }, {}, pj2, STATS, kl), "1", "unloading never picked")
local ANN_U = sh("1", "Ann", "Unloading", "Titanium", "5", "Bay A")
local id, msg = MM.plus("nickel", { ANN_U, BEN_U, CAL }, {}, pk({ ANN_U, BEN_U, CAL }), STATS, kl)
eq(id, nil, "unloading only: no donor"); eq(msg, "No miner to spare", "unloading only: plain msg")
local id2, msg2 = MM.plus("nickel", { ANN, BEN, CAL }, { ["1"] = { ore = "copper", once = false } }, pj, STATS, kl)
eq(id2, "2", "sticky pinned ship not picked; other picked"); eq(msg2, nil, "sticky pin: no msg")
-- forced plus takes the last ship of an ore (donor reaches 0, note says so)
local kid, _, kfrom, knote = MM.plus("nickel", { ANN, CAL }, {}, pk({ ANN, CAL }), STATS, kl)
eq(kid, "1", "plus: donor may drop to 0"); eq(kfrom, "titanium", "plus 0: from"); eq(knote, "Titanium now has 0 miners", "plus 0: note")
-- low donor is still picked by forced plus (Titanium low, 2 ships, rate loss Ann 40 < Ben 60 to copper)
local LOWALL = function(o, d) if o == "Titanium" and tostring(d) == "5" then return { rate = 500, auto = false } elseif o == "Nickel" and tostring(d) == "7" then return { rate = 100, auto = false } end end
local low_id, _, low_from, low_note = MM.plus("copper", { ANN, BEN, CAL, EVE }, {}, pk({ ANN, BEN, CAL, EVE }, LOWALL), STATS, kl)
eq(low_id, "1", "plus: most ships even if low (Ann, lowest loss)"); eq(low_from, "titanium", "plus low: from"); eq(low_note, nil, "plus low: titanium keeps 1")
-- spare ore first: Nickel auto (1 ship) beats low Titanium (2 ships)
local SPARE = function(o, d) if o == "Titanium" and tostring(d) == "5" then return { rate = 500, auto = false } elseif o == "Nickel" and tostring(d) == "7" then return nil end end
local spn_id, _, spn_from, spn_note = MM.plus("copper", { ANN, BEN, CAL, EVE }, {}, pk({ ANN, BEN, CAL, EVE }, SPARE), STATS, kl)
eq(spn_id, "3", "plus: spare-ore ship first"); eq(spn_from, "nickel", "plus spare: from"); eq(spn_note, "Nickel now has 0 miners", "plus spare: note")
-- all other miners manually assigned / single miner
local STICKY2 = { ["1"] = { ore = "titanium", once = false }, ["2"] = { ore = "titanium", once = false } }
local sk_id, sk_msg = MM.plus("nickel", { ANN, BEN, CAL }, STICKY2, pj, STATS, kl)
eq(sk_id, nil, "all sticky: no donor"); eq(sk_msg, "No miner to spare: all other miners are manually assigned", "all sticky msg")
local one_id, one_msg = MM.plus("nickel", { CAL }, {}, pk({ CAL }), STATS, kl)
eq(one_id, nil, "single miner: no donor"); eq(one_msg, "No miner to spare: no other miner", "single miner msg")

local NICK_INFO = function(o, d) if o == "Nickel" and tostring(d) == "7" then return { rate = 100, auto = false } end end
local pj3 = pk({ ANN, BEN, CAL }, NICK_INFO)
local mid, mto, mmsg = MM.minus("titanium", { ANN, BEN, CAL }, {}, pj3, STATS, kl)
eq(mid, "2", "minus: lowest rate loss (Ben 60-30)"); eq(mto, "nickel", "minus to fewest vs target"); eq(mmsg, nil, "minus no msg")
local cid, cto = MM.minus("titanium", { ANN, BEN, CAL }, { ["2"] = { ore = "titanium", once = true } }, pj3, STATS, kl)
eq(cid, "2", "minus cancels pending pin"); eq(cto, nil, "minus cancel no target")
local sid2, sto = MM.minus("titanium", { ANN, BEN, CAL }, { ["1"] = { ore = "titanium", once = false } }, pj3, STATS, kl)
eq(sid2, "2", "minus skips sticky"); eq(sto, "nickel", "minus sticky target")
local nid, nto = MM.minus("titanium", { ANN, BEN, CAL }, {}, pk({ ANN, BEN, CAL }), STATS, kl)
eq(nid, "2", "minus no target: fewest count (nickel 1 < titanium 2)"); eq(nto, "nickel", "minus no target: to nickel")
local lone_id, _, lone_msg = MM.minus("titanium", { ANN, BEN }, {}, pk({ ANN, BEN }), STATS, kl)
eq(lone_id, nil, "minus: no other ore"); eq(lone_msg, "No other ore to move to", "minus no other ore msg")
local ANN_U2, BEN_U2 = sh("1", "Ann", "Unloading", "Titanium", "5", "Bay A"), sh("2", "Ben", "Unloading", "Titanium", "5", "Bay A")
local uid, _, umsg = MM.minus("titanium", { ANN_U2, BEN_U2, CAL }, {}, pk({ ANN_U2, BEN_U2, CAL }, NICK_INFO), STATS, kl)
eq(uid, nil, "minus unloading only"); eq(umsg, "No miner on this ore", "minus unloading msg")

-- rebalance_low (kept as a function, no longer used by Rebalance): old one-move rules
local rb, rmsg = MM.rebalance_low({ ANN, BEN, CAL }, {}, pj3, STATS, kl)
eq(#rb, 1, "rebalance_low one move"); eq(rb[1].id, "2", "rebalance_low donor"); eq(rb[1].key, "nickel", "rebalance_low key")
eq(rmsg, "Moving 1 ships at the next trip end", "rebalance_low msg")
local rb0, rmsg0 = MM.rebalance_low({ ANN, BEN, CAL }, {}, pk({ ANN, BEN, CAL }), STATS, kl)
eq(#rb0, 0, "rebalance_low nothing"); eq(rmsg0, "No low job", "rebalance_low nothing msg")
-- Rebalance = always a full redistribute, message always a distribution (no 'Already balanced' / 'Nothing to rebalance')
local rr, rrmsg = MM.rebalance({ ANN, BEN, CAL }, {}, pk({ ANN, BEN, CAL }), STATS, kl)
eq(#rr, 1, "rebalance: full redistribute, even split (Nickel 2 by name order)"); eq(rr[1].id, "2", "rebalance redistribute donor"); eq(rr[1].key, "nickel", "rebalance redistribute key")
eq(rrmsg, "Rebalanced: Nickel 2, Titanium 1 (1 moves): Ben (#2) -> Nickel", "rebalance distribution msg")
local EVE_INFO = function(o, d) if (o == "Nickel" and tostring(d) == "7") or (o == "Copper" and tostring(d) == "3") then return { rate = 100, auto = false } end end
local rb2 = MM.rebalance({ ANN, BEN, CAL, EVE }, {}, pk({ ANN, BEN, CAL, EVE }, EVE_INFO), STATS, kl)
eq(#rb2, 1, "two needy, one donor ship used once"); eq(rb2[1].id, "1", "copper neediest by name takes ann"); eq(rb2[1].key, "copper", "copper key")

-- redistribute
local r1, r1m = MM.redistribute({ ANN, BEN }, {}, pk({ ANN, BEN, CAL }), STATS, kl, { "titanium", "nickel" })
eq(#r1, 1, "no-job ore gets one miner"); eq(r1[1].key, "nickel", "no-job ore: key"); eq(r1[1].id, "2", "no-job ore: lowest loss ship")
eq(r1m, "Rebalanced: Nickel 1, Titanium 1 (1 moves): Ben (#2) -> Nickel", "redistribute msg")
local TI_NI = function(o, d) if o == "Titanium" and tostring(d) == "5" then return { rate = 300, auto = false } elseif o == "Nickel" and tostring(d) == "7" then return { rate = 100, auto = false } end end
local F, G, H, I = sh("6", "Fay", "Mining", "Titanium", "5", "Bay A"), sh("7", "Gus", "Mining", "Titanium", "5", "Bay A"), sh("8", "Hal", "Mining", "Titanium", "5", "Bay A"), sh("9", "Ivy", "Mining", "Titanium", "5", "Bay A")
local RS = { ANN, BEN, F, G, H, I, CAL }
local r2, r2m = MM.redistribute(RS, {}, MM.jobs(RS, mkctx(TI_NI)), STATS, kl, { "titanium", "nickel" })
eq(#r2, 1, "rate split: one surplus ship"); eq(r2[1].id, "6", "rate split: lowest loss (Fay)"); eq(r2[1].key, "nickel", "rate split: to nickel")
eq(r2m, "Rebalanced: Nickel 2, Titanium 5 (1 moves): Fay (#6) -> Nickel", "rate split msg")
local r3, r3m = MM.redistribute({ ANN, BEN, F, G }, {}, pk({ ANN, BEN, F, G }), STATS, kl, { "titanium", "nickel" })
eq(#r3, 2, "even split: two move"); eq(r3[1].id, "6", "even split: Fay first"); eq(r3[2].id, "7", "even split: Gus second")
eq(r3[1].key, "nickel", "even split: key 1"); eq(r3[2].key, "nickel", "even split: key 2")
local r4 = MM.redistribute({ ANN, BEN, F, G }, { ["1"] = { ore = "titanium", once = false } }, pk({ ANN, BEN, F, G }), STATS, kl, { "titanium", "nickel" })
eq(#r4, 2, "sticky: two others move"); eq(r4[1].id ~= "1" and r4[2].id ~= "1", true, "sticky ANN never moved")
local r5, r5m = MM.redistribute({ ANN, CAL }, {}, pk({ ANN, CAL }), STATS, kl, { "titanium", "nickel" })
-- balanced: 0 moves, still a distribution message
eq(#r5, 0, "balanced: no moves"); eq(r5m, "Rebalanced: Nickel 1, Titanium 1 (0 moves)", "balanced msg")
local r6, r6m = MM.redistribute({ ANN, BEN, CAL }, {}, pk({ ANN, BEN, CAL }), STATS, kl, { "titanium" })
eq(#r6, 1, "ore without docks: its ship leaves"); eq(r6[1].id, "3", "no-dock ore: Cal moves"); eq(r6[1].key, "titanium", "no-dock ore: to titanium")
eq(r6m, "Rebalanced: Titanium 3 (1 moves): Cal (#3) -> Titanium", "no-dock msg")
-- fewer miners than ores with docks: says so (never "Already balanced")
local rs1, rs1m = MM.redistribute({ ANN, BEN }, {}, pk({ ANN, BEN }), STATS, kl, { "titanium", "nickel", "copper" })
eq(#rs1, 1, "short: one move (copper first by name)"); eq(rs1[1].key, "copper", "short: move goes to copper")
eq(rs1m:find("Not enough miners: 2 miners for 3 ores with docks", 1, true) ~= nil, true, "short: msg with moves")
local rs2, rs2m = MM.redistribute({ ANN }, {}, pk({ ANN }), STATS, kl, { "titanium", "nickel" })
eq(#rs2, 0, "short: no move possible"); eq(rs2m:find("(0 moves)", 1, true) ~= nil, true, "short: 0 moves stated")
eq(rs2m:find("Not enough miners: 1 miners for 2 ores with docks", 1, true) ~= nil, true, "short: msg without moves")
-- unloading ship is movable (sticky BEN stays; ANN unloading leaves)
local ANN_U3 = sh("1", "Ann", "Unloading", "Titanium", "5", "Bay A")
local ru, rum = MM.redistribute({ ANN_U3, BEN, CAL }, { ["2"] = { ore = "titanium", once = false } }, pk({ ANN_U3, BEN, CAL }), STATS, kl, { "titanium", "nickel" })
eq(#ru, 1, "unloading ship moved"); eq(ru[1].id, "1", "unloading: Ann moves"); eq(ru[1].key, "nickel", "unloading: to nickel")
eq(rum, "Rebalanced: Nickel 2, Titanium 1 (1 moves): Ann (#1) -> Nickel", "unloading msg")
-- 4 ores with docks + 7 miners on 2 ores: every ore gets >= 1 (quota 2,2,2,1 by name order)
local function counts(ships, moves)
  local mk, c = {}, {}
  for _, m in ipairs(moves) do mk[tostring(m.id)] = m.key end
  for _, s in ipairs(ships) do local k = mk[tostring(s.id)] or kl(s.assign.ore); c[k] = (c[k] or 0) + 1 end
  return c
end
local f4, f4m = MM.redistribute(RS, {}, pk(RS), STATS, kl, { "titanium", "nickel", "copper", "silica" })
local f4c = counts(RS, f4)
eq(f4c.copper, 2, "4 ores: copper 2"); eq(f4c.nickel, 2, "4 ores: nickel 2"); eq(f4c.silica, 2, "4 ores: silica 2"); eq(f4c.titanium, 1, "4 ores: titanium 1")
eq(#f4, 5, "4 ores: 5 moves"); eq(f4m:find("+2 more", 1, true) ~= nil, true, "4 ores: '+2 more' after 3 ships")
eq(f4m:find("Not enough", 1, true), nil, "4 ores: enough miners, no short text")
-- 0-miner ore with a dock still gets a job row (count 0)
local ctx0 = mkctx(nil, nil, { "Copper" })
local j0found
for _, j in ipairs(MM.jobs({ ANN }, ctx0)) do if j.ore == "Copper" then j0found = j end end
eq(j0found ~= nil and j0found.count, 0, "0-miner ore job row"); eq(j0found and j0found.key, "copper", "0-miner ore key")

-- Jolly ships: last resort for + / -, never moved by pick_donor / redistribute, not in N or quotas, still in the job count
local JO = sh("9", "Jo", "Mining", "Titanium", "5", "Bay A", { jolly = true })
local jid, _, jfrom, _, jjolly = MM.plus("nickel", { JO, CAL }, {}, pk({ JO, CAL }), STATS, kl)
eq(jid, "9", "jolly: last resort when nothing else"); eq(jfrom, "titanium", "jolly: from"); eq(jjolly, true, "jolly: flag")
local cid, _, _, _, cjolly = MM.plus("copper", { JO, CAL }, {}, pk({ JO, CAL }), STATS, kl)
eq(cid, "3", "jolly: non-jolly first"); eq(cjolly, false, "non-jolly: flag false")
local JOU = sh("9", "Jo", "Unloading", "Titanium", "5", "Bay A", { jolly = true })
local ju_id, ju_msg = MM.plus("nickel", { JOU, CAL }, {}, pk({ JOU, CAL }), STATS, kl)
eq(ju_id, nil, "jolly unloading: skipped"); eq(ju_msg, "No miner to spare", "jolly unloading msg")
local mj_id, mj_to = MM.minus("titanium", { JO, CAL }, {}, pk({ JO, CAL }, NICK_INFO), STATS, kl)
eq(mj_id, "9", "minus: jolly last resort"); eq(mj_to, "nickel", "minus jolly: to nickel")
local rj, rjm = MM.redistribute({ JO, ANN, BEN, CAL }, {}, pk({ JO, ANN, BEN, CAL }), STATS, kl, { "titanium", "nickel" })
eq(rjm, "Rebalanced: Nickel 2, Titanium 1 (1 moves): Ben (#2) -> Nickel", "redistribute: jolly not in N/quotas")
eq(#rj, 1, "redistribute: jolly never moved (one move)"); eq(rj[1].id, "2", "redistribute: Ben moves, not Jo")
local pd = MM.pick_donor("nickel", { JO, ANN, BEN, CAL }, {}, pk({ JO, ANN, BEN, CAL }), {}, STATS, kl)
eq(pd ~= "9", true, "pick_donor: jolly never donor")
local jc = pk({ JO, ANN })
eq(jc[1].count, 2, "jolly still counts in its ore job row")
"""

# tab wiring with stubbed UI / api / FS: picker options + write, enrich flag, ore cell text, + feedback text
TAB = r"""
local MC = dofile(SRC .. "mine_cfg.lua")
local DOC, PINS, WROTE, SAVEDPINS, MODAL = { ship = {} }, {}, nil, nil, nil
local CELL, TIP, BIND, BR = {}, {}, {}, {}
local function F(n) return n end
local UI = setmetatable({}, { __index = function() return function() end end })
UI.index = function() return F end
UI.cell = function(n, t) CELL[n] = t end
UI.text = function(n, t) CELL[n] = t end
UI.tip = function(n, t) TIP[n] = t end
UI.cname = function(n) return n end
UI.bind_button = function(_, n, cb) BIND[n] = cb end
UI.SC = { read = function() return DOC end, write = function(d) WROTE = d; return true end }
UI.list = function(o)
  if o.key ~= "mnM" then return end
  for _, r in ipairs(o.rows or {}) do o.rowFn(r, F) end
  o.bindFn(nil, F, function() return 1 end)
end
local api = setmetatable({}, { __index = function() return function() end end })
api.modalSelect = function(a) MODAL = a end
local FS = setmetatable({}, { __index = function() return function() return {} end end })
FS.pins_load = function() return PINS end
FS.pins_save = function(p) SAVEDPINS = p end
FS.get_state = function() return { ships = {} } end
local S = { rlRole = "Mine" }
local X = { UI = UI, api = api, FS = FS, SRC = SRC, MC = MC, M = { repaint = function() end, openLog = function() end },
  getS = function() return S end, ST = { key_of_label = function(l) return tostring(l):lower() end },
  mineLines = function() return {} end, mineDrop = function() end, dockOpts = function() return {} end,
  poolReal = function() return {} end, poolNow = function() return {} end,
  setBrush = function(n, c) BR[n] = c end, holo = function() end, tip = function(n, t) TIP[n] = t end,
  doingText = function() return "Mining" end, distText = function() return "1 km" end, hullColour = function() return "FFFFFF" end,
  hsPct = function() return "" end, ROLE_COL = {}, rname = function(r) return r end, enable = function() end,
  selectAll = function() end, applyRole = function() end }
local T = dofile(SRC .. "miners_tab.lua")(X)
local function ship(id, name, ore) return { id = id, name = name, role = "Mine", status = "Mining", cargo = 50, assign = { ore = ore, dockId = "5", dockName = "Bay A" } } end
local function paint(list, doc, pins)
  DOC, PINS, WROTE, SAVEDPINS, MODAL = doc, pins or {}, nil, nil, nil
  S.mnPins, S.mnCache, S.mnRows, S.mnMsg = nil, nil, nil, nil
  CELL, TIP, BR = {}, {}, {}
  T.bind()
  T.repaint(list)
end
-- enrich + ore cell (72 px Ore column = 9 chars: 'Jolly (<ore>)' never fits, so 'Jolly' and the live ore in the tip)
paint({ ship("1", "Ann", "Titanium") }, { ship = { ["1"] = { ["mine.jolly"] = true } } })
eq(S.mnAll[1].jolly, true, "enrich: jolly copied")
eq(CELL["Txt_FmOre"], "Jolly", "ore cell: Jolly")
eq(TIP["Btn_FmOre"], "Jolly: after each trip it goes where it is needed most across all ores. Now: Titanium", "ore tip: live ore")
eq(BR["Btn_FmOre"], "C38800", "ore brush gold")
paint({ ship("2", "Ben", "Nickel") }, { ship = { ["2"] = {} } })
eq(S.mnAll[1].jolly, false, "enrich: plain ship not jolly")
eq(CELL["Txt_FmOre"], "Nickel", "ore cell: plain ore"); eq(TIP["Btn_FmOre"], "", "ore tip cleared"); eq(BR["Btn_FmOre"], "333333", "ore brush dark")
-- picker: Jolly option next to Auto, current = Jolly; Auto clears mine.jolly with (Jolly off)
paint({ ship("1", "Ann", "Titanium") }, { ship = { ["1"] = { ["mine.jolly"] = true } } })
BIND["Btn_FmOre"]()
eq(MODAL.id, "jolly", "picker: current Jolly"); eq(MODAL.options[2].id, "jolly", "picker: Jolly after Auto")
eq(MODAL.options[2].text, "Jolly (wildcard)", "picker: Jolly text")
MODAL.onPick("auto")
eq(DOC.ship["1"]["mine.jolly"], nil, "picker: Auto clears mine.jolly"); eq(WROTE ~= nil, true, "picker: UI.SC.write called")
eq(S.mnMsg, "Pin removed (Jolly off)", "picker: Jolly off text")
-- picker: Jolly on a pinned ship writes mine.jolly and clears the pin
paint({ ship("2", "Ben", "Nickel") }, { ship = { ["2"] = {} } }, { ["2"] = { ore = "nickel", once = false, seq = 1 } })
BIND["Btn_FmOre"]()
eq(MODAL.id, "nickel", "picker: pinned ore current")
MODAL.onPick("jolly")
eq(DOC.ship["2"]["mine.jolly"], true, "picker: Jolly writes mine.jolly"); eq(S.mnPins["2"], nil, "picker: Jolly clears pin")
eq(SAVEDPINS["2"], nil, "picker: pin file without the pin")
eq(S.mnMsg, "Ben (#2): Jolly, goes where it is needed most after each trip", "picker: Jolly message")
-- picker: an ore on a Jolly ship turns Jolly off
paint({ ship("2", "Ben", "Nickel") }, { ship = { ["2"] = { ["mine.jolly"] = true } } })
BIND["Btn_FmOre"]()
MODAL.onPick("titanium")
eq(DOC.ship["2"]["mine.jolly"], nil, "picker: ore clears mine.jolly"); eq(S.mnMsg:find("(Jolly off)", 1, true) ~= nil, true, "picker: ore Jolly off text")
-- + takes the Jolly ship last: ' (Jolly, last resort)' and the donor note; Ann (plain) is taken before Jo
paint({ ship("9", "Jo", "Titanium"), ship("3", "Cal", "Nickel") }, { ship = { ["9"] = { ["mine.jolly"] = true } } })
BIND["Btn_MnJobPlus_1"]()
eq(S.mnMsg, "Jo (#9) moved Titanium -> Nickel. Unloads first, then mines Nickel. (Jolly, last resort)\nTitanium now has 0 miners", "plus jolly message")
paint({ ship("1", "Ann", "Titanium"), ship("9", "Jo", "Titanium"), ship("3", "Cal", "Nickel") }, { ship = { ["9"] = { ["mine.jolly"] = true } } })
eq(S.mnJ[2].count, 2, "jolly still in Titanium job count")
BIND["Btn_MnJobPlus_1"]()
eq(S.mnMsg:find("Ann (#1) moved", 1, true) ~= nil, true, "plus: plain ship first"); eq(S.mnMsg:find("(Jolly", 1, true), nil, "plus: no Jolly text for plain ship")
"""

def check_no_idle_rebalance_text():
    scr = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "mods", "FleetUI", "Scripts")
    for name in ("miners_model.lua", "miners_tab.lua"):
        src = open(os.path.join(scr, name), encoding="utf-8").read()
        for bad in ("Already balanced", "Nothing to rebalance"):
            assert bad not in src, "%s still has %r" % (name, bad)


if __name__ == "__main__":
    try:
        T.run(BODY)
        T.run(TAB)
        check_no_idle_rebalance_text()
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
