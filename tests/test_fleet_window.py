import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from test_fleet_ell import run, SCR, HERE

BODY = r"""
local LU = dofile(SRC .. "listutil.lua")
eq(LU.DESIGN_W, 1400, "design w"); eq(LU.DESIGN_H, 750, "design h")
for _, r in ipairs({ {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3440, 1440} }) do
  local w, h = LU.winWidth(r[1]), LU.winHeight(r[2])
  local tag = r[1] .. "x" .. r[2]
  eq(w <= LU.MAX_FRAC * r[1] and h <= LU.MAX_FRAC * r[2], true, "within 90% " .. tag)
  if r[1] >= 1920 and r[2] >= 1080 then eq(w, 1400, "= 1920 layout w " .. tag); eq(h, 750, "= 1920 layout h " .. tag) end
  for _, S in ipairs({ 0.8, 1.0, 1.25, 1.5 }) do
    local L = LU.layout(r[1], r[2], S)
    eq(L.realW >= w and L.realH >= h, true, "real window >= config " .. tag .. "@" .. S)
    eq(L.realW <= 0.95 * r[1] and L.realH <= 0.95 * r[2], true, "real window <= 95% " .. tag .. "@" .. S)
    eq(math.floor(L.realW / S) == L.virtW and math.floor(L.realH / S) == L.virtH, true, "layout consistent " .. tag .. "@" .. S)
    eq(math.abs(L.virtW * S - L.realW) < S and math.abs(L.virtH * S - L.realH) < S, true, "scaled virt box == real window " .. tag .. "@" .. S)
    eq(LU.virtSize(r[1], r[2], S) == L.virtW, true, "virtSize = layout " .. tag .. "@" .. S)
  end
end
eq(LU.winWidth(nil), 1400, "fallback w"); eq(LU.winHeight(nil), 750, "fallback h")
LU.setPct(80); local c, d = LU.curWinSize(); LU.setPct(150); local a, b = LU.curWinSize(); LU.setPct(100)
eq(c, 1400, "80% keeps config w"); eq(d, 750, "80% keeps config h")
eq(a, 1500, "150% grows real w (1000 x 1.5)"); eq(b, 840, "150% grows real h (560 x 1.5)")
"""


def test_window_maths():
    run(BODY)


def test_window_pak():
    ue = os.path.join(os.path.dirname(HERE), "ue", "MiningUnitUI", "scripts")
    pak = open(os.path.join(ue, "add_fleet_window.py"), encoding="utf-8").read()
    lua = open(os.path.join(SCR, "listutil.lua"), encoding="utf-8").read()
    m = re.search(r"WIN_W, WIN_H = (\d+), (\d+)", pak)
    d = re.search(r"P\.DESIGN_H, P\.MAX_FRAC = \d+, \d+, (\d+), (\d+)", lua)
    assert m and d and m.groups() == d.groups(), (m and m.groups(), d and d.groups())
    assert pak.count("'Box_WinW'") >= 2 and "CLIP_TO_BOUNDS" in pak and "'Sz_WinVirt'" in pak
    # ONE window box for every tab: tab pages all live under Ov_Win > Col_Centre (single Box_WinW), no per-tab sizing
    assert pak.count("_sz(main, 'Box_WinW'") == 1
    assert "Chk_StRepair" not in pak and "Row_StRepair" not in pak and "Txt_StRepairLbl" not in pak
    ui = open(os.path.join(SCR, "fleet_ui.lua"), encoding="utf-8").read()
    assert "SetMinDesiredHeight" in ui and "Sz_WinVirt" in ui and "StRepair" not in ui


def test_sector_cols():
    # Sector selector 26 rows: fixed 600 modal, every cell a SizeBox (Sz_Sec*_i) with its Txt inside; new Risk/Stations cells
    ue = os.path.join(os.path.dirname(HERE), "ue", "MiningUnitUI", "scripts")
    pak = open(os.path.join(ue, "add_fleet_window.py"), encoding="utf-8").read()
    assert "SEC_N = 26" in pak and "'Sz_SecW', 'Bx_Sec_In', 600" in pak
    for n in ("Sz_SecName_%d", "Sz_SecId_%d", "Sz_SecDist_%d", "Sz_SecRisk_%d", "Txt_SecRisk_%d", "Txt_SecSt_%d", "Sz_SecHdRisk", "Sz_SecHdDist", "Sz_SecHdId", "Sz_SecHdSector"):
        assert ("'%s'" % n) in pak, n


def test_prepass_probe():
    # prepass probe: call counter + shown-time accumulator, 10 s print line, ui.hook / hook_off.txt kill switch before RegisterHook
    lua = open(os.path.join(SCR, "fleet_win.lua"), encoding="utf-8").read()
    assert "HC = HC + 1" in lua and "HMS = HMS + (os.clock() - t0)" in lua
    assert "prepass calls/s=%.0f ms/s=%.2f shown=%s" in lua and "probeTick()" in lua
    assert 'FC.on("ui.hook", "../../MSFleet/hook_off.txt")' in lua
    assert "prepass hook OFF (ui.hook / hook_off.txt): button clicks need the fallback" in lua
    assert lua.index("ui.hook") < lua.index("pcall(RegisterHook, HOOK, onPrepass)")


if __name__ == "__main__":
    test_window_maths(); test_window_pak(); test_sector_cols(); test_prepass_probe()
