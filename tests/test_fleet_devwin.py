"""Dev settings window (dev_win.lua): widget manifest, builder drift guard, Lua fake test, source checks.
Run: python -I tests\\test_fleet_devwin.py"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SRC = os.path.join(ROOT, "mods", "FleetUI", "Scripts")
PYS = os.path.join(ROOT, "ue", "FleetUI", "scripts")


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


def const(txt, name):
    m = re.search(r"^" + name + r"\s*=\s*(.+?)\s*(?:#.*)?$", txt, re.M)
    return eval(m.group(1)) if m else None


def manifest_checks():
    man = set()
    for line in read(os.path.join(HERE, "data", "dev_settings_widgets.txt")).splitlines():
        if line.strip():
            man.add(line.split()[0])
    dev = read(os.path.join(SRC, "dev_win.lua"))
    names = set(re.findall(r'"((?:Btn|Chk|Edt|Txt|Sc|Row|Sz|Col)_\w+)"', dev))
    cp = read(os.path.join(SRC, "combat_page.lua"))
    add = read(os.path.join(PYS, "add_dev_settings.py"))
    n = const(add, "CB_N") or 16
    ns = len(const(add, "CB_SECS") or [0] * 8)
    for m in re.finditer(r'"((?:Btn|Chk|Edt|Txt|Row|Sz|Col)_Cb\w*)"(\s*\.\.\s*(?:i|s)(\s*\.\.\s*"(_\w+)")?)?', cp):
        base, idx, _, suf = m.groups()
        if idx:
            cnt = ns if base.endswith("Sec_") else n
            names.update("%s%d%s" % (base, k, suf or "") for k in range(1, cnt + 1))
        else:
            names.add(base)
    names.update(["Btn_StTsMinus", "Btn_StTsPlus", "Txt_StTsVal", "Chk_SsAutoLoad", "Chk_SsAutoRole", "Row_StTags", "Chk_SsTags", "Txt_SsTagsLbl"])
    chk("manifest: derived %d names" % len(names), len(names) > 100)
    missing = sorted(names - man)
    chk("manifest: all widget names present (missing %s)" % missing[:8], not missing)
    chk("manifest: body teleport row/button/label present", {"Row_DvBodyTp", "Btn_DvBodyTp", "Txt_DvBodyTp"} <= man)


def drift_checks():
    a = read(os.path.join(PYS, "add_dev_settings.py"))
    b = read(os.path.join(PYS, "add_role_pages.py"))
    for k in ("CB_N", "CB_ROW_H", "CB_SECS"):
        chk("drift %s equal" % k, const(a, k) is not None and const(a, k) == const(b, k))
    cs = read(os.path.join(SRC, "combat_settings.lua"))
    sizes = {}
    for s in re.findall(r'sec = "(\w+)"', cs):
        sizes[s] = sizes.get(s, 0) + 1
    chk("drift CB_N %s >= largest section %d" % (const(a, "CB_N"), max(sizes.values())), const(a, "CB_N") >= max(sizes.values()))


def source_checks():
    fu = read(os.path.join(SRC, "fleet_ui.lua"))
    m = re.search(r'"Btn_Cog", function\(\)(.*?)end\)', fu, re.S)
    body = m.group(1) if m else ""
    chk("src Btn_Cog tries UI.dev.open()", "UI.dev.open()" in body)
    chk("src Btn_Cog falls back to Pnl_Settings", "Pnl_Settings" in body and body.index("UI.dev.open()") < body.index("Pnl_Settings"))
    chk("src fleet_ui literal UI.bindCombat()", "UI.bindCombat()" in fu)
    fw = read(os.path.join(PYS, "add_fleet_window.py"))
    chk("src add_fleet_window builds Pnl_Settings", re.search(r"add\(main, U\.CanvasPanel, 'Pnl_Settings'", fw) is not None)
    rp = read(os.path.join(PYS, "add_role_pages.py"))
    chk("src add_role_pages builds Pnl_PageCombat", "'Sz_CbPool', 'Pnl_PageCombat'" in rp)
    ss = read(os.path.join(SRC, "shipset_ui.lua"))
    dv = read(os.path.join(SRC, "dev_win.lua"))
    chk("src dev_win binds Btn_DvBodyTp before bindCombat", "UI.bind_button(f, \"Btn_DvBodyTp\"" in dv and dv.index("\"Btn_DvBodyTp\"") < dv.index("UI.bindCombat(f"))
    bt = read(os.path.join(SRC, "body_tp.lua"))
    for bad in ("DMSCharacter", "SetCharacterLocation", "LocalEnv", "K2_GetActorLocation", "/Game/"):
        chk("src body_tp.lua has no game name %s" % bad, bad not in bt)
    chk("src body_tp.lua calls MSCore MS.body.teleport_body_to_camera only", "MS.body" in bt and "teleport_body_to_camera" in bt)
    das = read(os.path.join(PYS, "add_dev_settings.py"))
    chk("src add_dev_settings builds Row_DvBodyTp/Btn_DvBodyTp", "'Row_DvBodyTp'" in das and "'Btn_DvBodyTp'" in das)
    ss = read(os.path.join(SRC, "shipset_ui.lua"))
    chk("src shipset_ui defines cfind with Pnl_Settings fallback", re.search(r'local function cfind\(\).*UI\.index\("Pnl_Settings"\)', ss) is not None)
    chk("src shipset_ui cog code uses cfind()", len(re.findall(r"cfind\(\)", ss)) >= 3)


BODY = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") else print("ok " .. name) end end
local mk = dofile(SRC .. "dev_win.lua")

local function env(o)
  o = o or {}
  local X = { calls = {}, binds = {}, polls = 0, paints = 0 }
  local function rec(s) X.calls[#X.calls + 1] = s end
  X.f = function(nm) return nm end
  X.api = { paintScope = function(fn) X.paints = X.paints + 1; X.paintFn = fn end,
    subClose = function(id) rec("close:" .. id) end }
  if o.subOpen ~= nil then X.api.subOpen = function() return o.subOpen end end
  if o.shown then X.api.subShown = function() return true end; X.api.subFind = function() return X.f end end
  X.UI = { paintCombat = function() end,
    sub_find = function(f) rec("sub_find"); X.subf = f; return f end,
    bind_button = function(f, nm, fn) X.binds[nm] = { f = f, fn = fn } end,
    bindCombat = function(f, rp) rec("bindCombat"); X.bcf = f; X.rp = rp end,
    cbp = function() return "CBP" end,
    SSU = { cog = function() rec("cog") end, cogClose = function() rec("cogClose") end },
    CBP = { reset = function(c) rec("reset:" .. tostring(c)) end, flush = function(c, force) rec("flush:" .. tostring(c) .. ":" .. tostring(force)) end,
      poll = function(c) X.polls = X.polls + 1; return 3 end, chunks = function() rec("chunks") end } }
  X.M = { stepTextSize = function(d) rec("step:" .. d) end, applyTextSize = function(f) rec("apply:" .. tostring(f)) end }
  X.D = mk({ UI = X.UI, api = X.api, M = X.M })
  return X
end

-- open
eq(env().D.open(), false, "open: no api.subOpen -> false")
eq(env({ subOpen = false }).D.open(), false, "open: subOpen false -> false")
eq(env({ subOpen = true }).D.open(), true, "open: subOpen true -> true")

-- find
eq(env().D.find(), nil, "find: nil when not shown")
do local X = env({ shown = true }); eq(X.D.find(), X.f, "find: finder when shown") end

-- bind
do
  local X = env(); local f = function() end
  X.D.bind(f)
  eq(X.calls[1], "sub_find", "bind: sub_find first"); eq(X.subf, f, "bind: sub_find gets finder")
  for _, nm in ipairs({ "Btn_DvClose", "Btn_DvOutside", "Btn_StTsMinus", "Btn_StTsPlus", "Btn_DvBodyTp" }) do
    eq(X.binds[nm] and X.binds[nm].f, f, "bind: " .. nm .. " via finder")
  end
  eq(X.bcf, f, "bind: bindCombat gets finder"); eq(type(X.rp), "function", "bind: bindCombat repaint fn")
  X.binds.Btn_DvClose.fn(); X.binds.Btn_DvOutside.fn()
  eq(X.calls[#X.calls], "close:dev", "bind: close handler subClose('dev')")
  X.binds.Btn_StTsMinus.fn(); eq(X.calls[#X.calls], "step:-1", "bind: minus steps -1")
  X.binds.Btn_StTsPlus.fn(); eq(X.calls[#X.calls], "step:1", "bind: plus steps 1")
  eq(pcall(X.binds.Btn_DvBodyTp.fn), true, "bodytp: handler never throws without MSCore (no UI.text / api.ok)")
end

-- show (shown: repaint; not shown: no repaint)
do
  local X = env({ shown = true }); X.D.show()
  eq(X.calls[1], "cog", "show: SSU.cog"); eq(X.calls[2], "reset:CBP", "show: Combat reset"); eq(X.calls[3], "apply:true", "show: applyTextSize(true)")
  eq(X.paints, 1, "show: repaint"); eq(X.paintFn, X.UI.paintCombat, "show: paints UI.paintCombat")
  local Y = env(); Y.D.show(); eq(Y.paints, 0, "show: no paint when find() nil")
end

-- hide
do
  local X = env(); X.D.hide()
  eq(X.calls[1], "cogClose", "hide: SSU.cogClose"); eq(X.calls[2], "flush:CBP:true", "hide: flush pending Combat edits")
  local Z = env(); Z.UI.CBP.flush = function() error("boom") end
  eq(pcall(Z.D.hide), true, "hide: flush error swallowed")
end

-- tick
do
  local X = env(); eq(X.D.tick(), 0, "tick: 0 when find() nil"); eq(X.polls, 0, "tick: no poll when find() nil"); eq(X.paints, 0, "tick: no paint when find() nil")
  local Y = env({ shown = true }); eq(Y.D.tick(), 3, "tick: returns poll count when shown"); eq(Y.polls, 1, "tick: polled once"); eq(Y.paints, 1, "tick: painted")
end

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
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    fails = len([l for l in out if l.startswith("FAIL")])
    oks = len([l for l in out if l.startswith("ok")])
    if p.returncode != 0:
        fails += 1
    manifest_checks()
    drift_checks()
    source_checks()
    fails += len(FAILS)
    oks += len(OKS)
    print("test_fleet_devwin: %d ok, %d FAIL" % (oks, fails))
    if fails:
        print("FAIL test_fleet_devwin (%d failed)" % fails)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
