"""Per-ship settings model checks: shipset_model.lua resolve/apply/WIP/roles/dots/reset/copy.
Run: python -I tests\\test_fleet_shipset_model.py"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


BODY = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") else print("ok " .. name) end end
local SC = dofile(SRC .. "shipcfg.lua")
local ORE_IDS = { "titanium", "nickel", "cobalt", "iridium", "waterice", "silica", "graphite", "lonsdaleite", "strangematter" }
local ORE_OPTS = {}; for _, i in ipairs(ORE_IDS) do ORE_OPTS[#ORE_OPTS + 1] = { id = i, text = i:upper(), item = "ITEM_" .. i } end
local M = dofile(SRC .. "shipset_model.lua")(SC, { ores = ORE_OPTS })
local B = M.BYKEY
local function ctx(sid, group, role) return { sid = sid, group = group, role = role } end
local function rv(doc, key, c) return (M.resolve(doc, B[key], c)) end

-- table shape: wired keys
local want = { "fuel.thruster", "fuel.h2.on", "fuel.h2.below", "fuel.h2.upto", "fuel.warp.on", "fuel.warp.below", "fuel.warp.upto",
  "fuel.d2.on", "fuel.d2.below", "fuel.d2.upto", "move.allow_warp", "move.warp_trip_km", "dock.repair", "dock.hold_limit", "dock.refuel", "dock.park", "dock.wait",
  "combat.fight", "combat.flee", "combat.retreat_hull", "combat.big_avoid",
  "combat.atk.km", "combat.atk.pick", "combat.atk.fight", "combat.atk.flee", "combat.atk.idle", "combat.atk.warp", "combat.atk.coop", "combat.atk.emer",
  "combat.def.r", "combat.def.giveup", "combat.def.fight", "combat.def.flee", "combat.def.pick", "combat.def.ret", "combat.def.loiter", "combat.def.lkm",
  "combat.haul.spacing", "combat.esc_flee", "combat.dg_avoid", "combat.dg_level", "combat.esc.dist", "combat.esc.stance", "combat.esc.lite", "mine.radius", "mine.mdist", "mine.wrange", "mine.belt", "gen.autostart_load", "gen.autostart_role", "role.ores", "role.clean_kinds" }
eq(#M.FIELDS, #want, "wired count")
for _, k in ipairs(want) do eq(B[k] ~= nil, true, "wired " .. k) end
-- planned, not wired keys (the WIP rows are gone from the UI): must stay unknown to the model
local PLANNED = { "fuel.reserve", "fuel.refuel_dock", "move.max_warp_dist", "move.danger_level", "move.max_speed", "dock.home_dock", "dock.park_dock", "dock.go_home_cargo",
  "combat.fight_range", "role.collect_filter", "gen.name_tag", "gen.paused", "gen.alerts" }
eq(#PLANNED, 13, "planned count")
for _, k in ipairs(PLANNED) do eq(B[k], nil, "planned not wired " .. k) end

-- dynamic dock enums: any numeric id string accepted, inherit default
do
  local dd = SC.empty()
  eq(M.apply(dd, "dock.refuel", 1, "12"), true, "dyn apply id"); eq(SC.get(dd, "ship", 1, "dock.refuel"), "12", "dyn stores string id")
  eq(M.apply(dd, "dock.refuel", 1, "x1"), false, "dyn rejects non-numeric"); eq(M.apply(dd, "dock.park", 1, 12), false, "dyn rejects number type")
  eq(M.show(dd, B["dock.refuel"], { sid = 1 }), "12", "dyn show id fallback")
  eq(M.show(dd, B["dock.refuel"], { sid = 1, docks = { { id = "12", text = "S / D" } } }), "S / D", "dyn show dock text")
  eq(M.show(dd, B["dock.park"], { sid = 1 }), "Inherit", "dyn show inherit")
  eq(M.apply(dd, "dock.refuel", 1, "inherit"), true, "dyn back to inherit"); eq(SC.get(dd, "ship", 1, "dock.refuel"), nil, "dyn cleared")
end

-- defaults (engine Config defaults)
local E = SC.empty()
local c0 = ctx(1, "G", "mine")
eq(rv(E, "fuel.thruster", c0), "best", "def thruster"); eq(rv(E, "fuel.h2.on", c0), true, "def h2.on"); eq(rv(E, "fuel.d2.on", c0), false, "def d2.on")
eq(rv(E, "fuel.warp.below", c0), 50, "def below"); eq(rv(E, "fuel.d2.upto", c0), 300, "def upto"); eq(rv(E, "move.warp_trip_km", c0), 5, "def trip")
eq(rv(E, "dock.hold_limit", c0), 300, "def hold"); eq(rv(E, "dock.wait", c0), 10, "def wait"); eq(rv(E, "combat.retreat_hull", c0), 30, "def retreat")
eq(rv(E, "dock.repair", c0), false, "def repair"); eq(rv(E, "move.allow_warp", c0), true, "def allow_warp")
local _, src = M.resolve(E, B["dock.wait"], c0); eq(src, "default", "source default")

-- layers: ship > group > role > global > default
local d = SC.empty()
SC.set(d, "global", nil, "dock.wait", 20); eq(rv(d, "dock.wait", c0), 20, "global")
SC.set(d, "role", "mine", "dock.wait", 30); eq(rv(d, "dock.wait", c0), 30, "role beats global")
SC.set(d, "group", "G", "dock.wait", 40); eq(rv(d, "dock.wait", c0), 40, "group beats role")
SC.set(d, "ship", 1, "dock.wait", 50); eq(rv(d, "dock.wait", c0), 50, "ship beats group")
_, src = M.resolve(d, B["dock.wait"], c0); eq(src, "ship", "source ship")
eq(rv(d, "dock.wait", ctx(2, "G", "mine")), 40, "other ship sees group")
eq(rv(d, "dock.wait", ctx(2, "H", "mine")), 30, "other group sees role")
eq(rv(d, "dock.wait", ctx(2, "H", "haul")), 20, "other role sees global")
eq(rv(d, "dock.wait", ctx(2, nil, nil)), 20, "no group/role -> global")
-- clamp
SC.set(d, "ship", 1, "dock.wait", 9999); eq(rv(d, "dock.wait", c0), 300, "clamp max")
SC.set(d, "ship", 1, "dock.hold_limit", 1); eq(rv(d, "dock.hold_limit", c0), 30, "clamp min")
SC.set(d, "ship", 1, "combat.retreat_hull", 0); eq(rv(d, "combat.retreat_hull", ctx(1, "G", "escort")), 1, "clamp retreat lo")
SC.set(d, "ship", 1, "fuel.h2.below", 99999); eq(rv(d, "fuel.h2.below", c0), 5000, "clamp fuel hi")
-- wrong type skipped, next layer used
SC.set(d, "ship", 1, "dock.wait", "x"); eq(rv(d, "dock.wait", c0), 40, "string for num skipped")
SC.set(d, "ship", 1, "move.allow_warp", 1); eq(rv(d, "move.allow_warp", c0), true, "number for bool skipped")
SC.set(d, "ship", 1, "fuel.thruster", "bogus"); eq(rv(d, "fuel.thruster", c0), "best", "bad enum id skipped")
SC.set(d, "ship", 1, "fuel.thruster", true); eq(rv(d, "fuel.thruster", c0), "best", "bool for enum skipped")
SC.set(d, "group", "G", "move.allow_warp", false); eq(rv(d, "move.allow_warp", c0), false, "group bool false after bad ship")

-- apply
local a = SC.empty()
eq(M.apply(a, "move.allow_warp", 7, "off"), true, "apply off"); eq(SC.get(a, "ship", 7, "move.allow_warp"), false, "off stored false")
eq(M.state(a, B["move.allow_warp"], 7), "off", "state off")
eq(M.apply(a, "move.allow_warp", 7, "off"), false, "apply same = no change")
eq(M.apply(a, "move.allow_warp", 7, "on"), true, "apply on"); eq(SC.get(a, "ship", 7, "move.allow_warp"), true, "on stored true")
eq(M.sel_get(a, B["move.allow_warp"], 7), "on", "sel_get on")
eq(M.apply(a, "move.allow_warp", 7, "inherit"), true, "apply inherit"); eq(SC.get(a, "ship", 7, "move.allow_warp"), nil, "inherit removes")
eq(a.ship["7"], nil, "layer pruned"); eq(M.state(a, B["move.allow_warp"], 7), "inherit", "state inherit")
eq(M.apply(a, "move.allow_warp", 7, "maybe"), false, "bad bool input"); eq(M.apply(a, "move.allow_warp", 7, 1), false, "number to bool refused")
eq(M.apply(a, "dock.wait", 7, 99999), true, "apply num"); eq(SC.get(a, "ship", 7, "dock.wait"), 300, "num clamped on write")
eq(M.state(a, B["dock.wait"], 7), "set", "state set"); eq(M.sel_get(a, B["dock.wait"], 7), 300, "sel_get num")
eq(M.apply(a, "dock.wait", 7, 12.7), true, "apply float"); eq(SC.get(a, "ship", 7, "dock.wait"), 12, "num floored")
eq(M.apply(a, "dock.wait", 7, "abc"), false, "string to num refused"); eq(M.apply(a, "dock.wait", 7, 0 / 0), false, "nan refused")
eq(M.apply(a, "dock.wait", 7, math.huge), false, "inf refused"); eq(SC.get(a, "ship", 7, "dock.wait"), 12, "refused keeps value")
eq(M.apply(a, "dock.wait", 7, "inherit"), true, "num inherit"); eq(SC.get(a, "ship", 7, "dock.wait"), nil, "num inherit removes")
eq(M.apply(a, "fuel.thruster", 7, "d2"), true, "apply enum"); eq(SC.get(a, "ship", 7, "fuel.thruster"), "d2", "enum stored")
eq(M.sel_get(a, B["fuel.thruster"], 7), "d2", "sel_get enum"); eq(M.show(a, B["fuel.thruster"], ctx(7)), "Deuterium", "show enum")
eq(M.apply(a, "fuel.thruster", 7, "nope"), false, "bad enum refused"); eq(M.apply(a, "fuel.thruster", 7, "inherit"), true, "enum inherit")
eq(M.apply(a, "fuel.h2.on", 7, "inherit"), false, "inherit on absent = no change")
eq(M.apply(a, "no.such.key", 7, "on"), false, "unknown key refused")
eq(M.show(SC.empty(), B["move.allow_warp"], ctx(1)), "Inherit: On", "show inherit bool")
eq(M.show(SC.empty(), B["dock.repair"], ctx(1)), "Inherit: Off", "show inherit bool off")

-- WIP keys never write
local w = SC.empty()
for _, k in ipairs(PLANNED) do
  for _, inp in ipairs({ "on", "off", "inherit", 5, "x", true }) do eq(M.apply(w, k, 3, inp), false, "wip " .. k .. " " .. tostring(inp)) end
end
eq(SC.encode(w), SC.encode(SC.empty()), "doc empty after wip applies"); eq(next(w.ship), nil, "no ship layer")

-- rows: no role filter
local function keys(rows) local o = {}; for _, f in ipairs(rows) do o[#o + 1] = f.key end; return table.concat(o, ",") end
eq(keys(M.rows("combat")), "combat.fight,combat.flee,combat.retreat_hull,combat.big_avoid,combat.atk.km,combat.atk.pick,combat.atk.fight,combat.atk.flee,combat.atk.idle,combat.atk.warp,combat.atk.coop,combat.atk.emer,combat.def.r,combat.def.giveup,combat.def.fight,combat.def.flee,combat.def.pick,combat.def.ret,combat.def.loiter,combat.def.lkm,combat.haul.spacing,combat.esc_flee,combat.dg_avoid,combat.dg_level,combat.esc.dist,combat.esc.stance,combat.esc.lite", "combat rows, no role filter")
eq(M.role_ok, nil, "role_ok removed")
eq(keys(M.rows("move")), "move.allow_warp,move.warp_trip_km", "move rows")
eq(#M.rows("fuel"), 10, "fuel rows 10"); eq(#M.rows("dock"), 5, "dock rows 5")
eq(M.ROLEKEY.Mine, "mine", "ROLEKEY"); eq(M.ROLEKEY.Escort, "escort", "ROLEKEY escort")

-- dots / reset / copy_group
local g = SC.empty()
M.apply(g, "fuel.h2.below", 4, 100); M.apply(g, "fuel.d2.on", 4, "on"); M.apply(g, "dock.wait", 4, 5); M.apply(g, "dock.wait", 5, 6)
local dt = M.dots(g, 4)
eq(dt.fuel, 2, "dots fuel"); eq(dt.dock, 1, "dots dock"); eq(dt.move, 0, "dots move"); eq(dt.gen, 0, "dots gen"); eq(M.dots(g, 5).dock, 1, "dots other ship")
SC.set(g, "ship", 4, "role.junk", 1); eq(M.dots(g, 4).role, 1, "page override counts any key on page")
eq(M.copy_group(g, 4, "G"), 3, "copy_group count (junk not copied)")
eq(SC.get(g, "group", "G", "fuel.h2.below"), 100, "copy num"); eq(SC.get(g, "group", "G", "fuel.d2.on"), true, "copy bool")
eq(SC.get(g, "group", "G", "role.junk"), nil, "copy skips unknown key"); eq(SC.get(g, "ship", 4, "dock.wait"), 5, "copy keeps ship")
eq(rv(g, "dock.wait", ctx(9, "G", "mine")), 5, "group member inherits copy")
M.reset(g, 4); eq(g.ship["4"], nil, "reset removes ship layer"); eq(M.dots(g, 4).fuel, 0, "dots after reset"); eq(SC.get(g, "group", "G", "dock.wait"), 5, "reset keeps group")
eq(M.dots(g, 5).dock, 1, "reset keeps other ship")

-- multi-ship: mixed / state_all / apply_all
do
  local m = SC.empty(); local f = B["dock.wait"]; local h = B["fuel.h2.on"]
  local cs = { ctx(1, nil, "mine"), ctx(2, nil, "mine") }
  eq(M.mixed(m, f, cs), "10", "mixed: same value -> value"); eq(M.state_all(m, f, { 1, 2 }), "inherit", "state_all: all inherit")
  SC.set(m, "ship", 1, "dock.wait", 20)
  eq(M.mixed(m, f, cs), "Mixed", "mixed: two different -> Mixed"); eq(M.state_all(m, f, { 1, 2 }), "mixed", "state_all: differ -> mixed")
  eq(M.apply_all(m, "dock.wait", { 1, 2 }, 30), true, "apply_all changed"); eq(SC.get(m, "ship", 1, "dock.wait"), 30, "apply_all ship 1"); eq(SC.get(m, "ship", 2, "dock.wait"), 30, "apply_all ship 2")
  eq(M.mixed(m, f, cs), "30", "mixed: equal after apply_all"); eq(M.state_all(m, f, { 1, 2 }), "set", "state_all: common state")
  eq(M.apply_all(m, "dock.wait", { 1, 2 }, 30), false, "apply_all unchanged -> false")
  SC.set(m, "ship", 1, "fuel.h2.on", true)
  eq(M.mixed(m, h, cs), "Mixed", "mixed bool: differ")
end

-- csv set fields: absent = all on, uncheck -> csv of the rest, all on again -> key removed, none -> ""
do
  local f = B["role.ores"]
  eq(f.type, "set", "ores is a set"); eq(#f.opts, 9, "9 ore options"); eq(#B["role.clean_kinds"].opts, 3, "3 kinds")
  local s = SC.empty()
  eq(M.set_has(s, f, 1, "cobalt"), true, "absent key = on"); eq(M.set_state(s, f, { 1, 2 }, "cobalt"), "on", "state on")
  eq(M.set_apply(s, "role.ores", 1, "cobalt", true), false, "check when all on = no change")
  eq(M.set_apply(s, "role.ores", 1, "cobalt", false), true, "uncheck one")
  eq(SC.get(s, "ship", 1, "role.ores"), "titanium,nickel,iridium,waterice,silica,graphite,lonsdaleite,strangematter", "csv of the other 8")
  eq(M.set_has(s, f, 1, "cobalt"), false, "cobalt off"); eq(M.set_has(s, f, 1, "nickel"), true, "nickel on")
  eq(M.set_state(s, f, { 1, 2 }, "cobalt"), "mixed", "mixed across two ships"); eq(M.set_state(s, f, { 1 }, "cobalt"), "off", "state off")
  eq(M.state(s, f, 1), "set", "state set")
  eq(M.set_apply(s, "role.ores", 1, "cobalt", true), true, "re-check cobalt"); eq(SC.get(s, "ship", 1, "role.ores"), nil, "all checked -> key removed")
  for _, i in ipairs(ORE_IDS) do M.set_apply(s, "role.ores", 1, i, false) end
  eq(SC.get(s, "ship", 1, "role.ores"), "", "all unchecked -> empty string"); eq(M.set_has(s, f, 1, "nickel"), false, "empty = none")
  eq(M.set_apply(s, "role.ores", 1, "nope", true), false, "unknown option refused"); eq(M.set_apply(s, "move.allow_warp", 1, "x", true), false, "non-set key refused")
  M.set_apply(s, "role.clean_kinds", 2, "shards", false); eq(SC.get(s, "ship", 2, "role.clean_kinds"), "ores,cores", "kinds csv")
  eq(M.dots(s, 1).role, 1, "role dot counts the set key")
  M.reset(s, 1); eq(SC.get(s, "ship", 1, "role.ores"), nil, "reset clears the set")
  eq(M.set_names(f, "cobalt").img, "Img_SsOreIcon_cobalt", "ore icon name"); eq(M.set_names(B["role.clean_kinds"], "ores").img, nil, "kinds no icon")
  local all, seen, dup = M.all_names(), {}, false
  for _, nm in ipairs(all) do if seen[nm] then dup = true end seen[nm] = true end
  eq(dup, false, "all_names unique"); eq(seen.Chk_SsOre_cobalt and seen.Txt_SsKindsLbl_cores and seen.Txt_SsOresHdr and seen.Col_SsKinds and seen.Img_SsOreIcon_iridium, true, "all_names has set widgets")
end

-- INI base (inherit display)
do
  local b = { fleet_repair_on_refuel = "1", dock_hold_limit = "120", fuel_hydrogen_on = "0", warp_trip_km = "0" }
  local cb = { sid = "1", role = "mine", base = b }
  local e = SC.empty()
  local v, s0 = M.resolve(e, B["dock.repair"], cb); eq(v, true, "ini repair true"); eq(s0, "ini", "ini source")
  eq(M.show(e, B["dock.repair"], cb), "Inherit: On", "show inherit uses ini")
  eq(M.show(e, B["gen.autostart_load"], { sid = "1", role = "mine", base = { auto_start_on_load = "0" } }), "Inherit: Off", "autostart_load shows ini off")
  eq(M.show(e, B["gen.autostart_load"], ctx(1)), "Inherit: On", "autostart_load default on")
  eq(rv(e, "dock.hold_limit", cb), 120, "ini hold_limit"); eq(rv(e, "fuel.h2.on", cb), false, "ini beats default true")
  eq(rv(e, "move.warp_trip_km", cb), 0, "ini trip 0 not clamped"); eq(rv(e, "fuel.thruster", cb), "best", "no ini key -> default")
  local g2 = SC.empty(); SC.set(g2, "global", nil, "dock.repair", false); eq(rv(g2, "dock.repair", cb), false, "global beats ini")
  local s2 = SC.empty(); SC.set(s2, "ship", "1", "fuel.h2.on", true); eq(rv(s2, "fuel.h2.on", cb), true, "ship beats ini base 0")
  eq(rv(e, "dock.repair", { sid = "1", role = "mine" }), false, "no base -> default")
end

-- group base layer (per-ship combat rows)
do
  local MO = dofile("@SRC@shipset_model.lua")(SC, { pick = { { id = "closest", text = "Closest first" }, { id = "farthest", text = "Farthest first" } } })
  local K = MO.BYKEY
  eq(#K["combat.atk.pick"].opts, 3, "pick opts = inherit + 2")
  local e = SC.empty()
  local gc = { sid = "1", role = "mine", gsets = { A = { km = 50, fight = 1, pick = "farthest" }, D = { R = "bad" } } }
  local v, src = MO.resolve(e, K["combat.atk.km"], gc); eq(v, 50, "group km"); eq(src, "group", "group source")
  v, src = MO.resolve(e, K["combat.atk.fight"], gc); eq(v, true, "group fight bool"); eq(src, "group", "group fight source")
  eq(MO.show(e, K["combat.atk.pick"], gc), "Inherit: Farthest first", "enum inherit shows group option")
  local sd = SC.empty(); SC.set(sd, "ship", "1", "combat.atk.km", 70)
  eq((MO.resolve(sd, K["combat.atk.km"], gc)), 70, "ship override beats group")
  v, src = MO.resolve(e, K["combat.atk.km"], { sid = "1", role = "mine" }); eq(v, 30, "no gsets -> default"); eq(src, "default", "default source")
  v, src = MO.resolve(e, K["combat.def.r"], gc); eq(v, 15, "wrong-typed group value skipped"); eq(src, "default", "skipped -> default")
  eq(MO.apply(e, "combat.atk.pick", "1", "nonsense"), false, "apply unknown enum id")
  eq(MO.apply(e, "combat.atk.pick", "1", "farthest"), true, "apply known enum id")
end

-- Miner/Escort per-ship fields: INI unit strings, belt words, escort group values
do
  local MO = dofile("@SRC@shipset_model.lua")(SC, {})
  local K, e = MO.BYKEY, SC.empty()
  local function cb(t) return { sid = "1", role = "mine", base = t } end
  eq((MO.resolve(e, K["mine.radius"], cb({ radius = "5km" }))), 5, "ini radius 5km")
  eq((MO.resolve(e, K["mine.radius"], cb({ radius = "0" }))), 0, "ini radius 0")
  eq((MO.resolve(e, K["mine.mdist"], cb({ mining_distance = "2500m" }))), 2500, "ini mdist m")
  eq((MO.resolve(e, K["mine.mdist"], cb({ mining_distance = "2km" }))), 2000, "ini mdist km->m")
  eq((MO.resolve(e, K["mine.wrange"], cb({ warp_range = "2500m" }))), 2, "ini wrange m->km floored")
  eq((MO.resolve(e, K["mine.wrange"], cb({ warp_range = "junk" }))), 50, "ini junk -> default")
  eq(MO.show(e, K["mine.belt"], cb({ belt_sector = "none" })), "Inherit: None", "belt inherit shows ini")
  eq(MO.apply(e, "mine.belt", "1", "auto"), true, "belt auto")
  eq(MO.apply(e, "mine.belt", "1", "77"), true, "belt sector id")
  eq(MO.apply(e, "mine.belt", "1", "bogus"), false, "belt bogus")
  eq(MO.show(e, K["mine.belt"], cb({})), "77", "belt own sector id shown")
  eq(MO.apply(e, "dock.refuel", "1", "auto"), false, "dock dyn still digits only")
  local gc = { sid = "1", role = "escort", gsets = { E = { dist = 450, stance = "break", lite = 3 } } }
  eq((MO.resolve(e, K["combat.esc.dist"], gc)), 450, "esc dist group"); eq((MO.resolve(e, K["combat.esc.lite"], gc)), 3, "esc lite group")
  eq(MO.show(e, K["combat.esc.stance"], gc), "Inherit: Break formation", "esc stance group")
  eq((MO.resolve(e, K["combat.esc.dist"], { sid = "1" })), 300, "esc dist default")
end

-- every option has a hover tip (ship_win.lua paints them)
for _, f in ipairs(M.FIELDS) do eq(type(f.tip) == "string" and f.tip ~= "", true, "tip " .. f.key) end

print("info shipset model checks " .. n .. ", failed " .. fails)
'''


def main():
    lua = find_lua()
    if not lua:
        print("FAIL lua.exe not found")
        return 1
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        body = BODY.replace("@SRC@", SCR.replace("\\", "/") + "/")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(body)
        p = subprocess.run([lua, drv], capture_output=True, text=True)
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    bad = [l for l in out if l.startswith("FAIL")]
    if p.returncode != 0 or bad:
        print("FAIL test_fleet_shipset_model (lua rc %d, %d failed)" % (p.returncode, len(bad)))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
