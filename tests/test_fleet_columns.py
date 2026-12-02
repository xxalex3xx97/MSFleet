import ast, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from test_fleet_ell import run, SCR, HERE

BODY = r"""
local LU = dofile(SRC .. "listutil.lua")
for _, r in ipairs({ {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3440, 1440} }) do
  for _, S in ipairs({ 0.8, 1.0, 1.5 }) do
    for name, L in pairs(LU.LISTS) do
      local ch, hidden, px, inner = LU.colChars(name, r[1], S)
      local tag = name .. " " .. r[1] .. "x" .. r[2] .. "@" .. S
      local sum, hasHidden = 0, false
      for k, v in pairs(px) do sum = sum + v; if hidden[k] then hasHidden = true end end
      eq(sum <= inner or hasHidden == false and sum - inner <= 0, true, "sum px <= list inner " .. tag .. " sum " .. sum .. " inner " .. inner)
      eq(sum <= LU.layout(r[1], nil, S).virtW - LU.WIN_PAD, true, "sum px <= window inner " .. tag)
      for _, c in ipairs(L.cols) do
        eq(hidden[c.k] == true and ch[c.k] == 0 or ch[c.k] >= LU.MIN_CHARS, true, "limit >= 3 or hidden " .. tag .. " " .. c.k)
        eq(hidden[c.k] == nil or c.opt ~= nil, true, "only optional columns hide " .. tag .. " " .. c.k)
      end
    end
  end
end
-- 1920 layout = ultrawide layout; bigger text never gives MORE chars
for name in pairs(LU.LISTS) do
  local a, b = LU.colChars(name, 1920, 1.0), LU.colChars(name, 3440, 1.0)
  for k, v in pairs(a) do eq(v, b[k], "ultrawide == 1920 " .. name .. " " .. k) end
  local c8, c15 = LU.colChars(name, 1920, 0.8), LU.colChars(name, 1920, 1.5)
  for k, v in pairs(c8) do eq(c15[k] <= v, true, "150% <= 80% " .. name .. " " .. k) end
end
"""


def test_columns_maths():
    run(BODY)


def test_layout_min_virtual():
    run(r"""
local LU = dofile(SRC .. "listutil.lua")
for _, S in ipairs({ 0.8, 1.0, 1.25, 1.5 }) do
  local L = LU.layout(1920, 1080, S)
  eq(L.virtW >= LU.MINV_W or L.realW == math.floor(0.95 * 1920), true, "virtW >= MINV_W or 95% cap " .. S)
  eq(L.realW <= 0.95 * 1920, true, "realW <= 95% of 1920 " .. S)
  eq(math.floor(L.realW / S) == L.virtW and math.floor(L.realH / S) == L.virtH, true, "layout consistent " .. S)
  eq(LU.colChars("esc", 1920, S).name >= LU.MIN_CHARS, true, "min chars at " .. S)
end
""")


def _lua_px(name):
    lua = open(os.path.join(SCR, "listutil.lua"), encoding="utf-8").read()
    blk = lua.split("  %s = {" % name)[1].split("} } },")[0] if name != "dock" else lua.split("  dock = {")[1].split("} } },")[0]
    return [int(x) for x in re.findall(r"px = (\d+)", blk)]


