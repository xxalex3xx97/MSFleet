"""General-tab fuel boxes (Chk_RlMFuelHydrogenOn / FuelWarpOn / FuelDeuteriumOn): paint from the ini, a click writes fuel_*_on via
MC.save_general, the paint retry (7ec1c57) reaches a late widget, and no click is silently dropped.
Runs the real ui_core.lua, mine_cfg.lua and paintMine/fieldPage/mineFlush/pollMine extracted from fleet_ui.lua, with a widget stub.
Hermetic: the pristine ini is a fixture written to a temp dir (FALLBACK values); the live FleetSettings.ini is never read or written.
Run: python -I tests\\test_fleet_fuelbox.py"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SC = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")
FALLBACK = "fuel_hydrogen_on=1\r\nfuel_warp_on=1\r\nfuel_deuterium_on=0\r\n"   # pristine fixture; matches BOXES pristine values


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


def extract(src, head):
    """text of 'local function <head>(' up to the first column-0 'end' (the function's own end)"""
    i = src.index("\nlocal function %s(" % head) + 1
    j = src.index("\nend\n", i) + len("\nend\n")
    return src[i:j]


DRIVER = r'''
local SC, INI, PRISTINE, FUNCS = arg[1], arg[2], arg[3], arg[4]
local fails, n = 0, 0
local function eq(a, b, name)
  n = n + 1
  if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]")
  else print("ok " .. name) end
end
MC = dofile(SC .. "mine_cfg.lua")
US = dofile(SC .. "uc_store.lua")   -- settings live in userConfig.json (INI arg = its path)
US.init(INI, { wait_import = false })
UI =dofile(SC .. "ui_core.lua")
HELD = false   -- true = the 0.6 s read hold after a tab change (fleet_win.lua holdReads)
api = { ok = function(o) return type(o) == "table" and o.ok == true end, reading = function() return not HELD end,
        holdReads = function() end, itemIconOn = function() return true end }
UI.init(api)
UI.DGU = { paint = function() end, poll = function() return 0 end }
UI.sel_field = function() end
UI.text = function() end
K = { MF = {}, mineLines = function() return MC.read() end, poolReal = function() return {} end, mineDrop = function() end }
for _, f in ipairs(MC.FIELDS) do K.MF[f.w] = f end
M = { repaint = function() end, mineDocks = function() return {} end }
step = function() end
SEL = {}
DOCKTAGS = {}
FS = { dock_tags = function() return DOCKTAGS end }   -- engine dock tags (fleet_stubs.lua dock_tags)
function selIds() return SEL end
F = dofile(FUNCS)

local BOXES = {
  { w = "FuelHydrogenOn", k = "fuel_hydrogen_on", pristine = "1" },
  { w = "FuelWarpOn", k = "fuel_warp_on", pristine = "1" },
  { w = "FuelDeuteriumOn", k = "fuel_deuterium_on", pristine = "0" },
}
local W = {}
local function find(name) return W[name] end
local function widget(st) return { ok = true, st = st, SetIsChecked = function(self, v) self.st = v end, IsChecked = function(self) return self.st end } end
local function boxName(b) return "Chk_RlM" .. b.w end
local function initSt(b) return b.pristine ~= "1" end   -- engine shows the opposite of the ini: a paint must write it
local function addBox(b, st) W[boxName(b)] = widget(st == nil and initSt(b) or st) end
local function box(b) return W[boxName(b)] end
local function click(b) local c = box(b); c.st = not c.st end
local function ini(k, sec) return MC.get(MC.read(), sec)[k] end
local function session(sel, extra)
  local fh = io.open(PRISTINE, "rb"); local s = fh:read("*a"); fh:close()
  os.remove(INI)   -- INI = the userConfig.json of this run: start from an empty store, then store pristine + extra as the settings text
  US.init(INI, { wait_import = false })
  local lines, eol = MC.split_text(s .. (extra or ""))
  assert(MC.write(lines, eol), "seed store")
  S = { painted = {}, mine = { ov = {}, pend = {}, store = {}, wAt = -1e9, fails = 0 } }   -- wAt far past: the 1 s write gate is open
  SEL = sel or {}
  W = {}
end
local noted = false
local function paint()   -- paintMine after the General boxes runs into the dock section, which is stubbed: its error is not a box result
  local ok, err = pcall(F.paint, find, find)
  if not ok and not noted then noted = true; print("note paintMine dock tail stopped (stubbed deps): " .. tostring(err)) end
end

-- 1. paint shows the ini (all widgets present at first paint)
session(); for _, b in ipairs(BOXES) do addBox(b) end
paint()
for _, b in ipairs(BOXES) do
  eq(box(b).st, b.pristine == "1", "paint: " .. b.k .. " box shows ini")
  eq(S.painted["M." .. b.w], b.pristine, "paint: " .. b.k .. " marker")
end

-- 2. a click on each box writes its key (0/1) through MC.save_general, the other keys stay
for _, b in ipairs(BOXES) do
  session(); for _, o in ipairs(BOXES) do addBox(o) end
  paint(); click(b)
  local seen = F.poll(find, find)
  local want = box(b).st and "1" or "0"
  eq(seen >= 1, true, "click: " .. b.k .. " seen by poll")
  eq(ini(b.k), want, "click: " .. b.k .. " written to ini")
  for _, o in ipairs(BOXES) do if o ~= b then eq(ini(o.k), o.pristine, "click: " .. b.k .. " leaves " .. o.k) end end
  eq(next(S.mine.pend), nil, "click: " .. b.k .. " queue drained")
  paint()
  eq(box(b).st, want == "1", "click: " .. b.k .. " kept after repaint")
end

-- 2b. a ship selected on the General page: the gen key still goes top level and drops the [ship.5] override
session({ 5 }, "\r\n[ship.5]\r\nfuel_hydrogen_on=1\r\n")
for _, o in ipairs(BOXES) do addBox(o) end
paint(); click(BOXES[1]); F.poll(find, find)
eq(ini("fuel_hydrogen_on"), "0", "ship selected: top-level fuel_hydrogen_on written")
eq(ini("fuel_hydrogen_on", "ship.5"), nil, "ship selected: [ship.5] override dropped")

-- 3. widget missing at first paint, present later: retry paints it, the marker is set, a later click is written
for _, b in ipairs(BOXES) do
  session(); for _, o in ipairs(BOXES) do if o ~= b then addBox(o) end end
  paint()
  eq(S.painted["M." .. b.w], nil, "late: " .. b.k .. " no marker while missing")
  eq(F.poll(find, find), 0, "late: " .. b.k .. " poll quiet while missing")
  addBox(b); paint()
  eq(box(b).st, b.pristine == "1", "late: " .. b.k .. " retry paint shows ini")
  eq(S.painted["M." .. b.w], b.pristine, "late: " .. b.k .. " marker set by retry")
  click(b); F.poll(find, find)
  eq(ini(b.k), box(b).st and "1" or "0", "late: " .. b.k .. " click after retry written")
end

-- 4. widget appears late: the first paint fails and asks the tick for a repaint (S.sig=nil); an unpainted box read is never a click;
--    the next paint (the tick) paints it from the ini; then a click is written
for _, b in ipairs(BOXES) do
  session(); for _, o in ipairs(BOXES) do if o ~= b then addBox(o) end end
  S.sig = "x"; paint()
  eq(S.sig, nil, "retry: " .. b.k .. " failed paint requests a tick repaint")
  addBox(b, b.pristine == "1"); click(b)   -- box shows the ini value, user flips it before any repaint
  F.poll(find, find)
  eq(ini(b.k), b.pristine, "retry: " .. b.k .. " click on unpainted box does not write")
  paint()
  eq(box(b).st, b.pristine == "1", "retry: " .. b.k .. " next paint shows ini")
  click(b); F.poll(find, find)
  eq(ini(b.k), box(b).st and "1" or "0", "retry: " .. b.k .. " click after paint written")
end

-- 5. widget replaced after a good paint (marker says ini value): the new widget must still get the ini value
session(); for _, o in ipairs(BOXES) do addBox(o) end
paint()
W[boxName(BOXES[1])] = widget(false)   -- engine default, ini says 1
paint()
eq(box(BOXES[1]).st, true, "replaced widget: " .. BOXES[1].k .. " repainted from ini")

-- 6. dock tag [DEUTERIUM] (fuel mask 2) with the ini off: the box shows the INI value (unchecked), no dock-tag override; the ini is not written
session(); for _, o in ipairs(BOXES) do addBox(o) end
DOCKTAGS = { fuelD = { "1" } }
paint()
eq(box(BOXES[3]).st, false, "dock tag: deuterium box shows ini 0 (unchecked)")
eq(S.painted["M.FuelDeuteriumOn"], "0", "dock tag: deuterium marker 0")
F.poll(find, find)
eq(ini("fuel_deuterium_on"), "0", "dock tag: ini stays 0 after paint + poll")
DOCKTAGS = {}

-- 7. hide/close flush (the M.onHide hook runs this same pollMine + mineFlush): a tick on Deuterium that the 1 Hz poll
--    has not seen yet is written, and a fresh load of the ini reads 1 (round trip)
session(); for _, o in ipairs(BOXES) do addBox(o) end
paint(); click(BOXES[3])
F.poll(find, find)
if next(S.mine.pend) then F.flush() end
eq(ini("fuel_deuterium_on"), "1", "hide flush: deuterium written")
eq(next(S.mine.pend), nil, "hide flush: queue drained")

-- 8. fast fuel poll (M.tick, 250 ms): click then immediate quit = no hide event, no timer, no full poll. The last flush was just now
--    (the old 1 s gate would hold the write), and the ini already holds the new value after one fast poll
session(); for _, o in ipairs(BOXES) do addBox(o) end
paint(); S.mine.wAt = os.clock()
click(BOXES[3]); F.fast(find, find)
eq(ini("fuel_deuterium_on"), "1", "fast: click written at once, no 1 s gate")
eq(next(S.mine.pend), nil, "fast: queue drained")

-- 9. click during the 0.6 s read hold: not read, not dropped, not repainted over; the first poll after the hold saves it
session(); for _, o in ipairs(BOXES) do addBox(o) end
paint(); HELD = true
click(BOXES[1]); F.fast(find, find); paint()
eq(ini("fuel_hydrogen_on"), "1", "hold: click not written while reads are held")
eq(box(BOXES[1]).st, false, "hold: repaint keeps the click")
HELD = false
F.fast(find, find)
eq(ini("fuel_hydrogen_on"), "0", "hold: click saved on the first poll after the hold")

-- 10. unreadable fuel box: no print while reads are held; with reads open a missing box is reported once, with the reason
local realprint, seenLines = print, {}
print = function(s) seenLines[#seenLines + 1] = tostring(s) end
session(); for _, o in ipairs(BOXES) do if o ~= BOXES[1] then addBox(o) end end   -- Hydrogen widget missing
paint(); HELD = true; F.fast(find, find); HELD = false
local function count(pat) local c = 0; for _, l in ipairs(seenLines) do if l:find(pat, 1, true) then c = c + 1 end end; return c end
eq(count("fuel check unreadable"), 0, "held: no unreadable print while reads are held")
F.fast(find, find); F.fast(find, find)
eq(count("fuel check unreadable FuelHydrogenOn: widget missing"), 1, "open: missing box reported once with reason")
print = realprint

print(fails == 0 and ("FUELBOX PASS " .. n) or ("FUELBOX FAIL " .. fails .. " of " .. n))
os.exit(fails == 0 and 0 or 1)
'''


def main():
    lua = find_lua()
    if not lua:
        print("FAIL lua.exe not found")
        return 1
    with open(os.path.join(SC, "fleet_ui.lua"), encoding="utf-8") as fh:
        src = fh.read().replace("\r\n", "\n")
    funcs = "".join(extract(src, h) for h in ("fieldPage", "paintMine", "mineFlush", "pollMineFields", "pollMine", "pollFuel"))
    funcs += "\nreturn { paint = paintMine, poll = pollMine, flush = mineFlush, fast = pollFuel }\n"
    with tempfile.TemporaryDirectory() as td:
        pristine = os.path.join(td, "pristine.ini")
        with open(pristine, "w", encoding="utf-8", newline="") as fh:
            fh.write(FALLBACK)
        fpath = os.path.join(td, "funcs.lua")
        with open(fpath, "w", encoding="utf-8") as fh:
            fh.write(funcs)
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(DRIVER)
        work = os.path.join(td, "userConfig.json")
        p = subprocess.run([lua, drv, SC + os.sep, work, pristine, fpath],
                           capture_output=True, text=True, timeout=60)
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    bad = [l for l in out if l.startswith("FAIL")]
    src_ui = open(os.path.join(SC, "fleet_ui.lua"), encoding="utf-8").read().replace("\r\n", "\n")
    for hook in ("M.onHide", "M.onClose"):   # the real hide/close hooks must flush the fuel boxes (run by the app, not extracted here)
        body = src_ui[src_ui.index("function " + hook + "()"):]
        body = body[:body.index("\nend\n")]
        if "mineFlush()" not in body or 'pollMine(UI.index("Pnl_PageRole")' not in body:
            print("FAIL " + hook + " has no fuel flush (pollMine + mineFlush)")
            bad.append(hook)
    if p.returncode != 0 or bad or not any(l.startswith("FUELBOX PASS") for l in out):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
