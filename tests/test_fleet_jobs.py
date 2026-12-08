import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_fleet_pager as T

BODY = r"""
local J = dofile(SRC .. "jobs_model.lua")
-- state mapping: 5 states, anything else raw
eq(J.state("Mining"), "Mining", "mining"); eq(J.state("mining"), "Mining", "mining lc")
eq(J.state("Traveling"), "Travelling", "traveling"); eq(J.state("Unloading"), "Unloading", "unloading")
eq(J.state("Unload: waiting for dock Bay 2"), "Waiting dock", "waiting dock"); eq(J.state("Refuel: waiting for dock 7"), "Waiting dock", "waiting dock refuel")
eq(J.state("Idle"), "Idle", "idle"); eq(J.state(""), "Idle", "empty"); eq(J.state(nil), "Idle", "nil"); eq(J.state("-"), "Idle", "dash")
eq(J.state("Refueling"), "Refueling", "raw refueling"); eq(J.state("Unload: flying"), "Unload: flying", "raw net phase")
-- status_text: raw engine status -> display text
local pa = { ore = "Titanium" }
local pn = { ore = "Nickel" }
local function T(raw, a, key, x) return J.status_text(raw, key, "Mine", a, x) end
eq(J.status_text("Hauling", nil, "Haul", nil), "Hauling", "non-miner keeps text")
eq(T("Mining", pa, "titanium"), "Mining [TITANIUM]", "mining"); eq(T("Mining", nil), "Mining", "mining no target")
eq(T("Mining", pa, "titanium", { purpose = "approach" }), "Approaching rock [TITANIUM]", "approach")
eq(T("Mining", pa, "titanium", { purpose = "undock" }), "Undocking", "undock")
eq(T("Traveling", pa, "titanium", { purpose = "unload" }), "Traveling to unload [TITANIUM]", "trip unload")
eq(T("Traveling", pa, "titanium", { purpose = "refuel" }), "Traveling to refuel", "trip refuel")
eq(T("Traveling", pa, "titanium", { purpose = "park" }), "Traveling to park", "trip park")
eq(T("Traveling", pa, "titanium", { purpose = "warp" }), "Traveling to sector [TITANIUM]", "warp")
eq(T("Traveling", pa, "titanium"), "Traveling [TITANIUM]", "traveling plain")
eq(T("Waiting", pa, "titanium", { purpose = "unload" }), "Waiting for dock [TITANIUM]", "wait dock")
eq(T("Waiting", pa, "titanium", { purpose = "refuel" }), "Waiting for dock to refuel", "wait refuel")
eq(T("Waiting for dock: x (1)", { ore = "Water ice" }, "waterice"), "Waiting for dock [WATERICE]", "net wait text")
eq(T("Unloading", pn, "nickel", { handled = "waterice", purpose = "unload" }), "[NICKEL] Unloading [WATERICE]", "unloading other ore")
eq(T("Unloading", pn, "nickel", { handled = "nickel" }), "Unloading [NICKEL]", "unloading target ore")
eq(T("Unloading", pn, "nickel"), "Unloading [NICKEL]", "unloading no handled")
eq(T("Unloading", pn, "nickel", { handled = "-" }), "Unloading [NICKEL]", "handled dash")
eq(T("Unloading, left: waterice 2472", pn, "nickel"), "[NICKEL] Unloading [WATERICE]", "status text ore")
eq(T("Unloading, left: nickel 3", pn, "nickel"), "Unloading [NICKEL]", "status text target")
eq(T("Unloading", nil, nil, { handled = "waterice" }), "Unloading [WATERICE]", "no target")
eq(T("Refueling", pn, "nickel", { handled = "hydrogen", purpose = "refuel" }), "Refueling [HYDROGEN]", "refueling fuel")
eq(T("Refueling", pn, "nickel"), "Refueling", "refueling plain")
eq(T("Collecting", pn, "nickel"), "Collecting ore [NICKEL]", "collecting")
eq(T("Idle", pn, "nickel"), "Idle [NICKEL]", "idle"); eq(T("", pn, "nickel"), "Idle [NICKEL]", "empty idle"); eq(T("-", nil), "Idle", "dash idle")
eq(T("idle", pn, "nickel", { detail = "Idle: idle: no pool rate or Auto" }), "Idle: no rate/Auto", "idle no rate")
eq(T("idle", pn, "nickel", { detail = "Idle: idle: no allowed ore" }), "Idle: no allowed ore", "idle no allowed ore")
eq(T("idle", pn, "nickel", { detail = "HALT: parked at dock, waiting for instruction" }), "Parked", "parked")
eq(T("idle", pn, "nickel", { detail = "HALT: idle: no sector has the ore, parked at base" }), "Parked", "parked at base")
eq(T("idle", pn, "nickel", { detail = "Idle: no sector has the ore (rocks: Asteroid Field 2213 0, Asteroid Field 2215 0); searching again in 60 s" }), "Idle: no ore (rocks: Asteroid Field 2213 0, Asteroid Field 2215 0)", "no ore rock list")
eq(T("idle", pn, "nickel", { detail = "Idle: no sector has the ore (rocks: ); searching again in 60 s" }), "Idle: no ore (rocks: )", "no ore empty list")
eq(T("idle", pn, "nickel", { detail = "Idle: no sector has the ore" }), "Idle: no ore", "no ore no list")
eq(T("idle", pn, "nickel", { detail = "HALT: Nothing to unload" }), "Idle [NICKEL]", "idle other detail")
eq(T("Error", pn, "nickel"), "Error", "error")
eq(J.handled_ore("Unloading, left: waterice 2472"), "waterice", "handled_ore"); eq(J.handled_ore("Traveling"), nil, "handled_ore none")
-- select-all rule
local all = J.role_ids({ { id = "1", role = "Mine" }, { id = "2", role = "Haul" }, { id = "3", role = "Mine" } })
eq(#all.Mine, 2, "role ids mine"); eq(#all.Haul, 1, "role ids haul")
eq(J.all_sel(all.Mine, {}), false, "none selected"); eq(J.all_sel(all.Mine, { ["1"] = true }), false, "partial")
eq(J.all_sel(all.Mine, { ["1"] = true, ["3"] = true, ["2"] = true }), true, "all selected"); eq(J.all_sel({}, {}), false, "empty role"); eq(J.all_sel(nil, {}), false, "nil ids")
eq(#J.to_change(all.Mine, { ["1"] = true }, true), 1, "select all skips already selected"); eq(J.to_change(all.Mine, { ["1"] = true }, true)[1], "3", "select all id")
eq(#J.to_change(all.Mine, { ["1"] = true, ["2"] = true }, false), 1, "clear only the role, not other roles"); eq(J.to_change(all.Mine, { ["1"] = true, ["2"] = true }, false)[1], "1", "clear id")
eq(#J.to_change(all.Mine, { ["1"] = true, ["3"] = true }, true), 0, "nothing to change")
"""

if __name__ == "__main__":
    try:
        T.run(BODY)
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