def test_columns_match_pak():
    ue = os.path.join(os.path.dirname(HERE), "ue", "MiningUnitUI", "scripts")
    win = open(os.path.join(ue, "add_fleet_window.py"), encoding="utf-8").read()
    rp = open(os.path.join(ue, "add_role_pages.py"), encoding="utf-8").read()
    def cols(src, wbp):
        blk = src.split("'%s'" % wbp)[1].split("root_kind")[0]
        return ast.literal_eval(blk[blk.index("[") : blk.rindex("]") + 1].replace("FONTS[0] + 1", "14"))
    for name, wbp in (("esc", "WBP_FleetEscortRow"), ("miner", "WBP_FleetMinerRow")):
        pak = [c[4] for c in cols(win, wbp) if len(c) > 4 and c[4]]
        assert pak == _lua_px(name), (name, pak, _lua_px(name))
    esc_head = ast.literal_eval(re.search(r"ESC_HEAD = (\[.*?\])  #", rp, re.S).group(1))
    assert [c[2] for c in esc_head if c[2]] == _lua_px("esc"), "ESC_HEAD"
    # sectors list (Attackers): head() cells + clipped row cells must equal LISTS.sec
    sec_head = ast.literal_eval(re.search(r"SEC_HEAD = (\[.*?\])  #", rp, re.S).group(1))
    assert [c[2] for c in sec_head if c[2]] == _lua_px("sec") == [60, 90, 60, 52], "SEC_HEAD"
    for n in ("'Sz_AtkSecScan_%d' % i, r, 52", "'Btn_AtkSecScan_%d' % i", "'Txt_AtkSecScan_%d' % i", "_clip(_sz(w, 'Sz_AtkSecScan", "'Sz_AtkSecHdScan'"):
        assert n in rp, n
    for n in ("Sz_AtkSecName_%d' % i, r, None, None, fill=1.0", "'Sz_AtkSec%s_%d' % (k, i), r, px", "for k, px, hexc in (('Cnt', 60, TEXT), ('Lvl', 90, TEXT), ('Age', 60, DIM))"):
        assert n in rp, n
    assert "_clip(_sz(w, 'Sz_AtkSec" in rp
    # docks: fixed cells in add_role_pages (chips 3 x (24+4), ore 70, kind 130+6 pad, del 42, edit 56)
    assert _lua_px("dock") == [84, 70, 136, 42, 56]
    assert "Sz_RlMDockKind_%d' % i, r, 130" in rp and "Sz_RlMDockOreTxt_%d' % i, r, 70" in rp and "'Del', 42, 20" in rp and "'Edit', 52, 20, pad=(4, 0, 0, 0)" in rp
    # clipping: every cell box + the dock cells
    uic = open(os.path.join(ue, "uicomp.py"), encoding="utf-8").read()
    assert uic.count("_clip(") >= 4 and "CLIP_TO_BOUNDS" in uic and "_clip(_btn(w, 'Btn_RlMDockName_" in rp
    # widget names unchanged (+ one new fixed-size cell Sz_RlMDockKind_i)
    for n in ("Txt_RlMDockName_%d", "Txt_RlMDockKindLbl_%d", "Btn_RlMDockEdit_%d", "Row_RlMDock_%d"):
        assert n in rp, n


SECSEL_BODY = r"""
local LU = dofile(SRC .. "listutil.lua")
local keys = { "name", "id", "dist", "risk", "st" }
local C = {}
for _, S in ipairs({ 0.8, 1.0, 1.5 }) do C[S] = LU.colChars("secsel", 1920, S) end
-- fixed 600 modal: inner = 600/S - pad; fixed cols 60+80+95 stay px, name/st share the rest
local px, hidden, inner = LU.colPx("secsel", 1920, 1.0)
eq(inner, 576, "secsel inner = 600 - pad"); eq(px.id, 60, "id px"); eq(px.dist, 80, "dist px"); eq(px.risk, 95, "risk px")
eq(px.name + px.st >= 576 - 235 - 1 and px.name + px.st <= 576 - 235, true, "fill cols share the rest")
local p15, _, inner15 = LU.colPx("secsel", 1920, 1.5)
local sum15 = 0; for _, v in pairs(p15) do sum15 = sum15 + v end
eq(sum15 <= inner15, true, "150 % row fits the modal")
for _, k in ipairs(keys) do eq(hidden[k], nil, "secsel never hides " .. k) end
-- bigger text = fewer chars, never below MIN_CHARS
for _, k in ipairs(keys) do
  eq(C[1.5][k] <= C[1.0][k] and C[1.0][k] <= C[0.8][k], true, "secsel 150 <= 100 <= 80 " .. k .. " " .. C[0.8][k] .. "/" .. C[1.0][k] .. "/" .. C[1.5][k])
  for _, S in ipairs({ 0.8, 1.0, 1.5 }) do eq(C[S][k] >= LU.MIN_CHARS, true, "secsel min chars " .. k .. "@" .. S) end
end
eq(C[1.0].name > 0 and C[1.0].st > 0, true, "name and st shown at 100")
-- window width does not change a fixed list
eq(LU.colChars("secsel", 1366, 1.0).name, LU.colChars("secsel", 3440, 1.0).name, "secsel ignores window width")
"""


def test_secsel_columns():
    run(SECSEL_BODY)


if __name__ == "__main__":
    test_columns_maths(); test_columns_match_pak()
