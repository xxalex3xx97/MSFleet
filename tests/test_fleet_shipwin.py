"""Ship settings window (ship_win.lua): fake-X Lua test (Mixed, multi-ship writes, group row) + manifest drift guard.
Run: python -I tests\\test_fleet_shipwin.py"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC = os.path.join(ROOT, "mods", "FleetUI", "Scripts")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


def read(p):
    with open(p, encoding="utf-8") as f:
        return f.read()


FAILS = []
OKS = []


def chk(name, cond):
    if cond:
        print("ok " + name)
        OKS.append(name)
    else:
        print("FAIL " + name)
        FAILS.append(name)


def manifest_checks():
    man = set()
    for line in read(os.path.join(HERE, "data", "ship_win_widgets.txt")).splitlines():
        if line.strip():
            man.add(line.split()[0])
    lua = read(os.path.join(SRC, "ship_win.lua"))
    names = set(re.findall(r'"((?:Btn|Chk|Edt|Txt|Sc|Row|Sz|Col|Sel|Sb)_\w+)"(?!\s*\.\.)', lua))
    chk("manifest: derived %d names" % len(names), len(names) >= 10)
    names.discard("Btn_FlSettings")   # action-bar button, lives in the fleet window
    missing = sorted(names - man)
    chk("manifest: every name in ship_win.lua is in ship_win_widgets.txt (missing %s)" % missing[:8], not missing)
    keys = ["Fuel", "Move", "Docks", "Auto", "Role", "Dg", "Mine", "Haul", "Atk", "Def", "Clean", "Esc"]
    pages = ["Main"] + keys
    nav = ["%s_Menu_%s" % (p, k) for p in ("Btn", "Txt", "Dot") for k in keys] + ["Pnl_" + p for p in pages] + ["%s_%s" % (p, k) for p in ("Btn_Back", "Txt_PageTitle") for k in keys]
    chk("manifest: menu/page/back widgets (missing %s)" % sorted(set(nav) - man)[:8], set(nav) <= man)
    gone = {"Pnl_Combat", "Btn_Menu_Combat", "Btn_Back_Combat", "Dot_Menu_Combat", "Row_SsRoleRole", "Sel_SsRoleRole", "Txt_SelSsRoleRole", "Txt_SsLblRoleRole"}
    chk("manifest: Combat menu + role-change selector removed (still there %s)" % sorted(gone & man), not (gone & man))
    alias = {p + n for p in ("Row_Ss", "Txt_SsLbl", "Edt_Ss", "Txt_SsRng", "Chk_SsInh", "Txt_SsInhLbl") for n in ("MoveWarpTripKmAtk", "MoveWarpTripKmDef", "MoveWarpTripKmEsc")}
    chk("manifest: warp trip alias rows on Attackers + Defenders (missing %s)" % sorted(alias - man)[:4], alias <= man)
    chk("src fleet_ui has no ship window package literal", "WBP_FleetShipSettings" not in read(os.path.join(SRC, "fleet_ui.lua")))


BODY = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") else print("ok " .. name) end end
local mk = dofile(SRC .. "ship_win.lua")
local real = dofile(SRC .. "shipcfg.lua")

local function env(o)
  o = o or {}
  local X = { binds = {}, texts = {}, vis = {}, sels = {}, hints = {}, closes = 0 }
  X.f = function(nm) return nm end
  X.doc = real.empty()
  X.SC = setmetatable({ read = function() return X.doc end, write = function(d) X.doc = d; X.writes = (X.writes or 0) + 1; return true end }, { __index = real })
  X.api = { setVis = function(w, v) X.vis[tostring(w)] = v end, subClose = function(id) X.closes = X.closes + 1 end }
  if o.subOpen ~= nil then X.api.subOpen = function() return o.subOpen end end
  if o.pending ~= nil then X.api.subPending = function() return o.pending end end
  if o.shown then X.api.subShown = function() return true end; X.api.subFind = function() return X.f end end
  X.api.subAvail = function() return true end
  X.UI = { SC = X.SC,
    sub_find = function(f) return f end,
    bind_button = function(f, nm, fn) X.binds[nm] = fn end,
    text = function(w, s) if w then X.texts[w] = s end end,
    focused = function() return false end,
    edit_field = function(f, nm, v) X.texts[nm] = v end,
    check_field = function(f, nm, v) X.texts[nm] = v; return true end,
    read_check = function() return nil end, read_edit = function() return nil end,
    sel_field = function(f, nm, cfg) X.sels[nm] = cfg end }
  X.ships = o.ships or { { id = 1, name = "A", role = "Mine", sel = true }, { id = 2, name = "B", role = "Mine", sel = true } }
  local roleOf = { Mine = "mine", Escort = "escort" }
local ores = {}
for _, i in ipairs({ "titanium", "nickel", "cobalt", "iridium", "waterice", "silica", "graphite", "lonsdaleite", "strangematter" }) do ores[#ores + 1] = { id = i, text = i, item = "ITEM_" .. i } end
  local mx = { UI = X.UI, api = X.api, SRC = SRC, SC = X.SC, opts = { ores = ores }, dim = function(b, on) X.dimmed = on end,
    selShips = function() return X.ships end,
    ctxOf = function(id) for _, s in ipairs(X.ships) do if tostring(s.id) == tostring(id) then return { sid = tostring(id), group = s.group, role = roleOf[s.role] or "" } end end end,
    hint = function(m) X.hints[#X.hints + 1] = m end, rname = function(r) return r end, roleOpts = function() return {} end,
    applyRole = function() return true end, msg = function() return nil end, groups = function() return { { i = 1, target = "G", text = "G1" } } end,
    withEscSel = function(i, fn) return fn() end, pbar = X.f,
    iniBase = function() return o.ini end,
    shipName = function(id) for _, s in ipairs(X.ships) do if tostring(s.id) == tostring(id) then return s.name, s.role end end end,
    dockOpts = (not o.nodocks) and function() return { { id = "11", text = "Alpha / Dock A" }, { id = "22", text = "Beta / Dock B" } } end or nil }
  X.W = mk(mx)
  return X
end

-- open
do local X = env(); eq(X.W.open(), false, "open: no api.subOpen -> false"); eq(X.hints[#X.hints], "Ship settings unavailable", "open: unavailable hint") end
do local X = env({ subOpen = true }); eq(X.W.open(), true, "open: subOpen true -> true") end
do local X = env({ subOpen = true, ships = { { id = 1, name = "A", role = "Mine" } } }); eq(X.W.open(), false, "open: none selected -> false"); eq(X.hints[1], "Select a ship", "open: select hint") end
do local X = env({ subOpen = false, pending = true }); eq(X.W.open(), false, "open: loading -> false"); eq(X.hints[#X.hints], "Ship settings are loading, they open by themselves", "open: loading hint") end
do local X = env({ subOpen = false, pending = false }); eq(X.W.open(), false, "open: not pending -> false"); eq(X.hints[#X.hints], "Ship settings unavailable", "open: not pending keeps unavailable hint") end
eq(env().W.find(), nil, "find: nil when not shown")

-- bind
do
  local X = env({ shown = true }); X.W.bind(X.f)
  X.binds.Btn_SwClose(); X.binds.Btn_SwOutside(); eq(X.closes, 2, "bind: close + outside -> subClose")
  eq(type(X.binds.Btn_SsReset), "function", "bind: reset"); eq(type(X.binds.Btn_SsCopyGroup), "function", "bind: copy group")
end

-- two ships: differing -> Mixed, same -> value, Sel set writes both ship layers
do
  local X = env({ subOpen = true, shown = true })
  X.W.open(); X.W.show()
  eq(X.texts.Txt_SwTitle, "2 ships selected", "title: N ships")
  local cfg = X.sels.Sel_SsFuelH2On
  eq(cfg.display(), "Inherit: On", "same value (both inherit) shows value")
  real.set(X.doc, "ship", "1", "fuel.h2.on", true)
  eq(cfg.display(), "Mixed", "differing values -> Mixed"); eq(cfg.get(), nil, "mixed: nothing selected")
  cfg.set("off")
  eq(real.get(X.doc, "ship", "1", "fuel.h2.on"), false, "set writes ship 1"); eq(real.get(X.doc, "ship", "2", "fuel.h2.on"), false, "set writes ship 2")
  eq(cfg.display(), "Off", "after set same value shown")
  real.set(X.doc, "ship", "1", "dock.wait", 20)
  X.W.paint(); eq(X.texts.Edt_SsDockWait, "Mixed", "num differing -> Mixed in edit box")
  local w = X.writes or 0
  eq(X.W.poll(), 0, "poll: Mixed unedited box writes nothing"); eq(X.writes or 0, w, "poll: no file write")
  X.UI.read_edit = function(f, nm) if nm == "Edt_SsDockWait" then return 30 end end
  eq(X.W.poll(), 1, "poll: typed number counted"); eq(real.get(X.doc, "ship", "2", "dock.wait"), 30, "poll: typed number writes ship 2")
end

-- autostart 3-state rows
do
  local X = env({ subOpen = true, shown = true }); X.W.open(); X.W.show()
  for _, nm in ipairs({ "Sel_SsGenAutostartLoad", "Sel_SsGenAutostartRole" }) do
    local cfg = X.sels[nm]
    eq(cfg ~= nil, true, nm .. " has sel"); eq(cfg.display(), "Inherit: On", nm .. " default Inherit: On")
    cfg.set("off"); eq(cfg.display(), "Off", nm .. " off shown")
  end
  for _, id in ipairs({ "1", "2" }) do
    eq(real.get(X.doc, "ship", id, "gen.autostart_load"), false, "autostart_load off ship " .. id); eq(real.get(X.doc, "ship", id, "gen.autostart_role"), false, "autostart_role off ship " .. id)
  end
end

-- dock selectors: inherit + docks; set writes the id string to every selected ship; no X.dockOpts = inherit only
do
  local X = env({ subOpen = true, shown = true })
  X.W.open(); X.W.show()
  local cfg = X.sels.Sel_SsDockRefuel
  local o = cfg.options()
  eq(#o, 3, "dock sel: inherit + 2 docks"); eq(o[1].id, "inherit", "dock sel: inherit first"); eq(o[3].text, "Beta / Dock B", "dock sel: dock text")
  eq(cfg.display(), "Inherit", "dock sel: inherit display")
  cfg.set("22")
  eq(real.get(X.doc, "ship", "1", "dock.refuel"), "22", "dock sel: ship 1 id string"); eq(real.get(X.doc, "ship", "2", "dock.refuel"), "22", "dock sel: ship 2 id string")
  eq(cfg.display(), "Beta / Dock B", "dock sel: shows dock text")
  cfg.set("inherit"); eq(real.get(X.doc, "ship", "1", "dock.refuel"), nil, "dock sel: inherit clears")
  eq(type(X.sels.Sel_SsDockPark), "table", "dock sel: park row")
  local Y = env({ subOpen = true, shown = true, nodocks = true })
  Y.W.open(); Y.W.show(); eq(#Y.sels.Sel_SsDockRefuel.options(), 1, "dock sel: no dockOpts -> inherit only")
end

-- INI base shown by Inherit
do
  local X = env({ subOpen = true, shown = true, ini = { fleet_repair_on_refuel = "1" }, ships = { { id = 1, name = "A", role = "Mine", sel = true } } })
  X.W.open(); X.W.show()
  local cfg = X.sels.Sel_SsDockRepair
  eq(cfg.display(), "Inherit: On", "ini: inherit shows INI value"); cfg.set("off"); eq(cfg.display(), "Off", "ini: off shown")
  cfg.set("inherit"); eq(cfg.display(), "Inherit: On", "ini: back to inherit shows INI value")
end

-- one ship title; group row only for 1 escort ship in a group
do
  local X = env({ subOpen = true, shown = true, ships = { { id = 1, name = "A", role = "Escort", group = "G", sel = true } } })
  X.W.open(); X.W.show()
  eq(X.texts.Txt_SwTitle, "1 ship: A", "title: one ship"); eq(X.vis.Row_SsRoleGroup, 0, "group row visible with 1 escort ship")
  local Y = env({ subOpen = true, shown = true, ships = { { id = 1, name = "A", role = "Escort", group = "G", sel = true }, { id = 2, name = "B", role = "Escort", group = "G", sel = true } } })
  Y.W.open(); Y.W.show(); eq(Y.vis.Row_SsRoleGroup, 1, "group row hidden with 2 ships")
  local Z = env({ subOpen = true, shown = true, ships = { { id = 1, name = "A", role = "Mine", sel = true } } })
  Z.W.open(); Z.W.show(); eq(Z.vis.Row_SsRoleGroup, 1, "group row hidden for non-escort")
end

-- ore / kind check sets: role-gated, written as csv, mixed
do
  local X = env({ subOpen = true, shown = true, ships = { { id = 1, name = "A", role = "Mine", sel = true } } })
  X.W.open(); X.W.show()
  eq(X.vis.Col_SsOres, nil, "ores block lives on its own Miner page: no role gating"); eq(X.texts.Chk_SsKinds_shards, true, "kinds painted for a miner too (own Cleaners page, no role gating)")
  eq(X.texts.Chk_SsOre_cobalt, true, "ores painted all checked by default"); eq(X.texts.Chk_SsOre_titanium, true, "titanium checked")
  X.UI.read_check = function(f, nm) if nm == "Chk_SsOre_cobalt" then return false end end
  eq(X.W.poll(), 1, "poll: unchecked ore counted")
  eq(real.get(X.doc, "ship", "1", "role.ores"), "titanium,nickel,iridium,waterice,silica,graphite,lonsdaleite,strangematter", "unchecking one writes the other 8")
  eq(X.texts.Chk_SsOre_cobalt, false, "repaint: cobalt unchecked")
  X.UI.read_check = function(f, nm) if nm == "Chk_SsOre_cobalt" then return true end end
  X.W.poll(); eq(real.get(X.doc, "ship", "1", "role.ores"), nil, "checking all deletes the key")
  X.UI.read_check = function() return nil end
  eq(X.W.poll(), 0, "poll: no click writes nothing")
  local Y = env({ subOpen = true, shown = true, ships = { { id = 1, name = "A", role = "Clean", sel = true } } })
  Y.W.open(); Y.W.show()
  eq(Y.vis.Col_SsKinds, nil, "cleaner: kinds block not gated"); eq(Y.texts.Chk_SsOre_cobalt, true, "cleaner: ores painted too"); eq(Y.texts.Chk_SsKinds_shards, true, "kinds painted all checked")
  Y.UI.read_check = function(f, nm) if nm == "Chk_SsKinds_shards" then return false end end
  Y.W.poll(); eq(real.get(Y.doc, "ship", "1", "role.clean_kinds"), "ores,cores", "kinds csv written")
  local Z = env({ subOpen = true, shown = true })
  real.set(Z.doc, "ship", "1", "role.ores", "titanium")
  Z.W.open(); Z.W.show()
  eq(Z.texts.Txt_SsOreLbl_nickel, "nickel (mixed)", "two ships differing -> (mixed)")
  eq(Z.texts.Txt_SsOreLbl_titanium, "titanium", "same state -> no mixed"); eq(Z.texts.Chk_SsOre_nickel, false, "mixed paints unchecked")
  Z.UI.read_check = function(f, nm) if nm == "Chk_SsOre_nickel" then return true end end
  Z.W.poll(); eq(real.get(Z.doc, "ship", "1", "role.ores"), "titanium,nickel", "click on mixed turns it on for ship 1")
  eq(real.get(Z.doc, "ship", "2", "role.ores"), nil, "ship 2 unchanged (already all on)")
end

-- menu pages: nav stack, one Pnl_* visible, dots from ship overrides (any selected ship)
do
  local roles = { "Mine", "Haul", "Atk", "Def", "Clean", "Esc" }
  local keys = { "Fuel", "Move", "Docks", "Auto", "Role", "Dg", "Mine", "Haul", "Atk", "Def", "Clean", "Esc" }
  local pages = { "Main" }; for _, k in ipairs(keys) do pages[#pages + 1] = k end
  local function shown(X) local o = {}; for _, c in ipairs(pages) do if X.vis["Pnl_" .. c] == 0 then o[#o + 1] = c end end return table.concat(o, ",") end
  local X = env({ subOpen = true, shown = true })
  X.W.open(); X.W.bind(X.f); X.W.show()
  eq(shown(X), "Main", "nav: open -> only Main"); eq(X.W.nav(), "main", "nav: main")
  eq(X.vis.Pnl_Combat, nil, "nav: no Combat page any more")
  for _, k in ipairs(keys) do eq(X.vis["Dot_Menu_" .. k], 1, "nav: no dot " .. k); eq(type(X.binds["Btn_Menu_" .. k]), "function", "nav: bound menu " .. k); eq(type(X.binds["Btn_Back_" .. k]), "function", "nav: bound back " .. k) end
  eq(X.binds.Btn_Menu_Combat, nil, "nav: no Combat menu button")
  eq(X.texts.Txt_Menu_Move, "Movement", "nav: label Move"); eq(X.texts.Txt_Menu_Dg, "Danger", "nav: label Danger"); eq(X.texts.Txt_Menu_Role, "Role", "nav: label Role (no role change)")
  eq(X.texts.Txt_Menu_Mine, "Miner", "nav: label Miner"); eq(X.texts.Txt_Menu_Haul, "Hauler", "nav: label Hauler"); eq(X.texts.Txt_Menu_Atk, "Attackers", "nav: label Attackers")
  eq(X.texts.Txt_Menu_Def, "Defenders", "nav: label Defenders"); eq(X.texts.Txt_Menu_Clean, "Cleaners", "nav: label Cleaners"); eq(X.texts.Txt_Menu_Esc, "Escort", "nav: label Escort")
  eq(X.texts.Txt_PageTitle_Auto, "Autostart", "nav: title Auto"); eq(X.texts.Txt_PageTitle_Role, "Role", "nav: title Role"); eq(X.texts.Txt_PageTitle_Atk, "Attackers", "nav: title Attackers")
  X.binds.Btn_Back_Fuel(); eq(shown(X), "Main", "nav: back on main is no-op"); eq(X.W.nav(), "main", "nav: still main")
  X.binds.Btn_Menu_Fuel(); eq(shown(X), "Fuel", "nav: Fuel only"); X.binds.Btn_Back_Fuel(); eq(shown(X), "Main", "nav: back Fuel -> Main")
  for _, k in ipairs({ "Move", "Docks", "Auto", "Dg" }) do X.binds["Btn_Menu_" .. k](); eq(shown(X), k, "nav: only " .. k); X.binds["Btn_Back_" .. k](); eq(shown(X), "Main", "nav: back " .. k) end
  X.binds.Btn_Menu_Role(); eq(shown(X), "Role", "nav: Role menu only"); eq(X.W.nav(), "Role", "nav: Role")
  for _, k in ipairs(roles) do X.binds["Btn_Menu_" .. k](); eq(shown(X), k, "nav: only " .. k); X.binds["Btn_Back_" .. k](); eq(shown(X), "Role", "nav: back " .. k .. " -> Role menu") end
  X.binds.Btn_Back_Role(); eq(shown(X), "Main", "nav: back Role -> Main")
  X.binds.Btn_Menu_Docks(); X.W.hide(); X.W.open(); X.W.show(); eq(shown(X), "Main", "nav: reopen -> Main")
  -- dots: field -> menu entry, ship 2 only counts in multi-select
  local doc = X.doc
  local function dots() X.W.paint(); local o = {}; for _, c in ipairs(keys) do if X.vis["Dot_Menu_" .. c] == 0 then o[#o + 1] = c end end return table.concat(o, ",") end
  real.set(doc, "ship", "2", "dock.wait", 20); eq(dots(), "Docks", "dot: Docks from ship 2")
  real.set(doc, "ship", "1", "gen.autostart_load", false); eq(dots(), "Docks,Auto", "dot: autostart -> Auto")
  real.set(doc, "ship", "1", "fuel.warp.on", true); eq(dots(), "Fuel,Docks,Auto", "dot: fuel")
  real.set(doc, "ship", "2", "combat.atk.km", 40); eq(dots(), "Fuel,Docks,Auto,Role,Atk", "dot: atk.km -> Atk + Role")
  real.set(doc, "ship", "2", "combat.def.r", 20); eq(dots(), "Fuel,Docks,Auto,Role,Atk,Def", "dot: def.r -> Def")
  real.set(doc, "ship", "2", "role.ores", "titanium"); eq(dots(), "Fuel,Docks,Auto,Role,Mine,Atk,Def", "dot: role.ores -> Mine")
  real.set(doc, "ship", "1", "combat.fight", false); eq(dots(), "Fuel,Docks,Auto,Role,Mine,Atk,Def,Esc", "dot: combat.fight -> Esc")
  real.set(doc, "ship", "1", "move.allow_warp", false); real.set(doc, "ship", "1", "combat.haul.spacing", 200); real.set(doc, "ship", "1", "combat.dg_avoid", false); real.set(doc, "ship", "1", "role.clean_kinds", "ores")
  eq(dots(), "Fuel,Move,Docks,Auto,Role,Dg,Mine,Haul,Atk,Def,Clean,Esc", "dot: all entries")
  X.binds.Btn_SsReset(); eq(dots(), "", "dot: reset clears all")
  real.set(doc, "ship", "1", "move.warp_trip_km", 9); eq(dots(), "Move,Role,Atk,Def,Esc", "dot: warp trip -> Move + Atk + Def + Esc + Role")
  X.binds.Btn_SsReset()
  local Y = env({ subOpen = true, shown = true, ships = { { id = 1, name = "A", role = "Mine", sel = true } } })
  Y.W.open(); Y.W.bind(Y.f); Y.W.show(); real.set(Y.doc, "ship", "2", "dock.wait", 20); Y.W.paint(); eq(Y.vis.Dot_Menu_Docks, 1, "dot: unselected ship ignored")
end

-- warp trip km: ONE key, three widget sets (Movement, Attackers, Defenders); typing in an alias writes the same key
do
  local X = env({ subOpen = true, shown = true, ships = { { id = 1, name = "A", role = "Attack", sel = true } } })
  X.W.open(); X.W.show()
  for _, sfx in ipairs({ "", "Atk", "Def" }) do eq(X.texts["Edt_SsMoveWarpTripKm" .. sfx], "5", "warp trip " .. sfx .. ": default painted") end
  eq(X.texts.Txt_SsLblMoveWarpTripKmAtk, "Warp trip km", "warp trip alias label")
  X.UI.read_edit = function(f, nm) if nm == "Edt_SsMoveWarpTripKmDef" then return 12 end end
  eq(X.W.poll(), 1, "warp trip: alias edit counted"); eq(real.get(X.doc, "ship", "1", "move.warp_trip_km"), 12, "warp trip: alias writes the move key")
  for _, sfx in ipairs({ "", "Atk", "Def" }) do eq(X.texts["Edt_SsMoveWarpTripKm" .. sfx], "12", "warp trip " .. sfx .. ": all widgets repaint") end
  eq(X.texts.Chk_SsInhMoveWarpTripKmAtk, false, "warp trip: alias inherit box unchecked after override")
end

-- placement: the keys moved onto role pages are all painted
do
  local X = env({ subOpen = true, shown = true }); X.W.open(); X.W.show()
  for _, nm in ipairs({ "Sel_SsCombatAtkPick", "Sel_SsCombatDefPick", "Edt_SsCombatHaulSpacing", "Edt_SsCombatEscFlee", "Sel_SsCombatFight", "Sel_SsCombatFlee", "Edt_SsCombatRetreatHull", "Sel_SsCombatBigAvoid", "Sel_SsCombatDgAvoid", "Sel_SsCombatDgLevel" }) do
    eq(X.sels[nm] ~= nil or X.texts[nm] ~= nil, true, "placement: " .. nm .. " painted")
  end
end

-- bar / poll
do local X = env(); X.W.bar(1); eq(X.dimmed, true, "bar: dim on with a selection"); eq(type(X.binds.Btn_FlSettings), "function", "bar: bound"); X.W.bar(0); eq(X.dimmed, false, "bar: dim off with none") end
do local X = env(); eq(X.W.poll(), 0, "poll: 0 when find() nil") end

-- openShip (row cog): ready opens only that ship; pending parks, onReady opens it when main is up; off/missing -> hint
do
  local X = env({ subOpen = true, shown = true })
  eq(X.W.openShip(2), true, "openShip: ready -> true"); X.W.show(); eq(X.texts.Txt_SwTitle, "1 ship: B", "openShip: only that ship")
end
do
  local X = env({ subOpen = false, pending = true, shown = true }); local opened
  X.api.subWant = function(id) X.wantId = id end
  eq(X.W.openShip(1), false, "openShip: pending -> false"); eq(X.hints[#X.hints], "Ship settings are loading, they open by themselves", "openShip: pending hint")
  eq(X.wantId, "ship", "openShip: subWant(ship)"); eq(X.W.want.sids[1], "1", "openShip: parked id")
  X.api.subOpen = function() opened = (opened or 0) + 1; return true end
  X.api.mainOpen = function() return true end
  X.api.subReg = function(id, spec) X.spec = spec end
  X.W.reg(); X.spec.onReady()
  eq(opened, 1, "openShip: onReady opens once when main up"); eq(X.W.want, nil, "openShip: onReady clears want")
end
do
  local X = env({ subOpen = false, pending = true }); local opened = 0
  X.W.openShip(1)
  X.api.subOpen = function() opened = opened + 1; return true end
  X.api.mainOpen = function() return false end
  X.api.subReg = function(id, spec) X.spec = spec end
  X.W.reg(); X.spec.onReady()
  eq(opened, 0, "openShip: main closed -> nothing opens"); eq(X.W.want, nil, "openShip: main closed clears want")
end
do local X = env({ subOpen = false, pending = false }); eq(X.W.openShip(1), false, "openShip: off -> false"); eq(X.hints[#X.hints], "Ship settings unavailable", "openShip: off hint"); eq(X.W.want, nil, "openShip: off no want") end
do local X = env({ subOpen = false, pending = false }); eq(X.W.openShip("99"), false, "openShip: missing id -> false"); eq(X.hints[#X.hints], "Ship settings unavailable", "openShip: missing hint") end

print(fails == 0 and ("LUA PASS " .. n) or ("LUA FAIL " .. fails))
os.exit(fails == 0 and 0 or 1)
'''


BODY2 = r'''
local SRC, TMP = "@SRC@", "@TMP@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") else print("ok " .. name) end end
local function slurp(p) local f = io.open(p, "rb"); if not f then return "" end local d = f:read("*a"); f:close(); return d end
FText = function(s) return { ToString = function() return s end } end

local SC = dofile(SRC .. "shipcfg.lua")
local US = dofile(SRC .. "uc_store.lua")   -- per-ship settings live in userConfig.json section "ships"
local USER = TMP .. "/userConfig.json"
US.init(USER, { wait_import = false })
local C = dofile(SRC .. "ui_core.lua")
local TREE = {}
local function mk(name)
  local w = { name = name, vis = nil, text = nil, checked = false, etext = "", focus = false }
  function w:IsValid() return true end
  function w:SetIsChecked(v) self.checked = v end
  function w:IsChecked() return self.checked end
  function w:SetText(t) self.etext = t.ToString() end
  function w:GetText() return FText(self.etext) end
  function w:HasKeyboardFocus() return self.focus end
  function w:SetWidthOverride(v) self.wd = v end
  function w:SetMinDesiredWidth(v) self.mn = v end
  function w:SetMaxDesiredWidth(v) self.mx = v end
  function w:SetHeightOverride(v) self.ht = v end
  return w
end
local api = {
  ok = function(o) return type(o) == "table" end, reading = function() return true end, holdReads = function() end,
  setText = function(o, s) if type(o) == "table" then o.text = tostring(s) end end,
  setVis = function(o, v) if type(o) == "table" then o.vis = v end end,
  onClick = function(b, fn) b.click = fn end, guard = function(_, fn) return fn end, modalOff = function() return true end,
  subAvail = function() return true end, subOpen = function() return true end, subShown = function() return true end, subFind = function() return function(nm) return TREE[nm] end end, subClose = function() end,
}
local ICON = { calls = {}, mode = "ok" }
api.itemIconOn = function(img, key) ICON.calls[img.name] = key; if ICON.mode == "ok" then return true end return false, ICON.mode end
C.init(api)
local UI = setmetatable({ sub_find = function(f) return f end, index = function() return function(nm) return TREE[nm] end end, SC = SC }, { __index = C })

local ORES = {}
for _, i in ipairs({ "titanium", "nickel", "cobalt", "iridium", "waterice", "silica", "graphite", "lonsdaleite", "strangematter" }) do ORES[#ORES + 1] = { id = i, text = i, item = "ITEM_" .. i } end
local M0 = dofile(SRC .. "shipset_model.lua")(SC, { ores = ORES })
local names = M0.all_names()
for _, nm in ipairs(names) do TREE[nm] = mk(nm) end
for _, nm in ipairs({ "Btn_SwClose", "Btn_SwOutside", "Btn_SsReset", "Btn_SsCopyGroup", "Btn_SsResetGroup", "Txt_SwTitle", "Txt_SwMsg", "Txt_SsReset", "Row_SsRoleGroup", "Row_SsRoleBtns", "Txt_SsLblRoleGroup", "Sel_SsRoleGroup", "Txt_SelSsRoleGroup", "Sz_SwW", "Sz_SwSb", "Btn_Menu_Fuel", "Btn_Back_Fuel", "Btn_Menu_Role", "Btn_Back_Role", "Btn_Menu_Atk", "Btn_Back_Atk" }) do TREE[nm] = mk(nm) end

for _, sfx in ipairs({ "Atk", "Def", "Esc" }) do for _, pf in ipairs({ "Row_Ss", "Txt_SsLbl", "Edt_Ss", "Txt_SsRng", "Chk_SsInh", "Txt_SsInhLbl" }) do TREE[pf .. "MoveWarpTripKm" .. sfx] = mk(pf .. "MoveWarpTripKm" .. sfx) end end
for _, sfx in ipairs({ "Mine", "Haul", "Atk", "Def", "Clean", "Esc" }) do for _, k in ipairs({ "CombatDgAvoid", "CombatDgLevel" }) do for _, pf in ipairs({ "Row_Ss", "Txt_SsLbl", "Sel_Ss", "Txt_SelSs" }) do TREE[pf .. k .. sfx] = mk(pf .. k .. sfx) end end end
for _, nm in ipairs({ "Img_SsIconFuelH2On", "Img_SsIconFuelWarpOn", "Img_SsIconFuelD2On" }) do TREE[nm] = mk(nm) end
local SEL, hints = {}, {}
local ships = {
  { id = 11, name = "Alpha", role = "Mine" }, { id = 22, name = "Bravo", role = "Escort" }, { id = 33, name = "Gamma", role = "Mine" },
}
local function setsel(...) SEL = {}; for _, i in ipairs({ ... }) do SEL[i] = true end end
local GS = {}
local GK, calls, ESCSEL, RMSG = { [22] = "T9" }, {}, 5, nil
local GROUPS = { { target = "T7" }, { target = "T9" } }
local ROPTS = { { id = "Escort", text = "Escort" }, { id = "Mine", text = "Miner" } }
local X = { UI = UI, api = api, SRC = SRC, dim = function(o, on) o.dimOn = on end,
  selShips = function() local o = {}; for _, s in ipairs(ships) do o[#o + 1] = { id = s.id, name = s.name, role = s.role, sel = SEL[s.id] == true } end return o end,
  ctxOf = function(id) local r; for _, s in ipairs(ships) do if tostring(s.id) == tostring(id) then r = s.role end end
    return { sid = tostring(id), group = GK[tonumber(id)], role = M0.ROLEKEY[r] or "", gsets = GS } end,
  fuelItems = { Hydrogen = "ITEM_H", Warp = "ITEM_W", Deuterium = "ITEM_D" },
  opts = { ores = ORES, pick = { { id = "closest", text = "Near" }, { id = "farthest", text = "Farthest first" } } },
  hint = function(m) hints[#hints + 1] = m end,
  roleOpts = function() return ROPTS end, rname = function(r) return r end,
  applyRole = function(ids, role) calls[#calls + 1] = { id = ids[1], role = role, sel = ESCSEL }; local gi = ESCSEL and GROUPS[ESCSEL]
    if role == "Escort" and gi then GK[tonumber(ids[1])] = gi.target elseif role ~= "Escort" then GK[tonumber(ids[1])] = nil end
    for _, s in ipairs(ships) do if s.id == tonumber(ids[1]) then s.role = role end end
    RMSG = "Role " .. role .. " sent"; return true end,
  msg = function() return RMSG end,
  groups = function() local o = {}; for i, g in ipairs(GROUPS) do o[i] = { i = i, target = g.target, text = "Group " .. i } end return o end,
  withEscSel = function(i, fn) local old = ESCSEL; ESCSEL = i; local r = fn(); ESCSEL = old; return r end }
local W = dofile(SRC .. "ship_win.lua")(X)
local function T(nm) return TREE[nm] end
local function click(nm) T(nm).click() end
local function fileDoc() return (SC.read()) end
local function put(d) assert(SC.write(d)) end
local bound = false
local function openw() assert(W.open()); if not bound then W.bind(W.find()); bound = true end W.show() end   -- the loader binds once at creation

-- ship 11 (miner), role + group layers seeded
local d = SC.empty(); SC.set(d, "role", "mine", "fuel.h2.on", false); SC.set(d, "group", "T9", "fuel.h2.on", false); put(d)
setsel(11); openw()
eq(T("Txt_SwTitle").text, "1 ship: Alpha", "title")
eq(T("Txt_SelSsFuelH2On").text, "Inherit: Off", "inherit text from role layer")
eq(T("Txt_SelSsFuelWarpOn").text, "Inherit: On", "inherit text from default")
click("Sel_SsFuelWarpOn"); eq(T("Txt_SelSsFuelWarpOn").text, "On", "cycle -> On")
eq(SC.get(fileDoc(), "ship", 11, "fuel.warp.on"), true, "bool true written")
click("Sel_SsFuelWarpOn"); eq(SC.get(fileDoc(), "ship", 11, "fuel.warp.on"), false, "bool false written"); eq(T("Txt_SelSsFuelWarpOn").text, "Off", "Off text")
click("Sel_SsFuelWarpOn"); eq(SC.get(fileDoc(), "ship", 11, "fuel.warp.on"), nil, "inherit removes key")
eq(T("Txt_SelSsFuelWarpOn").text, "Inherit: On", "back to inherit text")

-- fuel icons: itemIconOn(image, item key), ok -> shown (4); failure/pending -> Collapsed (1), never an error
eq(ICON.calls.Img_SsIconFuelH2On, "ITEM_H", "icon: hydrogen key"); eq(ICON.calls.Img_SsIconFuelWarpOn, "ITEM_W", "icon: warp key"); eq(ICON.calls.Img_SsIconFuelD2On, "ITEM_D", "icon: deuterium key")
eq(T("Img_SsIconFuelH2On").vis, 4, "icon: shown on success")
eq(ICON.calls.Img_SsOreIcon_cobalt, "ITEM_cobalt", "icon: ore item key"); eq(T("Img_SsOreIcon_cobalt").vis, 4, "icon: ore shown on success")
ICON.mode = "nope"; W.paint(); eq(T("Img_SsIconFuelH2On").vis, 1, "icon: failure -> collapsed"); eq(T("Img_SsIconFuelD2On").vis, 1, "icon: failure -> collapsed (all)")
ICON.mode = "pending"; W.paint(); eq(T("Img_SsIconFuelWarpOn").vis, 1, "icon: pending -> collapsed, retried by poll")
ICON.mode = "ok"; W.poll(); eq(T("Img_SsIconFuelWarpOn").vis, 4, "icon: poll repaint retries -> shown")

click("Sel_SsFuelThruster"); eq(SC.get(fileDoc(), "ship", 11, "fuel.thruster"), "best", "enum written")
click("Sel_SsFuelThruster"); click("Sel_SsFuelThruster"); click("Sel_SsFuelThruster"); eq(SC.get(fileDoc(), "ship", 11, "fuel.thruster"), nil, "enum cycles back to inherit")

eq(T("Edt_SsFuelH2Below").etext, "50", "number shows default"); eq(T("Chk_SsInhFuelH2Below").checked, true, "inherit checked")
T("Edt_SsFuelH2Below").etext = "7000"; W.poll()
eq(SC.get(fileDoc(), "ship", 11, "fuel.h2.below"), 5000, "typed 7000 stored as 5000")
eq(T("Edt_SsFuelH2Below").etext, "5000", "repaint shows clamped value"); eq(T("Chk_SsInhFuelH2Below").checked, false, "inherit unchecked after typing")
T("Edt_SsFuelH2Below").etext = "12"; T("Edt_SsFuelH2Below").focus = true; W.poll()
eq(SC.get(fileDoc(), "ship", 11, "fuel.h2.below"), 5000, "focused box not committed"); eq(T("Edt_SsFuelH2Below").etext, "12", "focused box not repainted")
T("Edt_SsFuelH2Below").focus = false; W.poll(); eq(SC.get(fileDoc(), "ship", 11, "fuel.h2.below"), 12, "committed once focus leaves")
T("Chk_SsInhFuelH2Below").checked = true; W.poll(); eq(SC.get(fileDoc(), "ship", 11, "fuel.h2.below"), nil, "inherit check removes key")
eq(T("Edt_SsFuelH2Below").etext, "50", "repaint shows resolved value")
T("Chk_SsInhFuelH2Below").checked = false; W.poll(); eq(SC.get(fileDoc(), "ship", 11, "fuel.h2.below"), 50, "uncheck inherit stores the shown value")

-- late widget: missing on the first paint, found by the next poll
T("Edt_SsFuelD2Upto").etext = "zz"
local late = TREE.Edt_SsFuelD2Upto; TREE.Edt_SsFuelD2Upto = nil
W.show(); eq(late.etext, "zz", "late widget untouched while missing")
TREE.Edt_SsFuelD2Upto = late; W.poll(); eq(late.etext, "300", "late widget painted by the next poll")

-- miner: no group tools
eq(T("Row_SsRoleGroup").vis, 1, "miner: group row collapsed"); eq(T("Row_SsRoleBtns").vis, 1, "miner: group buttons collapsed")

-- reset
do local dd = fileDoc(); SC.set(dd, "ship", "11", "dock.wait", 20); put(dd) end
click("Btn_SsReset"); eq(fileDoc().ship["11"], nil, "reset clears the ship layer"); eq(T("Txt_SwMsg").text, "Overrides cleared", "reset message")
eq(SC.get(fileDoc(), "role", "mine", "fuel.h2.on"), false, "reset keeps role layer")

-- escort ship 22 in group T9: group layer shows through
W.hide(); setsel(22); openw()
eq(T("Txt_SwTitle").text, "1 ship: Bravo", "escort title"); eq(T("Txt_SelSsFuelH2On").text, "Inherit: Off", "group layer through escort")

-- Role / group tools
local function wired() local d = fileDoc(); for _, l in ipairs({ "global", "role", "group", "ship" }) do for _, lay in pairs(d[l]) do for k in pairs(lay) do if not M0.BYKEY[k] then return k end end end end return nil end
local d2 = SC.empty(); SC.set(d2, "ship", "22", "dock.wait", 20); SC.set(d2, "ship", "22", "fuel.thruster", "h2"); put(d2)
W.show()
eq(T("Row_SsRoleGroup").vis, 0, "escort in group: group row"); eq(T("Row_SsRoleBtns").vis, 0, "escort in group: buttons")
eq(T("Txt_SelSsRoleGroup").text, "Group 2", "group shown")
click("Btn_SsCopyGroup"); eq(SC.get(fileDoc(), "group", "T9", "dock.wait"), 20, "copy: group layer keyed by target"); eq(SC.get(fileDoc(), "group", "T9", "fuel.thruster"), "h2", "copy: enum")
eq(T("Txt_SwMsg").text, "Copied 2 settings to the group", "copy message"); eq(SC.get(fileDoc(), "ship", "22", "dock.wait"), 20, "copy keeps ship layer")
click("Btn_SsResetGroup"); eq(fileDoc().ship["22"], nil, "reset to group clears ship layer"); eq(T("Txt_SwMsg").text, "This ship now follows its group", "reset-group message")
eq(SC.get(fileDoc(), "group", "T9", "dock.wait"), 20, "reset-group keeps group layer")
click("Btn_SsCopyGroup"); eq(T("Txt_SwMsg").text, "No overrides to copy", "copy nothing message")
calls = {}; click("Sel_SsRoleGroup")
eq(#calls, 1, "group set: one applyRole"); eq(calls[1].role, "Escort", "group set: Escort"); eq(calls[1].sel, 1, "group set: escSel during call"); eq(ESCSEL, 5, "group set: escSel restored")
eq(GK[22], "T7", "group set: ship joined"); eq(T("Txt_SelSsRoleGroup").text, "Group 1", "group shown after join"); eq(T("Txt_SwMsg").text, "Role Escort sent", "group set message")
eq(T("Row_SsRoleGroup").vis, 0, "role change UI gone: group row still follows the escort ship")
eq(wired(), nil, "no key outside the wired table written")
W.hide()

-- per-ship combat rows inherit the group tab values; fight off pins the group's real flee
GS = { A = { km = 50, fight = 1, flee = 40, pick = "closest" } }
put(SC.empty()); setsel(11); openw()
eq(T("Edt_SsCombatAtkKm").etext, "50", "group km shown as resolved"); eq(T("Chk_SsInhCombatAtkKm").checked, true, "group km: inherit checked")
eq(T("Txt_SelSsCombatAtkPick").text, "Inherit: Near", "enum inherit shows group option")
eq(T("Txt_SelSsCombatAtkFight").text, "Inherit: On", "group fight on shown")
eq(SC.get(fileDoc(), "ship", 11, "combat.atk.flee"), nil, "flee not set yet")
click("Sel_SsCombatAtkFight"); eq(SC.get(fileDoc(), "ship", 11, "combat.atk.fight"), true, "fight on written")
click("Sel_SsCombatAtkFight"); eq(SC.get(fileDoc(), "ship", 11, "combat.atk.fight"), false, "fight off written")
eq(SC.get(fileDoc(), "ship", 11, "combat.atk.flee"), 40, "fight off pins the group flee while flee inherits")
do local dd = fileDoc(); SC.set(dd, "ship", "11", "combat.atk.flee", 10); SC.set(dd, "ship", "11", "combat.atk.fight", nil); put(dd) end
click("Sel_SsCombatAtkFight"); click("Sel_SsCombatAtkFight")
eq(SC.get(fileDoc(), "ship", 11, "combat.atk.flee"), 10, "own flee kept")
W.hide(); GS = {}

-- failed write: message, file unchanged, repaint from file
setsel(11); openw()
US.init(TMP .. "/nodir/userConfig.json", { wait_import = false }); hints = {}
click("Sel_SsMoveAllowWarp")
eq(hints[1], "Could not write userConfig.json", "write failure message"); eq(T("Txt_SelSsMoveAllowWarp").text, "Inherit: On", "write failure: repaint from file")
US.init(USER, { wait_import = false }); W.hide()

-- page size: menu hubs compact (380 x 420), field pages fixed wide (900 x 640)
setsel(11); openw()
eq(T("Sz_SwW").wd, 380, "size: hub compact width"); eq(T("Sz_SwSb").ht, 420, "size: hub compact height")
T("Btn_Menu_Fuel").click(); eq(T("Sz_SwW").wd, 900, "size: field page wide"); eq(T("Sz_SwSb").ht, 640, "size: field page height")
T("Btn_Back_Fuel").click(); eq(T("Sz_SwW").wd, 380, "size: back to hub compact")
T("Btn_Menu_Role").click(); eq(T("Sz_SwW").wd, 380, "size: Role sub-menu compact"); eq(T("Sz_SwSb").ht, 420, "size: Role sub-menu compact height")
T("Btn_Menu_Atk").click(); eq(T("Sz_SwW").wd, 900, "size: role field page wide"); eq(T("Sz_SwSb").ht, 640, "size: role field page height")
T("Btn_Back_Atk").click(); eq(T("Sz_SwW").wd, 380, "size: back to Role menu compact"); T("Btn_Back_Role").click(); eq(T("Sz_SwW").wd, 380, "size: back to hub compact")
W.hide()

print(fails == 0 and ("LUA PASS " .. n) or ("LUA FAIL " .. fails))
os.exit(fails == 0 and 0 or 1)
'''


def main():
    lua = find_lua()
    if not lua:
        print("FAIL lua.exe not found")
        return 1
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(BODY.replace("@SRC@", SRC.replace("\\", "/") + "/"))
        p = subprocess.run([lua, drv], capture_output=True, text=True)
        drv2 = os.path.join(td, "drv2.lua")   # ported single-ship modal behaviour (real ui_core, fake widgets)
        with open(drv2, "w", encoding="utf-8") as fh:
            fh.write(BODY2.replace("@SRC@", SRC.replace("\\", "/") + "/").replace("@TMP@", td.replace("\\", "/")))
        p2 = subprocess.run([lua, drv2], capture_output=True, text=True)
    p = type("R", (), {"stdout": p.stdout + p2.stdout, "stderr": p.stderr + p2.stderr, "returncode": p.returncode or p2.returncode})
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    fails = len([l for l in out if l.startswith("FAIL")])
    oks = len([l for l in out if l.startswith("ok")])
    if p.returncode != 0:
        fails += 1
    manifest_checks()
    fails += len(FAILS)
    oks += len(OKS)
    print("test_fleet_shipwin: %d ok, %d FAIL" % (oks, fails))
    if fails:
        print("FAIL test_fleet_shipwin (%d failed)" % fails)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
