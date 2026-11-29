import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_fleet_pager as T

BODY = r"""
local D = dofile(SRC .. "dock_model.lua")
local MC = dofile(SRC .. "mine_cfg.lua")
local function sp(t) return table.concat(t, ",") end
local function name(n, keys) local st = D.edit_from(n); for _, k in ipairs(keys) do D.edit_toggle(st, k) end; return st end
local function pv(n, keys) return D.edit_preview(n, name(n, keys)) end
-- several ores allowed, exclusivity
local st = name("Bay", { "ore:titanium", "ore:nickel" })
eq(D.edit_preview("Bay", st), "[TITANIUM] [NICKEL] Bay", "two ores")
D.edit_toggle(st, "ore:titanium"); eq(D.edit_preview("Bay", st), "[NICKEL] Bay", "untick one ore")
D.edit_toggle(st, "misc"); eq(st.misc, true, "misc on"); eq(next(st.ore), nil, "misc clears ores"); eq(D.edit_preview("Bay", st), "[MISC] Bay", "misc name")
D.edit_toggle(st, "park"); eq(st.misc, false, "park clears misc"); eq(D.edit_preview("Bay", st), "[PARKING] Bay", "park name")
D.edit_toggle(st, "refuel"); eq(st.park, false, "refuel clears park"); eq(D.edit_preview("Bay", st), "[REFUEL] Bay", "refuel name")
D.edit_toggle(st, "ore:cobalt"); eq(st.refuel, false, "ore clears refuel"); eq(D.edit_preview("Bay", st), "[COBALT] Bay", "ore after refuel")
D.edit_toggle(st, "refuel"); D.edit_toggle(st, "refuel"); eq(st.refuel, false, "refuel untick"); eq(D.edit_preview("Bay", st), "Bay", "all clear")
-- fuel tags only with REFUEL
st = name("Bay", { "H" }); eq(st.fuel.H, false, "H ignored without refuel"); eq(D.edit_preview("Bay", st), "Bay", "H ignored name")
st = name("Bay", { "refuel", "H", "D" }); eq(D.edit_preview("Bay", st), "[REFUEL] [HYDROGEN] [DEUTERIUM] Bay", "fuel tags")
D.edit_toggle(st, "refuel"); eq(st.fuel.H, false, "untick refuel clears fuel")
-- WARP ticks REFUEL, always [REFUEL][WARP]
st = name("Bay", { "ore:iron" }); st = name("Bay", { "ore:titanium", "W" })
eq(st.refuel, true, "W ticks refuel"); eq(next(st.ore), nil, "W clears ore"); eq(D.edit_preview("Bay", st), "[REFUEL] [WARP] Bay", "warp name")
D.edit_toggle(st, "W"); eq(D.edit_preview("Bay", st), "[REFUEL] Bay", "untick W keeps refuel")
-- WARP-only dock shows as plain Misc, nothing ticked, name kept
st = D.edit_from("Bay [WARP]"); eq(st.refuel, false, "warp-only no refuel"); eq(st.fuel.W, false, "warp-only W off"); eq(D.kind(D.parse("Bay [WARP]")), "misc", "warp-only misc")
-- AUTO-FILTER only with an ore
st = name("Bay", { "autof" }); eq(st.autof, false, "autof ignored w/o ore")
st = name("Bay", { "ore:silica", "autof" }); eq(D.edit_preview("Bay", st), "[SILICA] [AUTO-FILTER] Bay", "autof name")
D.edit_toggle(st, "ore:silica"); eq(st.autof, false, "autof cleared with last ore")
st = name("Bay", { "ore:silica", "autof", "misc" }); eq(st.autof, false, "autof cleared by misc")
-- load existing name
st = D.edit_from("Home [Titanium] [Cobalt] [Auto-Filter] x")
eq(st.ore.titanium and st.ore.cobalt and st.autof, true, "from name"); eq(sp(D.edit_spec(st).ore), "titanium,cobalt", "spec ore order")
eq(D.edit_preview("Home [Titanium] [Cobalt] [Auto-Filter] x", st), "Home [TITANIUM] [COBALT] [AUTO-FILTER] x", "normalised, text kept")
st = D.edit_from("[PARKING] p"); eq(st.park, true, "from park")
st = D.edit_from("[REFUEL] [DEUTERIUM] f"); eq(st.refuel and st.fuel.D and not st.fuel.H, true, "from fuel")
-- modal AUTO-FILTER box = edit_toggle(st, "autof"); an existing tag survives edits and Apply
st = D.edit_from("[TITANIUM] [AUTO-FILTER] Bay"); D.edit_toggle(st, "ore:nickel")
eq(D.apply("[TITANIUM] [AUTO-FILTER] Bay", D.edit_spec(st)), "[TITANIUM] [NICKEL] [AUTO-FILTER] Bay", "apply keeps AUTO-FILTER")
st = D.edit_from("[TITANIUM] [AUTO-FILTER] Bay"); eq(D.apply("[TITANIUM] [AUTO-FILTER] Bay", D.edit_spec(st)), nil, "untouched apply no change")
st = D.edit_from("[TITANIUM] Bay"); D.edit_toggle(st, "autof"); eq(D.apply("[TITANIUM] Bay", D.edit_spec(st)), "[TITANIUM] [AUTO-FILTER] Bay", "box on adds tag")
st = D.edit_from("[TITANIUM] [AUTO-FILTER] Bay"); D.edit_toggle(st, "autof"); eq(D.apply("[TITANIUM] [AUTO-FILTER] Bay", D.edit_spec(st)), "[TITANIUM] Bay", "box off removes tag")
-- S5: toggle AUTO-FILTER twice returns the original name
local o = "Dock A [TITANIUM] [NICKEL]"
local a = D.toggle_autof(o); eq(a, "Dock A [TITANIUM] [NICKEL] [AUTO-FILTER]", "autof on")
eq(D.toggle_autof(a), o, "autof round trip")
o = "[IRIDIUM] Dock B"; eq(D.toggle_autof(D.toggle_autof(o)), o, "round trip leading tag")
eq(D.toggle_autof("Dock [MISC]"), nil, "autof on non-ore nil"); eq(D.toggle_autof("plain"), nil, "autof on plain nil")
-- mine_cfg.dock_move: INI lists + pool rows
local lines = { "unload_docks_titanium=5,7", "unload_docks_nickel=7", "refuel_docks=7,9", "pool_rows=titanium:7:100:1:0:0:60;nickel:7:50:0:1:0:120;titanium:5:10:0:0:0:180;refuel:9:0:0:0:0:180" }
eq(MC.dock_move(lines, 7, 8), true, "move true")
local g = MC.get(lines, nil)
eq(g.unload_docks_titanium, "5,8", "titanium list"); eq(g.unload_docks_nickel, "8", "nickel list"); eq(g.refuel_docks, "8,9", "refuel list")
eq(g.pool_rows, "titanium:8:100:1:0:0:60;nickel:8:50:0:1:0:120;titanium:5:10:0:0:0:180;refuel:9:0:0:0:0:180", "pool rows moved")
eq(MC.dock_move(lines, 8, nil), true, "delete true")
g = MC.get(lines, nil)
eq(g.unload_docks_titanium, "5", "del titanium"); eq(g.unload_docks_nickel, "", "del nickel"); eq(g.refuel_docks, "9", "del refuel")
eq(g.pool_rows, "titanium:5:10:0:0:0:180;refuel:9:0:0:0:0:180", "del pool rows")
eq(MC.dock_move(lines, 42, nil), false, "nothing to move")
-- existing target row wins over the migrated one
lines = { "unload_docks_cobalt=1,2", "pool_rows=cobalt:1:10:0:0:0:60;cobalt:2:99:1:0:0:120" }
MC.dock_move(lines, 2, 1); g = MC.get(lines, nil)
eq(g.unload_docks_cobalt, "1", "dedupe list"); eq(g.pool_rows, "cobalt:1:10:0:0:0:60", "dedupe pool")
"""

def check_rate_manual():  # static: rate > 0 switches the dock to manual unless the user touched Auto
    src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "mods", "FleetUI", "Scripts", "fleet_ui.lua"), encoding="utf-8").read()
    poll = src[src.index("function M.dePoll()"):src.index("local function deSave")]
    save = src[src.index("local function deSave"):src.index("function M.deApply()")]
    # Auto click marks the box as touched (Auto ticked in same edit wins, rate kept)
    assert "de.autoTouched = true" in poll, "auto click must set autoTouched"
    # rate > 0 changed and Auto untouched -> auto=0 (blank/0 rate never matches v > 0, auto unchanged)
    assert "not de.autoTouched and de.auto == 1" in poll and "v > 0 and v ~= de.pr.rate then de.auto = 0" in poll, "rate>0 must switch auto off"
    # saved: rate written before auto, auto only when changed
    assert save.index('set("rate"') < save.index('set("auto"'), "rate before auto"
    assert "if de.auto ~= de.pr.auto then" in save, "auto written only when changed"


if __name__ == "__main__":
    try:
        check_rate_manual()
        T.run(BODY)
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
