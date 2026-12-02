"""UI.cell (ui_core.lua): the full string goes to the text AND the tooltip, no truncation.
Runs the real ui_core.lua under lua.exe with a widget stub.
Run: python -I tests\\test_fleet_truncation.py   (prints "ok name" / "FAIL name: detail", exit 1 on any FAIL)"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")
FAILS = []


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\depsirst\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


DRIVER = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") else print("ok " .. name) end end
FText = function(s) return s end
local UI = dofile(SRC .. "ui_core.lua")
UI.init({ ok = function(o) return type(o) == "table" and o.ok == true end })
local function widget()
  local w = { ok = true, text = nil, tip = nil, vis = nil }
  w.SetText = function(self, s) self.text = s end
  w.SetToolTipText = function(self, s) self.tip = s end
  w.SetVisibility = function(self, v) self.vis = v end
  return w
end
local FULL = "Fleet Mining Ship Alpha Long Name That Would Be Cut Off  (custom) - In Group Escort Lead"
local o = widget()
UI.cell(o, FULL)
eq(o.text, FULL, "cell text is full string")
eq(o.tip, FULL, "cell tooltip is full string")
eq(o.vis, 0, "cell tooltip widget made visible")
local o2 = widget()
UI.cell(o2, "")
eq(o2.text, "", "cell empty text")
eq(o2.tip, nil, "cell empty -> no tooltip")
local o3 = widget()
UI.tip(o3, "same")
UI.tip(o3, "same")
eq(o3.tip, "same", "tip repeated text ok")
local calls = 0
o3.SetToolTipText = function(self, s) calls = calls + 1; self.tip = s end
UI.tip(o3, "same")
eq(calls, 0, "tip same text not re-set")
UI.tip(o3, "other")
eq(calls, 1, "tip new text re-set")
eq(o3.tip, "other", "tip new text stored")
local bad = { ok = false }
UI.tip(bad, "x")
eq(bad.tip, nil, "tip skips dead widget")
print("N " .. n .. " " .. fails)
'''


def run():
    lua = find_lua()
    if not lua:
        FAILS.append("lua")
        print("FAIL truncation: lua.exe not found")
        return
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(DRIVER.replace("@SRC@", SCR.replace("\\", "/") + "/"))
        r = subprocess.run([lua, drv], capture_output=True, text=True, encoding="utf-8", timeout=30)
    out = r.stdout.splitlines()
    for line in out:
        if line.startswith("FAIL"):
            FAILS.append(line)
            print(line)
        elif line.startswith("ok "):
            print(line)
    if r.returncode != 0 or not out or not out[-1].startswith("N "):
        FAILS.append("driver")
        print("FAIL truncation: driver error: " + (r.stderr or "no output").strip())
        return
    print("ok truncation_cell_full_text (%s asserts)" % out[-1].split()[1])


# ---- S3: pak scripts (ue/MiningUnitUI/scripts) text audit -------------------------------
# Static check: each list/row widget must be created with TextOverflowPolicy.ELLIPSIS (direct
# set_editor_property or the _ell helper) AND sit in a Fill slot (fill=1.0 / h='Fill') or in a
# clipped SizeBox/HBox (_clip). Generator blocks are looked up by regex in the script source.
PAK_DIR = os.path.join(os.path.dirname(HERE), "ue", "MiningUnitUI", "scripts")
ELL_ANY = r"ELLIPSIS|_ell\("
FILL = r"fill=1\.0|h='Fill'"
CLIP = r"_clip\("
# generator blocks inside uicomp.py (_cell / chip / _cell_box)
TEXT_BLOCK = ("uicomp.py", r"if kind == 'text':", r"elif kind == 'namepill'")
ICON_BLOCK = ("uicomp.py", r"elif kind == 'icontext':", r"^def list_row_wbp")
BTN_BLOCK = ("uicomp.py", r"elif kind == 'btn':", r"elif kind == 'check':")
CHIP_BLOCK = ("uicomp.py", r"^def chip\(", r"^def ")
CELL_BOX = ("uicomp.py", r"^def _cell_box\(", r"^def col_head")
# (quoted literal as written in the scripts, ellipsis check, container check, note)
# check = (file, start regex, end regex or None = that line only, pattern that must match)
PAK_WIDGETS = [
    ("'Txt_FeName'", TEXT_BLOCK + ("ELLIPSIS",), CELL_BOX + (CLIP,), "list cell kind 'text', fill cell with min 60 px (clipped)"),
    ("'Txt_FeRole'", CHIP_BLOCK + ("ELLIPSIS",), CELL_BOX + (CLIP,), "chip() text: no ellipsis; chip sits in a fixed 76 px clipped cell"),
    ("'Txt_FeDoing'", ICON_BLOCK + ("ELLIPSIS",), CELL_BOX + (CLIP,), "icontext Doing text, fixed 80 px clipped cell"),
    ("'Txt_FeDist'", TEXT_BLOCK + ("ELLIPSIS",), CELL_BOX + (CLIP,), "list cell kind 'text', fixed 60 px clipped cell"),
    ("'Txt_FmName'", TEXT_BLOCK + ("ELLIPSIS",), CELL_BOX + (CLIP,), "list cell kind 'text', fill cell (clipped)"),
    ("'Txt_FmOre'", BTN_BLOCK + ("ELLIPSIS",), CELL_BOX + (CLIP,), "btn() label: no ellipsis; 68x20 button in clipped cell"),
    ("'Txt_FmDoing'", ICON_BLOCK + ("ELLIPSIS",), CELL_BOX + (CLIP,), "icontext Doing text, fill cell (clipped)"),
    ("'Txt_FmDist'", TEXT_BLOCK + ("ELLIPSIS",), CELL_BOX + (CLIP,), "list cell kind 'text', fixed 56 px clipped cell"),
    ("'Txt_MnJobName_%d'", ("add_role_pages.py", r"'Txt_MnJobName_%d'", None, ELL_ANY), ("add_role_pages.py", r"'Txt_MnJobName_%d'", None, FILL), "Miners job name, fill in Row_MnJobHd (no ellipsis)"),
    ("'Txt_MnJobRate_%d'", ("add_role_pages.py", r"'Txt_MnJobRate_%d'", None, ELL_ANY), ("add_role_pages.py", r"'Txt_MnJobRate_%d'", None, FILL), "Miners job rate: plain label in VBox Col_MnJobCol_i (no fill, no clip)"),
    ("'Txt_MnJobSub_%d'", ("add_role_pages.py", r"'Txt_MnJobSub_%d'", None, ELL_ANY), ("add_role_pages.py", r"'Txt_MnJobSub_%d'", None, FILL), "Miners job sub line: plain label in VBox Col_MnJobCol_i (no fill, no clip)"),
    ("'Txt_MnJobDock_%d'", ("add_role_pages.py", r"'Txt_MnJobDock_%d'", None, ELL_ANY), ("add_role_pages.py", r"'Txt_MnJobDock_%d'", None, FILL), "Miners job dock line: plain label in VBox Col_MnJobCol_i (no fill, no clip)"),
    ("'Txt_RlMDockName_%d'", ("add_role_pages.py", r"'Txt_RlMDockName_%d'", None, ELL_ANY), ("add_role_pages.py", r"_clip\(_btn\(w, 'Btn_RlMDockName_%d'", None, CLIP), "dock name: _ell, inside clipped fill button"),
    ("'Txt_RlMDockKindLbl_%d'", ("add_role_pages.py", r"'Txt_RlMDockKindLbl_%d'", None, ELL_ANY), ("add_role_pages.py", r"_clip\(_sz\(w, 'Sz_RlMDockKind_%d'", None, CLIP), "dock kind label: _ell, fixed 130 px clipped SizeBox"),
    ("'Txt_AtkSecName_%d'", ("add_role_pages.py", r"'Txt_AtkSecName_%d'", None, ELL_ANY), ("add_role_pages.py", r"_clip\(_sz\(w, 'Sz_AtkSecName_%d'", None, CLIP), "attackers sector name: no _ell / ellipsis (parent is clipped fill SizeBox)"),
    ("'Txt_SecName_%d'", ("add_fleet_window.py", r"'Txt_SecName_%d'", None, ELL_ANY), ("add_fleet_window.py", r"'Sz_SecName_%d' % i, 'Row_SecCols_%d' % i, None, None, fill=1\.0", None, FILL), "sector name: _ell, fill SizeBox"),
    ("'Txt_SecSt_%d'", ("add_fleet_window.py", r"'Txt_SecSt_%d'", None, ELL_ANY), ("add_fleet_window.py", r"'Txt_SecSt_%d'", None, FILL), "sector status: _ell, fill slot in Row_SecOres"),
]


def _load_pak():
    files = {}
    if os.path.isdir(PAK_DIR):
        for fn in sorted(os.listdir(PAK_DIR)):
            if fn.endswith(".py"):
                with open(os.path.join(PAK_DIR, fn), encoding="utf-8", errors="replace") as fh:
                    files[fn] = fh.read().splitlines()
    return files


def _span(files, fname, start, end=None):
    """(lineno, text) of the first line matching start; end None = that line, else the block up to the next end match"""
    lines = files.get(fname, [])
    for i, ln in enumerate(lines):
        if re.search(start, ln):
            if end is None:
                return i + 1, ln
            for j in range(i + 1, len(lines)):
                if re.search(end, lines[j]):
                    return i + 1, "\n".join(lines[i:j])
            return i + 1, "\n".join(lines[i:])
    return 0, ""


def _where(files, literal):
    for fn, lines in files.items():
        for i, ln in enumerate(lines):
            if literal in ln:
                return "%s:%d" % (fn, i + 1)
    return None


def run_pak_ellipsis():
    files = _load_pak()
    if not files:
        FAILS.append("pak_ellipsis")
        print("FAIL pak_ellipsis: no scripts at %s" % PAK_DIR)
        return
    failing = []
    for literal, ell, cont, note in PAK_WIDGETS:
        name = literal.strip("'")
        built = _where(files, literal)
        if built is None:
            FAILS.append(name)
            failing.append(name)
            print("FAIL %s: not built by any pak script" % name)
            continue
        reasons = []
        el, et = _span(files, ell[0], ell[1], ell[2] if len(ell) == 4 else None)
        if ell[2] is None and el:  # direct statement: report the builder line, not the first literal hit (may be a print)
            built = "%s:%d" % (ell[0], el)
        if el == 0:
            reasons.append("builder for ellipsis check not found")
        elif not re.search(ell[-1], et):
            reasons.append("no ELLIPSIS (%s:%d)" % (ell[0], el))
        cl, ct = _span(files, cont[0], cont[1], cont[2] if len(cont) == 4 else None)
        if cl == 0:
            reasons.append("container check not found")
        elif not re.search(cont[-1], ct):
            reasons.append("not in Fill slot or clipped SizeBox (%s:%d)" % (cont[0], cl))
        if reasons:
            FAILS.append(name)
            failing.append(name)
            print("FAIL %s: %s; built at %s; %s" % (name, "; ".join(reasons), built, note))
        else:
            print("ok %s (built at %s; ELLIPSIS + fill/clip)" % (name, built))
    print("pak_ellipsis: %d widgets, %d failing: %s" % (len(PAK_WIDGETS), len(failing), ", ".join(failing) or "none"))


# ---- S7: minimum list widths fit the minimum window (listutil.lua LU.LISTS, P.MINV_W) -------
# need = non-optional fixed px + min of each fill column; inner = list width at MINV_W (frac lists) or the fixed modal, at S = 1.0 and 1.5 (PCT_MAX)
MINW_DRIVER = r'''
local LU = dofile("@SRC@listutil.lua")
print(string.format("CONST %d %d %d", LU.MINV_W, LU.WIN_PAD, LU.MINV_H))
for group, map in pairs(LU.HEADS) do for k, name in pairs(map) do print("HEAD " .. group .. " " .. k .. " " .. name) end end
for name, L in pairs(LU.LISTS) do
  local need = 0
  for _, c in ipairs(L.cols) do if not c.opt then need = need + (c.px or c.min) end end
  for _, S in ipairs({ 1.0, LU.PCT_MAX / 100 }) do
    local inner = L.fixed and (math.floor(L.fixed / S) - L.pad) or (math.floor((LU.MINV_W - LU.WIN_PAD) * L.frac) - L.pad)
    print(string.format("MINW %s %.1f %d %d", name, S, need, inner))
  end
end
print("N_DONE")
'''


def run_min_width():
    lua = find_lua()
    if not lua:
        FAILS.append("min_width")
        print("FAIL min_width: lua.exe not found")
        return
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "minw.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(MINW_DRIVER.replace("@SRC@", SCR.replace("\\", "/") + "/"))
        r = subprocess.run([lua, drv], capture_output=True, text=True, encoding="utf-8", timeout=30)
    out = r.stdout.splitlines()
    if r.returncode != 0 or "N_DONE" not in out:
        FAILS.append("min_width")
        print("FAIL min_width: driver error: " + (r.stderr or "no output").strip())
        return
    minv_w, win_pad = 0, 0
    opt_head = set(re.findall(r"'(Sz_\w+)'", re.search(r"OPT_HEAD = \((.*?)\)", open(os.path.join(PAK_DIR, "add_role_pages.py"), encoding="utf-8").read(), re.S).group(1)))
    for line in out:
        p = line.split()
        if p[:1] == ["CONST"]:
            minv_w, win_pad = int(p[1]), int(p[2])
        elif p[:1] == ["HEAD"]:
            if p[3] in opt_head:
                print("ok head %s.%s = %s (var=True in OPT_HEAD)" % (p[1], p[2], p[3]))
            else:
                FAILS.append("head " + p[3]); print("FAIL head %s: not in OPT_HEAD (add_role_pages.py)" % p[3])
        elif p[:1] == ["MINW"]:
            name, S, need, inner = p[1], float(p[2]), int(p[3]), int(p[4])
            tag = "min_width %s@%.1f need %d <= inner %d (MINV_W %d - WIN_PAD %d = %d)" % (name, S, need, inner, minv_w, win_pad, minv_w - win_pad)
            if need <= inner and need <= minv_w - win_pad:
                print("ok " + tag)
            else:
                FAILS.append("min_width " + name)
                print("FAIL " + tag)


if __name__ == "__main__":
    run()
    run_pak_ellipsis()
    run_min_width()
    sys.exit(1 if FAILS else 0)
