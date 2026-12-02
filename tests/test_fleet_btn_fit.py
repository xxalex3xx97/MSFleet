"""Button width audit: every fixed-px button must fit its longest label at every UI text scale.
Rule: px >= ceil(chars * fontPx * 0.62 * scale) + 14  (scale max = 150 %, listutil.lua pct 80..150)."""
import ast, math, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
UE = os.path.join(os.path.dirname(HERE), "ue", "MiningUnitUI", "scripts")
SCALES = [0.8, 0.9, 1.0, 1.25, 1.5]
FONTS = (11, 10, 13)
# dynamic row-button labels (longest the Lua ever sets); ore buttons ellipsize, not listed
ROW_LABELS = {
    "Txt_FeLog": "Log", "Txt_FeAction": "- Remove", "Txt_FtPick": "Follow",
    "Txt_FmLog": "Log", "Txt_FmRestart": "Restart", "Txt_FmAction": "Remove",
    "Txt_FrLog": "Log", "Txt_FrDetails": "Details",
}


RX = r"sized_button\(\s*\w+,\s*([^,]+),\s*[^,]+,\s*[^,]+,\s*('(?:[^'\\]|\\.)*'),\s*(\d+|None),\s*[^,]+,?([^)]*)\)"


def need(label, font, s):
    return math.ceil(len(label) * font * 0.62 * s) + 14


def read(n):
    return open(os.path.join(UE, n), encoding="utf-8").read()


def collect():
    """-> [(name, px, label, font)]"""
    out = []
    for fn in ("add_fleet_window.py", "add_role_pages.py", "uicomp.py", "add_ship_win.py", "add_dev_settings.py"):
        src = read(fn)
        for m in re.finditer(RX, src):
            name, label, w, rest = m.group(1), ast.literal_eval(m.group(2)), m.group(3), m.group(4)
            if w == "None" or not label:
                continue
            font = FONTS[0] if "FONTS[0]" in rest else FONTS[1]
            out.append((fn + ":" + name.strip("'"), int(w), label, font))
    win = read("add_fleet_window.py")
    for blk_start in ("FLEET_COLS = [", "'WBP_FleetEscortRow'", "'WBP_FleetMinerRow'", "'WBP_FleetTargetRow'"):
        s = win[win.index(blk_start):]
        s = s[s.index("["):]
        depth, i = 0, 0
        while True:
            depth += (s[i] == "[") - (s[i] == "]")
            i += 1
            if depth == 0:
                break
        cols = ast.literal_eval(s[:i].replace("FONTS[0] + 1", "14"))
        for c in cols:
            if c[1] == "btn" and c[3] in ROW_LABELS:
                out.append(("row:" + c[0], c[4], ROW_LABELS[c[3]], FONTS[1]))
    return out


def test_btn_fit():
    bad = []
    for name, px, label, font in collect():
        for s in SCALES:
            if px < need(label, font, s):
                bad.append("%s '%s' px %d < %d @%s" % (name, label, px, need(label, font, s), s))
    for b in bad:
        print("VIOLATION", b)
    assert not bad, "%d violations" % len(bad)


# ---- S8: list text budget (listutil.lua LU.LISTS via colPx at 1920x1080) + no pre-truncation in cells
sys.path.insert(0, HERE)
from test_fleet_ell import run as lua_run, SCR  # Lua driver pattern shared with test_fleet_textsize.py

BUDGET_BODY = r"""
local LU = dofile(SRC .. "listutil.lua")
for name, _ in pairs(LU.LISTS) do
  for _, S in ipairs({@SCALES@}) do
    local px, hidden, inner = LU.colPx(name, 1920, S)
    local sum = 0
    for _, v in pairs(px) do sum = sum + v end
    eq(sum <= inner and "ok" or ("sum " .. sum .. " > inner " .. inner), "ok", "text budget " .. name .. "@" .. S)
  end
end
""".replace("@SCALES@", ", ".join(repr(s) for s in SCALES))

CELL_FILES = ("fleet_ui.lua", "group_tabs.lua", "miners_tab.lua", "fleet_win.lua")
CELL_WIDGETS = ("Txt_FeName", "Txt_FeDoing", "Txt_AtkSecName", "Txt_SecName", "Txt_SecSt", "Txt_MnJobName")


def test_text_budget():
    lua_run(BUDGET_BODY)


def test_no_pretruncation():
    src = {fn: open(os.path.join(SCR, fn), encoding="utf-8").read() for fn in CELL_FILES}
    ell_call = re.compile(r"(?<![A-Za-z0-9_])(?:\w+\.)?ell\(")   # matches LU.ell( / P.ell( / ell(, not UI.cell(
    for fn, text in src.items():
        for i, ln in enumerate(text.splitlines(), 1):
            if ell_call.search(ln) and not ln.lstrip().startswith("--"):
                raise AssertionError("%s:%d ell( call: %s" % (fn, i, ln.strip()))
    all_src = "\n".join(src.values())
    for w in CELL_WIDGETS:
        assert re.search(r'UI\.cell\(\s*\w+\(\s*"%s["_]' % w, all_src), "no UI.cell for " + w


if __name__ == "__main__":
    n = len(collect())
    try:
        test_btn_fit()
        print("OK", n, "buttons, 0 FAIL")
        test_text_budget()
        print("ok text_budget (%d scales per list)" % len(SCALES))
        test_no_pretruncation()
        print("ok no_pretruncation (%d files, %d cell widgets)" % (len(CELL_FILES), len(CELL_WIDGETS)))
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
