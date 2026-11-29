import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_fleet_pager as T

BODY = r"""
local D = dofile(SRC .. "dock_model.lua")
local function sp(t) return table.concat(t, ",") end
local function ids(l) local o = {}; for _, d in ipairs(l) do o[#o + 1] = d.id end; return o end
-- parse
local p = D.parse("Bay [Titanium] [nickel] [Auto-Filter] x")
eq(sp(p.ores), "titanium,nickel", "ores"); eq(p.autof, true, "autof"); eq(D.kind(p), "ore", "kind ore")
eq(sp(D.parse("[ICE]").ores), "waterice", "ice alias"); eq(sp(D.parse("[Water_Ice][waterice]").ores), "waterice", "ice dup")
eq(D.kind(D.parse("[M I S C]")), "misc", "kind misc"); eq(D.kind(D.parse("[parking]")), "park", "kind park")
eq(D.kind(D.parse("[WARP]")), "misc", "warp only misc"); eq(D.kind(D.parse("[WARP][REFUEL]")), "fuel", "warp+refuel fuel")
eq(D.parse("[Refuel][Hydrogen][deuterium]").fuel.D, true, "fuel D"); eq(D.parse("[Refuel]").fuel.H, false, "fuel H off")
-- apply round trips per kind
local function rt(spec) local x = D.apply("Dock A", spec); return x, D.parse(x) end
local nm, t = rt({ ore = { "titanium", "nickel" }, autof = true })
eq(nm, "[TITANIUM] [NICKEL] [AUTO-FILTER] Dock A", "ore name"); eq(D.kind(t), "ore", "ore rt"); eq(t.autof, true, "ore autof")
nm, t = rt({ misc = true }); eq(nm, "[MISC] Dock A", "misc name"); eq(D.kind(t), "misc", "misc rt"); eq(t.misc, true, "misc flag")
nm, t = rt({ park = true, ore = { "cobalt" } }); eq(nm, "[PARKING] Dock A", "park excl"); eq(D.kind(t), "park", "park rt")
nm, t = rt({ refuel = true, fuel = { H = true, W = true }, autof = true }); eq(nm, "[REFUEL] [HYDROGEN] [WARP] Dock A", "fuel name")
eq(D.kind(t), "fuel", "fuel rt"); eq(t.fuel.W, true, "fuel W"); eq(t.autof, false, "autof only ore")
nm = D.apply("Dock A", { misc = true, fuel = { H = true } }); eq(nm, "[MISC] Dock A", "fuel needs refuel")
eq(D.apply("Dock A", {}), nil, "no change")
-- keeps user text, replaces at old position, idempotent
eq(D.apply("Home [x] [MISC] base", { park = true }), "Home [x] [PARKING] base", "keep text/pos")
local a = D.apply("Home [Nickel] base [AUTO-FILTER]", { ore = { "silica" } })
eq(a, "Home [SILICA] base", "replace"); eq(D.apply(a, { ore = { "silica" } }), nil, "idempotent")
eq(D.apply("[REFUEL] [HYDROGEN] z", { refuel = true, fuel = { H = true } }), nil, "idempotent fuel")
eq(D.apply("Dock [MISC]", {}), "Dock", "clear all")
-- lines: groups, one row per dock
local docks = { { name = "p [PARKING]" }, { name = "o1 [TITANIUM] [NICKEL]" }, { name = "m" }, { name = "f [REFUEL] [WARP]" }, { name = "o2 [COBALT]" } }
local L = D.lines(docks)
local s = {}
for _, l in ipairs(L) do s[#s + 1] = l.h or l.d.name:sub(1, 2) end
eq(sp(s), "Ore,o1,o2,Fuel,f ,Misc,m,Parking,p ", "lines")
eq(#D.lines({}), 0, "lines empty")
-- pages
local function names(pg) local o = {}; for _, r in ipairs(pg.rows) do o[#o + 1] = r.h or r.d.name end; return sp(o) end
local function mk(k) local d = {}; for i = 1, k do d[i] = { name = "d" .. i } end; return d end
local P0 = D.pages(D.lines(mk(0)), 4); eq(#P0, 1, "p0 count"); eq(#P0[1].rows, 0, "p0 rows")
local P1 = D.pages(D.lines(mk(1)), 4); eq(#P1, 1, "p1 count"); eq(names(P1[1]), "Misc,d1", "p1 rows")
local P3 = D.pages(D.lines(mk(3)), 4); eq(#P3, 1, "p3 one page"); eq(#P3[1].rows, 4, "p3 rows")
local P4 = D.pages(D.lines(mk(4)), 4); eq(#P4, 2, "p4 pages"); eq(names(P4[2]), "Misc (continued),d4", "p4 cont")
local P7 = D.pages(D.lines(mk(7)), 4)
eq(#P7, 3, "p7 pages"); eq(names(P7[2]), "Misc (continued),d4,d5,d6", "p7 p2"); eq(names(P7[3]), "Misc (continued),d7", "p7 p3")
for _, pg in ipairs(P7) do eq(pg.rows[#pg.rows].h, nil, "no hdr end"); eq(#pg.rows <= 4, true, "page max") end
local mix = {}; for i = 1, 3 do mix[#mix + 1] = { name = "o" .. i .. " [IRIDIUM]" } end; mix[4] = { name = "m" }
local PM = D.pages(D.lines(mix), 4)
eq(names(PM[1]), "Ore,o1 [IRIDIUM],o2 [IRIDIUM],o3 [IRIDIUM]", "mix p1"); eq(names(PM[2]), "Misc,m", "mix p2 fresh hdr")
local PE = D.pages({ { h = "Ore" }, { d = { name = "a [COBALT]" } }, { h = "Misc" }, { d = { name = "b" } } }, 3)
eq(names(PE[1]), "Ore,a [COBALT]", "no hdr at page end"); eq(names(PE[2]), "Misc,b", "hdr starts next")
-- state
eq(D.state(0, false, 5), "grey", "grey"); eq(D.state(nil, false, 0), "grey", "grey nil"); eq(D.state("", false, 0), "grey", "grey blank")
eq(D.state(10, false, 10), "green", "green"); eq(D.state(10, false, 9), "orange", "orange"); eq(D.state(0, true, 0), "green", "auto 0/0")
eq(D.state(nil, true, nil), "green", "auto nil")
-- cards
local function cn(cs) local o = {}; for _, c in ipairs(cs) do o[#o + 1] = c.h and ("H:" .. c.h) or c.d.name end; return sp(o) end
local CD = D.cards({ { name = "p [PARKING]" }, { name = "t [TITANIUM]" }, { name = "n [NICKEL]" }, { name = "f [REFUEL] [WARP]" }, { name = "m [MISC]" }, { name = "t2 [TITANIUM]" } }, {})
eq(cn(CD), "H:Titanium,t [TITANIUM],t2 [TITANIUM],H:Nickel,n [NICKEL],H:Fuel,f [REFUEL] [WARP],H:Misc,m [MISC],H:Parking,p [PARKING]", "card order")
eq(CD[1].key, "dock:titanium", "card key"); eq(CD[1].ore, "titanium", "card ore"); eq(CD[1].n, 2, "card n"); eq(CD[1].folded, false, "card unfolded")
eq(CD[6].ore, nil, "fuel no ore"); eq(CD[6].key, "dock:fuel", "fuel key")
local CF = D.cards({ { name = "t [TITANIUM]" }, { name = "t2 [TITANIUM]" }, { name = "n [NICKEL]" } }, { ["dock:titanium"] = true })
eq(cn(CF), "H:Titanium,H:Nickel,n [NICKEL]", "folded titanium"); eq(CF[1].folded, true, "folded flag"); eq(CF[1].n, 2, "folded n")
local C2 = D.cards({ { name = "x [COBALT] [NICKEL]" } }, {})
eq(cn(C2), "H:Cobalt,x [COBALT] [NICKEL]", "two-ore once under first"); eq(#C2, 2, "two-ore single row")
-- pages mid-card keep key
local P8 = D.pages(D.cards({ { name = "t1 [TITANIUM]" }, { name = "t2 [TITANIUM]" }, { name = "t3 [TITANIUM]" }, { name = "t4 [TITANIUM]" }, { name = "t5 [TITANIUM]" }, { name = "t6 [TITANIUM]" }, { name = "t7 [TITANIUM]" } }, {}), 4)
eq(names(P8[2]), "Titanium (continued),t4 [TITANIUM],t5 [TITANIUM],t6 [TITANIUM]", "card cont rows")
eq(P8[2].rows[1].key, "dock:titanium", "cont key"); eq(P8[2].rows[1].ore, "titanium", "cont ore"); eq(P8[2].rows[1].folded, false, "cont folded")
-- all headers folded: pages without error, every header present once
local PF = D.pages(D.cards({ { name = "t [TITANIUM]" }, { name = "n [NICKEL]" }, { name = "f [REFUEL]" } }, { ["dock:titanium"] = true, ["dock:nickel"] = true, ["dock:fuel"] = true }), 4)
local hc = 0; for _, pg in ipairs(PF) do for _, r in ipairs(pg.rows) do if r.h then hc = hc + 1 end end end
eq(hc, 3, "all folded headers")
-- station selector: dock.sid > 0 wins, else the station whose dock_ids lists the dock, else nil (Other)
local ST = { { id = "7", name = "Alpha", dock_ids = { 11, 12 } }, { id = "9", name = "Beta", dock_ids = {} } }
local SD = { { id = "11", name = "a1", sid = nil }, { id = "12", name = "a2", sid = "" }, { id = "13", name = "b1", sid = "9" },
             { id = "14", name = "x", sid = "-1" }, { id = "15", name = "y", sid = "9" } }
eq(D.station_of(SD[1], ST), "7", "station by list"); eq(D.station_of(SD[3], ST), "9", "station by sid")
eq(D.station_of(SD[4], ST), nil, "no station"); eq(D.station_of({ id = "11", sid = "0" }, nil), nil, "sid 0 no list")
eq(sp(ids(D.by_station(SD, "7", ST))), "11,12", "one station only")
eq(sp(ids(D.by_station(SD, "9", ST))), "13,15", "sid station")
eq(sp(ids(D.by_station(SD, "none", ST))), "14", "none = without station")
eq(sp(ids(D.by_station(SD, "all", ST))), "11,12,13,14,15", "all unchanged")
eq(sp(ids(D.by_station(SD, nil, ST))), "11,12,13,14,15", "nil = all")
eq(sp(ids(D.by_station(SD, "42", ST))), "", "unknown station empty")
local fleet = dofile(SRC .. "fleet_stubs.lua")
fleet.docks = function() return { { id = "1", sid = "41740", station = "Main Base" }, { id = "2", sid = "41740", station = "Main Base" }, { id = "3" } } end
local DS = fleet.dock_stations()
eq(#DS, 1, "one station (sid -1 dropped)"); eq(DS[1].id, "41740", "dock_stations id"); eq(DS[1].name, "Main Base", "dock_stations name"); eq(DS[1].docks, 2, "dock_stations docks")
-- stations.txt merge: player 1 always, a dock row, or unknown player with docks; NPC (0) without a dock row never; stale = ' (far)'; 0 docks allowed
fleet.docks = function() return { { id = "10", sid = "2", station = "Station 2", stale = true }, { id = "11", sid = "9", station = "Gone" } } end
fleet.station_list = function() return {
  { id = "1", name = "Player A", docks = 0, stale = false, player = 1 },
  { id = "2", name = "Starter Station 2", docks = 0, stale = true, player = 1 },
  { id = "3", name = "NPC Base", docks = 2, stale = false, player = 0 },
  { id = "4", name = "Unknown", docks = 1, stale = false, player = -1 },
  { id = "5", name = "Empty", docks = 0, stale = false, player = -1 } } end
local got = {}
for _, s in ipairs(fleet.dock_stations()) do got[#got + 1] = s.id .. ":" .. s.name .. ":" .. s.docks end
eq(table.concat(got, ","), "9:Gone:1,1:Player A:0,2:Starter Station 2 (far):1,4:Unknown:0", "dock_stations merge")
"""

if __name__ == "__main__":
    try:
        T.run(BODY)
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
