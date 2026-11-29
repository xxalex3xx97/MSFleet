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
eq(MM.plus("nickel", { ANN, BEN, CAL }, {}, pj, STATS, kl), "2", "plus picks highest nickel rate donor")
eq(select(2, MM.plus("nickel", { ANN, BEN, CAL }, {}, pj, STATS, kl)), nil, "plus no msg")
local BEN_U = sh("2", "Ben", "Unloading", "Titanium", "5", "Bay A")
local pj2 = pk({ ANN, BEN_U, CAL })
eq(MM.plus("nickel", { ANN, BEN_U, CAL }, {}, pj2, STATS, kl), "1", "unloading never picked")
local ANN_U = sh("1", "Ann", "Unloading", "Titanium", "5", "Bay A")
local id, msg = MM.plus("nickel", { ANN_U, BEN_U, CAL }, {}, pk({ ANN_U, BEN_U, CAL }), STATS, kl)
eq(id, nil, "no donor"); eq(msg, "No miner to spare", "no donor msg")
local id2, msg2 = MM.plus("nickel", { ANN, BEN, CAL }, { ["1"] = { ore = "copper", once = false } }, pj, STATS, kl)
eq(id2, "2", "sticky pinned ship not picked; other picked"); eq(msg2, nil, "sticky pin: no msg")
local id3, msg3 = MM.plus("nickel", { ANN, CAL }, {}, pk({ ANN, CAL }), STATS, kl)
eq(id3, nil, "donor keeps one ship"); eq(msg3, "No miner to spare", "keep one msg")
local low_info = function(o, d) if tostring(d) == "5" then return { rate = 500, auto = false } end end
local id4 = MM.plus("nickel", { ANN, BEN, CAL }, {}, pk({ ANN, BEN, CAL }, low_info), STATS, kl)
eq(id4, nil, "low donor never picked")

local NICK_INFO = function(o, d) if o == "Nickel" and tostring(d) == "7" then return { rate = 100, auto = false } end end
local pj3 = pk({ ANN, BEN, CAL }, NICK_INFO)
local mid, mto, mmsg = MM.minus("titanium", { ANN, BEN, CAL }, {}, pj3, STATS, kl)
eq(mid, "1", "minus lowest rate for target"); eq(mto, "nickel", "minus to needy ore"); eq(mmsg, nil, "minus no msg")
local cid, cto = MM.minus("titanium", { ANN, BEN, CAL }, { ["2"] = { ore = "titanium", once = true } }, pj3, STATS, kl)
eq(cid, "2", "minus cancels pending pin"); eq(cto, nil, "minus cancel no target")
local sid2, sto = MM.minus("titanium", { ANN, BEN, CAL }, { ["1"] = { ore = "titanium", once = false } }, pj3, STATS, kl)
eq(sid2, "2", "minus skips sticky"); eq(sto, "nickel", "minus sticky target")
local nid, _, nmsg = MM.minus("titanium", { ANN, BEN, CAL }, {}, pk({ ANN, BEN, CAL }), STATS, kl)
eq(nid, nil, "minus no needy"); eq(nmsg, "No other ore needs a miner", "minus no needy msg")
local ANN_U2, BEN_U2 = sh("1", "Ann", "Unloading", "Titanium", "5", "Bay A"), sh("2", "Ben", "Unloading", "Titanium", "5", "Bay A")
local uid, _, umsg = MM.minus("titanium", { ANN_U2, BEN_U2, CAL }, {}, pk({ ANN_U2, BEN_U2, CAL }, NICK_INFO), STATS, kl)
eq(uid, nil, "minus unloading only"); eq(umsg, "No miner on this ore", "minus unloading msg")

local rb, rmsg = MM.rebalance({ ANN, BEN, CAL }, {}, pj3, STATS, kl)
eq(#rb, 1, "rebalance one move"); eq(rb[1].id, "2", "rebalance donor"); eq(rb[1].key, "nickel", "rebalance key")
eq(rmsg, "Moving 1 ships at the next trip end", "rebalance msg")
local rb0, rmsg0 = MM.rebalance({ ANN, BEN, CAL }, {}, pk({ ANN, BEN, CAL }), STATS, kl)
eq(#rb0, 0, "nothing to rebalance"); eq(rmsg0, "Nothing to rebalance", "nothing msg")
local EVE_INFO = function(o, d) if (o == "Nickel" and tostring(d) == "7") or (o == "Copper" and tostring(d) == "3") then return { rate = 100, auto = false } end end
local rb2 = MM.rebalance({ ANN, BEN, CAL, EVE }, {}, pk({ ANN, BEN, CAL, EVE }, EVE_INFO), STATS, kl)
eq(#rb2, 1, "two needy, one donor ship used once"); eq(rb2[1].id, "1", "copper neediest by name takes ann"); eq(rb2[1].key, "copper", "copper key")
"""

if __name__ == "__main__":
    try:
        T.run(BODY)
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
