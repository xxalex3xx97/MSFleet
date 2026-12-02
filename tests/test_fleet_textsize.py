import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from test_fleet_ell import run, SCR, HERE

BODY = r"""
local LU = dofile(SRC .. "listutil.lua")
-- clamp / step
eq(LU.clampPct(100), 100, "100"); eq(LU.clampPct(80), 80, "min"); eq(LU.clampPct(150), 150, "max")
eq(LU.clampPct(70), 80, "below min"); eq(LU.clampPct(200), 150, "above max"); eq(LU.clampPct(103), 105, "rounds to step 5"); eq(LU.clampPct(102), 100, "rounds down")
eq(LU.clampPct(nil), 100, "nil"); eq(LU.clampPct("abc"), 100, "garbage"); eq(LU.clampPct(""), 100, "empty"); eq(LU.clampPct("0/0"), 100, "garbage 2")
eq(LU.clampPct(0/0), 100, "nan"); eq(LU.clampPct(math.huge), 100, "inf"); eq(LU.clampPct("115"), 115, "numeric string")
eq(LU.stepPct(100, 1), 105, "step up"); eq(LU.stepPct(100, -1), 95, "step down"); eq(LU.stepPct(150, 1), 150, "stops at max"); eq(LU.stepPct(80, -1), 80, "stops at min"); eq(LU.stepPct(nil, 1), 105, "garbage steps from 100")
local c = 0; local v = 80; while v < 150 do v = LU.stepPct(v, 1); c = c + 1 end; eq(c, 14, "80..150 = 14 steps")
-- persistence round trip (pure) + missing/garbage -> 100
for _, p in ipairs({ 80, 95, 100, 125, 150 }) do eq(LU.parsePref(LU.fmtPref(p)), p, "roundtrip " .. p) end
eq(LU.parsePref(""), 100, "empty file"); eq(LU.parsePref(nil), 100, "nil file"); eq(LU.parsePref("text_size_pct=zzz\n"), 100, "garbage value"); eq(LU.parsePref("other=1\n"), 100, "key missing")
eq(LU.parsePref("\nx=1\r\ntext_size_pct=130\r\n"), 130, "crlf + other keys"); eq(LU.parsePref("text_size_pct=999"), 150, "clamped")
eq(LU.fmtPref("junk"), "text_size_pct=100\n", "fmt garbage")
-- 100 % == today's limits exactly
for _, r in ipairs({ {1366, 768}, {1600, 900}, {1920, 1080}, {3440, 1440} }) do
  local a, b = LU.rowChars(r[1], r[2], 1.0), LU.rowChars(r[1], r[2])
  eq(a.name, b.name, "default S name " .. r[1]); eq(a.doing, b.doing, "default S doing " .. r[1])
end
eq(LU.pct(), 100, "default pct")
-- S = .8 / 1 / 1.5: bigger text = fewer (or equal) chars, never below MIN_CHARS (column tables: tests/test_fleet_columns.py)
for _, r in ipairs({ {1920, 1080}, {1600, 900}, {1366, 768} }) do
  local prev
  for _, S in ipairs({ 0.8, 1.0, 1.5 }) do
    local k = LU.rowChars(r[1], r[2], S)
    eq(k.name >= LU.MIN_CHARS and k.doing >= LU.MIN_CHARS, true, "min chars " .. r[1] .. "@" .. S)
    if prev then eq(k.name <= prev.name and k.doing <= prev.doing, true, "bigger text, fewer chars " .. r[1] .. "@" .. S) end
    prev = k
  end
end
-- setPct drives the cached limits
LU.setPct(150); eq(LU.rowLimits().name < LU.rowChars(nil, nil, 1.0).name, true, "limits follow the pref")
LU.setPct(100); eq(LU.rowLimits().name, LU.rowChars(nil, nil, 1.0).name, "back to 100")
"""


def test_textsize_maths():
    run(BODY)


STEP_BODY = r"""
local LU = dofile(SRC .. "listutil.lua")
-- 100 % -> 150 %: window box (Box_WinW real px, Sz_WinVirt virt px) changes, and the esc list hides dist + hull on the next paint
LU.setPct(100); local r1, _, v1 = LU.curWinSize(); local _, h1 = LU.colChars("esc", 1366, 1.0)
LU.setPct(150); local r2, _, v2 = LU.curWinSize(); local _, h2 = LU.colChars("esc", 1366, 1.5)
eq(r1 ~= r2 or v1 ~= v2, true, "box size changes with text size")
eq(v1 ~= v2, true, "virt size changes with text size")
eq(h1.dist or h1.hull, nil, "100 % hides no esc column")
eq(h2.dist and h2.hull, true, "150 % hides dist + hull on esc list")
LU.setPct(100)
"""


def test_textsize_step_clears():
    run(STEP_BODY)
    lua = open(os.path.join(SCR, "fleet_ui.lua"), encoding="utf-8").read()
    body = lua[lua.index("function M.stepTextSize(dir)"):]
    body = body[:body.index("\nend\n") + 5]
    for needle in ("S.sig = nil", "S.painted = {}", "S.mnCache = nil", "M.applyWinWidth()", "M.repaint()"):
        assert needle in body, needle
    assert body.index("S.mnCache = nil") < body.index("M.repaint()") and body.index("M.applyWinWidth()") < body.index("M.repaint()")


def test_textsize_sources():
    ue = os.path.join(os.path.dirname(HERE), "ue", "MiningUnitUI", "scripts")
    pak = open(os.path.join(ue, "add_fleet_window.py"), encoding="utf-8").read()
    lua = open(os.path.join(SCR, "fleet_ui.lua"), encoding="utf-8").read()
    for n in ("Sc_TextSize", "Row_StTextSize", "Txt_StTsLbl", "Btn_StTsMinus", "Txt_StTsVal", "Btn_StTsPlus", "Btn_StCombat"):
        assert "'%s'" % n in pak, n
    for n in ("Sc_TextSize", "Btn_StTsMinus", "Btn_StTsPlus", "Txt_StTsVal", "Btn_StCombat", "Btn_StClose", "Btn_StOutside"):
        assert '"%s"' % n in lua, n
    assert "SetUserSpecifiedScale" in lua and "USER_SPECIFIED" in pak
    assert "'Ov_Win', 'Sz_WinVirt'" in pak and "'Sz_WinVirt', 'Sc_TextSize'" in pak and "'Sc_TextSize', 'Box_WinW'" in pak   # Box_WinW > Sc_TextSize > Sz_WinVirt > Ov_Win
    for n in ("Box_WinW", "Ov_Win"):   # existing names kept
        assert "'%s'" % n in pak, n


if __name__ == "__main__":
    test_textsize_maths(); test_textsize_sources(); test_textsize_step_clears()
