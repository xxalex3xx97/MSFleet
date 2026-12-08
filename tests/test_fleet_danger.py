"""Sector danger config checks: danger_cfg.lua parse/serialize/read/write, rows sort + bad-row skip, fleet.sector_danger wiring.
Run: python -I tests\\test_fleet_danger.py"""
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
local C = dofile(SRC .. "danger_cfg.lua")
local tmp = os.getenv("DANGER_TMP")

-- defaults
local d = C.parse(nil)
eq(d.level, 2, "nil -> level 2"); eq(d.miner, 1, "nil -> miner 1"); eq(d.escort, 1, "nil -> escort 1")
eq(C.parse("").haul, 1, "empty -> defaults")
eq(C.DEF.level, 2, "DEF not mutated by parse")
d.level = 3; eq(C.DEF.level, 2, "parse returns a copy")

-- bad values
eq(C.parse("level=abc").level, 2, "bad level -> 2")
eq(C.parse("level=0").level, 1, "level 0 clamps to 1")
eq(C.parse("level=9").level, 3, "level 9 clamps to 3")
eq(C.parse("miner=7").miner, 1, "bad flag -> 1")
eq(C.parse("miner=0").miner, 0, "flag 0 -> 0")
eq(C.parse("haul=0\nfoo=5\nbogus").haul, 0, "unknown keys ignored, good key kept")
eq(C.parse("  clean = 0  \r\n").clean, 0, "spaces and CRLF tolerated")

-- round trip
local t = { level = 3, miner = 0, haul = 1, clean = 0, escort = 1 }
local s = C.serialize(t)
eq(s, "level=3\nminer=0\nhaul=1\nclean=0\nescort=1\n", "serialize order")
local back = C.parse(s)
eq(back.level, 3, "round trip level"); eq(back.miner, 0, "round trip miner"); eq(back.clean, 0, "round trip clean")

-- store read/write (userConfig.json section danger, current save = world _default)
local US = dofile(SRC .. "uc_store.lua")
US.init(tmp .. "/userConfig.json", { wait_import = false })
local function slurp(f) local h = io.open(f, "rb"); if not h then return nil end local d = h:read("a"); h:close(); return d end
eq(C.read().level, 2, "empty store -> defaults")
eq(C.write(C.DEF), true, "writing the defaults changes nothing")
eq(slurp(tmp .. "/userConfig.json"), nil, "unchanged values write no file")
eq(C.write({ level = 1, miner = 0, haul = 1, clean = 1, escort = 0 }), true, "write ok")
local r = C.read()
eq(r.level, 1, "read back level"); eq(r.miner, 0, "read back miner"); eq(r.escort, 0, "read back escort")
local f = slurp(tmp .. "/userConfig.json")
eq(f ~= nil and f:find('"_default"', 1, true) ~= nil and f:find('"miner": "0"', 1, true) ~= nil, true, "toggle OFF stored in the current save's override (engine re-reads it)")
eq(slurp(tmp .. "/FleetDanger.txt"), nil, "no legacy FleetDanger.txt written")
US.init(tmp .. "/no_such_dir/userConfig.json", { wait_import = false })
eq(C.write({ level = 1, miner = 0, haul = 1, clean = 1, escort = 0 }), false, "write failure -> false")
US.init(tmp .. "/other.json", { wait_import = true })
eq(C.write({ level = 1, miner = 0, haul = 1, clean = 1, escort = 0 }), false, "store not imported/ready -> write false (UI shows Could not write)")

