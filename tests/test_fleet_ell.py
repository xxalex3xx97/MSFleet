import shutil
import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\depsirst\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


PRE = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") end end
'''.replace("@SRC@", SCR.replace("\\", "/") + "/")


def run(body):
    lua = find_lua()
    assert lua, "lua.exe not found"
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(PRE + body + "\nprint('N ' .. n .. ' ' .. fails)\n")
        r = subprocess.run([lua, drv], capture_output=True, text=True, encoding="utf-8", timeout=30)
    out = r.stdout.splitlines()
    assert r.returncode == 0, r.stderr
    assert out and out[-1].startswith("N "), out
    bad = [l for l in out if l.startswith("FAIL")]
    assert not bad, chr(10).join(bad)
    print("ok %s asserts" % out[-1].split()[1])


BODY = r"""
local LU = dofile(SRC .. "listutil.lua")
eq(LU.ell("abcdefghijklmnopqrstuvwxyz", 14), "abcdefghijk...", "cut to 14")
eq(#LU.ell("abcdefghijklmnopqrstuvwxyz", 14), 14, "len 14")
eq(LU.ell("short", 14), "short", "short kept")
eq(LU.ell("12345678901234", 14), "12345678901234", "exact kept")
eq(LU.ell(nil, 5), "", "nil empty")
eq(LU.ell("abcdef", 2), "a...", "tiny n min 1 char")

-- resolution -> row text limits
local fb = LU.FALLBACK
local base = LU.rowChars(1920, 1080)
eq(fb.name, base.name, "fallback = 1920 name"); eq(fb.doing, base.doing, "fallback = 1920 doing")
eq(LU.winWidth(1920), 1400, "window 1920 = 1400"); eq(LU.winHeight(1080), 750, "window h 1080 = 750"); eq(LU.winHeight(768), 691, "h 768 = 0.9 x 768")
eq(LU.winWidth(1366), 1229, "window 1366 = 1229 (0.9 x 1366)")
eq(LU.winWidth(1280), 1152, "window 1280 = 0.9 x 1280")
local prev = { name = 0, doing = 0 }
for _, r in ipairs({ {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1440}, {3440, 1440} }) do
  local c = LU.rowChars(r[1], r[2])
  local tag = r[1] .. "x" .. r[2]
  local win = LU.winWidth(r[1])
  eq(win <= LU.MAX_FRAC * r[1] and win <= LU.DESIGN_W, true, "window within 90% of screen " .. tag)
  eq(c.name >= LU.MIN_CHARS and c.doing >= LU.MIN_CHARS, true, "limits >= min " .. tag)
  eq(c.name >= prev.name and c.doing >= prev.doing, true, "wider screen keeps more " .. tag)
  if r[1] >= 1920 then eq(c.name, base.name, "same as 1920 name " .. tag); eq(c.doing, base.doing, "same as 1920 doing " .. tag); eq(win, 1400, "same window " .. tag) end
  prev = c
end
eq(LU.rowChars(0, 0).name, base.name, "zero -> 1920"); eq(LU.rowChars(nil, nil).doing, base.doing, "nil -> 1920")
eq(LU.rowChars(1366, 0).name, LU.rowChars(1366, 768).name, "height ignored")
eq(LU.rowChars(640, 480).name >= LU.MIN_CHARS, true, "tiny screen floors at MIN_CHARS")
local x, y = LU.parseRes("\n[/Script/Engine.GameUserSettings]\nResolutionSizeX=1366\nResolutionSizeY=768\nLastUserConfirmedResolutionSizeX=5\n")
eq(x, 1366, "parse X"); eq(y, 768, "parse Y")
eq(LU.parseRes(""), nil, "parse empty")
"""


def test_ell():
    run(BODY)


def test_pak_source_names():
    import re
    ue = os.path.join(os.path.dirname(HERE), "ue", "MiningUnitUI", "scripts")
    src = open(os.path.join(ue, "add_fleet_window.py"), encoding="utf-8").read()
    assert "'Box_WinW'" in src and "'Ov_Win'" in src
    for n in ("Txt_FeName", "Bdr_FeChip", "Txt_FeRole", "Row_FeDoing", "Txt_FeState", "Txt_FeDoing", "PB_FeHull", "Txt_FeHullPct", "Txt_FeDist",
              "Btn_FeLog", "Txt_FeLog", "Btn_FePin", "Txt_FePin", "Btn_FeAction", "Txt_FeAction", "Img_FeHolo", "Pnl_FlLoading", "Panel", "Col_Centre"):
        assert "'%s'" % n in src, n
    lua = open(os.path.join(SCR, "fleet_ui.lua"), encoding="utf-8").read()
    assert '"Box_WinW"' in lua
    # fixed escort px in the pak = LU.ROW_FIXED
    blk = src.split("'WBP_FleetEscortRow'")[1].split("root_kind")[0]
    import ast
    cols = ast.literal_eval(blk[blk.index("[") : blk.rindex("]") + 1].replace("FONTS[0] + 1", "14"))
    px = [c[4] for c in cols if len(c) > 4 and c[4]]
    assert sum(px) == 476, px


if __name__ == "__main__":
    test_ell()
