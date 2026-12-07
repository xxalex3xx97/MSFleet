"""Sub-window loader (sub_win.lua) with fake E/widgets, ui_core sub_find/bind_button, and source checks on fleet_win/main.
Run: python -I tests\\test_fleet_subwin.py"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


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


def lua_body(txt, head):  # text of a lua function from 'head' to the next top-level 'end'
    m = re.search(re.escape(head) + r"(.*?)^end", txt, re.S | re.M)
    return m.group(1) if m else ""


BODY = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") else print("ok " .. name) end end
local function has(list, pat) local c = 0; for _, l in ipairs(list) do if l:find(pat) then c = c + 1 end end return c end
local mkSW = dofile(SRC .. "sub_win.lua")

-- fake environment; every case builds its own
local function env(o)
  o = o or {}
  local X = { log = {}, ev = {}, creates = 0, clock = 100, PCV = { addr = 1 }, kill = o.kill or {}, insts = {}, names = o.names or { "A", "B" }, hit = o.hit, nodes = o.nodes, createNil = o.createNil }
  local function mk(name)
    local w = { name = name, adds = 0, rm = 0, vis = nil, scales = {} }
    function w:IsValid() return true end
    function w:SetVisibility(v) self.vis = v; X.ev[#X.ev + 1] = "vis" .. tostring(v) end
    function w:AddToViewport(z) self.adds = self.adds + 1; self.z = z; self.inV = true end
    function w:RemoveFromParent() self.rm = self.rm + 1; self.inV = false end
    function w:IsInViewport() return self.inV == true end
    function w:SetUserSpecifiedScale(s) self.scales[#self.scales + 1] = s end
    return w
  end
  X.mk = mk
  X.lib = { Create = function(_, p, cls, p2) X.creates = X.creates + 1; if X.createNil then return nil end
    local i = mk("inst"); X.insts[#X.insts + 1] = i; return i end }
  X.E = {
    ok = function(o) return type(o) == "table" end,
    try = function(_, fn) return pcall(fn) end,
    L = function(s) X.log[#X.log + 1] = s end,
    setVis = function(w, v) w:SetVisibility(v) end,
    addr = function(o) return o.addr end,
    now = function() return X.clock end,
    lib = function() return X.lib end,
    pc = function() return X.PCV end,
    cls = function(spec) return {} end,
    walk = function(win)
      win.map = {}
      if X.nodes == 0 then return 0, false end
      for _, nm in ipairs(X.names) do win.map[nm] = mk(nm) end
      return #X.names, X.hit
    end,
    wIn = function(win, nm) return win.map and win.map[nm] end,
    killed = function(id) return X.kill[id] end,
    Z = 7,
  }
  X.SW = mkSW(X.E)
  return X
end
local function up(X, id, spec) spec = spec or {}; spec.pkg = spec.pkg or "/Game/X"; X.SW.register(id, spec); X.SW.tick(); return X.SW end

-- 1 register + tick creates once
do
  local X = env(); local seen
  local SW = up(X, "w", { must = { "A", "B" }, bind = function(find) seen = find("A") end })
  eq(X.creates, 1, "1 one Create"); local i = X.insts[1]
  eq(i.adds, 1, "1 AddToViewport once"); eq(i.z, 7, "1 AddToViewport(Z)"); eq(i.vis, 1, "1 SetVisibility(1)")
  eq(SW.avail("w"), true, "1 avail"); eq(seen ~= nil, true, "1 must widgets found by bind"); eq(has(X.log, "created"), 1, "1 created log")
  -- 2 second tick: no second Create
  SW.tick(); X.clock = X.clock + 10; SW.tick(); eq(X.creates, 1, "2 no second Create")
end

-- 3 open / close order
do
  local X = env(); local cb = {}
  local SW = up(X, "w", { onShow = function() cb[#cb + 1] = "show" end, onHide = function() cb[#cb + 1] = "hide"; X.ev[#X.ev + 1] = "HIDECB" end })
  X.ev = {}
  eq(SW.open("w"), true, "3 open ok"); local i = X.insts[1]
  eq(i.vis, 0, "3 open setVis 0"); eq(cb[1], "show", "3 onShow called"); eq(SW.isShown("w"), true, "3 shown")
  SW.close("w")
  eq(cb[2], "hide", "3 onHide called"); eq(i.vis, 1, "3 close setVis 1")
  eq(X.ev[#X.ev - 1], "HIDECB", "3 onHide before setVis(1)"); eq(X.ev[#X.ev], "vis1", "3 setVis(1) last")
  eq(i.rm, 0, "3 RemoveFromParent never called"); eq(SW.isShown("w"), false, "3 not shown")
end

-- 4 hideAll / showAll / closeAll
do
  local X = env(); local SW = X.SW
  SW.register("a", { pkg = "p" }); SW.register("b", { pkg = "p" })
  SW.tick(); X.clock = X.clock + 5; SW.tick()
  eq(X.creates, 2, "4 both created"); SW.open("a"); SW.open("b")
  SW.hideAll(); eq(SW.isShown("a") or SW.isShown("b"), false, "4 hideAll closes both"); eq(SW.count(), 0, "4 count 0 after hideAll")
  SW.showAll(); eq(SW.isShown("a") and SW.isShown("b"), true, "4 showAll restores both")
  eq(SW.count(), 2, "4 count 2")
  -- order: bottom to top = a then b, so closeTop closes b first
  SW.closeTop(); eq(SW.isShown("b"), false, "4 order: b was on top"); eq(SW.isShown("a"), true, "4 order: a still open")
  SW.closeTop()
  SW.open("a"); SW.open("b"); SW.closeAll(); SW.showAll()
  eq(SW.isShown("a") or SW.isShown("b"), false, "4 closeAll then showAll opens nothing")
end

-- 5 closeTop order + count
do
  local X = env(); local SW = X.SW
  SW.register("a", { pkg = "p" }); SW.register("b", { pkg = "p" })
  SW.tick(); X.clock = X.clock + 5; SW.tick(); SW.open("b"); SW.open("a")
  eq(SW.count(), 2, "5 count 2"); eq(SW.closeTop(), true, "5 closeTop true"); eq(SW.isShown("a"), false, "5 last opened closes first"); eq(SW.isShown("b"), true, "5 other still open"); eq(SW.count(), 1, "5 count 1")
  eq(SW.closeTop(), true, "5 closeTop second"); eq(SW.count(), 0, "5 count 0"); eq(SW.closeTop(), false, "5 closeTop empty false")
end

-- 6 Create returns nil
do
  local X = env({ createNil = true }); local SW = up(X, "w")
  eq(X.creates, 1, "6 first attempt"); eq(has(X.log, "failed %(1/2%)"), 1, "6 fails=1 logged")
  X.clock = X.clock + 2; SW.tick(); eq(X.creates, 1, "6 no retry before 5s")
  X.clock = X.clock + 3; SW.tick(); eq(X.creates, 2, "6 retry after 5s"); eq(has(X.log, "failed %(2/2%)"), 1, "6 fails=2 logged")
  eq(has(X.log, " OFF "), 1, "6 exactly one OFF line"); eq(SW.open("w"), false, "6 open false")
  X.clock = X.clock + 60; SW.tick(); eq(X.creates, 2, "6 OFF: no more Create"); eq(has(X.log, " OFF "), 1, "6 still one OFF line")
end

-- 7 missing must
do
  local X = env({ names = { "A" } }); local SW = up(X, "w", { must = { "A", "B" } })
  eq(has(X.log, "widget missing B"), 1, "7 missing named"); eq(has(X.log, "failed %(1/2%)"), 1, "7 fails=1")
  eq(X.insts[1].rm, 1, "7 half-made instance RemoveFromParent"); eq(SW.avail("w"), false, "7 not avail")
end

-- 8 CAP HIT
do
  local X = env({ hit = true }); local SW = up(X, "w", { must = { "A" } })
  eq(has(X.log, "CAP HIT"), 1, "8 CAP HIT fails"); eq(X.insts[1].rm, 1, "8 instance removed"); eq(SW.avail("w"), false, "8 not avail")
end

-- 9 killed at register
do
  local X = env({ kill = { w = true } }); local SW = up(X, "w")
  eq(X.creates, 0, "9 tick never calls Create"); eq(SW.avail("w"), false, "9 off"); eq(has(X.log, "OFF"), 1, "9 OFF logged")
  X.clock = X.clock + 60; SW.tick(); eq(X.creates, 0, "9 still no Create")
end

-- 10 addr differs
do
  local X = env(); local SW = up(X, "w")
  eq(SW.avail("w"), true, "10 avail same world"); X.PCV = { addr = 2 }; eq(SW.avail("w"), false, "10 world changed: avail false")
end

-- 11 drop
do
  local X = env(); local SW = up(X, "w")
  SW.open("w")
  local out = SW.drop()
  eq(#out, 1, "11 drop returns instances"); eq(out[1], X.insts[1], "11 same instance"); eq(SW.avail("w"), false, "11 built=false"); eq(SW.isShown("w"), false, "11 not shown")
  eq(X.insts[1].rm, 0, "11 drop itself does not RemoveFromParent")
  SW.tick(); eq(X.creates, 1, "11 no recreate before 5s")
  X.clock = X.clock + 5; SW.tick(); eq(X.creates, 2, "11 recreated after 5s"); eq(SW.avail("w"), true, "11 avail again")
  -- off kept across drop
  local Y = env({ createNil = true }); local S2 = up(Y, "w"); Y.clock = Y.clock + 5; S2.tick()
  S2.drop(); Y.clock = Y.clock + 60; S2.tick(); eq(Y.creates, 2, "11 off kept after drop")
end

-- 12 scale
do
  local X = env({ names = { "A", "Sc_TextSize" } }); X.SW.scale(1.25)
  local SW = up(X, "w", { scale = "Sc_TextSize" }); local sc = X.insts[1] and nil
  local function scw() local f = SW.find("w"); return f and f("Sc_TextSize") end
  local w = scw(); eq(w ~= nil, true, "12 scale widget found")
  eq(#w.scales, 1, "12 scale applied on create"); eq(w.scales[1], 1.25, "12 scale value")
  SW.scale(1.25); eq(#w.scales, 1, "12 same value: no second native call")
  SW.scale(1.5); eq(#w.scales, 2, "12 new value applied"); eq(w.scales[2], 1.5, "12 new value 1.5")
  SW.scale(1.5); eq(#w.scales, 2, "12 repeat 1.5: no call")
  SW.open("w"); eq(#w.scales, 2, "12 open: no redundant call")
end

-- 13 ownerOf
do
  local X = env(); local SW = up(X, "w")
  local f = SW.find("w"); local a = f("A")
  eq(SW.ownerOf(a), "w", "13 ownerOf map widget"); eq(SW.ownerOf(X.mk("foreign")), nil, "13 foreign widget nil")
end

-- 14 bind error
do
  local X = env(); local SW = up(X, "w", { bind = function() error("boom") end })
  eq(has(X.log, "bind error"), 1, "14 bind error fails"); eq(SW.avail("w"), false, "14 not avail"); eq(X.insts[1].rm, 1, "14 instance removed")
end

-- 15 ui_core sub_find / bind_button / reset
do
  FText = function(s) return { ToString = function() return s end } end
  local C = dofile(SRC .. "ui_core.lua")
  local clicks = 0
  local api = { ok = function(o) return type(o) == "table" end, reading = function() return true end, holdReads = function() end,
    onClick = function(b, fn) clicks = clicks + 1; b.click = fn end, guard = function(_, fn) return fn end, modalOff = function() return true end,
    setText = function() end, setVis = function() end }
  C.init(api)
  local T = { B = { }, P = { } }
  local function sfind(nm) return T[nm] end
  local function pfind(nm) return T[nm] end
  eq(C.sub_find(sfind), sfind, "15 sub_find returns find")
  local ran = 0
  C.bind_button(sfind, "B", function() ran = ran + 1 end)
  T.B.click(); eq(ran, 1, "15 sub click runs")
  C.reset()
  T.B.click(); eq(ran, 2, "15 sub click still runs after reset")
  local c0 = clicks
  C.bind_button(sfind, "B", function() ran = ran + 10 end)
  eq(clicks, c0, "15 sub not re-bound after reset"); T.B.click(); eq(ran, 12, "15 sub latest fn wins")
  -- plain find is cleared by reset
  local pran = 0
  C.bind_button(pfind, "P", function() pran = pran + 1 end); local c1 = clicks
  C.reset()
  C.bind_button(pfind, "P", function() pran = pran + 1 end)
  eq(clicks, c1 + 1, "15 plain find re-bound after reset")
end

print(fails == 0 and ("LUA PASS " .. n) or ("LUA FAIL " .. fails))
-- pending (ship window loading hint): registered + not created + not off
do
  local X = env(); X.SW.register("w", { pkg = "/Game/X" })
  eq(X.SW.pending("w"), true, "p1 registered, not ticked -> pending")
  X.SW.tick(); eq(X.SW.pending("w"), false, "p2 built -> not pending")
  eq(X.SW.pending("nope"), false, "p3 unknown id -> not pending")
end
do
  local X = env({ kill = { w = true } }); X.SW.register("w", { pkg = "/Game/X" })
  eq(X.SW.pending("w"), false, "p4 kill switch at register -> not pending")
end
do
  local X = env({ createNil = true }); X.SW.register("w", { pkg = "/Game/X" })
  X.SW.tick(); eq(X.SW.pending("w"), true, "p5 first failure -> still pending")
  X.clock = X.clock + 10; X.SW.tick(); eq(X.SW.pending("w"), false, "p6 two failures -> OFF -> not pending")
end
-- want (cog asked before build): onReady once on create, wanted() tracks it, no-op on built/off, cleared by drop
do
  local X = env(); local got = 0
  X.SW.register("w", { pkg = "/Game/X", onReady = function() got = got + 1 end })
  X.SW.want("w"); eq(X.SW.wanted(), true, "want: wanted true")
  X.SW.tick(); eq(got, 1, "want: onReady once on create"); eq(X.SW.wanted(), false, "want: cleared after create")
  X.SW.tick(); eq(got, 1, "want: no repeat")
end
do
  local X = env(); local got = 0
  local SW = up(X, "w", { onReady = function() got = got + 1 end })
  SW.want("w"); eq(SW.wanted(), false, "want: built window no-op"); eq(got, 0, "want: built no onReady")
end
do
  local X = env({ kill = { w = true } }); X.SW.register("w", { pkg = "/Game/X" })
  X.SW.want("w"); eq(X.SW.wanted(), false, "want: killed window no-op")
end
do
  local X = env({ createNil = true }); local got = 0
  X.SW.register("w", { pkg = "/Game/X", onReady = function() got = got + 1 end })
  X.SW.want("w"); X.SW.tick(); eq(X.SW.wanted(), true, "want: one failure still wanted")
  X.clock = X.clock + 10; X.SW.tick(); eq(X.SW.wanted(), false, "want: OFF clears wanted"); eq(got, 0, "want: OFF never onReady")
end
do
  local X = env(); X.SW.register("w", { pkg = "/Game/X" }); X.SW.want("w")
  X.SW.drop(); eq(X.SW.wanted(), false, "want: drop clears wanted")
end
os.exit(fails == 0 and 0 or 1)
'''

FAILS = []
OKS = []


def chk(name, cond):
    if cond:
        print("ok " + name)
        OKS.append(name)
    else:
        print("FAIL " + name)
        FAILS.append(name)


def source_checks():
    fw = read(os.path.join(SRC, "fleet_win.lua"))
    mn = read(os.path.join(SRC, "main.lua"))
    chk("src fleet_win OURS[addr] or SOURS[addr]", "OURS[addr] or SOURS[addr]" in fw)
    chk("src fleet_win SBTN[key]", "SBTN[key]" in fw)
    chk("src fleet_win pcall(SW.hideAll)", "pcall(SW.hideAll)" in fw)
    chk("src fleet_win pcall(SW.showAll)", "pcall(SW.showAll)" in fw)
    chk("src fleet_win function M.escape()", "function M.escape()" in fw)
    chk("src fleet_win dropSubs() inside destroy", "dropSubs()" in lua_body(fw, "local function destroy()"))
    chk("src fleet_win SW.closeAll inside hide", "SW.closeAll" in lua_body(fw, "local function hide()"))
    chk("src main W.escape", "W.escape" in mn)
    pw = lua_body(fw, "local function startPrewarm()")
    chk("src startPrewarm drives SW.tick", "pcall(SW.tick)" in pw)
    chk("src SW.tick call not gated on M.isOpen()", not any("pcall(SW.tick)" in l and "M.isOpen()" in l for l in fw.splitlines()))
    chk("src prebuildTick never calls SW.tick", "SW.tick" not in lua_body(fw, "prebuildTick = function()"))
    chk("src no SW.tick on PB done", 'PB.state == "done" then pcall(SW.tick)' not in fw)
    chk("src fleet_win exactly 1 RegisterHook", len(re.findall(r"RegisterHook", fw)) == 1)
    # z-order: main < sub-windows < popup lift; popups (inside main WBP) must be above every sub-window
    zs = {k: re.search(r"^local %s = (\d+)" % k, fw, re.M) for k in ("Z", "Z_SUB", "Z_POP")}
    chk("src fleet_win Z/Z_SUB/Z_POP constants found", all(zs.values()))
    if all(zs.values()):
        z, zsub, zpop = (int(zs[k].group(1)) for k in ("Z", "Z_SUB", "Z_POP"))
        chk("src z order Z < Z_SUB < Z_POP (popup above sub-windows)", z < zsub < zpop)
    chk("src sub-windows get Z_SUB (E table)", "Z = Z_SUB," in fw)
    chk("src popupLayer helper defined", "local function popupLayer(on)" in fw)
    chk("src modalSelect lifts popup", "popupLayer(true)" in lua_body(fw, "local function modalSelect(a)"))
    chk("src sectorSelect lifts popup", "popupLayer(true)" in lua_body(fw, "local function sectorSelect(a)"))
    chk("src modalClose drops popup", "popupLayer(false)" in lua_body(fw, "local function modalClose()"))
    chk("src sectorClose drops popup", "popupLayer(false)" in lua_body(fw, "local function sectorClose()"))


CFG_OFF = ('{\n  "ui.tags": false,\n  "ui.modal": false,\n  "ui.hook": false,\n'
           '  "ui.subwin": false,\n  "debug_probes": false,\n  "subwin_ids_off": ["12"]\n}\n')
FC_DRV = r'''
local FC = dofile("@FC@")
local r = {}
for _, k in ipairs({ "ui.tags", "ui.modal", "ui.hook", "ui.subwin" }) do r[#r + 1] = tostring(FC.flag(k, true)) .. "/" .. tostring(FC.on(k)) end
r[#r + 1] = tostring(FC.flag("debug_probes", true)) .. "/" .. tostring(FC.debug())
r[#r + 1] = tostring(FC.ids_off()["12"]) .. "/" .. tostring(FC.ids_off()["13"])
print("CFG " .. table.concat(r, " "))
'''


def config_checks(lua):
    # fleet_config.lua with a sample config.json, every flag false: all features off, ids_off lists "12"
    with tempfile.TemporaryDirectory() as td:
        scr = os.path.join(td, "FleetUI", "Scripts")
        os.makedirs(scr)
        os.makedirs(os.path.join(td, "MSFleet"))
        shutil.copy(os.path.join(SRC, "fleet_config.lua"), scr)
        with open(os.path.join(td, "MSFleet", "config.json"), "w", encoding="utf-8") as fh:
            fh.write(CFG_OFF)
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(FC_DRV.replace("@FC@", os.path.join(scr, "fleet_config.lua").replace("\\", "/")))
        p = subprocess.run([lua, drv], capture_output=True, text=True)
    got = [l for l in (p.stdout + p.stderr).splitlines() if l.startswith("CFG ")]
    chk("config all false: flags, on, debug, ids_off",
        got == ["CFG false/false false/false false/false false/false false/false true/nil"])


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
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    fails = len([l for l in out if l.startswith("FAIL")])
    oks = len([l for l in out if l.startswith("ok")])
    if p.returncode != 0:
        fails += 1
    source_checks()
    config_checks(lua)
    fails += len(FAILS)
    oks += len(OKS)
    print("test_fleet_subwin: %d ok, %d FAIL" % (oks, fails))
    if fails:
        print("FAIL test_fleet_subwin (%d failed)" % fails)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