-- levels + colours
eq(#C.levels, 3, "three selector levels"); eq(C.levels[2].id, 2, "level ids")
eq(C.COLOR[3], "red", "high colour"); eq(C.COLOR[-1], "grey", "unknown grey")

-- rows: real engine format (text level), High first, unscanned ('?') last with unknown set
local rows = C.rows({
  { "1903", "X", "0", "None", "0" },
  { "5", "Y", "-1", "?", "-1" },
  { "2225", "Icy Asteroid Field", "180", "High", "0" },
})
eq(#rows, 3, "real-format rows all kept")
eq(rows[1].name, "Icy Asteroid Field", "High sorted first")
eq(rows[1].level, 3, "High -> 3"); eq(rows[1].count, 180, "count parsed")
eq(rows[2].level, 0, "None -> 0")
eq(rows[3].name, "Y", "unscanned last")
eq(rows[3].unknown, true, "unknown flag set")
eq(rows[3].count, -1, "unknown count kept as -1")

-- numeric level still accepted; bad rows skipped; sort level desc, count desc, name asc
local rows2 = C.rows({
  { "10", "Beta", "5", "2", "30" },
  { "11", "Alpha", "5", "2", "10" },
  { "12", "Gamma", "20", "1", "5" },
  { "13", "Delta", "3", "3", "0" },
  { "14", "Zed", "x", "2", "1" },
  { "", "NoId", "1", "1", "1" },
  { "15", "Short", "1", "1" },
  { "16", "Neg", "-1", "1", "1" },
  { "17", "BadLvl", "1", "9", "1" },
  { "18", "Zu", "-1", "-1", "0" },
  { "19", "Au", "-1", "-1", "0" },
  { "20", "NoAge", "-1", "-1" },
  { "21", "Bogus", "1", "Huge", "1" },
})
eq(#rows2, 6, "bad rows skipped, unknown kept")
eq(rows2[1].name, "Delta", "level 3 first")
eq(rows2[2].name, "Alpha", "tie count: name asc")
eq(rows2[3].name, "Beta", "tie count second")
eq(rows2[4].name, "Gamma", "level 1 last")
eq(rows2[5].name, "Au", "unknown after known, name asc")
eq(rows2[6].name, "Zu", "unknown last")
eq(rows2[2].age, 10, "age parsed"); eq(rows2[1].count, 3, "count parsed")
eq(#C.rows(nil), 0, "nil rows -> empty")

-- fleet.sector_danger wiring (stubs file is only checked as text here)
local f = io.open(SRC .. "fleet_stubs.lua", "rb"); local src = f:read("*a"); f:close()
eq(src:find("function fleet.sector_danger()", 1, true) ~= nil, true, "stubs define fleet.sector_danger")
eq(src:find('"SectorDanger.txt"', 1, true) ~= nil, true, "stubs read SectorDanger.txt")
-- per-ship override line (S4b): count / clear per role page, ship layer of combat.dg_avoid only
US.init(tmp .. "/own.json", { wait_import = false })
local SC = dofile(SRC .. "shipcfg.lua")
local od = SC.empty()
for _, id in ipairs({ "1", "2", "6" }) do SC.set(od, "ship", id, "combat.dg_avoid", id == "1") end   -- Haul x3
SC.set(od, "ship", "1", "fuel.x", 5)                                                                 -- other key must survive
SC.set(od, "ship", "3", "combat.dg_avoid", true)                                                     -- Clean x1
SC.set(od, "ship", "4", "fuel.x", 7)                                                                 -- no dg_avoid: never counted
SC.set(od, "ship", "5", "combat.dg_avoid", false)                                                    -- no role entry = Miner
SC.set(od, "global", nil, "combat.dg_avoid", false); SC.set(od, "group", "g", "combat.dg_avoid", true); SC.set(od, "role", "Haul", "combat.dg_avoid", true)
eq(SC.write(od), true, "seed ships doc")
local roles = { ["1"] = "Haul", ["2"] = "Haul", ["6"] = "Haul", ["3"] = "Clean", ["4"] = "Haul" }
eq(#C.own_ids("Haul", roles), 3, "Haul page: 3 ships")
eq(#C.own_ids("Clean", roles), 1, "Clean page: 1 ship")
eq(#C.own_ids("Escort", roles), 0, "Escort page: 0 ships")
eq(#C.own_ids("Miner", roles), 1, "Miner page: ship without role entry")
eq(#C.own_ids("Haul", nil), 0, "roles unavailable: Haul count 0 (ships count on Miner only)")
eq(C.own_text(1), "1 ship has its own setting", "text singular")
eq(C.own_text(3), "3 ships have their own setting", "text plural")
local before = slurp(tmp .. "/own.json")
C.own_ids("Haul", roles); eq(slurp(tmp .. "/own.json"), before, "counting writes nothing")
-- UI: line + Clear hidden at 0, shown at N, clear only on press
local S0 = { painted = {} }
local vis, txt, clicks, repaints = {}, {}, {}, 0
local UIs = { check_field = function() end, sel_field = function() end, text = function(o, s) txt[o] = s end,
  bind_button = function(find, name, fn) if find(name) ~= nil then clicks[name] = fn end end }
local DU = dofile(SRC .. "danger_ui.lua")({ UI = UIs, SRC = SRC, getS = function() return S0 end, M = { repaint = function() repaints = repaints + 1 end },
  roles = function() return roles end, setVis = function(o, v) vis[o] = v end })
local function find(nm) if nm:find("DgOwn", 1, true) and nm:find("Escort", 1, true) then return nil end return nm end   -- Escort: old WBP without the new widgets
DU.paint(find, "Haul")
eq(vis["Txt_DgOwn_Haul"], 0, "Haul line visible"); eq(vis["Btn_DgOwnClear_Haul"], 0, "Haul Clear visible")
eq(txt["Txt_DgOwn_Haul"], "3 ships have their own setting", "Haul line text")
eq(#C.own_ids("Haul", roles), 3, "painting does not clear")
DU.paint(find, "Escort")
eq(vis["Txt_DgOwn_Escort"], nil, "old WBP: absent widgets skipped, no error")
local real = US.get().set_section
US.get().set_section = function() return false end
clicks["Btn_DgOwnClear_Haul"]()
eq(S0.msg, "Could not write userConfig.json", "write failure shows the existing hint"); eq(S0.hint, true, "hint flag")
eq(#C.own_ids("Haul", roles), 3, "failed write keeps the overrides")
US.get().set_section = real
clicks["Btn_DgOwnClear_Haul"]()
eq(#C.own_ids("Haul", roles), 0, "Clear press removes the Haul ships' overrides")
eq(#C.own_ids("Clean", roles), 1, "other role untouched")
local od2 = SC.read()
eq(SC.get(od2, "ship", "1", "fuel.x"), 5, "other keys of the ship kept")
eq(SC.get(od2, "ship", "4", "fuel.x"), 7, "unrelated ship kept")
eq(SC.get(od2, "global", nil, "combat.dg_avoid"), false, "global layer untouched")
eq(SC.get(od2, "group", "g", "combat.dg_avoid"), true, "group layer untouched")
eq(SC.get(od2, "role", "Haul", "combat.dg_avoid"), true, "role layer untouched")
eq(SC.get(od2, "ship", "5", "combat.dg_avoid"), false, "Miner ship value untouched by Haul clear")
local of = slurp(tmp .. "/own.json")
eq(of ~= nil and of:find('"_default"', 1, true) ~= nil, true, "clear written to the current save's (world) override")
eq(C.read().miner, 1, "danger flags readers unchanged")
DU.paint(find, "Haul")
eq(vis["Btn_DgOwnClear_Haul"], 1, "line + Clear hidden after clear (N==0)")
local sw = io.open(SRC .. "ship_win.lua", "rb"); local swsrc = sw:read("*a"); sw:close()
eq(swsrc:find('f.label .. " (own setting)"', 1, true) ~= nil and swsrc:find('f.key == "combat.dg_avoid"', 1, true) ~= nil, true, "ship window marks combat.dg_avoid label '(own setting)'")
-- poll: unticked box reaches the store; unreadable box logs once per role
UIs.read_check = function(f, nm) return false end
eq(DU.poll(find, "Miner"), 1, "poll: box OFF -> 1 change"); eq(C.read().miner, 0, "poll: store miner == 0")
eq(DU.poll(find, "Miner"), 0, "poll: second read no change")
local logs, rp = {}, print
print = function(m) logs[#logs + 1] = m end
UIs.read_check = function() return nil end
local DU2 = dofile(SRC .. "danger_ui.lua")({ UI = UIs, SRC = SRC, getS = function() return S0 end, M = { repaint = function() end }, reading = function() return true end })
DU2.poll(find, "Miner"); DU2.poll(find, "Miner"); DU2.poll(find, "Haul")
print = rp
local unr = {}
for _, m in ipairs(logs) do if m:find("danger check unreadable", 1, true) then unr[#unr + 1] = m end end
eq(#unr, 2, "unreadable: one log line per role"); eq((unr[1] or ""):find("danger check unreadable Miner", 1, true) ~= nil, true, "unreadable log text")
-- poll diagnostics: tuple line only on change, starved once after 5 s, flip line on write
local nowt, rdg = 0, false
local DU3 = dofile(SRC .. "danger_ui.lua")({ UI = UIs, SRC = SRC, getS = function() return S0 end, M = { repaint = function() end }, reading = function() return rdg end, clock = function() return nowt end })
local function cnt(pat) local k = 0; for _, m in ipairs(logs) do if m:find(pat, 1, true) then k = k + 1 end end return k end
logs = {}; print = function(m) logs[#logs + 1] = m end
UIs.read_check = function() return nil end
DU3.poll(find, "Haul"); nowt = 3; DU3.poll(find, "Haul")
eq(cnt("danger poll starved"), 0, "starved: not before 5 s"); eq(cnt("] poll Haul"), 1, "poll line: unchanged tuple not repeated")
nowt = 6; DU3.poll(find, "Haul"); nowt = 7; DU3.poll(find, "Haul")
eq(cnt("danger poll starved Haul"), 1, "starved: logged once after 5 s")
rdg = true; UIs.read_check = function() return false end; nowt = 8
eq(DU3.poll(find, "Haul"), 1, "poll: reading + box OFF -> 1 change")
eq(cnt("danger flip Haul 1->0 write=true"), 1, "flip line logged"); eq(C.read().haul, 0, "flip: store haul == 0")
print = rp
-- ui_core walk: breadth-first, wanted widget at depth 1 beside a huge first subtree is still found
local function node(name, kids) return { name = name, kids = kids or {} } end
local big = node("Big", {})
local function fill(nd, cnt, d) for i = 1, cnt do local c = node("n" .. d .. "_" .. i); nd.kids[i] = c end end
fill(big, 300, 1); for _, c in ipairs(big.kids) do fill(c, 100, 2) end   -- 30301 nodes under Big
local root = node("Root", { big, node("Chk_DgAvoid_Miner") })
local mk = function(nd) return setmetatable({}, { __index = function(_, k)
  if k == "GetFName" then return function() return { ToString = function() return nd.name end } end end
  if k == "GetChildrenCount" then return function() return #nd.kids end end
  if k == "GetChildAt" then return function(_, i) return nd.kids[i + 1] and nd.wrap(nd.kids[i + 1]) end end end }) end
local cache = {}
local function wrap(nd) if not cache[nd] then nd.wrap = wrap; cache[nd] = mk(nd) end return cache[nd] end
local UC2 = dofile(SRC .. "ui_core.lua")
UC2.init({ w = function() return wrap(root) end, ok = function(o) return o ~= nil end, reading = function() return true end })
local lg = {}
print = function(m) lg[#lg + 1] = m end
local fnd = UC2.index("Page", { "Chk_DgAvoid_Miner" })
print = rp
eq(fnd("Chk_DgAvoid_Miner") ~= nil, true, "walk: wanted widget beside a 30k subtree is found"); eq(#lg, 0, "walk: found early, no cap line")
UC2.reset()
print = function(m) lg[#lg + 1] = m end
UC2.index("Page", { "Nope" })
print = rp
eq(#lg, 1, "walk: cap hit logs one line"); eq((lg[1] or ""):find("CAP HIT) missing Nope", 1, true) ~= nil, true, "walk: cap line names the missing widget")
print("info danger checks " .. n .. ", failed " .. fails)
'''


def main():
    lua = find_lua()
    if not lua:
        print("FAIL lua.exe not found")
        return 1
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        body = BODY.replace("@SRC@", SCR.replace("\\", "/") + "/").replace('os.getenv("DANGER_TMP")', '"%s"' % td.replace("\\", "/"))
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(body)
        p = subprocess.run([lua, drv], capture_output=True, text=True)
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    bad = [l for l in out if l.startswith("FAIL")]
    if p.returncode != 0 or bad:
        print("FAIL test_fleet_danger (lua rc %d, %d failed)" % (p.returncode, len(bad)))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
