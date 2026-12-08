"""Fleet UI static checks (plain CPython, no UE, no game needed).

  python -I tests\\test_fleet_ui.py     prints "ok name" / "FAIL name: detail" per check, exit 1 on any FAIL

Name check (f): a name in fleet_ui.lua M.NAMES passes when it is a quoted literal in one of the three python
generators, or when it is built from a role/class token (Defend, Haul, Attack, Escort, All, Miner, ...) and every
alphabetic piece of its prefix (before the token) and the token itself appear in the generator text.
"""
import shutil
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCR = os.path.join(ROOT, "mods", "FleetUI", "Scripts")
UE =os.path.join(ROOT, "ue", "MiningUnitUI", "scripts")
STUBS = os.path.join(SCR, "fleet_stubs.lua")
FLEET = os.path.join(SCR, "fleet_ui.lua")
CORE = os.path.join(SCR, "ui_core.lua")
FLEET_MAIN = os.path.join(SCR, "main.lua")
FLEET_WIN = os.path.join(SCR, "fleet_win.lua")
UICOMP = os.path.join(UE, "uicomp.py")
PY_FILES = [os.path.join(UE, n) for n in ("add_fleet_window.py", "add_role_pages.py", "uicomp.py")]
NEW_FILES = [STUBS, FLEET, CORE] + PY_FILES
GEN_TOKENS = ("Mine", "Defend", "Haul", "Attack", "Escort", "All", "Miner", "Hauler", "Fighter", "Frigate", "Capital")
SECRET_RE = re.compile(r"TODO|FIXME|XXX|(?i:password|passwd|api[_-]?key|secret|private key)"
                       r"|gh[pousr]_[A-Za-z0-9]{20,}|sk-[A-Za-z0-9]{20,}")
FAILS = []


def read(p):
    with open(p, encoding="utf-8") as f:
        return f.read()


def report(name, problems):
    if problems:
        print("FAIL " + name + ": " + "; ".join(problems))
        FAILS.append(name)
    else:
        print("ok " + name)


def check_demo_flag():  # (a)
    ok = re.search(r"^fleet\.FLEET_DEMO\s*=\s*false\s*$", read(STUBS), re.M)
    report("fleet_demo_false", [] if ok else ["no 'fleet.FLEET_DEMO = false' literal in fleet_stubs.lua"])


def check_no_game_paths():  # (b)
    bad = [os.path.basename(p) for p in (STUBS, FLEET, CORE) if "/Game/" in read(p)]
    report("no_game_paths", ["'/Game/' found in " + ", ".join(bad)] if bad else [])


def check_stub_calls():  # (c)
    stubs = read(STUBS)
    defined = set(re.findall(r"^function fleet\.([A-Za-z_]\w*)\(", stubs, re.M))
    data = set(re.findall(r"^fleet\.([A-Za-z_]\w*)\s*=", stubs, re.M))
    called = set(re.findall(r"\bFS\.([A-Za-z_]\w*)", read(FLEET)))
    missing = sorted(n for n in called if n not in defined and n not in data)
    report("stub_calls_defined", ["fleet_ui.lua uses stub(s) not in fleet_stubs.lua: " + ", ".join(missing)]
           if missing else [])


def check_stub_log():  # (d)
    txt = read(STUBS)
    problems = []
    if '"FLEET STUB"' not in txt:
        problems.append('no "FLEET STUB" literal')
    if not re.search(r"print\(TAG \.\. ", txt):
        problems.append("stub() does not print through TAG")
    report("stub_log_tag", problems)


def check_fleet_main():  # (h)
    txt = read(FLEET_MAIN)
    report("fleet_main_keys", [k for k in ("Key.F5", "Key.ESCAPE") if k not in txt])


def check_close_name():  # (i)
    m = re.search(r"M\.NAMES = \{(.*?)\n\}", read(FLEET), re.S)
    ok = m and "Btn_FlClose" in m.group(1)
    report("close_btn_in_names", [] if ok else ["Btn_FlClose not in fleet_ui.lua M.NAMES"])


def check_fleet_win():  # (j)
    problems = []
    if not os.path.exists(FLEET_WIN):
        problems.append("fleet_win.lua missing")
    elif "wbp_loader" in read(FLEET_WIN):
        problems.append("fleet_win.lua mentions wbp_loader")
    else:
        w, u = read(FLEET_WIN), read(os.path.join(SCR, "fleet_ui.lua"))
        for s in ("require", "mscore_wbp", "ship_hologram", "item_icon", "MSCore"):
            if s not in w: problems.append("fleet_win.lua lacks " + s)
        for s in ("fleet_ship_entry", "DMSPlayerShipObject", "ShipHologram", 'require "mscore"', 'require("mscore")', 'pcall(require, "mscore")'):
            if s in w: problems.append("fleet_win.lua mentions " + s)
        for s in ("S.icons", "api.shipIcons", "RemoveEntry"):
            if s in u: problems.append("fleet_ui.lua mentions " + s)
        for s in ("api.shipHolo(", "api.itemIcon(", "S.holoPending"):
            if s not in u: problems.append("fleet_ui.lua lacks " + s)
        for s in ("S.holo[", "S.holo =", "holo = setmetatable", "FindAllOf"):
            if s in u: problems.append("fleet_ui.lua mentions " + s)
        if re.search(r"S\.\w+\s*=\s*tex", u): problems.append("fleet_ui.lua stores a texture in S")
        if "set_ship_hologram" in w or "set_item_icon" in w: problems.append("fleet_win.lua uses old wrapper")
    report("fleet_win", problems)


def check_gt_loops():  # FleetUI loops run on the game thread (M.loopGT / loopGT), never LoopAsync (Lua state race, crash 2026-11-23)
    pr = []
    for fn in sorted(os.listdir(SCR)):
        if fn.endswith(".lua") and "LoopAsync" in read(os.path.join(SCR, fn)): pr.append(fn + " still has LoopAsync")
    w = read(FLEET_WIN)
    if "function M.loopGT(" not in w or "LoopInGameThreadWithDelay" not in w or "CancelDelayedAction" not in w: pr.append("fleet_win.lua M.loopGT helper missing")
    for fn in ("dock_filter.lua", "renamer.lua"):
        if "local function loopGT(" not in read(os.path.join(SCR, fn)): pr.append(fn + " loopGT helper missing")
    for head in ("local function modalWatch(", "local function sectorWatch(", "local function startPrewarm(", "local function startLoop("):
        body = lua_body(w, head)
        if "ExecuteInGameThread" in body or "M.loopGT(" not in body: pr.append(head + " is not a game-thread loop")
    if w.count("M.loopGT(250") != 3 or "M.loopGT(PW_LOOP" not in w or "M.loopGT(500" not in w: pr.append("expected 5 loopGT call sites (250 x3, PW_LOOP, 500)")
    if "UnregisterHook(" in w: pr.append("hook must never be unregistered")
    pp = lua_body(w, "local function onPrepass(")
    gate = pp.find("PAINTING or next(BTN) == nil or not S.shown")
    natives = [i for i in (pp.find("self:get()"), pp.find("GetAddress"), pp.find("GetFullName")) if i >= 0]
    if gate < 0 or not natives or gate > min(natives): pr.append("onPrepass must bail before self:get/GetAddress/GetFullName")
    if 'step("prepass n=" .. PREN)' not in pp: pr.append("onPrepass prepass counter journal missing")
    if not re.search(r"local function step\(name\).*io\.stdout:flush", w): pr.append("step() must flush")
    report("gt_loops", pr)


def check_dock_filter():  # slice L1: AUTO-FILTER applier lives in FleetUI (dock_filter.lua), loaded before fleet_win
    problems = []
    dfp = os.path.join(SCR, "dock_filter.lua")
    if not os.path.exists(dfp):
        problems.append("dock_filter.lua missing")
    else:
        df = read(dfp)
        for s in ("DockFilter", "set_dock_filter"):
            if s not in df: problems.append("dock_filter.lua lacks " + s)
    m = read(FLEET_MAIN)
    if "dock_filter.lua" not in m or not m.index("dock_filter.lua") < m.index("local okW"):
        problems.append("main.lua must load dock_filter.lua before the fleet_win load")
    if 'require "mscore"' in read(FLEET_WIN): problems.append("fleet_win.lua has require \"mscore\"")
    report("dock_filter", problems)


def check_tex_lifetime():  # model of the ask-every-paint rule (not the Lua itself)
    class Prov:
        def __init__(s): s.h = object()
        def refresh(s): s.h = object()
        def get(s): return s.h
    p, used = Prov(), []
    paint = lambda: used.append(p.get())
    paint(); old = used[-1]
    p.refresh(); paint()
    ok = used[-1] is p.h and used[-1] is not old
    report("tex_lifetime_model", [] if ok else ["painter used a stale handle"])


def check_img_guard():  # (k)
    txt = read(UICOMP)
    m = re.search(r"def _img\(.*?(?=\ndef )", txt, re.S)
    ok = m and "ValueError" in m.group(0)
    report("img_guard", [] if ok else ["uicomp.py _img has no ValueError guard"])


def check_img_icons():  # (l)
    bad = []
    for p in PY_FILES:
        for i, line in enumerate(read(p).splitlines(), 1):
            if line.lstrip().startswith("def "):
                continue
            # 4th positional arg (icon) of _img(w, name, parent, icon, ...) must not be None
            if re.search(r"_img\(\s*[^,()]+,\s*[^,]+,\s*[^,]+,\s*None\s*[,)]", line):
                bad.append("%s:%d" % (os.path.basename(p), i))
    report("img_icon_not_none", ["_img( with icon None at " + ", ".join(bad)] if bad else [])


def generated_ok(name, py_text):
    if name in REMOVED:   # a removed widget never passes as 'generated'
        return False
    for tok in GEN_TOKENS:
        if tok in name:
            prefix = name.split(tok, 1)[0]
            pieces = re.findall(r"[A-Z][a-z]*|[a-z]+", prefix)
            return tok in py_text and all(p in py_text for p in pieces)
    return False


def loop_ok(name, py_text):
    # names the python builds in loops: Opt_Modal_%d / Txt_ModalC1_%d, Txt_FlStat<Next|Speed> via 'Txt_FlStat' + k
    m = re.match(r"(Btn|Txt)_(Rl|Es|Fl|Gn)EmergencyStop$", name)   # estop(w, pre, ...) builds them from 'Btn_%sEmergencyStop'
    if m:
        # Gn = General tab footer (add_role_pages footer(main, 'Gn', ...), e-stop only)
        extra = {"Fl": "estop(main, 'Fl'", "Gn": "footer(main, 'Gn'"}.get(m.group(2), "")
        return ("'%s_%%sEmergencyStop'" % m.group(1)) in py_text and (not extra or extra in py_text)
    # Txt_RsLine_1..8 (Reason box) and Txt_LgLine_1..30 (Log dialog): one loop each, '%d' suffix
    m = re.match(r"Txt_(Rs|Lg)Line_\d+$", name)
    if m:
        return ("'Txt_%sLine_%%d'" % m.group(1)) in py_text
    # round 4 designer pools (add_role_pages.py / add_fleet_window.py): the generator must hold the same format string
    m = re.match(r"(Opt_Sec|Bdr_SecCur|Row_SecOres|Bdr_RlHStepBg|Txt_RlHStepNo|Edt_RlHStepAmt|Btn_RlHStepIf|Txt_RlHStepIf|Txt_RlHStepSum|Sel_RlHStepDock|Sel_RlHStepItem|Img_RlHStepItemImg)_\d+$", name)
    if m:
        return ("'%s_%%d'" % m.group(1)) in py_text
    m = re.match(r"Txt_Sec(Name|Id|Dist)_\d+$", name)
    if m:
        return ("'Txt_Sec%s_%%d'" % m.group(1)) in py_text   # add_fleet_window cell generator (Sz_Sec<Col>_%d > Txt_Sec<Col>_%d)
    m = re.match(r"(Btn_\w+)_Sz$", name)   # uicomp sized_button(w, '<Btn>', ...) builds the SizeBox '<Btn>_Sz'
    if m:
        return ("'%s'" % m.group(1)) in py_text and "sized_button" in py_text
    if re.match(r"(Btn|Txt)_FlChip_\d+$", name):   # chip slots built in one loop: 'Btn_FlChip' + '_%d' % k_
        return ("'%s_FlChip' + " % name.split("_")[0]) in py_text and "'_%d' % k_" in py_text
    if re.match(r"Img_SecOre_\d+_\d+$", name):
        return "'Img_SecOre_%d_%d'" in py_text
    if re.match(r"Sel_RlHStepAct_\d+$", name):
        return "sel_z(w, 'RlHStepAct_%d'" in py_text
    m = re.match(r"Btn_RlHStep(Up|Dn|Del)_\d+$", name)
    if m:
        return "'Btn_RlHStep%s_%d'" in py_text and ("('%s'," % m.group(1)) in py_text
    m = re.match(r"Sel_RlHCond(Scope|Op|Mode)$", name)
    if m:
        return ("sel_z(w, 'RlHCond%s'" % m.group(1)) in py_text
    if re.match(r"(Opt_Modal|Txt_ModalC1)_\d+$", name):
        return ("'%s_%%d'" % name.rsplit("_", 1)[0]) in py_text
    if re.match(r"(Row_RlHItem|Img_RlHItemImg|Txt_RlHItemTxt|Txt_RlHItemAmt|Btn_RlHItemDel|Txt_RlHItemDelTxt|Img_ModalIcon|Row_PmRow|Txt_PmName|Btn_PmDel|Img_PmDelImg|Row_RlHRule|Chk_RlHRuleOn|Txt_RlHRuleTxt)_\d+$", name):
        return ("'%s_%%d'" % name.rsplit("_", 1)[0]) in py_text
    m = re.match(r"(Btn_RlMDockHdr)_\d+$", name)   # add_role_pages: 'Btn_RlMDockHdr_%d' % i (pooled dock group header)
    if m:
        return ("'%s_%%d'" % m.group(1)) in py_text
    m = re.match(r"Btn_RlHRule(Up|Dn|Del)_\d+$", name)   # built as 'Btn_RlHRule%s_%d' % (k, i) over ('Up','Dn','Del')
    if m:
        return "'Btn_RlHRule%s_%d'" in py_text and ("('%s'," % m.group(1)) in py_text
    m = re.match(r"(?:Sel|Sz|Edt)_(RlH(?:Add|R)\w+?)(?:_Sz)?$", name)   # sel_in(w, '<key>', ...) / edit_in(w, '<key>', ...) build Sel_/Sz_/Edt_<key>(_Sz)
    if m:
        return ("'%s'" % m.group(1)) in py_text and ("sel_in" in py_text or "edit_in" in py_text)
    if name in ("Sz_FgArrowOpen", "Sz_FgArrowShut"):   # uicomp group header icon_arrow: Sz_<base[4:]>Open > <base>Open
        return "icon_arrow" in py_text and "Img_FgArrow" in py_text
    m = re.match(r"Img_RlMFuel(Hydrogen|Warp|Deuterium)$", name)   # add_role_pages: k = 'RlMFuel' + g ; _ship_img(w, 'Img_' + k, ...)
    if m:
        return "'Img_' + k" in py_text and "'RlMFuel' + g" in py_text and ("'%s'" % m.group(1)) in py_text
    if re.match(r"Txt_DetLog_\d+$", name):
        return "'Txt_DetLog_%d'" in py_text
    m = re.match(r"(Til_DetC|Img_DetCI|Txt_DetCA|Bdr_DetCS|Row_DetG)_\d+$", name)
    if m:
        return ("'%s_%%d'" % m.group(1)) in py_text
    m = re.match(r"(Row_CdRow|Btn_CdConn|Txt_CdConn|Txt_CdUnit|Edt_CdVal|Btn_CdDel|Img_CdItemImg|Sel_CdItem|Txt_SelCdItem)_\d+$", name)   # Pnl_Cond pooled rows, '<base>_%d' % i
    if m:
        return ("'%s_%%d'" % m.group(1)) in py_text
    m = re.match(r"(?:Sel_|Txt_Sel)(CdSubj|CdOp)_\d+$", name)   # sel_z(main, 'CdSubj_%d' % i, ...)
    if m:
        return ("'%s_%%d'" % m.group(1)) in py_text
    m = re.match(r"(Btn_FlJob|Txt_FlJob[ABC])_\d+$", name)   # S6 Mining jobs pooled rows, 'Btn_FlJob_%d' / 'Txt_FlJob%s_%d' % (c, i)
    if m:
        return ("'Btn_FlJob_%d'" if m.group(1) == "Btn_FlJob" else "'Txt_FlJob%s_%d'") in py_text
    m = re.match(r"PB_Det(Power|Hull|Shield|Cargo)$", name)
    if m:
        return "'PB_Det' + key" in py_text and ("('%s'," % m.group(1)) in py_text
    return name in ("Txt_FlStatNext", "Txt_FlStatSpeed") and "'Txt_FlStat' + k" in py_text


def role_key_ok(name, py_text):
    # Sel_/Edt_/Chk_Rl<letter><key>: allowed only when add_role_pages has <key> under that role letter
    m = re.match(r"(?:Sel|Edt|Chk|Btn)_Rl([DHAE])([A-Za-z]\w*)$", name)
    if not m:
        return False
    letter, key = m.groups()
    head = re.search(r"\('\w+', '%s', \[" % letter, py_text)
    if not head:
        return False
    nxt = re.search(r"\('\w+', '[A-Z]', \[", py_text[head.end():])
    section = py_text[head.end():head.end() + nxt.start()] if nxt else py_text[head.end():]
    return ("('%s', '" % key) in section


def check_names_in_py():  # (f)
    m = re.search(r"M\.NAMES = \{(.*?)\n\}", read(FLEET), re.S)
    names = re.findall(r"\"([A-Za-z_]\w*)\"", m.group(1)) if m else []
    py_text = "\n".join(read(p) for p in PY_FILES)
    quoted = set(re.findall(r"['\"]([A-Za-z_]\w*)['\"]", py_text))
    literal = [n for n in names if n in quoted]
    pattern = [n for n in names if n not in quoted and (generated_ok(n, py_text) or role_key_ok(n, py_text) or loop_ok(n, py_text)
               or (n.endswith("_Cell") and n[:-len("_Cell")] in quoted))]
    missing = [n for n in names if n not in quoted and n not in pattern]
    print("info names_in_py: %d in M.NAMES, %d literal, %d pattern-allowed (%s)"
          % (len(names), len(literal), len(pattern), ", ".join(pattern) or "-"))
    report("names_in_py", ["missing from add_fleet_window/add_role_pages/uicomp: " + ", ".join(missing)]
           if (missing or not names) else [])


def check_no_secrets():  # (g)
    bad = []
    for p in NEW_FILES:
        for i, line in enumerate(read(p).splitlines(), 1):
            if SECRET_RE.search(line):
                bad.append("%s:%d" % (os.path.basename(p), i))
    report("no_todo_secrets", ["hit in " + ", ".join(bad)] if bad else [])


def check_engine_hooks():  # (m)
    txt = read(STUBS)
    miss = [n for n in ("MiningCmd.txt", "FleetShips.txt", "ship_enable", "ship_disable") if n not in txt]
    report("stubs_engine_names", ["missing " + ", ".join(miss)] if miss else [])
    report("stubs_demo_still_false", [] if "fleet.FLEET_DEMO = false" in txt else ["FLEET_DEMO literal gone"])
    report("stubs_parse_cols", [] if all(("r[%d]" % i) in txt for i in (7, 8, 9)) and "parse_assign(r[10])" in txt else ["r[7..9] or assign r[10] not parsed"])
    report("stubs_fields", [] if all(k in txt for k in ("hull = pc(", "shield = pc(", "cargo = pc(")) else ["hull/shield/cargo fields missing"])
    report("stubs_no_class", [] if "class =" not in txt else ["class field still in stubs"])
    ui = read(FLEET)
    report("ui_no_cargo_nil_guard", [] if 'api.setVis(f("Txt_FrNoCargo"), hasCargo and 1 or 0)' in ui else ["NoCargo not under nil guard"])
    report("ui_hull_shield_text", [] if ui.count("hsPct(s)") >= 2 else ["hull/shield text missing"])
    report("stubs_no_game_path", ["'/Game/' in fleet_stubs.lua"] if "/Game/" in txt else [])


def check_pool():  # crash fix 2026-11-20: pool entries, never RemoveEntry
    lua = [os.path.join(SCR, n) for n in os.listdir(SCR) if n.endswith(".lua")]
    bad = [os.path.basename(p) for p in lua if "RemoveEntry" in read(p)]
    report("pool_no_remove_entry", ["RemoveEntry in " + ", ".join(bad)] if bad else [])
    win = read(FLEET_WIN)
    creates = [m.start() for m in re.finditer(r"BP_CreateEntry", win)]
    loop = re.search(r"while #st.ents < cap do(.*?)\n  end\n", win, re.S)
    inside = loop and all(loop.start(1) <= c < loop.end(1) for c in creates)
    report("pool_create_guarded", [] if creates and inside else ["BP_CreateEntry not only inside 'while #st.ents < cap'"])
    report("pool_collapse_path", [] if "setVis(r.w, 1)" in win and "setVis(r.w, 0)" in win else ["setVis(r.w, 0/1) missing"])
    pp = re.search(r"local function onPrepass\(self\)(.*?)\nend\n", win, re.S)
    report("pool_prepass_pcall", [] if pp and "pcall(function()" in pp.group(1) and "ok(wdg)" in pp.group(1) else ["onPrepass not pcall/ok guarded"])
    # model of the pool loop: n = 8, 0, 8
    ents, creates_n, removes, vis = 0, 0, 0, []
    for n in (8, 0, 8):
        while ents < n:
            ents += 1
            creates_n += 1
        vis.append(sum(1 for i in range(1, ents + 1) if i <= n))
    report("pool_model", [] if (removes, creates_n, vis) == (0, 8, [8, 0, 8]) else ["model %r" % ((removes, creates_n, vis),)])


def bind_body(txt, head):  # one bind_button block: head up to the next two-space-indented 'end)'
    i = txt.find(head)
    return txt[i:txt.find("\n  end)", i)] if i >= 0 else ""


def check_select_all():  # slice H
    ui = read(FLEET)
    py_text = "\n".join(read(q) for q in PY_FILES)
    report("sel_labels", [] if "Select all" in py_text and "Unselect all" in py_text else ["Select all / Unselect all text missing in the WBP py scripts"])
    report("sel_toggle_filtered", [] if "ipairs(inFilter(shipsNow())) do ids[#ids + 1]" in ui and "selectAll(ids)" in ui and "clsFilter" not in ui else ["Select all not over the visible ships"])
    report("sel_all_unsel_bound", [] if 'UI.bind_button(pf, "Btn_FlSelAll"' in ui and 'UI.bind_button(pf, "Btn_FlUnselAll"' in ui and "Btn_FlUnselectAll" not in ui and "actionLabel" not in ui else ["Btn_FlSelAll/Btn_FlUnselAll not bound, or old Btn_FlUnselectAll/actionLabel left"])
    ua = bind_body(ui, 'UI.bind_button(pf, "Btn_FlUnselAll"')
    report("unsel_visible_only", [] if "inFilter(shipsNow())" in ua and "setSel(sh.id, false)" in ua and "FS.unselect_all()" in ua and "not next(S.sel)" in ua else ["Unselect all: untick visible ships, FS.unselect_all only when nothing is left"])
    report("set_filter_pure", [] if "clearSel" not in ui and "clearSel" not in lua_body(ui, "local function setFilter(") else ["setFilter still clears the selection"])
    report("sel_ids_all_ticked", [] if "local function selIds() return idsOf(shipsNow()) end" in ui else ["selIds must be all ticked ships (no filter)"])
    report("chip_active_gold", [] if 'bgOf(btn, active and "#F2C14E" or "#333333")' in ui and 'UI.tint(txt, active and "#1A1A1A" or "#4FC3C3")' in lua_body(ui, "local function chipPaint(") else ["chipPaint active colour"])
    report("haul_clear_confirm", [] if all(x in ui for x in ('"Btn_RlHClear"', '"Txt_RlHClear"', "Click again to confirm", "Remove all steps", "S.clrAt = os.clock()", "S.clrAt = nil")) and "S.clrAt and os.clock() - S.clrAt >= 3" in lua_body(ui, "function M.tick(") and "Click again to confirm" in lua_body(ui, "local function paintHaul(") else ["haul clear two-click confirm missing"])
    tk = lua_body(ui, "function M.tick(")
    report("fgpoll_before_throttle", [] if "pcall(M.fgPoll)" in tk and tk.find("pcall(M.fgPoll)") < tk.find("S.tAt < ") and "M.fgPoll()" not in lua_body(ui, "function M.pollChecks(") else ["header select poll must run every tick, before the 1 s throttle, and not in pollChecks"])
    de_ = lua_body(ui, "function M.deRepaint(")
    report("de_autofilter_box_in_modal", [] if '{ "Chk_DeAutoFilter", "autof" }' in ui and 'api.setVis(pp("Row_DeAuto"), de.dk == "ore" and 0 or 1)' in de_ else ["dock edit modal must have the AUTO-FILTER box (ore docks only), polled via DE_CHK"])
    report("card_filter_box_gone", [n for n in ("Chk_RlMDockAutoFilter", "Txt_RlMDockAutoFilterLbl", "pollPool") if n in ui])
    report("old_role_bar_gone", [n for n in ("Btn_FlApply", "Sel_FlRole", "Btn_FlNewGroup", "Btn_FlFleetOpen", "Txt_FlApply", "Txt_FlFleetOpen") if n in ui])
    be = lua_body(ui, "local function bindFleetEntry(")
    fa = bind_body(be, 'UI.bind_button(f, "Btn_FlAdd"')
    report("row_add_bound", [] if fa and "r.item.id" in fa and "selIds" not in fa and "hint(tostring(why))" in fa and "S.hint = tostring" not in fa and "FS.fleet_open_assign(" in fa else ["Btn_FlAdd must use only this row's ship id, never selIds()"])
    prow = lua_body(ui, "local function paintRow(")
    report("row_add_caps", [] if 'S.fleetAssignCaps == "ok"' in prow and 'api.setVis(f("Sz_FlAdd")' in prow and "tostring(S.fleetAssignCaps)" in prow and "FS.fleet_assign_caps" not in prow and "S.fleetAssignCaps = " in lua_body(ui, "local function fleetsRefresh(") else ["Sz_FlAdd must follow cached fleetAssignCaps and be in the row signature"])
    report("row_role_sel_bound", [] if 'UI.bind_button(f, "Btn_FrSel"' in be and 'UI.bind_button(f, "Btn_FrRole"' in be and "Btn_FrRowHit" not in ui and "pickRoleModal" in be and "\nlocal pickRoleModal, hint" in ui else ["Btn_FrSel/Btn_FrRole not bound or pickRoleModal not forward-declared"])
    report("sel_toggle_border", [] if "SetRenderScale" not in ui and "Bdr_FrSelOn" in ui and "Chk_FrSel" not in ui else ["selection marker must be Bdr_FrSelOn, no checkbox, no SetRenderScale"])
    report("sel_no_remove_entry", ["RemoveEntry"] if "RemoveEntry" in ui else [])

    def toggle(n, sel):  # model of the handler rule: returns new selected count
        if n == 0 and sel == 0:
            return 0
        return n if sel == 0 else 0
    report("no_cls_filter", [] if "clsFilter" not in ui and "S.cls" not in ui else ["clsFilter or S.cls still present"])
    report("cls_strip_hidden", [] if 'hideStrip(pf, "FlCls"' in ui and all(('p("%s" .. ' % n) in ui for n in ("Btn_", "Bdr_", "Txt_")) else ["class strip not hidden"])
    report("sel_toggle_model", [] if (toggle(5, 0), toggle(5, 2), toggle(0, 0)) == (5, 0, 0) else ["model wrong"])


def parse_detail(lines):  # python model of fleet.detail(): line 1 id|speed|energy|hull|hullmax|shield|shieldmax|used|cap|lp, then name|amount|key
    if not lines:
        return None
    row = lines[0].split("|")

    def v(i):
        try:
            x = float(row[i])
        except (IndexError, ValueError):
            return None
        return x if x >= 0 else None
    d = {"id": row[0], "speed": v(1), "energy": v(2), "hull": v(3), "hullmax": v(4), "shield": v(5), "shieldmax": v(6),
         "used": v(7), "cap": v(8), "lowpower": len(row) > 9 and row[9] == "1", "items": []}
    for ln in lines[1:]:
        it = ln.split("|")
        d["items"].append((it[0], float(it[1]) if len(it) > 1 else 0, it[2] if len(it) > 2 else None))
    return d


def lua_body(txt, head):  # text of a lua function from 'head' to the next top-level 'end'
    m = re.search(re.escape(head) + r"(.*?)^end", txt, re.S | re.M)
    return m.group(1) if m else ""


def check_details():  # slice B2-S3: ship Details panel + row click
    stubs, ui, py = read(STUBS), read(FLEET), read(PY_FILES[0])
    names = re.findall(r"\"([A-Za-z_]\w*)\"", re.search(r"M\.NAMES = \{(.*?)\n\}", ui, re.S).group(1))
    used = set(re.findall(r'(?:f|fe|pd)\("([A-Za-z_]\w*)"\)', ui)) | set(re.findall(r'"(Btn_Fr(?:RowHit|Details)|Btn_DetClose|Btn_DetLogToggle)"', ui))
    used |= {"Txt_DetLog_%d" % i for i in range(1, 11)} if '"Txt_DetLog_" .. i' in ui else set()
    miss = sorted(n for n in used if n.startswith(("Btn_Fr", "Txt_Fr", "Pnl_Det", "Txt_Det", "PB_Det", "Img_Det", "Img_Fc", "Txt_Fc", "Bdr_Det", "Dyn_Det", "Btn_Det")) and n not in names)
    report("det_names_in_NAMES", ["not in M.NAMES: " + ", ".join(miss)] if miss else [])
    report("det_stub_strings", [] if '"ship_detail"' in stubs and "FleetShipDetail.txt" in stubs and "MiningLog.txt" in stubs else ["ship_detail / FleetShipDetail.txt missing in stubs"])
    report("det_bound", [] if 'UI.bind_button(f, "Btn_FrSel"' in ui and 'UI.bind_button(f, "Btn_FrRole"' in ui and 'UI.bind_button(f, "Btn_FrDetails"' in ui else ["row buttons not bound"])
    cols = re.search(r"FLEET_COLS = \[(.*?)\)\]", py, re.S).group(1) + ")"
    report("det_button_last_col", [] if re.findall(r"\('(\w+)', '", cols)[-2:] == ["Btn_FrDetails", "Btn_FrCog"] else ["Btn_FrDetails not before Btn_FrCog (last)"])
    report("det_no_remove_entry", ["RemoveEntry"] if "RemoveEntry" in ui + read(FLEET_WIN) else [])
    sends = ui.count("FS.ship_detail(")
    report("det_sent_only_open_close", [] if sends == 2 and "FS.ship_detail(" not in lua_body(ui, "function M.tick()") + lua_body(ui, "function repaintDetailBody()")
           and "setDetail(" not in lua_body(ui, "function M.tick()") and "FS.ship_detail(0) end" in lua_body(ui, "function M.onClose()") else ["ship_detail sent outside open/close (found %d)" % sends])
    report("det_tick_repaints", [] if "if S.detail then M.repaintDetail() end" in lua_body(ui, "function M.tick()") else ["tick does not repaint the panel"])
    d = parse_detail(["7|12|85|40|100|-1|-1|30|120|1", "Iron Ore|25|ore_iron"])
    bad = [] if (d and d["id"] == "7" and d["shield"] is None and d["hull"] == 40 and d["cap"] == 120 and d["lowpower"]
                 and d["items"] == [("Iron Ore", 25, "ore_iron")]) else ["parse model %r" % (d,)]
    report("det_parse_model", bad if parse_detail([]) is None and parse_detail(["3|1"])["hull"] is None else ["short line / empty"])


def check_f2():  # slice F2: clean cells, detail polish, hidden class strips
    ui, py = read(FLEET), read(PY_FILES[1])
    report("f2_hull_bar_painted", [] if re.search(r'UI\.bar\(f\("PB_FrHull"\)', ui) else ["PB_FrHull not painted"])  # S3: bar is back (fraction hull/100)
    # L3a: the 'Now:' line under the Detail is blank now (Doing text is Txt_DetDoing); the per-ship Log dialog holds the history
    report("f2_log_strings", [] if 'UI.text(f("Txt_DetLog_1"), "")' in ui and '"No activity yet"' in ui else ["Txt_DetLog_1 blank / No activity yet missing"])
    report("f2_power_row_collapse", [] if re.search(r'setVis\(f\("Row_DetPower"\), d\.energy and 0 or 1\)', ui) else ["Row_DetPower collapse missing"])
    # owner text removed everywhere (user decision 2026-11-22): no Owner line, speed row still collapses
    report("f2_owner_speed_collapse", [] if ('Owner: ' not in ui and 'Sz_DetOwner' not in ui and 'setVis(f("Sz_DetSpeed"), d.speed and 0 or 1)' in ui) else ["owner text still present or speed collapse missing"])
    prefixes = re.findall(r"class_strip\(main, '(\w+)'", py + read(PY_FILES[0]))
    miss = [p for p in prefixes if not re.search(r'hideStrip\(\w+, "%s"' % p, ui)]
    report("f2_class_strips_hidden", ["no hideStrip for: " + ", ".join(miss)] if miss or not prefixes else [])
    report("role_locked_guard", [] if 'M.ROLE_BADGE_MOD = "Mod"' in ui and 'M.ROLE_LOCKED_TEXT = "Role cannot be changed: this ship is being handled by the standalone Mining mod."' in ui and ui.index("if roleLocked(ids) then return end") < ui.index('pickRoleModal(ids, "Role for ') and ui.count("pickRoleModal(") == 2 else ["role picker not guarded by roleLocked / badge const missing"])
    report("f2_chip_colour_shared", [] if 'UI.chip(f, "Bdr_FrChip", "Txt_FrRole", rbadge(s.role), K.ROLE_COL[s.role] or "A0A0A0")' in ui and 'UI.chip(f, "Bdr_DetChip", "Txt_DetRole", rname(ship.role), K.ROLE_COL[ship.role] or "A0A0A0")' in ui else ["detail chip colour differs from list chip"])
    report("f2_cargo_exclusive", [] if 'type(s.cargo) == "number"' in ui and 'setVis(f("Txt_FrCargoPct"), hasCargo and 0 or 1)' in ui and 'setVis(f("Txt_FrNoCargo"), hasCargo and 1 or 0)' in ui else ["cargo pct / no-cargo not exclusive"])


def check_g1a():  # slice G1a: ttl only on open, apply brush once per image
    w, ui = read(FLEET_WIN), read(FLEET)
    pr = []
    if "local function viaTex(fn, arg, opts)" not in w or "pcall(MSC[fn], arg, opts)" not in w: pr.append("viaTex opts missing")
    if not re.search(r"ttl\s*=\s*1e9", ui) or re.search(r"ttl\s*=\s*30", ui): pr.append("ttl policy: 1e9 only")
    for s in ("S.holoApplied", "S.iconApplied"):
        if s not in ui: pr.append(s + " missing")
    h = re.search(r"local function holo\(img, id\)(.*?)^end", ui, re.S | re.M)
    if not h or h.group(1).find("S.holoApplied[img]") < 0 or h.group(1).find("S.holoApplied[img]") > h.group(1).find("api.shipHolo("): pr.append("holo must check S.holoApplied before api.shipHolo")
    if "S.holoApplied[img] = tex" in ui: pr.append("texture stored")
    pa = re.search(r"local function paintRow\(.*?^end", ui, re.S | re.M)
    bi = re.search(r"local function bindFleetEntry\(.*?^end", ui, re.S | re.M)
    if not pa or "SetRenderScale" in pa.group(0): pr.append("SetRenderScale still in paintRow")
    if not bi or "SetRenderScale" in bi.group(0): pr.append("SetRenderScale still in bindFleetEntry")
    uc = open(os.path.join(ROOT, "ue", "MiningUnitUI", "scripts", "uicomp.py"), encoding="utf-8").read()
    ts = re.search(r"kind == 'seltoggle':[^\n]*\n(.*?)\n    elif ", uc, re.S)
    if not ts: pr.append("seltoggle missing in uicomp.py")
    elif "CheckBox" in ts.group(1): pr.append("seltoggle must not use U.CheckBox")
    report("g1a_source", pr)

    calls, applied, ttls = [], {}, []
    def holo(img, i, first):
        if applied.get(img) == i: return
        calls.append(i); ttls.append(1e9)
        applied[img] = i
    for n in range(5): holo("a", 7, n == 0)
    c1 = len(calls)
    holo("a", 8, False)
    pend, got = [0], []
    def holo_p(img, i):  # first ask pending, retry resolves
        if applied.get(img) == i: return
        pend[0] += 1
        if pend[0] == 1: return
        got.append(i); applied[img] = i
    for _ in range(4): holo_p("b", 9)
    report("g1a_apply_once_model", [] if (c1, len(calls), got, ttls[0], ttls[1]) == (1, 2, [9], 1e9, 1e9) else ["model %r" % ((c1, len(calls), got, ttls),)])


def check_holo_host():  # crash fix: host panel, release on open/close, one ask per id per paint
    w, ui = read(FLEET_WIN), read(FLEET)
    py = open(os.path.join(ROOT, "ue", "MiningUnitUI", "scripts", "add_fleet_window.py"), encoding="utf-8").read()
    pr = []
    if 'w("Pnl_HoloHost")' not in w: pr.append("Pnl_HoloHost lookup missing")
    sh = re.search(r"local function shipHolo\(id, opts\)(.*?)^end", w, re.S | re.M)
    if not sh or "o.host = h" not in sh.group(1): pr.append("host not in opts")
    elif sh.group(1).find('"no host"') < 0 or sh.group(1).find('"no host"') > sh.group(1).find("viaTex("): pr.append("no host must return before MSCore call")
    hr = re.search(r"local function holoRelease\(\)(.*?)^end", w, re.S | re.M)
    if not hr or "MSC.hologram_release" not in hr.group(1) or 'step("holo release")' not in hr.group(1): pr.append("holoRelease missing")
    b = re.search(r"^function M\.bind\(\)\n(.*?)\n", ui, re.S | re.M)
    if not b or "api.holoRelease" not in b.group(1): pr.append("release not first in M.bind (open path)")
    oc = re.search(r"^function M\.onClose\(\)(.*?)^end", ui, re.S | re.M)
    if not oc or oc.group(1).find("api.holoRelease") < 0 or oc.group(1).find("api.holoRelease") > oc.group(1).find("S = fresh()"): pr.append("onClose release must precede S = fresh()")
    if "local function beginPaint()" not in ui or "local function endPaint()" not in ui: pr.append("beginPaint/endPaint missing")
    wp = re.search(r"local function withPaint\(.*?^end", ui, re.S | re.M)
    if not wp or "beginPaint()" not in wp.group(0) or "endPaint()" not in wp.group(0) or "pcall(fn" not in wp.group(0): pr.append("withPaint must beginPaint, pcall body, endPaint")
    for fn in ("repaint(ships)", "repaintSel(id)", "repaintDetail()"):
        m = re.search(r"^function M\." + re.escape(fn) + r"(.*?)^end", ui, re.S | re.M)
        if not m or "withPaint(" not in m.group(1): pr.append("withPaint not in M." + fn)
    h = re.search(r"local function holo\(img, id\)(.*?)^end", ui, re.S | re.M)
    if h:
        g = h.group(1); a, l, c = g.find("S.holoApplied[img] == id"), g.find("K.paintTex[id]"), g.find("api.shipHolo(")
        if not (0 <= a < l < c): pr.append("holo order apply-once < paintTex < api.shipHolo")
        for s in ('step("holo ask id=', 'step("holo reuse paint id=', 'step("holo apply id='):
            if s not in g: pr.append("marker " + s)
    if "S.paintTex" in ui: pr.append("paintTex stored in S")
    if h and not re.search(r"K\.paintDepth > 0 and K\.paintTex\[id\] ~= nil", h.group(1)): pr.append("holo must use paintTex only when paintDepth > 0")
    if h and not re.search(r"if K\.paintDepth > 0 then K\.paintTex\[id\] =", h.group(1)): pr.append("holo must not store outside a paint")
    if "'Pnl_HoloHost'" not in py: pr.append("Pnl_HoloHost not built in add_fleet_window.py")
    report("holo_host_source", pr)

    log = []
    host = [True]
    def ship_holo(i):
        if not host[0]: return None
        log.append(("msc", i)); return "tex%s" % i
    applied, cache = {}, {}
    def holo(img, i):
        if applied.get(img) == i: return
        if i not in cache:
            cache[i] = ship_holo(i) or False
        if cache[i]: applied[img] = i
    def paint(imgs, i):
        cache.clear()
        for im in imgs: holo(im, i)
    imgs = ["r1", "r2", "r3", "r4"]
    paint(imgs, 5)
    n1 = len(log)
    paint(imgs, 5)
    n2 = len(log)
    host[0] = False; applied.clear(); n3 = len(log); paint(imgs, 5)
    rel = []
    def opn(): rel.append("open")
    def cls(): rel.append("close")
    opn(); cls()
    report("holo_host_model", [] if (n1, n2, len(log) - n3, rel) == (1, 1, 0, ["open", "close"]) else ["model %r" % ((n1, n2, len(log) - n3, rel),)])

    # depth model: no reuse outside a paint, nested keeps cache until outermost ends
    st = {"d": 0, "c": {}, "calls": 0, "ap": {}}
    def ask(i): st["calls"] += 1; return "t%d" % st["calls"]
    def h2(img, i):
        if st["ap"].get(img) == i: return
        if st["d"] > 0 and i in st["c"]: return
        t = ask(i)
        if st["d"] > 0: st["c"][i] = t
    def begin(): st["d"] += 1; st["c"] = {} if st["d"] == 1 else st["c"]
    def end():
        st["d"] = max(0, st["d"] - 1)
        if st["d"] == 0: st["c"] = {}
    begin(); h2("a", 1); begin(); h2("b", 1); end(); h2("c", 1); end()
    nested = st["calls"]
    h2("d", 1); h2("e", 1)
    report("holo_paint_depth_model", [] if (nested, st["calls"]) == (1, 3) else ["model %r" % ((nested, st["calls"]),)])


def check_a1():  # slice A1: every hologram ask goes through holo(), no refresh
    import glob
    pr, ui, w = [], read(FLEET), read(FLEET_WIN)
    body = re.search(r"local function holo\(img, id\)(.*?)^end", ui, re.S | re.M)
    for p in glob.glob(os.path.join(os.path.dirname(FLEET), "*.lua")):
        t = read(p)
        if body and p == FLEET: t = t.replace(body.group(0), "")
        if "api.shipHolo(" in t: pr.append("api.shipHolo( outside holo(): " + os.path.basename(p))
    if not re.search(r"local function shipHolo\(id, opts\).*local o = \{ ttl = 1e9 \}", w, re.S): pr.append("win shipHolo default 1e9 missing")  # crashfix: opts built inside api.shipHolo (was: opts or { ttl = 1e9 })
    if not re.search(r"itemIcon = function\(key, opts\).*opts or \{ ttl = 1e9 \}", w): pr.append("win itemIcon default 1e9 missing")
    ho = re.search(r"local function holoOpts\(\)(.*?)^end", ui, re.S | re.M)
    if not ho or not re.search(r"return \{ ttl = 1e9 \}", ho.group(1)) or "refresh_ok" in ho.group(1) or "OpenPass" in ho.group(1): pr.append("holoOpts must return ttl 1e9 only")
    if "refresh_ok" in w or "OpenPass" in ui: pr.append("refresh_ok/OpenPass leak")
    for p in glob.glob(os.path.join(os.path.dirname(FLEET), "*.lua")):
        if "refresh_ok = " in read(p): pr.append("refresh_ok in " + os.path.basename(p))
    if "ship_hologram(" in ui: pr.append("ship_hologram( in fleet_ui.lua")
    report("a1_holo_no_refresh", pr)


def check_g1b():  # slice G1b: signature repaint, prepass only for our widgets, debug steps
    w, ui = read(FLEET_WIN), read(FLEET)
    pr = []
    pr_ = lua_body(ui, "local function paintRow(")
    if "S.painted[entry]" not in pr_ or "table.concat({" not in pr_ or "tostring(s.owner)" not in pr_ or "S.holoApplied[" not in pr_        or not re.search(r"S\.painted\[entry\] == sg then return end", pr_): pr.append("paintRow signature skip missing")
    if "function M.repaintSel(" not in ui: pr.append("M.repaintSel missing")
    pc = lua_body(ui, "function M.pollChecks(")
    if "TAB_FLEET" in pc or "Chk_FrSel" in pc or "repaintSel" in pc: pr.append("pollChecks must not poll a Fleet-page checkbox")
    if "M.repaintSel(r.item.id)" not in lua_body(ui, "local function bindFleetEntry("): pr.append("Btn_FrSel does not use repaintSel")
    pp = lua_body(w, "local function onPrepass(")
    i_ours, i_name = pp.find("OURS[addr]"), pp.find("GetFullName")
    if i_ours < 0 or i_name < 0 or i_ours > i_name:
        # noAddr fallback branch uses the name first; the ours-lookup branch must lookup before its GetFullName
        i_name = pp.find("GetFullName", pp.find("else"))
        if i_ours < 0 or i_name < i_ours: pr.append("onPrepass GetFullName before OURS lookup")
    for t in (w, ui):
        if not re.search(r"^(local |K\.)DBG = .*\.debug\(\)", t, re.M): pr.append("DBG flag missing")
    if "step(" not in pr_ or "step(" not in lua_body(ui, "local function holo(") or "step(" not in pp: pr.append("step() missing in paintRow/holo/onPrepass")
    report("g1b_source", pr)

    painted, n = {}, [0]
    def paint(e, sig):
        if painted.get(e) == sig: return
        painted[e] = sig; n[0] += 1
    for _ in range(5): paint("e1", "a|0|Mine|Idle|90|50|10|x|1")
    c1 = n[0]
    paint("e1", "a|0|Mine|Idle|80|50|10|x|1")
    rows = {k: "id%d|0" % k for k in range(8)}
    for k in rows: paint(k, rows[k])
    before = n[0]
    rows[3] = "id3|1"
    for k in rows: paint(k, rows[k])
    report("g1b_signature_model", [] if (c1, n[0] - before) == (1, 1) and n[0] == 1 + 1 + 8 + 1 else ["model %r" % ((c1, n[0], before),)])


def check_slice_l():  # slice L: icon pending, cargo grid, row toggle, modal sizing, role choices
    ui, w, st, uc = read(FLEET), read(FLEET_WIN), read(os.path.join(os.path.dirname(FLEET), "fleet_stubs.lua")), read(os.path.join(os.path.dirname(FLEET), "ui_core.lua"))
    pr = []
    ic = lua_body(ui, "local function icon(")
    i_p, i_m = ic.find('if why == "pending"'), ic.find("S.iconMiss[key] = true")
    if i_p < 0 or i_m < 0 or i_p > i_m: pr.append("icon(): pending check must come before S.iconMiss[key] = true")
    if "Dyn_DetCargo" in ui or "dynList" in ui: pr.append("cargo still uses Dyn_DetCargo/dynList")
    rd = lua_body(ui, "function repaintDetailBody(")
    if "GRID_N = 8, 48" not in rd or "GRID_COLS" not in rd or "for i = 1, GRID_N do" not in rd or "S.cargoPending" not in rd or "Row_DetG_" not in rd: pr.append("cargo grid 8x48 loop missing")
    if "Txt_DetCN" in ui or "Txt_DetCN" in w: pr.append("Txt_DetCN still used")
    if "invsize = v(11)" not in st: pr.append("invsize not parsed in fleet_stubs.lua")
    if not re.search(r"pcall\(function\(\) til:SetToolTipText\(FText\(", rd): pr.append("tooltip pcall missing")
    if re.search(r'setVis\(f\("Bdr_FrSelOn"\), 0', ui): pr.append("Bdr_FrSelOn must never be vis 0")
    if 'f("Bdr_FrSelOn"), s.sel and 4 or 1' not in ui: pr.append("Bdr_FrSelOn vis 4/1 missing")
    for n in ("Txt_ModalEmpty", "Sz_ModalList", "SetMaxDesiredHeight"):
        if n not in w: pr.append(n + " missing in fleet_win.lua")
    if "empty = spec.empty" not in uc: pr.append("sel_field must pass empty")
    if "function fleet.docks" not in st: pr.append("fleet.docks missing")
    if "function fleet.dock_stations" not in st: pr.append("fleet.dock_stations missing")
    for t in ("No anchor yet", "No docks found"):
        if t not in ui: pr.append("role empty text missing: " + t)
    report("slice_l_source", pr)

    # model: icon state machine, pending never marks a miss
    miss, applied, seq = set(), {}, ["pending"] * 3 + ["ok"]
    def icon(img, key):
        if applied.get(img) == key: return False
        if key in miss: return False
        r = seq.pop(0) if seq else "ok"
        if r == "ok": applied[img] = key; return False
        if r == "pending": return True
        miss.add(key); return False
    pend = [icon("i", "k") for _ in range(6)]
    report("icon_pending_model", [] if (pend, miss, applied) == ([True, True, True, False, False, False], set(), {"i": "k"}) else ["model %r" % ((pend, miss, applied),)])

    def grid(inv, cap, n):
        tot = min(48, int(inv) if inv and inv > 0 else max(int(cap) if cap and cap > 0 else 0, n))
        tot = max(tot, min(n, 48))
        return tot, -(-tot // 8)
    ok = (grid(22, 30, 6) == (22, 3), grid(None, 0, 6) == (6, 1), grid(None, 20, 6) == (20, 3), grid(100, 0, 6) == (48, 6), grid(10, 0, 15) == (15, 2), grid(None, 0, 60) == (48, 6), grid(8, 0, 0) == (8, 1))
    report("cargo_grid_model", [] if all(ok) else ["grid sizing %r" % (ok,)])
    def tog(on): return not on
    report("row_toggle_model", [] if (tog(False), tog(True)) == (True, False) else ["toggle"])

    # collapsible log + scrollbar only on overflow
    lp = []
    if 'UI.bind_button(UI.index("Pnl_Detail"), "Btn_DetLogToggle"' not in ui or "S.logOpen = not S.logOpen" not in ui: lp.append("Btn_DetLogToggle not bound/flipping")
    fr = lua_body(ui, "local function fresh()")
    if "logOpen = false" not in fr: lp.append("logOpen default false missing in fresh()")
    if 'api.setVis(f("Col_DetLogBody"), S.logOpen and 0 or 1)' not in rd: lp.append("Col_DetLogBody toggle missing")
    if 'S.logOpen and "v" or "^"' not in rd: lp.append("chevron texts missing")
    if not re.search(r"if S\.logOpen then\s+local okl, lines = pcall\(FS\.log", rd): lp.append("FS.log not inside if S.logOpen")
    if rd.count("FS.log") != 1: lp.append("FS.log must appear once")
    if "GRID_TILE_PX = 46 -- mirror of DET_TILE in add_fleet_window.py" not in rd: lp.append("GRID_TILE_PX = 46 / mirror comment missing")
    if not re.search(r"pcall\(function\(\) scr:SetScrollBarVisibility\(want\) end\)", rd) or "S.cargoScroll ~= want" not in rd: lp.append("SetScrollBarVisibility pcall / S.cargoScroll guard missing")
    for n in ("Btn_DetLogToggle", "Col_DetLogBody", "Txt_DetLogChev"):
        if '"%s"' % n not in ui.split("M.NAMES")[1].split("\n}")[0]: lp.append(n + " not in M.NAMES")
    report("log_scroll_source", lp)
    def bar(rows_, avail, tile=46): return rows_ * tile > avail
    report("scrollbar_model", [] if (not bar(3, 150), bar(6, 150), bar(3, 120)) == (True, True, True) else ["overflow rule"])
    lg = False
    lg1 = not lg; lg2 = not lg1
    report("log_toggle_model", [] if (lg1, lg2) == (True, False) else ["log toggle"])


def check_role_opts():  # role option lists, haul item picker + rows, escort button labels
    ui, w = read(FLEET), read(FLEET_WIN)
    py = read(os.path.join(UE, "add_fleet_window.py"))
    pr = []
    for s in ("Closest first", "Farthest first", "The one attacking us", "Lowest hull first", "Highest hull first",
              "Hold position", "Return to dock", "Follow me", "Return to group center", "Diamond", "Circle",
              "Arrow (wedge)", "Line abreast", "Column (single file)", "Box", "Free (loose cloud)", "Formation"):
        if '"%s"' % s not in ui: pr.append("option text missing: " + s)
    for s in ("Ship settings", "Add to escort", "Remove from escort", "Follow this ship", "+ Add", "- Remove"):
        if '"%s"' % s not in ui: pr.append("escort label missing: " + s)
    if "if f.opts then return f.opts end" not in ui: pr.append("fieldOpts opts shortcut missing")
    # haul item picker (optItems / api.itemList) is rebuilt in round-3 part 2
    if "item_list" not in w or "itemList = function" not in w or "itemIconOn = itemIconOn" not in w: pr.append("item_list / itemIconOn wiring missing")
    if not re.search(r"^local MN = 90\b.*MODAL_N in add_fleet_window\.py", w, re.M): pr.append("MN = 90 missing in fleet_win.lua")
    if not re.search(r"^MODAL_N = 90\b", py, re.M): pr.append("MODAL_N = 90 missing in add_fleet_window.py")
    if 'w("Img_ModalIcon_" .. i)' not in w: pr.append("Img_ModalIcon not driven in modalPaint")
    report("role_opts_source", pr)
    # model of the haul rows: 6 max, remove keeps order
    rows = []
    def add(item, amount):
        if len(rows) >= 6: return False
        rows.append((item, amount)); return True
    r = [add("i%d" % k, k) for k in range(7)]
    del rows[1]
    report("haul_rows_model", [] if (r == [True] * 6 + [False] and [x[0] for x in rows] == ["i0", "i2", "i3", "i4", "i5"]) else ["rows model"])


ROLES5 = ("Mine", "Haul", "Defend", "Attack", "Escort")
ROLE_LETTER = {"Haul": "H", "Defend": "D", "Attack": "A", "Escort": "E"}
HELP_KEYS = {"D": ("Anchor", "Radius", "GiveUp", "Flee", "Pick", "Return"), "H": ("From", "To", "Item", "Amount", "Repeat", "AddRow"),
             "A": ("Search", "SearchKm", "Pick", "Flee", "Idle"), "E": ("Follow", "Slot", "Dist", "Warp")}
REMOVED = ([n % r for r in ROLES5 for n in ("Img_Rl%sHolo", "Bdr_Rl%sChip", "Bdr_Rl%sChip_Row", "Txt_Rl%sRole", "Txt_Rl%sStateTxt", "Txt_Rl%sDoing",
                                            "Txt_Rl%sDoingLbl", "Row_Rl%sTop", "Col_Rl%sTop", "Row_Rl%sState", "Sp_Rl%s")]
           + ["Txt_Rl%s%sHelp" % (l, k) for l, ks in HELP_KEYS.items() for k in ks]
           # round 3 (WBP rebuilt 4e33926): list buttons, per-card strips, old modal close box, old haul single-item form
           + ["Txt_FgArrow", "Btn_FrRemove", "Txt_FrRemove", "Btn_FrGoto", "Txt_FrGoto", "Btn_ModalClose_Sz", "Sel_RlHItem", "Row_RlHItem", "Img_RlHItem",
              "Edt_RlHAmount", "Row_RlHAddRow", "Txt_RlHItemDelTxt_1"]
           + ["Btn_Rl%s%s" % (r, k) for r in ROLES5 for k in ("Recall", "Hold", "Default")])
ROLE_COL_WANT = {"Mine": "2EC92E", "Haul": "2EC92E", "Defend": "F2B01E", "Attack": "E24B4B", "Escort": "A56CE0", "Clean": "2FA4A4", "None": "9A9A9A"}


def check_role_tab():  # S3: sub-tabs, live fields, footers, modal current row, polish (source + python models)
    ui, w = read(FLEET), read(FLEET_WIN)
    names = ui.split("M.NAMES")[1].split("\n}")[0]
    pr = []
    for n in REMOVED:
        if '"%s"' % n in ui or '"%s"' % n in w or '"%s"' % n in names:
            pr.append("removed name still used: " + n)
    if re.search(r'Rl" \.\. role \.\. "(Chip|Role|StateTxt|Doing|DoingLbl|Holo|Top|State)\b', ui) or re.search(r'Rl" \.\. role \.\. "\w*Help', ui):
        pr.append("removed role-card widget built by concatenation")
    if re.search(r"holo\(pr\(", ui):
        pr.append("holo( call for a role card")
    report("s3_removed_names", pr)

    pr = []
    rr = lua_body(ui, "local function repaintRole(")
    if 'rlRole = "Mine"' not in lua_body(ui, "local function fresh()"): pr.append("S.rlRole default Mine missing")
    if 'api.setVis(pr("Pnl_Rl" .. role), on and 0 or 1)' not in rr or "local on = role == S.rlRole" not in rr: pr.append("one visible card rule missing")
    if 'bgOf(pr("Btn_RlTab" .. role)' not in rr or 'UI.tint(pr("Txt_RlTab" .. role)' not in rr: pr.append("sub-tab highlight missing")
    if 'UI.bind_button(pr, "Btn_RlTab" .. role, function() S.rlRole = role; S.hint = nil; S.msg = nil; M.repaint() end)' not in ui: pr.append("sub-tab buttons not bound")
    if 'M.ROLE_ALL = { "Mine", "Haul", "Defend", "Attack", "Escort" }' not in ui: pr.append("M.ROLE_ALL order")
    rb = lua_body(ui, "local function repaintBody(")
    if 'api.setVis(api.w("Bdr_FlActionBar"), S.page == K.TAB_FLEET and 0 or 1)' not in rb: pr.append("Bdr_FlActionBar not collapsed on Role/Escort and shown on Fleet")
    for n in ("Btn_RlEmergencyStop", "Btn_EsEmergencyStop", "Btn_EsUnselectTarget"):
        if 'UI.bind_button(%s, "%s"' % ("pr" if n.startswith("Btn_Rl") else "pe", n) not in ui: pr.append(n + " not bound")
    if 'rcmd("Btn_RlRecall", FS.recall)' not in ui or 'rcmd("Btn_RlHold", FS.hold)' not in ui or '"Select ships first"' not in ui: pr.append("role footer buttons: selection hint missing")
    if "v = syncBox(pr, f.n, f, cur)" not in lua_body(ui, "local function collect("): pr.append("collect() does not clamp (syncBox)")
    for n in ("Edt_RlASearchKm", "Txt_FlEscEmpty"):
        if '"%s"' % n not in ui: pr.append(n + " not used")
    if 'api.setVis(pe("Txt_FlEscEmpty"), #groups == 0 and 0 or 1)' not in ui: pr.append("Txt_FlEscEmpty rule missing")
    if 'src = "sector"' not in ui or "SEARCH_OPTS" in ui or 'M.ATTACK_SPECIALS = { { id = "current", text = "Current sector (where the ship is)" }, { id = "whole", text = "Whole system (may warp to other sectors)" },\n  { id = "center", text = "Around group center" }, { id = "hold", text = "Hold position (engage only what comes near)" } }' not in read(os.path.join(SCR, "sectors.lua")): pr.append("search options")
    if 'enable(pr("Edt_RlASearchKm"), (rv.search or "whole") == "center" or rv.search == "hold")' not in rr: pr.append("search km enable rule")
    if "min = 1, max = 1000" not in ui: pr.append("searchKm clamp 1..1000")
    if 'UI.bar(f("PB_FrHull")' not in ui: pr.append("PB_FrHull not painted")
    if ui.count("hsPct(s)") < 2: pr.append("hull text not in fleet + escort rows")
    if not re.search(r'string\.format\("%d selected", nSel\) \.\.', lua_body(ui, "local function fleetBar(")): pr.append("count text missing in the bottom selection bar")
    ch = re.search(r"K\.ROLE_COL = \{(.*?)\}", ui)
    got = dict(re.findall(r'(\w+) = "([0-9A-F]{6})"', ch.group(1))) if ch else {}
    if got != ROLE_COL_WANT: pr.append("ROLE_COL %r" % (got,))
    report("s3_role_tab_source", pr)

    pr = []
    if "SetBackgroundColor" in lua_body(w, "local function modalPaint(") or "OPT_GOLD" in w or "OPT_GREY" in w: pr.append("Opt_Modal background highlight code still there")
    ms = lua_body(w, "local function modalPaint(")
    if not re.search(r'setVis\(w\("Bdr_ModalCur_" \.\. i\), cur and 4 or 1\)', ms) or not re.search(r'setVis\(w\("Bdr_ModalBar_" \.\. i\), cur and 4 or 1\)', ms): pr.append("modal current row vis 4/1 missing")
    if re.search(r"setVis\([^\n]*Bdr_Modal(Cur|Bar)[^\n]*, 0\)", w): pr.append("Bdr_ModalCur/Bar must never be vis 0")
    if "o.id == m.id" not in ms or "id = a.id" not in w or "id = spec.get()" not in read(CORE): pr.append("current id not passed to modalSelect")
    report("s3_modal_source", pr)

    pr = []
    for pat in ('"%s created (%d %s)"', '"Group %s created'):   # own group creation is gone: its messages must be too
        if pat in ui: pr.append("old group message left: " + pat)
    report("s3_group_message_source", pr)

    # model: group message
    def msg(name, n): return "%s created (%d %s)" % (name, n, "ship" if n == 1 else "ships")
    report("s3_group_message_model", [] if (msg("Group 3", 1), msg("Group 3", 3)) == ("Group 3 created (1 ship)", "Group 3 created (3 ships)")
           and "Group Group" not in msg("Group 3", 2) else ["message model"])

    # model: live store with no selection (poll/set store first, the command only goes to a selection)
    rv, sent = {}, []
    def store(key, v, sel, lo=None, hi=None):
        if v is not None and lo is not None: v = max(lo, v)
        if v is not None and hi is not None: v = min(hi, v)
        rv[key] = v
        if sel: sent.append(key)
    store("R", 20, [])
    store("searchKm", 5000, [], 1, 1000)
    store("search", "center", [])
    report("s3_live_store_model", [] if rv == {"R": 20, "searchKm": 1000, "search": "center"} and not sent else ["live store %r %r" % (rv, sent)])

    # model: search km enable rule
    def km_state(search): return (True, 1.0) if search == "center" else (False, 0.4)
    report("s3_search_km_model", [] if (km_state("whole"), km_state("center"), km_state(None)) == ((False, 0.4), (True, 1.0), (False, 0.4)) else ["km enable"])

    # model: sub-tab switching shows exactly one card
    def vis(active): return [0 if r == active else 1 for r in ROLES5]
    report("s3_subtab_model", [] if all(vis(r).count(0) == 1 and vis(r)[ROLES5.index(r)] == 0 for r in ROLES5) else ["sub-tab model"])

    # model: modal current row (vis 4 only for the current option, collapsed for others and unused slots)
    def modal_vis(opts, cur, n=5):
        return [(4 if (i < len(opts) and opts[i] == cur) else 1) for i in range(n)]
    report("s3_modal_cur_model", [] if modal_vis(["a", "b", "c"], "b") == [1, 4, 1, 1, 1] and 0 not in modal_vis(["a"], "a") and modal_vis(["a"], None) == [1] * 5 else ["modal cur model"])


def check_fleets():  # game fleets replace the old groups: chips, pills, filter, no FleetGroups.txt
    ui, stubs = read(FLEET), read(STUBS)
    allsrc = "".join(read(os.path.join(SCR, n)) for n in os.listdir(SCR) if n.endswith(".lua"))
    report("fleets_no_fleetgroups_file", ["FleetGroups.txt"] if "FleetGroups.txt" in allsrc else [])
    report("fleets_modules_required", [] if 'dofile(SRC .. "fleets.lua")' in ui and 'dofile(SRC .. "fleet_chips.lua")' in ui and 'dofile(SRC .. "fleets.lua")' in stubs else ["fleets.lua / fleet_chips.lua not required"])
    need = ("fleets_list", "fleets_caps", "fleet_of_ship", "fleet_open_window", "fleet_open_assign", "fleet_assign_caps", "toggle_group")
    report("fleets_stub_names", ["missing stub " + n for n in need if "function fleet." + n not in stubs])
    report("fleets_write_stubs_gone", ["still " + n for n in ("fleet_create", "fleet_rename", "fleet_delete", "fleet_assign", "fleet_unassign") if re.search(r"function fleet\.%s\(" % n, stubs)])
    report("fleets_open_bound", [] if all(s in ui for s in ('bind_button(pf, "Btn_FlFleetsWin"', "FS.fleet_open_assign(", "FS.fleet_open_window(", "FS.fleet_assign_caps")) else ["open buttons not bound"])
    gone = ("FS.groups_load", "FS.groups_save", "fleet.groups_load", "fleet.groups_save", "new_group", "set_filter")  # fleet.haul_groups_save is the new Haul writer
    report("fleets_old_stubs_gone", [n for n in gone if n in ui + stubs])
    report("fleets_old_ui_gone", [n for n in ("Sel_FlGroup", "groupFind", "groupsEnsure", "S.groups", "S.groupFilter", "newGroup", "deleteGroup", "groupOpts") if n in ui])
    report("fleets_filter_hooks", [] if "inFilter(" in ui and "S.filterGen" in ui and "FC.toggle(S.fleetFilter" in ui and "FS.unselect_all()" in ui and " | Fleet: " in ui else ["filter hooks missing"])
    report("fleets_refresh_once", [] if ui.count("FS.fleets_list") == 1 and ui.count("FS.fleets_caps") == 1 and "os.clock() - S.fleetAt < 3" in ui and "FL.by_ship(" in ui and "FL.sig(" in ui else ["refresh: one list/caps call, 3 s throttle"])
    report("fleets_pills_chips", [] if all(s in ui for s in ("FC.pills(", "FC.chips(", "Txt_FlPill1", "Sz_FlPill2", "S.fleetSig", "Btn_FlChipMore", "api.modalSelect{ title = \"Fleets\"")) else ["pills/chips wiring missing"])
    new_names = ("Sz_FlChips", "Row_FlChips", "Btn_FlChipAll", "Txt_FlChipAll", "Btn_FlChipNone", "Txt_FlChipNone", "Btn_FlChipMore", "Txt_FlChipMore", "Sz_FlBar", "Row_FlGroup",
                 "Sz_FlPill1", "Txt_FlPill1", "Sz_FlPill2", "Txt_FlPill2", "Btn_FlFleetsWin", "Txt_FlFleetsWin") + tuple("%s_FlChip_%d" % (k, i) for k in ("Btn", "Txt") for i in (1, 10))
    m = re.search(r"M\.NAMES = \{(.*?)\n\}", ui, re.S)
    report("fleets_new_names", ["not in NAMES: " + n for n in new_names if not m or '"%s"' % n not in m.group(1)])
    report("fleets_no_remove_entry", ["RemoveEntry"] if "RemoveEntry" in ui + stubs else [])

    def flt(ships, fl):
        return ships if fl is None else [s for s in ships if s in fl]
    report("fleets_filter_model", [] if flt(["1", "2", "3"], None) == ["1", "2", "3"] and flt(["1", "2", "3"], {"2", "3"}) == ["2", "3"] else ["filter"])


MINECFG = os.path.join(SCR, "mine_cfg.lua")
MB_LOGIC = os.path.join(ROOT, "mods", "MSFleet", "mb_logic.hpp")


# ---- python models of mine_cfg.lua (same algorithm, same cases) ----
def m_split(s):
    eol = "\r\n" if "\r\n" in s else ("\n" if "\n" in s else "\r\n")
    # lua gmatch("(.-)\n") over s.."\n": pieces between newlines; the final empty piece (trailing newline) is dropped
    pieces = (s + "\n").split("\n")[:-1]
    lines = [p[:-1] if p.endswith("\r") else p for p in pieces]
    if lines and lines[-1] == "": lines.pop()
    return lines, eol


def m_join(lines, eol): return (eol.join(lines) + eol) if lines else ""


def m_header(l):
    m = re.match(r"^\s*\[(.*?)\]\s*$", l)
    return m.group(1) if m else None


def m_range(lines, section):  # 1-based like the lua: header at s0 (0 = top level), body s0+1..e0-1
    s0 = 0
    if section:
        s0 = None
        for i, l in enumerate(lines, 1):
            if m_header(l) == section: s0 = i; break
        if s0 is None: return None
    e0 = len(lines) + 1
    for i in range(s0 + 1, len(lines) + 1):
        if m_header(lines[i - 1]) is not None: e0 = i; break
    return s0, e0


def m_get(lines, section):
    r = m_range(lines, section)
    kv = {}
    if not r: return kv
    for i in range(r[0] + 1, r[1]):
        m = re.match(r"^\s*(\w+)\s*=\s*(.*?)\s*$", lines[i - 1])
        if m: kv[m.group(1)] = m.group(2)
    return kv


def m_patch(lines, section, vals, keys):
    r = m_range(lines, section)
    if not r:
        if lines and lines[-1].strip() != "": lines.append("")
        lines.append("[" + section + "]")
        r = (len(lines), len(lines) + 1)
    s0, e0 = r
    done = set()
    for i in range(s0 + 1, e0):
        m = re.match(r"^\s*(\w+)\s*=", lines[i - 1])
        if m and m.group(1) in vals:
            lines[i - 1] = m.group(1) + "=" + vals[m.group(1)]; done.add(m.group(1))
    ins = s0
    for i in range(s0 + 1, e0):
        if lines[i - 1].strip() != "": ins = i
    add = [k + "=" + vals[k] for k in keys if k not in done and k in vals]
    for j in range(len(add) - 1, -1, -1): lines.insert(ins, add[j])
    return lines


def m_fmt(x):
    s = "%.3f" % x
    s = re.sub(r"0+$", "", s)
    return re.sub(r"\.$", "", s)


def m_from_input(f, n):  # f = dict(kind, unit, min, max, zero)
    lo, hi = f.get("min", 0), f.get("max")
    if f["kind"] == "int":
        v = int(n + 0.5) if n >= 0 else -int(-n + 0.5)
        if f.get("zero") and v <= 0: return "0", 0
        v = max(v, lo)
        if hi is not None: v = min(v, hi)
        return "%d" % v, v
    scale = 1000 if f["unit"] == "km" else 1
    meters = n * scale
    if f.get("zero") and meters <= 0: return "0", 0
    meters = min(max(meters, lo), hi)
    x = float(("%.3f" if f["unit"] == "km" else "%.0f") % (meters / scale))
    return m_fmt(x) + f["unit"], x


def m_display(f, raw):
    raw = raw or ""
    if f["kind"] == "chk": return "1" if raw == "1" else "0"
    if raw == "": return ""
    if f["kind"] == "int":
        try: return "%d" % int(float(raw))
        except ValueError: return ""
    m = re.match(r"^(\d+\.?\d*)\s*(k?m?)\s*$", raw.lower())
    if not m: return ""
    return m_fmt(float(m.group(1)) * (1000 if m.group(2) == "km" else 1) / (1000 if f["unit"] == "km" else 1))


def m_idlist(s): return [x.strip() for x in (s or "").split(",") if x.strip()]


def m_rows(glob, tags, names, targets, maxrows=40):
    out = []
    for tid, key, tag, label in targets:
        seen = set()
        for locked, ids in ((True, tags.get(tag, [])), (False, m_idlist(glob.get(key)))):
            for i in ids:
                if i == "" or i in seen or len(out) >= maxrows: continue
                seen.add(i)
                out.append(dict(target=tid, label=label, dock=i, name=names.get(i, "Dock " + i), locked=locked))
    return out


def m_add_dock(lines, tid, dock, tags, targets):
    t = [x for x in targets if x[0] == tid][0]
    glob = m_get(lines, None)
    rows = m_rows(glob, tags, {}, targets)
    if any(r["target"] == tid and r["dock"] == dock for r in rows): return False, "already listed"
    if len(rows) >= 20: return False, "list full"
    lst = m_idlist(glob.get(t[1])) + [dock]
    m_patch(lines, None, {t[1]: ",".join(lst)}, [t[1]])
    return True, None


def m_del_dock(lines, tid, dock, targets):
    t = [x for x in targets if x[0] == tid][0]
    lst = m_idlist(m_get(lines, None).get(t[1]))
    if dock not in lst: return False
    lst.remove(dock)
    m_patch(lines, None, {t[1]: ",".join(lst)}, [t[1]])
    return True


def m_plan(ids, step):
    n = len(ids)
    return ([(i * step, "enable", x) for i, x in enumerate(ids)] + [(n * step, "write", None)]
            + [((n + 1 + i) * step, "start", x) for i, x in enumerate(ids)])


def check_mine_cfg():  # S4: mine_cfg.lua (INI, dock lists), Mine card bindings
    mc, ui, stubs = read(MINECFG), read(FLEET), read(STUBS)
    pr = []
    with open(MINECFG, "rb") as fh:
        if b"\r\n" not in fh.read(): pr.append("mine_cfg.lua not CRLF")
    if "RemoveEntry" in mc + ui + stubs: pr.append("RemoveEntry")
    if "/Game/" in mc: pr.append("/Game/ in mine_cfg.lua")
    report("s4_mine_cfg_file", pr)

    # bounds mirror: every FIELDS min/max/zero equals SETTING_BOUNDS in mb_logic.hpp
    hpp = {m.group(1): (float(m.group(2)), float(m.group(3)), m.group(4) == "true") for m in
           re.finditer(r'\{"(\w+)",\s*([\d.]+),\s*([\d.]+),\s*(true|false),\s*(?:true|false)\}', read(MB_LOGIC))}
    fields = []
    for m in re.finditer(r'\{ w = "(\w+)", k = "(\w+)", sc = "(ship|global)"(?:, gen = true)?, kind = "(\w+)"([^}]*)\}', mc):   # gen = true sits between sc and kind (L2)
        rest = m.group(5)
        mn, mx = re.search(r"min = (\d+(?:\.\d+)?)", rest), re.search(r"max = (\d+(?:\.\d+)?)", rest)
        fields.append(dict(w=m.group(1), k=m.group(2), sc=m.group(3), kind=m.group(4), unit=(re.search(r'unit = "(\w*)"', rest) or [None, ""])[1],
                           min=float(mn.group(1)) if mn else None, max=float(mx.group(1)) if mx else None, zero="zero = true" in rest))
    pr = []
    byk = {f["k"]: f for f in fields}
    for k in ("radius", "mining_distance", "warp_range", "max_radius", "idle_seconds", "wait_seconds", "dock_hold_limit", "warp_trip_km"):
        f = byk.get(k)
        if not f or k not in hpp: pr.append("missing " + k); continue
        if (float(f["min"]), float(f["max"])) != hpp[k][:2] or f["zero"] != hpp[k][2]: pr.append("bounds differ from SETTING_BOUNDS: " + k)
    # fuel keys come from a loop in mine_cfg: check the loop text and the bounds of the hpp
    for g in ("hydrogen", "warp", "deuterium"):
        for part in ("threshold", "amount"):
            if hpp.get("fuel_%s_%s" % (g, part)) != (0.0, 5000.0, False): pr.append("fuel bounds %s %s" % (g, part))
    if 'min = 0, max = 5000 }' not in mc or '"fuel_" .. g[2] .. "_threshold"' not in mc or '"fuel_" .. g[2] .. "_amount"' not in mc or '"fuel_" .. g[2] .. "_on"' not in mc: pr.append("fuel loop")
    if byk.get("repeat", {}).get("sc") != "ship" or 'k = "repeat", sc = "ship", kind = "chk", def = "1", hidden = true' not in mc: pr.append("repeat default must be 1")
    # Miners Operation: Radius default 0 (off), MaxRadius / Enabled / Repeat hidden (kept in MC.FIELDS for the default fill)
    if 'w = "Radius", k = "radius", sc = "ship", kind = "dist", unit = "km", def = "0"' not in mc: pr.append("Radius def must be 0")
    for w in ("MaxRadius", "Enabled", "Repeat"):
        if not re.search(r'\{ w = "%s"[^}]*hidden = true' % w, mc): pr.append(w + " must be hidden")
    if 'if f.hidden then return nil end' not in read(FLEET): pr.append("fieldPage must skip hidden fields")
    scopes = {k: byk[k]["sc"] for k in byk}
    # L2: the general fields (wait, dock hold, idle, warp trip) are global; per-ship Radius stays ship
    if not (scopes["max_radius"] == "global" and scopes["wait_seconds"] == "global" and scopes["radius"] == "ship" and scopes["idle_seconds"] == "global"): pr.append("scopes")
    report("s4_bounds_mirror", pr)

    # ---- INI patch model ----
    pr = []
    src = "; comment\r\nmax_radius=20km\r\nfoo=1\r\n\r\n[ship.5]\r\nradius=10km\r\nbar=2\r\n\r\n[ship.6]\r\nx=1\r\n"
    lines, eol = m_split(src)
    if eol != "\r\n" or m_join(lines, eol) != src: pr.append("split/join round trip")
    lf, eol2 = m_split(src.replace("\r\n", "\n"))
    if eol2 != "\n" or lf != lines: pr.append("LF file")
    before = list(lines)
    m_patch(lines, None, {"max_radius": "30km"}, ["max_radius"])          # replace a top-level key line
    if lines[1] != "max_radius=30km": pr.append("replace top-level")
    m_patch(lines, None, {"wait_seconds": "20"}, ["wait_seconds"])        # missing top-level key goes before the first [section]
    if lines.index("wait_seconds=20") > lines.index("[ship.5]") or lines[3] != "wait_seconds=20": pr.append("insert before first section")
    m_patch(lines, "ship.5", {"radius": "5km", "repeat": "1"}, ["radius", "repeat"])   # replace + insert inside the section
    i5 = lines.index("[ship.5]")
    if lines[i5 + 1] != "radius=5km" or "repeat=1" not in lines[i5:lines.index("[ship.6]")]: pr.append("ship section patch")
    m_patch(lines, "ship.7", {"radius": "5km"}, ["radius"])               # new section appended at the end, blank line before it
    if lines[-2:] != ["[ship.7]", "radius=5km"] or lines[-3] != "": pr.append("new ship section at end")
    untouched = [l for l in before if l.strip() and l not in ("max_radius=20km", "radius=10km")]
    if [l for l in lines if l in untouched] != untouched: pr.append("an unrelated line changed or moved")
    out = m_join(lines, eol)
    if "\n" in out.replace("\r\n", ""): pr.append("CRLF broken")
    empty = m_patch([], None, {"a": "1"}, ["a"])
    if empty != ["a=1"]: pr.append("empty file")
    head = m_patch(["[ship.1]", "x=1"], None, {"a": "1"}, ["a"])
    if head != ["a=1", "[ship.1]", "x=1"]: pr.append("file starting with a section: %r" % (head,))
    report("s4_ini_patch_model", pr)

    # ---- values ----
    pr = []
    F = dict(radius=dict(kind="dist", unit="km", min=100, max=100000, zero=True), mdist=dict(kind="dist", unit="m", min=1, max=5000),
             idle=dict(kind="int", unit="s", min=30, max=3600, zero=True), wait=dict(kind="int", unit="s", min=0, max=300),
             trip=dict(kind="int", unit="km", min=1, max=100, zero=True))
    cases = [("radius", 7, ("7km", 7)), ("radius", 0, ("0", 0)), ("radius", 0.01, ("0.1km", 0.1)), ("radius", 500, ("100km", 100)),
             ("mdist", 9999, ("5000m", 5000)), ("mdist", 0, ("1m", 1)), ("idle", 10, ("30", 30)), ("idle", 0, ("0", 0)), ("idle", 99999, ("3600", 3600)),
             ("wait", -4, ("0", 0)), ("wait", 301, ("300", 300)), ("trip", 0, ("0", 0)), ("trip", 2.6, ("3", 3))]
    for name, n, want in cases:
        got = m_from_input(F[name], n)
        if got != want: pr.append("clamp %s(%s) = %r want %r" % (name, n, got, want))
    if m_display(F["radius"], "5000") != "5" or m_display(F["radius"], "50km") != "50" or m_display(F["mdist"], "0.2km") != "200" or m_display(F["idle"], "") != "":
        pr.append("display")
    if m_display(dict(kind="chk"), "1") != "1" or m_display(dict(kind="chk"), None) != "0": pr.append("chk display")
    report("s4_bounds_clamp_model", pr)

    # Repeat default ON: a ship without its own repeat key shows checked and gets repeat=1 written on apply
    pr = []
    sec = m_get(["[ship.5]", "radius=5km"], "ship.5")
    eff = sec.get("repeat") or m_get([], None).get("repeat") or "1"
    ln = ["[ship.5]", "radius=5km"]
    if "repeat" not in sec: m_patch(ln, "ship.5", {"repeat": eff}, ["repeat"])
    if eff != "1" or "repeat=1" not in ln: pr.append("repeat default")
    keep = ["[ship.5]", "repeat=0"]
    if m_get(keep, "ship.5").get("repeat") != "0": pr.append("own repeat=0 must stay")
    if 'if vals[f.k] == nil and (sec[f.k] == nil or sec[f.k] == "") then' not in mc or "{ K.MF.Repeat }" not in ui: pr.append("source: repeat fill")
    report("s4_repeat_default_model", pr)

    # ---- dock lists ----
    pr = []
    T = [("titanium", "unload_docks_titanium", "titanium", "Titanium"), ("nickel", "unload_docks_nickel", "nickel", "Nickel"),
         ("misc", "unload_docks_misc", "misc", "Misc"), ("park", "parking_docks", "park", "Parking"), ("refuel", "refuel_docks", "refuel", "Refuel")]
    if m_idlist(" 1, 2 ,, 3 ") != ["1", "2", "3"] or ",".join(m_idlist("1,2,3")) != "1,2,3" or m_idlist("") != []: pr.append("list parse/serialize")
    ln = ["foo=1", "", "[ship.1]", "a=1"]
    ok1 = m_add_dock(ln, "titanium", "11", {}, T)
    ok2 = m_add_dock(ln, "titanium", "12", {}, T)
    if not (ok1[0] and ok2[0]) or m_get(ln, None).get("unload_docks_titanium") != "11,12" or ln.index("unload_docks_titanium=11,12") > ln.index("[ship.1]"): pr.append("add: %r" % (ln,))
    if m_add_dock(ln, "titanium", "12", {}, T) != (False, "already listed"): pr.append("duplicate not refused")
    if not m_del_dock(ln, "titanium", "11", T) or m_get(ln, None)["unload_docks_titanium"] != "12" or m_del_dock(ln, "titanium", "99", T): pr.append("del")
    if not m_del_dock(ln, "titanium", "12", T) or m_get(ln, None)["unload_docks_titanium"] != "": pr.append("del last")
    big = ["unload_docks_nickel=" + ",".join(str(i) for i in range(1, 41))]
    if m_add_dock(big, "titanium", "50", {}, T) != (False, "list full") or len(m_rows(m_get(big, None), {}, {}, T)) != 40: pr.append("max 40 rows")
    if m_add_dock(["[ship.1]"], "titanium", "5", {"titanium": ["5"]}, T) != (False, "already listed"): pr.append("tagged dock counted as listed")
    report("s4_dock_lists_model", pr)

    # rows: tagged docks are locked (no Del), then the INI list; a tagged dock that is also in the INI list shows once, locked
    pr = []
    glob = {"unload_docks_titanium": "7,8", "parking_docks": "3", "unload_docks_misc": "4"}
    rows = m_rows(glob, {"titanium": ["7", "9"], "refuel": ["2"], "park": ["3"]}, {"7": "Alpha (7)", "9": "Beta (9)"}, T)
    got = [(r["label"], r["dock"], r["locked"]) for r in rows]
    want = [("Titanium", "7", True), ("Titanium", "9", True), ("Titanium", "8", False), ("Misc", "4", False), ("Parking", "3", True), ("Refuel", "2", True)]
    if got != want: pr.append("rows %r" % (got,))
    if rows[0]["name"] != "Alpha (7)" or rows[2]["name"] != "Dock 8": pr.append("row names")
    lua_rows = lua_body(mc, "function M.rows(")
    if "locked" not in lua_rows or "tags[t.tag]" not in lua_rows or "M.MAXROWS" not in lua_rows: pr.append("source: M.rows")
    if 'api.setVis(pg("Btn_RlMDockDel_" .. i), d.locked and 1 or 0)' not in ui: pr.append("Del not hidden (vis 1) on locked rows")   # dock rows live on the General page (pg, L3b)
    if 'if d and not d.locked then' not in ui or 'MC.del_dock(r.target, r.dock)' not in ui: pr.append("Del on a locked row not refused")
    report("s4_dock_rows_model", pr)

    # mine start sequence
    pr = []
    p = m_plan(["1", "2", "3"], 400)
    want = [(0, "enable", "1"), (400, "enable", "2"), (800, "enable", "3"), (1200, "write", None), (1600, "start", "1"), (2000, "start", "2"), (2400, "start", "3")]
    if p != want: pr.append("plan %r" % (p,))
    if "function M.start_plan(" not in mc or "(n + i) * step" not in mc or "MC.start_plan(ids, 400)" not in ui: pr.append("source: start plan")
    if 'function fleet.mine_apply(plan, write)' not in stubs or '"ship_enable"' not in stubs or '"mine_start"' not in stubs: pr.append("stub mine_apply")
    if 'applyMine(ids);' not in ui or 'S.msg = "Role Miner sent"' not in ui: pr.append("applyRole does not start Mine")
    report("s4_mine_start_model", pr)

    # autostart on role change: applyRole starts Clean/Escort/Haul via shipcfg role_start
    pr = []
    ar = lua_body(ui, "local function applyRole(")
    if "UI.SC.role_start(" not in ar or "FS.clean_go(cgo)" not in ar or "FS.escort_set(rsm)" not in ar or "tostring(id)" not in ar: pr.append("applyRole lacks role_start autostart")
    report("s4_role_autostart", pr)

    # A6: group roles never start without a group
    pr = []
    rgt = read(os.path.join(SCR, "role_groups.lua"))
    gtt = read(os.path.join(SCR, "group_tabs.lua"))
    if "function fleet.group_missing(" not in stubs or "function fleet.ungrouped_role(" not in stubs: pr.append("stubs group_missing/ungrouped_role")
    if "FS.group_missing(id, role)" not in ar: pr.append("applyRole autostart not gated")
    if "FS.group_missing(ids[1], role)" not in ui or "K.ungroupedText(" not in ui: pr.append("fleet_ui gate/message")
    if stubs.count('{ "grp", 0 }') < 3: pr.append("ROLE_FILES grp")
    if rgt.count("grp = RG.lowId(g)") < 3: pr.append("RG.vals grp")
    if "RG.add(groups(), S.rgSel[r], id); push(g)" not in gtt: pr.append("assign does not push")
    report("a6_group_gate", pr)

    # bindings and names
    pr = []
    for pat in ('UI.bind_button(pg, "Btn_RlMAddDock", mineAddDock)', 'UI.bind_button(pg, "Btn_RlMDockStation", function() M.pickDockStation() end)', 'DK.by_station(docks, S.dockStation, stns)','tostring(S.dockStation)','pcall(FS.dock_stations)','"Other docks"','"No station found."','UI.bind_button(pg, "Btn_RlMDockDel_" .. i', 'if role == "Mine" then if not FS.mine_blocked() then mineDefault() end; return end',
                'for i = 1, MC.PAGE_N do', 'api.modalSelect{ title = "Add dock for"', "FS.dock_busy()", "FS.dock_tags()", '" (busy)"',
                'S.rlRole = role; S.hint = nil; S.msg = nil; M.repaint()', 'dofile(SRC .. "mine_cfg.lua")', "pollMine(pr, pg)", "paintMine(pr, pg)"):
        if pat not in ui: pr.append("fleet_ui.lua lacks " + pat)
    for fn in ("dock_tags", "dock_busy", "mine_apply"):
        if "function fleet.%s(" % fn not in stubs: pr.append("stub " + fn)
    py = "\n".join(read(p) for p in PY_FILES)
    for k in ("Row_RlMDock_%d", "Txt_RlMDockOre_%d", "Txt_RlMDockName_%d", "Btn_RlMDockDel_%d", "Img_RlMDockOre_%d", "Txt_RlMDockDelTxt_%d", "Btn_RlMAddDock",
              "Row_RlMDockCfg_%d", "Btn_RlMDockEdit_%d", "Txt_RlMDockKindLbl_%d", "Btn_RlMDockStation", "Txt_RlMDockStation",
              "Txt_RlMDockMax_%d", "Txt_DeCfgHdr", "Row_DeRate", "Row_DePorts", "Edt_DeRate", "Edt_DePorts", "Chk_DeAuto", "Btn_DeBelt", "Txt_RlMDockHdr_%d", "Sz_RlMDockHdr_%d", "Btn_RlMDockHdr_%d", "Bdr_RlMDockBg_%d", "Btn_RlMDockName_%d",
              "Btn_RlMDockPrev", "Btn_RlMDockNext", "Txt_RlMDockPage", "Row_RlMDockLegend",
              "Pnl_RlMDockEdit", "Chk_DeOre_%d", "Chk_DeMisc", "Chk_DePark", "Chk_DeRefuel", "Chk_DeHydrogen", "Chk_DeDeuterium", "Chk_DeWarp", "Chk_DeAutoFilter", "Txt_DeNew", "Btn_DeApply", "Btn_DeCancel", "Btn_DeRepick", "Btn_DeDelete", "Txt_DeDelete", "Btn_DeAdv", "Row_DeAdvBody", "Btn_DeKind",
              "'RlM' + key", "'RlMFuel' + g", "'Rl' + role if role != 'Mine' else 'RlMine'"):
        if k not in py: pr.append("python builders lack " + k)
    for n in ("Edt_RlM", "Chk_RlM", "Txt_RlM", "Bdr_RlMDockBg_", "Btn_RlMDockDel_"):
        if n not in ui: pr.append("fleet_ui.lua does not use " + n)
    # every INI key the Mine card writes: top-level for docks/global, [ship.<id>] for ship scope
    keys_ok = all(('key = "%s"' % k) in mc for k in ("unload_docks_titanium", "unload_docks_nickel", "unload_docks_cobalt", "unload_docks_iridium",
                  "unload_docks_waterice", "unload_docks_silica", "unload_docks_graphite", "unload_docks_misc", "parking_docks", "refuel_docks"))
    if not keys_ok: pr.append("dock INI keys")
    if 'uc_store.lua' not in mc or "ini_text(" not in mc: pr.append("settings text must come from the userConfig.json store (uc_store.lua, ini_text)")
    report("s4_mine_bindings", pr)


def m_atomic_write(fs, target, content):  # model of mine_cfg.lua M.write; fs = dict path -> content, fs["!fail"] = set of failing ops
    tmp, bak, fail, ops = target + ".tmp", target + ".bak", fs.setdefault("!fail", set()), []
    def put(path, s):
        if ("put", path) in fail: return False
        fs[path] = s; ops.append("put " + path); return True
    def fl():
        fs.pop(tmp, None); fs.pop(bak, None); return False, ops
    if not put(tmp, content) or fs.get(tmp) != content or ("verify",) in fail: return fl()
    old = fs.get(target)
    if old is not None:
        if not put(bak, old) or fs.get(bak) != old: return fl()
        if ("remove",) in fail: return fl()
        fs.pop(target); ops.append("remove target")
    if ("rename",) not in fail:
        fs[target] = fs.pop(tmp); ops.append("rename"); fs.pop(bak, None); return True, ops
    ops.append("step log")
    if put(target, content): fs.pop(tmp, None); fs.pop(bak, None); return True, ops
    if old is not None: put(target, old)
    fs.pop(tmp, None)
    if old is not None and fs.get(target) == old: fs.pop(bak, None)
    return False, ops


def m_flush(pend, ov, fails, saver):  # model of mineFlush: pend[w] = ids captured at queue time
    groups = {}
    for w, ids in pend.items(): groups.setdefault(",".join(ids), (ids, []))[1].append(w)
    calls = []
    for sig, (ids, ws) in groups.items():
        calls.append((ids, sorted(ws)))
        if saver(ids, ws):
            for w in ws: pend.pop(w); ov.pop(w, None)
            fails = 0
        else:
            fails += 1
            if fails >= 5: pend.clear(); fails = 0; return calls, fails, "gave up"
            return calls, fails, "retry"
    return calls, fails, "ok"


def check_mine_fix():  # S4 fixes: empty-apply guard, atomic INI write, no range_raw, pend targets, write backoff
    mc, ui = read(MINECFG), read(FLEET)
    pr = []
    ar = lua_body(ui, "local function applyRole(")
    if not re.search(r'if role == "Mine" then.*?if #ids == 0 then S\.msg = "Select ships first"; S\.hint = true; M\.repaint\(\); return end.*?applyMine\(ids\)', ar, re.S):
        pr.append("applyRole: empty-ids guard before applyMine missing")
    ids = []
    def apply_model(ids):  # returns (commands, writes)
        return ([], []) if not ids else ([("enable", i) for i in ids], ["write"])
    if apply_model(ids) != ([], []) or apply_model(["1"])[1] != ["write"]: pr.append("apply model")
    am = lua_body(ui, "local function applyMine(")
    if "m.pend" in am.split("FS.mine_apply")[0]: pr.append("applyMine must not take pend (queued for other ships)")
    report("s4fix_apply_guard", pr)

    pr = []
    fs = {"t.ini": "old"}
    ok, ops = m_atomic_write(fs, "t.ini", "new")
    if not (ok and fs == {"t.ini": "new", "!fail": set()} and ops == ["put t.ini.tmp", "put t.ini.bak", "remove target", "rename"]): pr.append("success path (no .tmp/.bak left) %r %r" % (fs, ops))
    fs = {"t.ini": "old", "!fail": {("put", "t.ini.tmp")}}
    ok, ops = m_atomic_write(fs, "t.ini", "new")
    if ok or fs.get("t.ini") != "old" or "t.ini.tmp" in fs: pr.append("tmp write failure must leave the target alone")
    fs = {"t.ini": "old", "!fail": {("put", "t.ini.bak")}}
    ok, ops = m_atomic_write(fs, "t.ini", "new")
    if ok or fs.get("t.ini") != "old" or "remove target" in ops or "t.ini.tmp" in fs or "t.ini.bak" in fs: pr.append(".bak copy failure must abort before removing the target")
    fs = {"t.ini": "old", "!fail": {("remove",)}}
    ok, ops = m_atomic_write(fs, "t.ini", "new")
    if ok or fs.get("t.ini") != "old" or "t.ini.bak" in fs or "t.ini.tmp" in fs: pr.append("remove failure keeps the original")
    fs = {"t.ini": "old", "!fail": {("rename",)}}
    ok, ops = m_atomic_write(fs, "t.ini", "new")
    if not ok or fs.get("t.ini") != "new" or "t.ini.tmp" in fs or "t.ini.bak" in fs or "step log" not in ops: pr.append("rename failure must fall back to a direct write: %r %r" % (fs, ops))
    fs = {"t.ini": "old", "!fail": {("rename",), ("put", "t.ini")}}
    ok, ops = m_atomic_write(fs, "t.ini", "new")
    if ok or "t.ini.tmp" in fs: pr.append("both fail: False and tmp removed")
    fs = {"!fail": set()}
    ok, ops = m_atomic_write(fs, "t.ini", "new")   # no target yet: no .bak, plain rename
    if not ok or fs.get("t.ini") != "new" or "t.ini.bak" in fs: pr.append("first write without a target")
    w = lua_body(mc, "function M.write(")
    # the atomic tmp/bak/rename replace is now the store's job (user_config.lua mutate/write_atomic, tests/test_fleet_userconfig.py); M.write only maps the lines into it and must fail closed
    for pat in ('UC.set("ini"', 'UC.set_section("iniShips"', "return false", "return true"):
        if pat not in w: pr.append("M.write lacks " + pat)
    if "io.open" in w: pr.append("M.write opens a file directly")
    ua = read(os.path.join(SCR, "user_config.lua"))
    for pat in ('p .. ".tmp"', "os.remove(p)", "os.rename(tmp, p)", "read_file(S.path) ~= data"):
        if pat not in ua: pr.append("user_config.lua lacks " + pat)
    if "never a partial" in mc: pr.append("misleading comment still there")
    if 'if ok then return true end\n  return false, "write failed"' not in mc.replace("\r\n", "\n"): pr.append("add_dock must return true on success")
    if "for _ = 1, 3 do" not in mc: pr.append("retry loop gone")
    report("s4fix_atomic_write_model", pr)

    pr = []
    if "range_raw" in mc: pr.append("range_raw fallback still in mine_cfg.lua")
    def eff(f, sec, glob):
        if f["sc"] == "ship" and sec.get(f["k"]): return sec[f["k"]]
        return glob.get(f["k"]) or f.get("def") or ""
    f = dict(k="radius", sc="ship", **{"def": "50km"})
    if eff(f, {}, {"range_raw": "1000"}) != "50km": pr.append("range_raw must never be shown")
    report("s4fix_no_range_raw", pr)

    pr = []
    saves = []
    def saver(ids, ws): saves.append((ids, sorted(ws))); return True
    pend = {"radius": ["5"], "warp_range": ["5"], "idle_seconds": ["7", "8"]}   # queued for ships 5 and 7/8, selection is now ship 9
    calls, fails, st = m_flush(pend, {}, 0, saver)
    if sorted(calls) != [(["5"], ["radius", "warp_range"]), (["7", "8"], ["idle_seconds"])] or pend: pr.append("flush targets %r" % (calls,))
    fl = lua_body(ui, "local function mineFlush(")
    if "grp.ids" not in fl or "selIds()" in fl: pr.append("mineFlush must use the captured ids, not selIds()")
    if "m.pend[f.w] = selIds()" not in ui: pr.append("pend must store the ids at queue time")
    report("s4fix_pend_targets", pr)

    pr = []
    pend = {"radius": ["5"]}
    fails, last = 0, None
    for _ in range(4):
        calls, fails, st = m_flush(pend, {}, fails, lambda i, w: False)
    if st != "retry" or fails != 4 or not pend: pr.append("4 failures keep retrying")
    calls, fails, st = m_flush(pend, {}, fails, lambda i, w: False)
    if st != "gave up" or pend or fails != 0: pr.append("5th failure must give up")
    if "m.fails >= 5" not in fl or "Could not write userConfig.json" not in fl or "m.wAt = os.clock()" not in fl: pr.append("source: give up / wAt on failure")
    if "((m.fails or 0) > 0 and 3 or 1)" not in ui: pr.append("source: 3 s backoff")
    report("s4fix_write_backoff", pr)


def m_parse_assign(v):  # model of parse_assign in fleet_stubs.lua
    v = (v or "").strip()
    if v in ("", "-"): return None
    if ":" not in v: return dict(ore=v, dockId="", dockName="")
    ore, rest = v.split(":", 1)
    if ":" not in rest: return dict(ore=ore, dockId=rest, dockName="")
    i, name = rest.split(":", 1)
    return dict(ore=ore, dockId=i, dockName=name)


def m_ship_row(line):  # real_ships reads r[10] only when present (old 9-column rows)
    r = line.split("|")
    return m_parse_assign(r[9] if len(r) >= 10 else None)


def m_doing(status, assign):  # model of doingText
    if assign and assign.get("ore") and "mining" in status.lower():
        return "Mining [%s]" % assign["ore"].upper()
    return status


def check_assign_doing():  # Part A Lua: Fleet miner assignment in the Doing text
    stubs, ui = read(STUBS), read(FLEET)
    pr = []
    if "r[10]" not in stubs or "parse_assign(r[10])" not in stubs: pr.append("fleet_stubs.lua does not read r[10]")
    if "assign = s.assign" not in ui: pr.append("shipsNow drops assign")
    for pat in ('UI.text(f("Txt_FrDoing"), doingText(s))', 'UI.cell(f("Txt_FeDoing"), og and ("In Group " .. og) or doingText(s))', '"Doing: " .. doingText(ship)', 'UI.text(f("Txt_DetLog_1"), "")', "assignSig(s), applied"):
        if pat not in ui: pr.append("fleet_ui.lua lacks " + pat)
    if 'UI.JM.status_text(' not in ui: pr.append("status_text use")
    if 'UI.text(f("Txt_FrDoing"), s.status)' in ui or '"Doing: " .. tostring(ship.status)' in ui: pr.append("raw status still shown")
    report("a_assign_source", pr)
    pr = []
    row = "5|Miner|3|0|0|-|100|80|40|Titanium:11:Dock Alpha"
    if m_ship_row(row) != dict(ore="Titanium", dockId="11", dockName="Dock Alpha"): pr.append("10-column row")
    if m_ship_row("5|Miner|3|0|0|-|100|80|40|-") is not None or m_ship_row("5|Miner|3|0|0|-|100|80|40|") is not None: pr.append("dash/empty")
    if m_ship_row("5|Miner|3|0|0|-|100|80|40") is not None: pr.append("old 9-column row")
    if m_parse_assign("Water ice:7:My Big Dock") != dict(ore="Water ice", dockId="7", dockName="My Big Dock"): pr.append("spaces")
    if m_parse_assign("Silica:9") != dict(ore="Silica", dockId="9", dockName="") or m_parse_assign("Silica") != dict(ore="Silica", dockId="", dockName=""): pr.append("fewer parts")
    report("a_assign_parse_model", pr)
    pr = []
    a = dict(ore="Titanium", dockId="11", dockName="Dock Alpha")
    if m_doing("Mining", a) != "Mining [TITANIUM]" or m_doing("mining", a) != "Mining [TITANIUM]": pr.append("mining")
    if m_doing("Docking", a) != "Docking" or m_doing("Mining", None) != "Mining": pr.append("unchanged")
    if m_doing("Mining", dict(ore="Nickel", dockId="4", dockName="")) != "Mining [NICKEL]": pr.append("no dock in text")
    report("a_doing_text_model", pr)


def m_modal_match(all_, q):  # model of modalMatch in fleet_win.lua
    q = str(q or "").lower()
    if q == "":
        return list(all_)
    return [o for o in all_ if o.get("pin") is True or q in (str(o.get("text") or o.get("id")) + " " + str(o.get("sub") or "")).lower()]


def check_r3a():  # round 3 part 1: modals (X, search, fixed icon boxes), role footer, fleet list, mine card, flee/fight
    ui, w, mc = read(FLEET), read(FLEET_WIN), read(os.path.join(SCR, "mine_cfg.lua"))
    stubs = read(STUBS)
    names = ui.split("M.NAMES")[1].split("\n}")[0]
    pr = []
    # -- modal filter model + source
    opts = [{"id": "a", "text": "Hangar One", "sub": "Station: Alpha"}, {"id": "b", "text": "Dock B", "sub": "Station: Beta"},
            {"id": "c", "text": "Parking", "pin": True}, {"id": "d", "text": None}]
    ids = lambda q: [o["id"] for o in m_modal_match(opts, q)]
    if ids("") != ["a", "b", "c", "d"]: pr.append("empty query must return all")
    if ids("HANGAR") != ["a", "c"]: pr.append("case-insensitive text match / pin kept: %r" % ids("HANGAR"))
    if ids("beta") != ["b", "c"]: pr.append("sub text must match: %r" % ids("beta"))
    if ids("zzz") != ["c"]: pr.append("pinned option must stay with no match")
    if ids("d") != ["b", "c", "d"]: pr.append("id used when text is nil: %r" % ids("d"))
    big = [{"id": i, "text": "item %d" % i} for i in range(200)]
    hit = m_modal_match(big, "item 19")[:90]   # filter over the FULL list, then the first 90
    if [o["id"] for o in hit][:2] != [19, 190] or len(hit) != 11: pr.append("filter must run before the 90 cap: %r" % len(hit))
    if "local modalMatch = LU.match" not in w: pr.append("modalMatch must be LU.match")
    lu_ = open(os.path.join(SCR, "listutil.lua"), encoding="utf-8").read()
    mm = lu_[lu_.index("match"):] if "match" in lu_ else ""
    if 'q == ""' not in mm or "o.pin == true" not in mm or "find(q, 1, true)" not in mm or ":lower()" not in mm or '" " .. tostring(o.sub or "")' not in mm: pr.append("modalMatch source")
    mp = lua_body(w, "local function modalPaint(")
    if "modalMatch(m.all, m.q)" not in mp or "math.min(#matched, MN)" not in mp: pr.append("modalPaint: filter then cap")
    if re.search(r"SetBrushFromTexture\(tex, true\)", w): pr.append("fleet_win.lua: SetBrushFromTexture(tex, true) in modal/row icon code")
    ii = lua_body(w, "local function itemIconOn(")
    if "SetBrushFromTexture(tex, false)" not in ii or "return false, why" not in ii: pr.append("itemIconOn must use (tex,false) and return (ok, why)")
    for f_, t_ in (("fleet_win.lua", w), ("fleet_ui.lua", ui)):
        if "Sz_ModalIcon_" in t_: pr.append(f_ + " references Sz_ModalIcon_ (fixed box, never touched)")
    if "S.mgen" not in lua_body(w, "local function modalClose(") or "S.mgen" not in lua_body(w, "local function modalSelect(") or "S.mgen" not in lua_body(w, "local function destroy("): pr.append("S.mgen not bumped in modalSelect/modalClose/M.close")
    mw = lua_body(w, "local function modalWatch(")
    if "M.loopGT(250" not in mw or "g ~= S.mgen or not S.modal" not in mw or "m.readAt" not in mw: pr.append("modalWatch: 250 ms loop / stops on mgen change")
    if 'Edt_ModalSearch' not in mw or "GetText():ToString()" not in mw: pr.append("modalWatch does not read the search box")
    if "m.iconT0 = m.iconT0 or os.clock()" not in mp: pr.append("icon retry start time must be set once")
    mk = lua_body(w, "local function modalPick(")
    if "m.shown[i]" not in mk or mk.index("modalClose()") > mk.index("m.onPick(o.id, o)"): pr.append("modalPick: m.shown[i] and close before onPick")
    ms = lua_body(w, "local function modalSelect(")
    if 'Edt_ModalSearch' not in ms or "FText(\"\")" not in ms or "readAt = os.clock() + 0.7" not in ms or "SetUserFocus" in ms: pr.append("modalSelect: clear search box, readAt, no focus")
    if 'onClick(w("Btn_ModalClose"), modalClose)' not in w or 'onClick(w("Btn_ModalOutside"), modalClose)' not in w: pr.append("modal close buttons not wired")
    for n in ("Edt_ModalSearch", "Img_ModalIcon_1", "Sz_FgArrowOpen", "Sz_FgArrowShut", "Btn_RlRecall", "Btn_RlHold", "Btn_RlDefault", "Chk_RlDFight", "Chk_RlAFight",
              "Img_RlMFuelHydrogen", "Img_RlMFuelWarp", "Img_RlMFuelDeuterium"):
        if '"%s"' % n not in names: pr.append(n + " not in M.NAMES")
    # -- removed names nowhere in the Lua
    lua_all = "\n".join(read(os.path.join(SCR, n)) for n in sorted(os.listdir(SCR)) if n.endswith(".lua"))
    for n in ("Txt_FgArrow", "Btn_FrRemove", "Btn_FrGoto", "Txt_FrRemove", "Txt_FrGoto", "Btn_ModalClose_Sz", "Btn_RlMineDefault", "Btn_RlMineRecall", "Btn_RlMineHold",
              "Sel_RlHItem", "Edt_RlHAmount", "Img_RlHItem\"", "Row_RlHAddRow", "Txt_RlHItemDelTxt"):
        if n in lua_all: pr.append("removed name still in Lua: " + n)
    if re.search(r"Btn_Rl(Mine|Haul|Defend|Attack|Escort)(Recall|Hold|Default)|Btn_Rl\" \.\. role", lua_all): pr.append("per-card footer strip still bound")
    # -- footer
    if 'UI.bind_button(pr, "Btn_RlDefault"' not in ui: pr.append("Btn_RlDefault not bound")
    bd = lua_body(ui, "function M.bind(")
    for pat in ('local role = S.rlRole', 'FS.defend_set(ids, stubVals("Defend"))', 'FS.attack_set(ids, stubVals("Attack"))', 'FS.haul_set(ids, { route = haulLoad()',
                'FS.escort_set(ids, { follow = v.follow, dist = v.dist })', "S.msg = \"Select ships first\"; S.hint = true"):
        if pat not in bd: pr.append("Role footer default lacks " + pat)
    # -- fleet list
    if 'api.setVis(f("Sz_FgArrowOpen"), r.folded and 1 or 4)' not in ui or 'api.setVis(f("Sz_FgArrowShut"), r.folded and 4 or 1)' not in ui: pr.append("group arrow vis toggles missing")
    if 'UI.bind_button(f, "Btn_FrDetails"' not in ui: pr.append("Btn_FrDetails handler missing")
    # -- mine card: dock hide + fuel icons + station
    if "function M.hides_special(tid) return tid ~= \"park\" and tid ~= \"refuel\" end" not in mc: pr.append("MC.hides_special")
    tids = re.findall(r'\{ id = "(\w+)", label = "[^"]+", key = "[^"]+", tag = "\w+"', mc)
    hides = lambda t: t != "park" and t != "refuel"
    if [t for t in tids if not hides(t)] != ["park", "refuel"] or len(tids) != 12: pr.append("hides_special false only for park/refuel: %r" % (tids,))   # 12 targets (L2: lonsdaleite, strangematter)
    tags = {"park": ["p1"], "refuel": ["r1", "r2"], "titanium": ["t1"]}
    def hide_set(tid):
        h = set()
        if hides(tid):
            for k in ("park", "refuel"): h.update(tags.get(k, []))
        return h
    if hide_set("titanium") != {"p1", "r1", "r2"} or hide_set("misc") != {"p1", "r1", "r2"} or hide_set("park") or hide_set("refuel"): pr.append("dock hide model")
    am = lua_body(ui, "local function mineAddDock(")
    if 'if MC.hides_special(tid) then for _, k in ipairs({ "park", "refuel" })' not in am or "hide[id] = true" not in am or "not hide[d.id]" not in am: pr.append("mineAddDock hide set")
    if "key = t.item" not in am or 'sub = d.station and ("Station: " .. d.station) or nil' not in am: pr.append("mineAddDock options: key/sub")
    if 'sid, sname = trim(p[6]), trim(p[7])' not in stubs or 'sid == "-1"' not in stubs: pr.append("fleet.docks station columns 6/7")
    fu = dict(re.findall(r'(\w+) = "(ITEM_\w+)"', mc.split("M.FUEL_ITEMS = {")[1].split("}")[0]))
    eng = re.findall(r'"(ITEM_\w+Fuel)"', read(os.path.join(ROOT, "mods", "MSFleet", "mb_logic.hpp")))
    if sorted(fu.values()) != sorted(eng): pr.append("FUEL_ITEMS %r vs engine %r" % (fu, eng))
    pm = lua_body(ui, "local function paintMine(")
    if 'S.painted["FI." .. g] ~= true' not in pm or "api.itemIconOn(pg(\"Img_RlMFuel\" .. g), MC.FUEL_ITEMS[g])" not in pm or 'why == "pending" then S.holoPending = true; S.painted.mineRows = nil' not in pm: pr.append("fuel icons: flag on success, retry on pending")
    ri = lua_body(ui, "local function rowIcon(")
    if 'why == "pending" then S.holoPending = true; S.painted.mineRows = nil' not in ri: pr.append("dock-row icon retry")
    # -- flee / fight
    flee = re.findall(r'n = "Edt_Rl([DA])Flee".*?min = 0, max = 100', ui)
    if sorted(flee) != ["A", "D"]: pr.append("flee min 0 max 100 on both roles")
    for L_ in "DA":
        if ui.index('"Chk_Rl%sFight"' % L_, ui.index("K.FIELDS = {")) > ui.index('"Edt_Rl%sFlee"' % L_, ui.index("K.FIELDS = {")): pr.append("Fight check must come before Flee")
    if 'enable(pr("Edt_Rl" .. M.FIELD_PREFIX[role] .. "Flee"), not rv.fight)' not in ui: pr.append("flee box not disabled by fight")
    if "v.flee = v.fight and 0 or v.flee" not in ui: pr.append("stub values: flee 0 when fight")
    pc = lua_body(ui, "function M.pollChecks(")
    if 'f.key == "fight" then edits = edits + 1' not in pc: pr.append("fight change must count as an edit")
    # model: clamp, 0 = never flee, uncheck restores the typed value
    clamp = lambda v: max(0, min(100, v))
    rv = {"flee": clamp(250), "fight": True}
    sent = rv["flee"] if not rv["fight"] else 0
    rv["fight"] = False
    if (clamp(-5), clamp(250), sent, rv["flee"] if not rv["fight"] else 0) != (0, 100, 0, 100): pr.append("flee/fight model")
    report("r3a_modals_footer_list_mine_flee", pr)


# ---- round 3 part 2 (cargo list and rules were replaced by the route editor, see check_r4_haul_ui) ----


def check_s2_role_avail():  # S2 D-E: RoleAvail.txt mask in real_ships, role_ok, greyed Defend/Attack, weapon refusal
    pr = []
    stubs, win, ui = read(STUBS), read(FLEET_WIN), read(FLEET)
    for pat in ('rdlines("RoleAvail.txt")', "rmask = ra[r[1]] or 7", "rscan = (ra[r[1]] == nil)", "function fleet.role_ok(ship, role)", "local RBIT = { Mine = 1, Haul = 2, Escort = 4, Defend = 8, Attack = 16, Clean = 32 }"):
        if pat not in stubs: pr.append("fleet_stubs.lua lacks " + pat)
    if "or 31" in stubs: pr.append("RoleAvail default must fail closed (7), not 31")
    if "o.off and { R = 0.45" not in win: pr.append("fleet_win.lua modalPaint does not grey o.off text")
    for pat in ("local function roleBlocked(ids, role)", 'opt.sub = "needs a weapon"', "options = roleOpts(ids)", 'if role == "Defend" or role == "Attack" then',
                'table.concat(nw, ", ") .. ": needs a weapon"', "local function anyScanning(ids)", '": scanning..."'):
        if pat not in ui: pr.append("fleet_ui.lua lacks " + pat)
    if "if #bad == 0 then" in ui: pr.append("applyRole still guards non-Mine msg on Mine-only bad")
    sn = lua_body(ui, "local function shipsNow(")  # rebuilt ship table must carry the RoleAvail fields (role_ok/anyScanning read them)
    for pat in ("rmask = s.rmask", "rscan = s.rscan"):
        if pat not in sn: pr.append("shipsNow drops " + pat)
    report("s2_role_avail", pr)

def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


def check_r3b():  # round 3 part 2: escort members, settings cog
    import subprocess, tempfile
    ui, w, mc, stubs = read(FLEET), read(FLEET_WIN), read(os.path.join(SCR, "mine_cfg.lua")), read(STUBS)
    names = ui.split("M.NAMES")[1].split("\n}")[0]
    pr = []
    for pat in ('function fleet.escort_load()', 'function fleet.escort_save(set)', '"FleetEscort.txt"', "local function atomic_write(name, text)", 'os.rename(path .. ".tmp", path)'):
        if pat not in stubs: pr.append("fleet_stubs.lua lacks " + pat)
    # the old cargo list + IF rules (and their model) are gone: the route editor is checked by check_r4_haul_ui
    for n in ("Dyn_FlEscGroups", "Btn_FlEscNew", "Sz_FlEscGroups", "Sb_FlEscGroups", "Bx_FlFollowing", "Sel_FlForm", "Txt_SelFlForm", "Bdr_EgRoot", "Row_EgRow", "Btn_EgPick", "Txt_EgName", "Btn_EgDel", "Txt_EgDel", "Txt_EsMsg", "Fe_Root", "Btn_Cog", "Pnl_Settings", "Btn_StClose", "Btn_StOutside"):
        if '"%s"' % n not in names: pr.append(n + " not in M.NAMES")
    # -- escort members model
    em, title = set(), lambda n: "Escorting you - %d %s" % (n, "ship" if n == 1 else "ships")
    ships = [("1", "None"), ("2", "None"), ("3", "Escort")]
    assigned = lambda: [i for i, r in ships if r == "Escort" or i in em]
    if assigned() != ["3"]: pr.append("escort baseline")
    em.add("1")
    if assigned() != ["1", "3"] or title(1) != "Escorting you - 1 ship" or title(2) != "Escorting you - 2 ships": pr.append("escort add / header text")
    em.discard("1")
    em.add("2"); em.add("1")
    back = {l for l in "\n".join(sorted(em)).splitlines()}   # file: one id per line
    if back != em: pr.append("escort file round-trip")
    em.clear()
    if assigned() != ["3"]: pr.append("stop all must clear the set")
    sel_txt = lambda sel: "Selected" if sel else "Select"
    sel_bg = lambda sel: "33291A" if sel else "2A2A2A"
    if (sel_txt(True), sel_txt(False), sel_bg(True), sel_bg(False)) != ("Selected", "Select", "33291A", "2A2A2A"): pr.append("select highlight model")
    for pat in ("escEnsure = function()", "pcall(FS.escort_load_groups)", "if inG[s.id] then assigned", 'string.format("Group %d - %d %s", S.escSel, #assigned, #assigned == 1 and "ship" or "ships")',
                "local function escAssign(id)", "local function escRemove(id)", "EG.add(groups, S.escSel, id)", "EG.remove(groups, id)", "FS.escort_save_groups, escEnsure()", "FS.escort_add(id, g.target)",
                "local ids = EG.del(groups, r.i)", "EG.new(K.CAPTAIN, M.ESC_DIST_DEF, \"diamond\")", '"Select or create a group first"', '"No escort group yet. Press + New escort group."',
                'UI.text(pe("Txt_FlStopAll"), "Empty group")', 'key = "escG"', 'box = "Dyn_FlEscGroups"', 'UI.sel_field(pe, "Sel_FlForm"', "EG.groupOf(escEnsure(), id)", 'dofile(SRC .. "escort_groups.lua")',
                'UI.text(pe("Txt_EsMsg"), S.escMsg or "")', 'setBrush(f("Fe_Root"), s.sel and "33291A" or "2A2A2A")',
                '" removed from escort"', '" added to escort"',
                'S.escMsg = "Selection cleared"', 'S.escMsg = "Group emptied"', "S.hint = nil; S.msg = nil; S.escMsg = nil",
                "tostring(S.escGroups and EG.groupOf(S.escGroups, s.id))"):
        if pat not in ui: pr.append("fleet_ui.lua lacks " + pat)
    # -- settings cog + modal
    # L3b: the cog switches to the General tab; the settings modal is no longer driven from Lua 
    if "Btn_Cog" not in ui or "api.setTab(K.TAB_CMB)" not in ui: pr.append("cog opens Pnl_Settings, whose Btn_StCombat must switch to TAB_CMB")
    if "settingsShow" in ui or "pollSettings" in ui or 'UI.index("Pnl_Settings")' in ui or "S.setOpen" in ui: pr.append("settings modal still driven from Lua")
    # Repair = Docks-tab General field (mine_cfg FIELDS); the cog-panel checkbox (Chk_StRepair/Row_StRepair/Txt_StRepairLbl) is gone
    if 'w = "Repair", k = "fleet_repair_on_refuel", sc = "global", kind = "chk", def = "0", gen = true' not in mc: pr.append("Repair General field missing")
    if 'M.REPAIR = { k = "fleet_repair_on_refuel", min = 0, max = 1 }' not in mc or "M.save({ [M.REPAIR.k] = on and \"1\" or \"0\" }, {}, {})" not in mc: pr.append("mine_cfg repair key / top-level write")
    eng = re.search(r'\{"fleet_repair_on_refuel", (\d+), (\d+),', read(os.path.join(ROOT, "mods", "MSFleet", "mb_logic.hpp")))
    if not eng or (int(eng.group(1)), int(eng.group(2))) != (0, 1): pr.append("SETTING_BOUNDS fleet_repair_on_refuel row is not {0,1}")
    if "StRepair" in ui: pr.append("cog repair widget still referenced in fleet_ui.lua")
    _t_ = read(os.path.join(ROOT, "ue", "MiningUnitUI", "scripts", "add_fleet_window.py"))
    if "StRepair" in _t_ or "Repair ships when" in _t_: pr.append("cog repair widget still in add_fleet_window.py")
    if "'RlMRepair'" not in read(os.path.join(ROOT, "ue", "MiningUnitUI", "scripts", "add_role_pages.py")): pr.append("Docks Repair checkbox missing in add_role_pages.py")
    # model: INI patch for the top-level key (insert before the first section, replace an existing line)
    k = "fleet_repair_on_refuel"
    a_ = m_patch(["radius=5km", "", "[ship.7]", "enabled=1"], None, {k: "1"}, [k])
    b_ = m_patch(["radius=5km", k + "=0", "[ship.7]", "enabled=1"], None, {k: "1"}, [k])
    if a_ != ["radius=5km", k + "=1", "", "[ship.7]", "enabled=1"] or b_ != ["radius=5km", k + "=1", "[ship.7]", "enabled=1"]: pr.append("ini patch model: %r %r" % (a_, b_))
    if m_patch([], None, {k: "0"}, [k]) != [k + "=0"]: pr.append("ini patch on an empty file")
    if "RemoveEntry" in ui or "RemoveEntry" in w: pr.append("RemoveEntry used")
    report("r3b_haul_escort_settings", pr)

# ---- round 4 slice 1: sectors.lua / haul_route.lua / roles / stubs / doing-now fallback ----
R4_SECS = [["12", "Zeta Belt", "Iron, Ice", "ITEM_Iron, ITEM_Ice", "1,10,20,30"], ["7", "  ", "Nickel", "ITEM_Nickel", "1,13,24,30"],
           ["3", "alpha", "six", "a,b,c,d,e,f", "2,0,0,0"], ["", "no id"], ["5", "Bad at", "", "", "1,2,3"], ["6", "NaN at", "", "", "1,x,3,4"]]


def sec_parse(rows):
    out = []
    for r in rows:
        r = list(r) + [""] * 5
        i = r[0].strip()
        if not i:
            continue
        name = r[1].strip() or i
        ores = [o.strip() for o in r[3].split(",") if o.strip()]
        try:
            t = [float(x) for x in r[4].split(",") if x != ""]
            at = t if len(t) == 4 else None
        except ValueError:
            at = None
        out.append(dict(id=i, name=name, ores=ores, at=at))
    return sorted(out, key=lambda s: (s["name"].lower(), s["id"]))


def sec_km(at, me):
    if not at or not me or at[0] != me[0]:
        return "-"
    d = math.sqrt(sum((at[i] - me[i]) ** 2 for i in (1, 2, 3)))
    return "%d km" % math.floor(d * 2.048 + 0.5)


MINE_SPEC = [("none", "(none - never warp)"), ("auto", "AUTO - closest sector with the ore")]
ATK_SPEC = [("current", "Current sector (where the ship is)"), ("whole", "Whole system (may warp to other sectors)"), ("center", "Around group center"), ("hold", "Hold position (engage only what comes near)")]


def sec_options(secs, me, specials):
    out = ["%s=%s" % (i, t) for i, t in specials]
    out += ["%s=%s (%s)|%s|%s|%s" % (s["id"], s["name"], s["id"], s["name"], s["id"], sec_km(s["at"], me)) for s in secs]
    return out


def sec_label(i, secs):
    fixed = {"auto": "AUTO", "current": "Current sector", "adjacent": "Current sector", "whole": "Whole system", "center": "Around group center"}
    if i in (None, "", "none"):
        return "(none)"
    if i in fixed:
        return fixed[i]
    for s in secs:
        if s["id"] == i:
            return "%s (%s)" % (s["name"], i)
    return i


def sec_scenario_py():
    secs = sec_parse(R4_SECS)
    out = ["|".join("%s,%s,%d,%s" % (s["id"], s["name"], len(s["ores"]), "nil" if s["at"] is None else "at") for s in secs)]
    zeta = [s for s in secs if s["id"] == "12"][0]
    out += [sec_km(zeta["at"], [1, 70, 80, 60]), sec_km(zeta["at"], [2, 70, 80, 60]), sec_km(zeta["at"], None), sec_km(None, [1, 0, 0, 0])]
    out.append(";".join(sec_options(secs, [1, 70, 80, 60], MINE_SPEC)))
    out.append(";".join(sec_options(secs, None, ATK_SPEC)))
    out.append(",".join(sec_label(x, secs) for x in (None, "", "none", "auto", "whole", "center", "adjacent", "12", "999")))
    out.append(str(len(zeta["ores"])) + ":" + ",".join(zeta["ores"]))
    return out


SEC_LUA_DRIVER = r"""local S = dofile(arg[1] .. "sectors.lua")
local rows = { { "12", "Zeta Belt", "Iron, Ice", "ITEM_Iron, ITEM_Ice", "1,10,20,30" }, { "7", "  ", "Nickel", "ITEM_Nickel", "1,13,24,30" },
  { "3", "alpha", "six", "a,b,c,d,e,f", "2,0,0,0" }, { "", "no id" }, { "5", "Bad at", "", "", "1,2,3" }, { "6", "NaN at", "", "", "1,x,3,4" } }
local out = {}
local secs = S.parse(rows)
local t = {}
for _, s in ipairs(secs) do t[#t + 1] = s.id .. "," .. s.name .. "," .. #s.ores .. "," .. (s.at == nil and "nil" or "at") end
out[#out + 1] = table.concat(t, "|")
local zeta
for _, s in ipairs(secs) do if s.id == "12" then zeta = s end end
out[#out + 1] = S.km(zeta.at, { 1, 70, 80, 60 })
out[#out + 1] = S.km(zeta.at, { 2, 70, 80, 60 })
out[#out + 1] = S.km(zeta.at, nil)
out[#out + 1] = S.km(nil, { 1, 0, 0, 0 })
local function opts(o) local q = {} for _, x in ipairs(o) do q[#q + 1] = x.id .. "=" .. (x.cols[2] and (x.text .. "|" .. table.concat(x.cols, "|")) or x.text) end return table.concat(q, ";") end
out[#out + 1] = opts(S.options(secs, { 1, 70, 80, 60 }, S.MINE_SPECIALS))
out[#out + 1] = opts(S.options(secs, nil, S.ATTACK_SPECIALS))
local l = {}
for _, x in ipairs({ "\0", "", "none", "auto", "whole", "center", "adjacent", "12", "999" }) do l[#l + 1] = S.label(x ~= "\0" and x or nil, secs) end
out[#out + 1] = table.concat(l, ",")
out[#out + 1] = #zeta.ores .. ":" .. table.concat(zeta.ores, ",")
print(table.concat(out, "\n"))
"""


def hrt_new():
    return dict(dock="", act="load", item="any", amt=0, cond=dict(on=False, scope="dock", item="", op="lt", n=0, mode="wait"))


HRT_ACTS, HRT_OPS, HRT_SCOPES, HRT_MODES = ("load", "unload", "wait", "refuel", "park"), ("lt", "gt", "eq"), ("dock", "ship"), ("wait", "skip")
HRT_OPTXT, HRT_SCTXT = dict(lt="below", gt="above", eq="equal to"), dict(dock="dock stock", ship="ship cargo")


def hrt_line(s):
    c = s["cond"]
    return "|".join(["S", str(s["dock"]), s["act"], str(s["item"]), str(s["amt"]), "1" if c["on"] else "0", c["scope"], str(c["item"]), c["op"], str(c["n"]), c["mode"]])


def hrt_parse(line):
    p = line.split("|")
    if p[0] != "S" or len(p) != 11:
        return None
    try:
        amt, n = float(p[4]), float(p[9])
    except ValueError:
        return None
    if p[2] not in HRT_ACTS or p[6] not in HRT_SCOPES or p[8] not in HRT_OPS or p[10] not in HRT_MODES:
        return None
    return dict(dock=p[1], act=p[2], item=p[3], amt=max(0, math.floor(amt)), cond=dict(on=p[5] == "1", scope=p[6], item=p[7], op=p[8], n=max(0, math.floor(n)), mode=p[10]))


def hrt_load(text):
    steps, rep = [], False
    for ln in (text + "\n").split("\n"):
        ln = ln.rstrip("\r")
        if ln == "P|1":
            rep = True
        elif len(steps) < 12:
            s = hrt_parse(ln)
            if s:
                steps.append(s)
    return steps, rep


def hrt_save(steps, rep):
    return "\n".join(["P|" + ("1" if rep else "0")] + [hrt_line(s) for s in steps]) + "\n"


def hrt_sum(s, name=None):
    c = s["cond"]
    if not c["on"]:
        return ""
    return "if %s %s %s %s: %s" % (HRT_SCTXT[c["scope"]], name(c["item"]) if name else c["item"], HRT_OPTXT[c["op"]], c["n"], c["mode"])


def hrt_step(dock=""):
    s = hrt_new()
    s["dock"] = dock
    return s


def hrt_ids(lst):
    return ",".join(s["dock"] for s in lst)


def hrt_scenario_py():
    out = [hrt_line(hrt_new())]
    st = hrt_step("7")
    st.update(act="unload", item="ITEM_Iron", amt=5)
    st["cond"].update(on=True, item="ITEM_Iron", n=50)
    out.append(hrt_line(st))
    out.append(str(hrt_line(hrt_parse(hrt_line(st))) == hrt_line(st)))
    for bad in ("", "X|1|load|any|0|0|dock||lt|0|wait", "S|1|load|any|0|0|dock||lt|0", "S|1|dance|any|0|0|dock||lt|0|wait", "S|1|load|any|0|0|moon||lt|0|wait",
                "S|1|load|any|0|0|dock||zz|0|wait", "S|1|load|any|0|0|dock||lt|0|later", "S|1|load|any|abc|0|dock||lt|0|wait", "S|1|load|any|0|0|dock||lt|x|wait", "S|1|load|any|0|0|dock||lt|0|wait|extra"):
        out.append(str(hrt_parse(bad)))
    f = hrt_parse("S|1|wait||50.7|1|ship|X|gt|-3|skip")
    out.append("%s,%s,%s" % (f["amt"], f["cond"]["n"], f["cond"]["op"]))
    lst, res = [], []
    for i in range(13):
        if len(lst) >= 12:
            res.append("Falsefull")
        else:
            lst.append(hrt_step(str(i + 1)))
            res.append("True")
    out.append(",".join(res))
    out.append(hrt_ids(lst))
    mv = []
    for i, d in ((1, -1), (12, 1), (1, 1)):
        j = i + d
        ok = 1 <= i <= len(lst) and 1 <= j <= len(lst)
        if ok:
            lst[i - 1], lst[j - 1] = lst[j - 1], lst[i - 1]
        mv.append(str(ok))
    out.append(",".join(mv) + ":" + hrt_ids(lst))
    lst.pop(1)
    out.append(hrt_ids(lst))
    nm = lambda k: k.replace("ITEM_", "")
    out.append(hrt_sum(st, nm) + "|" + hrt_sum(hrt_new()) + "|" + hrt_sum(f) + "|" + hrt_sum(f, nm))
    text = hrt_save([hrt_step(str(i)) for i in range(1, 15)], True)
    back, rep = hrt_load(text)
    out.append("%s,%s,%s" % (len(back), rep, text.splitlines()[0]))
    out.append("%s,%s" % (len(hrt_load("P|0\n" + hrt_line(st) + "\r\nS|bad\n")[0]), hrt_load("P|0\n")[1]))
    out.append(str(hrt_save([], False) == "P|0\n"))
    return out


HRT_LUA_DRIVER = r"""local H = dofile(arg[1] .. "haul_route.lua")
local out = {}
local function step(dock) local s = H.new(); s.dock = dock or ""; return s end
local function ids(l) local t = {} for _, x in ipairs(l) do t[#t + 1] = x.dock end return table.concat(t, ",") end
local function B(v) return v and "True" or "False" end
out[#out + 1] = H.line(H.new())
local st = step("7")
st.act, st.item, st.amt = "unload", "ITEM_Iron", 5
st.cond.on, st.cond.item, st.cond.n = true, "ITEM_Iron", 50
out[#out + 1] = H.line(st)
out[#out + 1] = B(H.line(H.parse(H.line(st))) == H.line(st))
for _, bad in ipairs({ "", "X|1|load|any|0|0|dock||lt|0|wait", "S|1|load|any|0|0|dock||lt|0", "S|1|dance|any|0|0|dock||lt|0|wait", "S|1|load|any|0|0|moon||lt|0|wait",
  "S|1|load|any|0|0|dock||zz|0|wait", "S|1|load|any|0|0|dock||lt|0|later", "S|1|load|any|abc|0|dock||lt|0|wait", "S|1|load|any|0|0|dock||lt|x|wait", "S|1|load|any|0|0|dock||lt|0|wait|extra" }) do
  out[#out + 1] = H.parse(bad) == nil and "None" or "PARSED"
end
local f = H.parse("S|1|wait||50.7|1|ship|X|gt|-3|skip")
out[#out + 1] = f.amt .. "," .. f.cond.n .. "," .. f.cond.op
local lst, res = {}, {}
for i = 1, 13 do
  local ok, why = H.add(lst)
  if ok then lst[#lst].dock = tostring(i) end
  res[#res + 1] = B(ok) .. (why or "")
end
out[#out + 1] = table.concat(res, ",")
out[#out + 1] = ids(lst)
local m1, m2, m3 = H.move(lst, 1, -1), H.move(lst, 12, 1), H.move(lst, 1, 1)
out[#out + 1] = B(m1) .. "," .. B(m2) .. "," .. B(m3) .. ":" .. ids(lst)
H.remove(lst, 2)
out[#out + 1] = ids(lst)
local nm = function(k) return (k:gsub("ITEM_", "")) end
out[#out + 1] = H.sum(st, nm) .. "|" .. H.sum(H.new()) .. "|" .. H.sum(f) .. "|" .. H.sum(f, nm)
local steps = {}
for i = 1, 14 do steps[#steps + 1] = step(tostring(i)) end
local text = H.save_text(steps, true)
local back, rep = H.load_text(text)
out[#out + 1] = #back .. "," .. B(rep) .. "," .. text:match("^[^\n]*")
local b2 = H.load_text("P|0\n" .. H.line(st) .. "\r\nS|bad\n")
local _, r3 = H.load_text("P|0\n")
out[#out + 1] = #b2 .. "," .. B(r3)
out[#out + 1] = B(H.save_text({}, false) == "P|0\n")
print(table.concat(out, "\n"))
"""


def run_lua(driver, *args):
    import subprocess, tempfile
    lua = find_lua()
    if not lua:
        return None, "lua.exe not found"
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w") as fh:
            fh.write(driver)
        r = subprocess.run([lua, drv] + list(args), capture_output=True, text=True, timeout=30)
    lines, skip = [], False
    for l in r.stdout.splitlines():
        l = l.rstrip("\r")
        if l.startswith("[FleetUI] FleetSettings path="):   # load probe of mine_cfg.lua (always on), not under test
            continue
        if l == "[FleetUI] STEP MSCore fleets API missing: game fleets off":   # the one expected line (no MSCore in the test env); print adds a blank after it
            skip = True
            continue
        if skip and l == "":
            skip = False
            continue
        skip = False
        lines.append(l)
    return lines, r.stderr.strip()[:300]


SHIP_KM_DRIVER = r"""local S = dofile(arg[1] .. "sectors.lua")
local me = { 6, -5, 395, 0 }
print(S.km({ 6, -5, 395, 0 }, me) .. "|" .. S.km({ 6, 85, 400, 0 }, me) .. "|" .. S.km({ 7, -5, 395, 0 }, me))
"""

# 2026-12-08 Sector Selector ore strip: 6th field "ITEM_X=12,ITEM_Y=64+" (64+ = capped fallback), no field = registry unusable ("?" per static ore).
# Output per row: id:key=count,... |highlight (1 = first icon is the ship's ore) |none (usable registry, no rocks)
SEC_ROCKS_DRIVER = r"""local S = dofile(arg[1] .. "sectors.lua")
local rows = { { "12", "Zeta Belt", "Iron, Ice", "ITEM_Iron, ITEM_Ice", "1,10,20,30", "ITEM_Iron=12,ITEM_Ice=64+" },
  { "20", "Gamma", "Iron", "ITEM_Iron", "1,10,20,30", "" }, { "21", "Delta", "Iron", "ITEM_Iron", "1,10,20,30", "ITEM_Iron=1" },
  { "22", "Epsilon", "Iron", "ITEM_Iron", "1,10,20,30" }, { "30", "Big", "Iron", "ITEM_Iron", "1,10,20,30", "ITEM_Iron=17208,ITEM_Ice=999" } }
local secs = S.parse(rows)
local out = {}
for _, ctx in ipairs({ { ores = true, ore = "ITEM_Iron" }, { ores = true, ore = "ITEM_Ice" }, { ores = true } }) do
  for _, o in ipairs(S.options(secs, nil, {}, ctx)) do
    local t = {}
    for k, key in ipairs(o.ores) do t[#t + 1] = key .. "=" .. o.orenum[k] end
    out[#out + 1] = o.id .. ":" .. table.concat(t, ",") .. "|" .. tostring(o.orehl) .. "|" .. tostring(o.none) .. "|" .. o.cols[5]
  end
  out[#out + 1] = "--"
end
print(table.concat(out, "\n"))
"""
SEC_ROCKS_WANT = ["30:ITEM_Iron=17,208,ITEM_Ice=999|1|false|", "21:ITEM_Iron=1|1|false|", "22:ITEM_Iron=?|1|false|", "20:ITEM_Iron=0|1|false|", "12:ITEM_Iron=12,ITEM_Ice=64+|1|false|", "--",
                  "30:ITEM_Ice=999,ITEM_Iron=17,208|1|false|", "21:ITEM_Ice=0,ITEM_Iron=1|1|false|", "22:ITEM_Iron=?|nil|false|", "20:ITEM_Ice=0|1|false|", "12:ITEM_Ice=64+,ITEM_Iron=12|1|false|", "--",
                  "30:ITEM_Iron=17,208,ITEM_Ice=999|nil|false|", "21:ITEM_Iron=1|nil|false|", "22:ITEM_Iron=?|nil|false|", "20:|nil|true|", "12:ITEM_Ice=64+,ITEM_Iron=12|nil|false|", "--"]


def check_r4_sectors():
    pr = []
    # ShipChunk.txt: every fleet ship has a chunk; the Lua reader prefers it, MiningStatusX is the fallback
    stubs = read(os.path.join(SCR, "fleet_stubs.lua"))
    if '"ShipChunk.txt"' not in stubs or '"MiningStatusX.txt"' not in stubs: pr.append("fleet_stubs.lua lacks the ShipChunk.txt reader / fallback")
    # me = {6,-5,395,0}: 1903 (same chunk) -> 0 km; 2213 at {6,85,400,0}: sqrt(90^2+5^2)*2.048 = 184.6 -> 185 km; other system -> -
    got2, err2 = run_lua(SHIP_KM_DRIVER, os.path.join(SCR, ""))
    if got2 is not None and "\n".join(got2).strip() != "0 km|185 km|-": pr.append("sectors km me={6,-5,395,0}: %r (%s)" % (got2, err2))
    src = read(os.path.join(SCR, "sectors.lua"))
    want = sec_scenario_py()
    if want[0].split("|") != ["7,7,1,at", "3,alpha,6,at", "5,Bad at,0,nil", "6,NaN at,0,nil", "12,Zeta Belt,2,at"]: pr.append("parse/sort model %r" % want[0])
    if want[1:5] != ["184 km", "-", "-", "-"]: pr.append("km model %r" % (want[1:5],))
    if want[7] != "(none),(none),(none),AUTO,Whole system,Around group center,Current sector,Zeta Belt (12),999": pr.append("label model %r" % want[7])
    if not want[5].startswith("none=(none - never warp);auto=AUTO - closest sector with the ore;7=7 (7)|7|7|"): pr.append("options model %r" % want[5])
    if not want[6].startswith("current=Current sector (where the ship is);whole=Whole system (may warp to other sectors);center=Around group center;hold=Hold position (engage only what comes near);7=7 (7)|7|7|-;3=alpha (3)|alpha|3|-;"): pr.append("options no-me model %r" % want[6])
    got, err = run_lua(SEC_LUA_DRIVER, os.path.join(SCR, ""))
    if got is None: print("info r4: lua.exe not found, sectors.lua run skipped")
    elif got != want: pr.append("sectors.lua vs model: %r != %r (%s)" % (got, want, err))
    got_r, err_r = run_lua(SEC_ROCKS_DRIVER, os.path.join(SCR, ""))
    if got_r is not None and got_r != SEC_ROCKS_WANT: pr.append("sectors rock counts: %r (%s)" % (got_r, err_r))
    for pat in ("M.MINE_SPECIALS", "M.ATTACK_SPECIALS", "2.048", "function M.label", "function M.options"):
        if pat not in src: pr.append("sectors.lua lacks " + pat)
    if re.search(r"\b(FText|StaticFindObject|RegisterHook|FindAllOf|io\.open)\b", src): pr.append("sectors.lua must stay pure")
    report("r4_sectors", pr)


def check_r4_route():
    pr = []
    src = read(os.path.join(SCR, "haul_route.lua"))
    for pat in ("M.MAX = 200", "M.POOL = 12", "M.MAXC = 20", "function M.sentence", "function M.cond_add", "function M.copy", "function M.needsItem", "function M.load_text", "function M.save_text", "function M.sum",
                'M.ACTS = { { id = "load", text = "Load item" }, { id = "unload", text = "Unload item" }, { id = "wait", text = "Wait" }, { id = "refuel", text = "Refuel" }, { id = "park", text = "Park" } }',
                '{ id = "stop", text = "Stop the route" }'):
        if pat not in src: pr.append("haul_route.lua lacks " + pat)
    if re.search(r"\b(FText|StaticFindObject|RegisterHook|FindAllOf|io\.open)\b", src): pr.append("haul_route.lua must stay pure")
    if os.path.exists(os.path.join(SCR, "haul_rules.lua")): pr.append("haul_rules.lua must be deleted")
    report("r4_route", pr)


def roles_load_py(text):
    out = {}
    for ln in text.split("\n"):
        ln = ln.rstrip("\r")
        if not ln:
            continue
        p = (ln + "|").split("|")
        i, r = p[0].strip(), p[1].strip()
        if i and r:
            out[i] = r
    return out


def roles_save_py(m):
    ids = sorted(m, key=lambda a: (0, int(a), a) if a.isdigit() else (1, 0, a))
    return "".join("%s|%s\n" % (i, m[i]) for i in ids)


def check_r4_roles():
    pr = []
    m = {"12": "Haul", "3": "Attack", "30": "Escort", "4": "Defend"}
    txt = roles_save_py(m)
    if txt != "3|Attack\n4|Defend\n12|Haul\n30|Escort\n" or roles_load_py(txt) != m: pr.append("roles round trip %r" % txt)
    if roles_load_py(" 5 | Haul \n\n|Haul\n6|\r\n7|Escort\r\n") != {"5": "Haul", "7": "Escort"}: pr.append("roles trim/empty")
    if roles_save_py({}) != "": pr.append("empty roles file")
    report("r4_roles", pr)


NET_ROWS = [("refuel", "7", "Dock A", "none"), ("unload", "7", "", "none"), ("refuel", "0", "", "flying"), ("none", "0", "", "none"), ("flee", "0", "", "none"), ("none", "0", "", "holding"), ("park", "", "", "")]


def net_row(intent, waits, dname, phase):  # real NetShips.txt layout (mb_net.hpp net_write): 17 columns
    return ["9", intent, "5,6", waits, "0", "12", "", "0", "300", "0", "Shotter", dname, "", "0", "0", "", phase]


def net_status_py(r):
    t = lambda i: r[i - 1].strip() if i <= len(r) else ""
    intent, phase, waits = t(2), t(17), t(4)
    word = intent[:1].upper() + intent[1:] if intent not in ("", "none") else "Dock"
    if waits not in ("", "0"):
        return word + ": waiting for dock " + (t(12) or waits)
    if phase not in ("", "none"):
        return word + ": " + phase
    if intent not in ("", "none"):
        return word
    return None


NET_LUA_DRIVER = r"""local FS = dofile(arg[1] .. "fleet_stubs.lua")
local function row(intent, waits, dname, phase)
  return { "9", intent, "5,6", waits, "0", "12", "", "0", "300", "0", "Shotter", dname, "", "0", "0", "", phase }
end
local out = {}
for _, c in ipairs({ { "refuel", "7", "Dock A", "none" }, { "unload", "7", "", "none" }, { "refuel", "0", "", "flying" }, { "none", "0", "", "none" },
  { "flee", "0", "", "none" }, { "none", "0", "", "holding" }, { "park", "", "", "" } }) do
  out[#out + 1] = tostring(FS.net_status(row(c[1], c[2], c[3], c[4])))
end
print(table.concat(out, "\n"))
"""


def check_r4_stubs():
    pr = []
    stubs, mc, ui, hpp = read(STUBS), read(MINECFG), read(FLEET), read(MB_LOGIC)
    for pat in ('function fleet.sectors()', 'dofile(SRC .. "sectors.lua")', '"Sectors"', 'function fleet.pinned()', '"MiningPinned"', 'function fleet.ship_chunk(id)', '"MiningStatusX.txt"', "r[10]",
                'function fleet.warp_belt(ids) send_all({ "warp_belt" }, ids) end', 'function fleet.haul_route_load(rid)', 'function fleet.haul_route_save(steps, rep, rid)', '"FleetHaulRoute.txt"',
                'dofile(SRC .. "haul_route.lua")', 'function fleet.roles_load()', 'function fleet.roles_save(map)', '"FleetRoles.txt"', "function fleet.haul_set(...) stub(", "fleet.net_status = net_status",
                'rdlines("NetShips.txt")', 'or net[r[1]] or "Idle"'):
        if pat not in stubs: pr.append("fleet_stubs.lua lacks " + pat)
    for name in sorted(os.listdir(SCR)):
        if name.endswith(".lua"):
            t = read(os.path.join(SCR, name))
            if ("haul_rules" in t or "FleetHaulRules" in t or "haul_cfg_" in t): pr.append(name + " still references haul_rules / FleetHaulRules")
            if "mscore.lua" in t: pr.append(name + " loads mscore.lua")
    if 'k = "belt_sector"' not in mc or 'kind = "sel"' not in mc or 'def = "auto"' not in mc: pr.append("mine_cfg lacks belt_sector sel field")
    if 'f.kind == "sel" then return raw end' not in mc: pr.append("display of sel kind")
    if '"belt_sector"' not in hpp: pr.append("engine has no belt_sector key")
    if re.search(r'\{"belt_sector"', hpp): pr.append("belt_sector got a SETTING_BOUNDS row: mine_cfg must mirror it")
    # doing-now fallback: NetShips.txt only for ships without a MiningStatus row
    want = [net_status_py(net_row(*c)) for c in NET_ROWS]
    if want != ["Refuel: waiting for dock Dock A", "Unload: waiting for dock 7", "Refuel: flying", None, "Flee", "Dock: holding", "Park"]: pr.append("net_status model %r" % (want,))
    got, err = run_lua(NET_LUA_DRIVER, os.path.join(SCR, ""))
    if got is None: print("info r4: lua.exe not found, net_status run skipped")
    elif got != [str(x) if x is not None else "nil" for x in want]: pr.append("net_status lua vs model %r (%s)" % (got, err))
    mb = read(os.path.join(ROOT, "mods", "MSFleet", "mb_net.hpp"))
    if mb.count('"|" + net_name(g_net_ship_names, s.sid)') != 1 or "net_phase_text(s.phase)" not in mb: pr.append("NetShips.txt writer layout changed: re-check net_status columns")
    report("r4_stubs", pr)


ACT_LUA_DRIVER = r"""local dir = arg[1]
local rec, delays = {}, {}
local real_open = io.open
io.open = function(n, m)
  if tostring(n):find("MiningCmd.txt", 1, true) and m == "w" then
    return { write = function(_, s) rec[#rec + 1] = s end, close = function() end }
  end
  return real_open(n, m)
end
local cur = 0
function ExecuteWithDelay(d, f) delays[#delays + 1] = { d, f } end
local calls = {
  { "start", {"7","3","9"} }, { "hold", {"7","3"} }, { "dock", {"7","3"} }, { "dock_auto", {"7","3"} }, { "undock", {"7","3"} },
  { "refuel", {"7","3"} }, { "recall", {"7","3"} }, { "emergency_stop", {"7","3"} }, { "park", {"7","3"} }, { "collect", {"7","3"} },
  { "dock_mining", {"7","3"} }, { "warp_belt", {"7","3"} }, { "dock_to", {"7","3"}, "42" }, { "set_role", {"7","3"}, "Mine" },
  { "set_role", {"7","3"}, "None" }, { "set_role", {"7","3"}, "Escort" },{ "ship_detail", 5 }, { "ship_detail", nil },
}
for _, c in ipairs(calls) do
  rec, delays = {}, {}
  local FS = dofile(dir .. "fleet_stubs.lua")
  FS[c[1]](c[2], c[3])
  local out = {}
  local function add(d, s) out[#out + 1] = d .. "@" .. (s:gsub("^%d+|", ""):gsub("%s+$", "")) end
  for _, l in ipairs(rec) do add(0, l) end
  for _, d in ipairs(delays) do rec = {}; d[2](); add(d[1], rec[1] or "NONE") end
  print(c[1] .. (c[3] and (":" .. c[3]) or "") .. " " .. table.concat(out, " "))
end
-- two calls in one tick: second batch queued after the first, nothing overwritten
rec, delays = {}, {}
local FS = dofile(dir .. "fleet_stubs.lua")
FS.hold({"1","2"}); FS.refuel({"3"})
local ds = {}
for _, d in ipairs(delays) do ds[#ds + 1] = d[1] end
print("TICK " .. #rec .. " " .. table.concat(ds, ","))
"""

ACT_CASES = [  # (label, [(delay, "ship|cmd")]) expected per call. L1: actions in the do: list send "do:<act>" (mb_actions.hpp)
    ("start", ["0@7|do:mine_start", "400@3|do:mine_start", "800@9|do:mine_start"]),
    ("hold", ["0@7|mine_stop", "400@3|mine_stop"]),
    ("dock", ["0@7|do:dock_auto", "400@3|do:dock_auto"]),
    ("dock_auto", ["0@7|do:dock_auto", "400@3|do:dock_auto"]),
    ("undock", ["0@7|do:undock", "400@3|do:undock"]),
    ("refuel", ["0@7|do:dock_refuel", "400@3|do:dock_refuel"]),
    ("recall", ["0@7|do:recall", "400@3|do:recall"]),
    ("emergency_stop", ["0@7|stop_all", "400@3|stop_all"]),
    ("park", ["0@7|do:park", "400@3|do:park"]),
    ("collect", ["0@7|collect_ore", "400@3|collect_ore"]),
    ("dock_mining", ["0@7|do:dock_mining", "400@3|do:dock_mining"]),
    ("warp_belt", ["0@7|warp_belt", "400@3|warp_belt"]),
    ("dock_to:42", ["0@7|do:dock_to:42", "400@3|do:dock_to:42"]),
    ("set_role:Mine", ["0@7|ship_enable", "400@3|ship_enable"]),
    ("set_role:None", ["0@7|ship_disable", "400@3|ship_disable"]),
    ("set_role:Escort", ["0@7|ship_disable", "400@3|ship_disable"]),
    ("ship_detail", ["0@5|ship_detail"]),
    ("ship_detail", ["0@0|ship_detail"]),
]


def check_actions():  # slice 2: every fleet action = ONE shared engine command per ship, 400 ms apart, queued
    pr = []
    got, err = run_lua(ACT_LUA_DRIVER, os.path.join(SCR, ""))
    if got is None:
        print("info actions: lua.exe not found, action run skipped"); return report("actions", pr)
    if len(got) != len(ACT_CASES) + 1: return report("actions", ["driver output %r (%s)" % (got, err)])
    for line, (label, want) in zip(got, ACT_CASES):
        name, _, rest = line.partition(" ")
        if name != label or rest.split() != want: pr.append("%s: got %r want %r" % (label, rest, want))
        if any("stop_all" in w for w in want) != (label == "emergency_stop"): pr.append(label + ": stop_all misuse")
    if got[-1] != "TICK 1 400,800": pr.append("same-tick queue: %r" % got[-1])
    stubs = read(STUBS)
    for pat in ('local free_at = 0', 'function fleet.dock_to(ids, dock_id)', '"do:dock_to:" .. tostring(dock_id)', 'send_all({ "collect_ore" }, ids)', 'send_all({ "ship_detail" }, { id or 0 })'):
        if pat not in stubs: pr.append("fleet_stubs.lua lacks " + pat)
    if re.search(r'send_all\(\{[^}]*,', stubs): pr.append("a stub sends several commands per ship")
    report("actions", pr)


# ---- round 4 slice 3: numeric clamp, Sector Selector modal, Mine warp, Haul route editor, role display ----
def sync_py(raw, cur, focused, lo=0, hi=None, integer=False):
    """python model of syncBox: returns (box rewrite text or None, number to store or None)"""
    if raw == "":
        return (None if focused else str(cur)), None
    if not re.match(r"^\d*$" if integer else r"^\d*\.?\d*$", raw):
        return str(cur), None
    try:
        n = float(raw)
    except ValueError:
        return None, None   # '.' while typing
    c = n
    if hi is not None and c > hi: c = hi
    if c < lo:
        if focused: return None, None
        c = lo
    fmt = lambda v: str(int(v)) if float(v) == int(v) else str(v)
    wrote = fmt(c) if c != n else None
    return wrote, (c if c != float(cur) else None)


SYNC_CASES = [("-5", 100, False, 0, 100), ("1555", 100, True, 0, 100), ("abc", 30, True, 0, 100), ("", 30, True, 0, 100), ("", 30, False, 0, 100),
              ("1", 30, True, 10, 100), ("1", 30, False, 10, 100), ("30", 20, True, 0, 100), ("30", 30, True, 0, 100), (".", 30, True, 0, 100),
              ("5.5", 30, True, 0, 9999, True), (" 7", 30, False, 0, 9999), ("77", 5, True, 0, None), ("0", 5, False, 0, 100)]


def check_r4_clamp():
    pr = []
    ui = read(FLEET)
    exp = [sync_py(*c) for c in SYNC_CASES]
    if exp[0] != ("100", None) or exp[1] != ("100", None) or exp[2] != ("30", None): pr.append("model: -5 / 1555 / abc %r" % (exp[:3],))
    if exp[3] != (None, None) or exp[4] != ("30", None): pr.append("model: empty box %r" % (exp[3:5],))
    if exp[5] != (None, None) or exp[6] != ("10", 10): pr.append("model: below minimum %r" % (exp[5:7],))
    if exp[7] != (None, 30.0) or exp[8] != (None, None) or exp[9] != (None, None): pr.append("model: in range %r" % (exp[7:10],))
    # the real syncBox (lua.exe) against the model
    body = lua_body(ui, "local function syncBox(")
    if not body: return report("r4_clamp", ["syncBox missing"])
    lines = []
    for k, c in enumerate(SYNC_CASES):
        raw, cur, foc, lo, hi = c[:5]
        lines.append('run(%d, "%s", %s, %s, {min = %s, max = %s, int = %s})' % (k, raw, cur, "true" if foc else "false", lo, "nil" if hi is None else hi, "true" if len(c) > 5 else "false"))
    drv = ('local box, wrote = {}, nil\nlocal UI = { read_edit = function() return box.raw end, focused = function() return box.foc end, '
           'edit_field = function(_, _, v) wrote = v end }\nlocal function syncBox(' + body + 'end\n'
           'function run(k, raw, cur, foc, f) box.raw, box.foc, wrote = raw, foc, nil; local r = syncBox(nil, "x", f, cur); '
           'print(k .. " " .. tostring(wrote) .. " " .. tostring(r)) end\n' + "\n".join(lines) + "\n")
    got, err = run_lua(drv)
    if got is None: print("info r4_clamp: lua.exe not found, syncBox run skipped")
    else:
        def norm(x): return "nil" if x is None else (str(int(x)) if float(x) == int(x) else str(x))
        for k, (w_, n_) in enumerate(exp):
            if k >= len(got) or got[k].split() != [str(k), norm(w_), norm(n_)]:
                pr.append("lua case %d %r: got %r want %r %r (%s)" % (k, SYNC_CASES[k][:3], got[k] if k < len(got) else None, w_, n_, err))
    # source: every numeric box goes through syncBox
    if "local function syncBox(pr, name, f, cur)" not in ui: pr.append("syncBox missing")
    if ui.index("local function syncBox(") > ui.index("function M.pollChecks("): pr.append("syncBox must sit above pollChecks")
    pc = lua_body(ui, "function M.pollChecks()")
    if "local t = syncBox(pr, f.n, f, cur)" not in pc or 'S.painted[role .. "." .. f.key] = t' not in pc: pr.append("pollChecks FIELDS edit branch does not use syncBox")
    if "v = syncBox(pr, f.n, f, cur)" not in lua_body(ui, "local function collect("): pr.append("collect() does not call syncBox")
    rpl = lua_body(ui, "function UI.routePoll(")   # route boxes live in the Pnl_Route modal (UI.routePoll)
    if rpl.count('syncBox(rp, "Edt_RlHStepAmt_" .. i, K.AMT') != 1 or 'syncBox(pc, "Edt_CdVal_" .. i' not in rpl or 'syncBox(pc, "Edt_CdMin", K.AMT' not in rpl: pr.append("haul route boxes do not use syncBox")
    if "AMT = { min = 0, max = 9999, int = true }" not in ui: pr.append("haul box bounds 0..9999 int")
    pm = lua_body(ui, "local function pollMineFields(")
    # pollMine writes into fd = f.gen and pg or pr (General fields live on Pnl_PageGeneral, L3b)
    if "UI.edit_field(fd, name, MC.display(f, i))" not in pm or "UI.edit_field(fd, name, prev)" not in pm or "num > typed and focused" not in pm: pr.append("pollMine does not rewrite the box")
    if "S.healT[name] or -99) >= 2" not in pm: pr.append("pollMine empty-box rewrite is not throttled (it re-arms holdReads every poll and starves every checkbox read)")
    if 'tostring(prev) ~= ""' not in pm: pr.append("pollMine rewrites an empty previous value onto an empty box (Edt_RlMRadius reads empty by default: every poll closed the read gate)")
    if "clampNum" in ui: pr.append("clampNum still used")
    for pat in ('key = "R", num = true, def = 15, min = 0', 'key = "giveup", num = true, def = 25, min = 0', 'key = "dist", num = true, def = M.ESC_DIST_DEF, min = 0', "min = 1, max = 1000"):
        if pat not in ui: pr.append("FIELDS bound missing: " + pat)
    if ui.count('key = "flee", num = true, def = 30, min = 0, max = 100') != 2: pr.append("flee 0..100 on both Defend and Attack")
    report("r4_clamp", pr)


def check_r4_sector_modal():
    pr = []
    ui, w, core, py = read(FLEET), read(FLEET_WIN), read(CORE), read(os.path.join(UE, "add_fleet_window.py"))
    sn = re.search(r"^local SN = (\d+)\b.*SEC_N in add_fleet_window\.py", w, re.M)
    sec_n = re.search(r"^SEC_N = (\d+)", py, re.M)
    if not sn or not sec_n or sn.group(1) != sec_n.group(1) or sn.group(1) != "26": pr.append("SN / SEC_N must both be 26 (%s, %s)" % (sn and sn.group(1), sec_n and sec_n.group(1)))
    mn, modal_n = re.search(r"^local MN = (\d+)", w, re.M), re.search(r"^MODAL_N = (\d+)", py, re.M)
    if not mn or not modal_n or mn.group(1) != modal_n.group(1): pr.append("MN != MODAL_N")
    if "local WALK_NODES, WALK_DEPTH = 6000, 48" not in w: pr.append("fleet_win WALK_NODES must be 6000")
    if "local WALK_NODES = 24000" not in core: pr.append("ui_core per-page cap is 24000 (BFS index, danger fix)")
    if '(m.id ~= nil and o.id == m.id) and 4 or 1)' not in w: pr.append("Bdr_SecCur_ must be 4 or 1, never 0")
    for m in re.finditer(r'setVis\(w\("(Opt_Sec_|Bdr_SecCur_)" \.\. i\), ([^\n]*)\)', w):
        if m.group(1) == "Bdr_SecCur_" and m.group(2).strip().endswith("0"): pr.append("Bdr_SecCur_ set to vis 0")
    if "Sz_ModalIcon" in w or "Sz_SecOre" in w or "Sz_ModalIcon" in ui or "Sz_SecOre" in ui: pr.append("Lua touches the fixed icon boxes")
    for pat in ("Btn_SecOutside", "Btn_SecClose", "Edt_SecSearch", "Row_SecOres_", "Row_SecOres2_", "Img_SecOre_", "Txt_SecOre_", "Txt_SecNone_", "Txt_SecName_", "Txt_SecId_", "Txt_SecDist_", "Txt_SecEmpty", "sectorSelect = sectorSelect",
                "if m.iconWait then", "m.iconT0 = m.iconT0 or os.clock()", "if S.smodal then S.smodal = nil", "if S.modal then S.modal = nil"):
        if pat not in w: pr.append("fleet_win.lua lacks " + pat)
    sp = lua_body(w, "local function sectorPick(i)")
    if not sp or sp.index("sectorClose()") > sp.index("m.onPick(o.id, o)"): pr.append("sector pick must close before onPick")
    if "if spec.open then spec.open(); return end" not in core: pr.append("sel_field: spec.open missing")
    if ui.count("openSectors(SEC.") != 3 or "SEC.ATTACK_SPECIALS" not in ui or "SEC.MINE_SPECIALS" not in ui or "SEC.WARP_SPECIALS" not in ui: pr.append("openSectors must serve Attack, Mine and Warp (L3e)")
    for pat in ('local SEC = dofile(SRC .. "sectors.lua")', "api.sectorSelect{ options = SEC.options(secs(), me, specials, { danger = FS.sector_danger(), stations = FS.stations(), ores = opt and opt.ores, ore = opt and opt.ore })", "local function meChunk()", "local at = FS.ship_chunk(S.cur or selIds()[1])",
                "No sector data yet. The Mining engine writes it once the game has loaded.", 'SEC.label(v or "whole", secs())'):
        if pat not in ui: pr.append("fleet_ui.lua lacks " + pat)
    if "SEARCH_OPTS" in ui: pr.append("SEARCH_OPTS still in fleet_ui.lua")
    if 'v.search = (S.rv.Attack or {}).search or "whole"' not in lua_body(ui, "local function stubVals("): pr.append("attack_set must receive search")
    for name in sorted(os.listdir(SCR)):
        if name.endswith(".lua") and re.search(r'mscore\.lua', read(os.path.join(SCR, name))): pr.append(name + " loads mscore.lua")
    names = ui.split("M.NAMES")[1].split("\n}")[0]
    for n in ("Pnl_Sector", "Btn_SecOutside", "Btn_SecClose", "Edt_SecSearch", "Opt_Sec_1", "Img_SecOre_1_1"):
        if '"%s"' % n not in names: pr.append(n + " not in M.NAMES")
    report("r4_sector_modal", pr)


def check_r4_warp():
    pr = []
    ui, mc = read(FLEET), read(MINECFG)
    bd = lua_body(ui, "function M.bind(")
    # Btn_RlMBeltWarp / Btn_RlMBeltPinned are deleted (P2 + L3b): the Warp footer (Btn_FlWarpSector / Go / Abort) replaces them
    if '"Btn_RlMBeltWarp"' in bd or '"Btn_RlMBeltPinned"' in bd or "Btn_RlMBeltWarp" in ui or "Btn_RlMBeltPinned" in ui: pr.append("Btn_RlMBelt* bindings must be gone")
    if 'act(pb, "Btn_FlWarpGo"' not in ui or "FS.warp_to(ids, sec)" not in ui: pr.append("Warp footer Go not bound to FS.warp_to")   # pinned resolves via FS.pinned() (L3e)
    if 'hint("No pinned sector (pin one on the map first)")' in ui: pr.append("old pinned-sector hint still in Lua")
    if 'k = "belt_sector"' not in mc: pr.append("belt_sector field")
    mf = lua_body(ui, "local function mineFlush(")
    if '(K.MF[w].sc == "global" and global or ship)[K.MF[w].k] = o.ini' not in mf: pr.append("mineFlush writes K.MF[w].k generically (belt_sector)")
    pm, paint = lua_body(ui, "local function pollMineFields("), lua_body(ui, "local function paintMine(")
    if 'f.kind ~= "sel"' not in pm or 'if f.kind == "sel" then' not in paint: pr.append("pollMine / paintMine must skip the select-kind Belt (no Edt_RlMBelt box)")
    if 'UI.sel_field(pr, "Sel_RlMBelt"' not in paint or "open = function() openSectors(SEC.MINE_SPECIALS, mineBelt(), mineSetBelt, { ores = true, ore = FS.mine_ore(selIds()[1]) }) end" not in paint: pr.append("Sel_RlMBelt hookup")
    if "m.ov.Belt = { disp = id, ini = id }" not in ui or "m.pend.Belt = ids" not in ui: pr.append("mineSetBelt")
    names = ui.split("M.NAMES")[1].split("\n}")[0]
    if '"Sel_RlMBelt"' not in names: pr.append("Sel_RlMBelt not in M.NAMES")
    for n in ("Btn_RlMBeltPinned", "Btn_RlMBeltWarp"):
        if '"%s"' % n in names: pr.append(n + " still in M.NAMES (deleted)")
    # model of the effective belt id: pending edit wins, else ship value, else global, else 'auto'; lowercased
    def belt(ov, sec, glob): return str(ov if ov else (sec.get("belt_sector") or glob.get("belt_sector") or "auto")).lower()
    if (belt(None, {}, {}), belt("AUTO", {}, {}), belt(None, {"belt_sector": "12"}, {"belt_sector": "3"}), belt(None, {}, {"belt_sector": "none"}), belt("7", {"belt_sector": "12"}, {})) != ("auto", "auto", "12", "none", "7"): pr.append("belt model")
    report("r4_warp", pr)


class HaulModel:
    """python model of the route editor state rules in fleet_ui.lua (selection follows moves, debounce, act defaults)"""
    def __init__(self): self.steps, self.sel, self.dirty, self.at = [], None, False, -10.0
    def add(self):
        if len(self.steps) >= 12: return False
        self.steps.append({"act": "load", "amt": 0}); self.sel = len(self.steps); return True
    def move(self, i, d):
        j = i + d
        if not (1 <= i <= len(self.steps) and 1 <= j <= len(self.steps)): return
        self.steps[i - 1], self.steps[j - 1] = self.steps[j - 1], self.steps[i - 1]
        if self.sel == i: self.sel = j
        elif self.sel == j: self.sel = i
    def remove(self, i):
        del self.steps[i - 1]
        if self.sel == i: self.sel = None
        elif self.sel and self.sel > i: self.sel -= 1
    def act(self, i, v):
        st = self.steps[i - 1]; was = st["act"]; st["act"] = v
        if v == "wait" and st["amt"] == 0: st["amt"] = 10
        elif was == "wait" and v != "wait": st["amt"] = 0
    def save(self, now):
        self.dirty = True
        if now - self.at >= 1: self.dirty, self.at = False, now; return True
        return False


def check_r4_haul_ui():
    pr = []
    ui, py = read(FLEET), read(os.path.join(UE, "add_role_pages.py"))
    step_n = re.search(r"^STEP_N = (\d+)", py, re.M)
    hr = read(os.path.join(SCR, "haul_route.lua"))
    if not step_n or step_n.group(1) != "12" or "M.POOL = 12" not in hr or "M.MAX = 200" not in hr: pr.append("pool 12 (STEP_N / HR.POOL), MAX 200")
    if 'local HR = dofile(SRC .. "haul_route.lua")' not in ui: pr.append("HR must load haul_route.lua")
    for name in sorted(os.listdir(SCR)):
        if name.endswith(".lua"):
            t = read(os.path.join(SCR, name))
            for pat in ("haul_rules", "FleetHaulRules", "haul_cfg", "haulRules", "S.haulLoaded", "rv.addItem", "rv.rows", "Sel_RlHFrom", "Sel_RlHTo", "TODO", "slice-3", "slice 3"):
                if pat in t: pr.append("%s still holds %s" % (name, pat))
    if os.path.exists(os.path.join(SCR, "haul_rules.lua")): pr.append("haul_rules.lua exists")
    ph = lua_body(ui, "local function paintHaul(")
    for pat in ("if S.painted.haulSig == sig then return end", "HR.line(s)", "HR.lines(s)", "tostring(off)", "tostring(S.items ~= nil)", 'api.setVis(pr("Pnl_RlHCond"), 1)',
                '"Pick dock"', '"IF +"', '"IF ("', "HR.sentence(s, itemName, dockText)", "HR.needsItem(s.act)", 'UI.check_field(pr, "Chk_RlHRepeat", S.routeRep)',
                '"Dock " .. id', "Sel_RlHStepDock_", "Sel_RlHStepAct_", "Sel_RlHStepItem_", "HR.ACTS", "optItems(true)", "for i = 1, HR.POOL do", "local si = off + i",
                "S.haulOff", "Txt_RlHPage", "Btn_RlHPgUp", "Btn_RlHPgDn", "Txt_RlHStepSum_", '" steps"'):
        if pat not in ph: pr.append("paintHaul lacks " + pat)
    for pat in ("Sel_RlHCond", "Chk_RlHCondOn", "Edt_RlHCondN", "haulSel", "HR.SCOPES", "s.cond.", "HR.sum(s"):
        if pat in ph or pat in ui: pr.append("old cond UI still present: " + pat)
    # condition modal
    for fn in ("local function condOpen(", "local function condClose(", "local function paintCond("):
        if not lua_body(ui, fn): pr.append(fn + " missing")
    co, cc, pcd = lua_body(ui, "local function condOpen("), lua_body(ui, "local function condClose("), lua_body(ui, "local function paintCond(")
    for pat in ("HR.copy(S.route[si])", "S.cd = { si = si, st =", '"Conditions - step "', 'api.setVis(api.w("Pnl_Cond"), 0)'):
        if pat not in co: pr.append("condOpen lacks " + pat)
    for pat in ("r.conds, r.mode, r.minwait = cd.st.conds, cd.st.mode, cd.st.minwait", "HR.normalize(r)", "haulSave()", "S.cd = nil", 'api.setVis(api.w("Pnl_Cond"), 1)', "S.painted.haulSig = nil"):
        if pat not in cc: pr.append("condClose lacks " + pat)
    for pat in ("for i = 1, HR.MAXC do", "HR.cond_set_subject", "HR.SUBJECTS", "HR.OPS", "HR.MODES", "HR.subjNeedsItem(c.subj)", "HR.unit(c.subj)", "Img_CdItemImg_", "optItems(false)",
                '"Max 20"', "No conditions: the ship leaves this step right away.", "HR.sentence(st, itemName, dockText)", "Edt_CdMin", "Edt_CdVal_", "Txt_CdUnit_", "Row_CdRow_", "Txt_CdConn_"):
        if pat not in pcd: pr.append("paintCond lacks " + pat)
    if "closeAll" in ui or "closeAll" in read(FLEET_WIN).replace("SW.closeAll", ""):  # SW.closeAll = sub-window loader, not a modal closeAll
        pr.append("closeAll must not exist (modals stack, Pnl_Cond stays open under pickers)")
    for n in ("Pnl_Cond", "Btn_CdOutside", "Txt_CdTitle", "Btn_CdClose", "Txt_CdHelp", "Txt_CdSummary", "Txt_CdEmpty", "Btn_CdAdd", "Txt_CdCount", "Sel_CdMode", "Edt_CdMin", "Btn_CdCancel",
              "Btn_CdSave", "Row_CdRow_1", "Btn_CdConn_1", "Sel_CdSubj_1", "Sel_CdItem_1", "Img_CdItemImg_1", "Sel_CdOp_1", "Edt_CdVal_1", "Txt_CdUnit_1", "Btn_CdDel_1",
              "Btn_RlHPgUp", "Btn_RlHPgDn", "Txt_RlHPage"):
        if '"%s"' % n not in ui.split("M.NAMES")[1].split("\n}")[0]: pr.append(n + " not in M.NAMES")
    if "RemoveEntry" in ui: pr.append("RemoveEntry used")
    hf = lua_body(ui, "local function haulFlush(")
    if "os.clock() - (S.routeAt or 0) < 1" not in hf or "FS.haul_route_save" not in hf: pr.append("haulFlush: 1 s debounce")
    hs = lua_body(ui, "local function haulSave(")
    if "S.painted.haulSig = nil" not in hs or "haulFlush()" not in hs: pr.append("haulSave")
    bd = lua_body(ui, "function M.bind(")
    for pat in ('"Btn_RlHStepUp_" .. i', '"Btn_RlHStepDn_" .. i', '"Btn_RlHStepDel_" .. i', '"Btn_RlHStepIf_" .. i', '"Btn_RlHAddStep"', 'hint("Route is full (" .. HR.MAX .. ")")',
                "HR.move(S.route, S.haulOff + i, d)", "HR.remove(S.route, S.haulOff + i)", "HR.add(S.route)", "condOpen(S.haulOff + i)", "S.haulOff = math.max(0, #S.route - HR.POOL)", "Btn_RlHPgUp", "Btn_RlHPgDn",
                "for i = 1, HR.POOL do", 'Btn_CdSave", function() condClose(true)', "condClose(false)", "HR.cond_add(S.cd.st)", "HR.cond_toggle(S.cd.st, i)", "HR.cond_remove(S.cd.st, i)"):
        if pat not in bd: pr.append("bind lacks " + pat)
    pc = lua_body(ui, "function M.pollChecks()")
    for pat in ("UI.routePoll()", "if S.routeOpen then"):
        if pat not in pc: pr.append("pollChecks lacks " + pat)
    if 'if S.rlRole == "Haul" then' in pc or 'UI.read_check(pr, "Chk_RlHRepeat")' in pc: pr.append("pollChecks still polls the route in the Haul card")
    rpl = lua_body(ui, "function UI.routePoll(")
    for pat in ('UI.read_check(rp, "Chk_RlHRepeat")', "if S.cd then", "S.cd.st.minwait = t", "haulFlush()", "S.routeRep = rv", 'syncBox(rp, "Edt_RlHStepAmt_" .. i, K.AMT, st.amt)'):
        if pat not in rpl: pr.append("routePoll lacks " + pat)
    for fn in ("function UI.routeOpen(", "function UI.routeClose(", "function UI.routePaint("):
        if not lua_body(ui, fn): pr.append(fn + " missing")
    if 'UI.hlLeave()' not in lua_body(ui, "function UI.routeClose("): pr.append("routeClose must save the route")
    if 'if S.routeOpen then UI.routeClose() end' not in lua_body(ui, "function M.onTab("): pr.append("onTab must close the route modal")
    if 'UI.routePaint()' not in lua_body(ui, "local function repaintBody("): pr.append("repaintBody lacks routePaint")
    if '"Route of convoy " .. k' not in lua_body(ui, "function UI.hlText("): pr.append("hlText title")
    if 'if role == "Haul" then paintHaul(pr) end' in ui: pr.append("route editor still painted in the Haul card")
    for n in ("Pnl_Route", "Btn_RtOutside", "Btn_RtClose", "Txt_RtTitle", "Btn_RtDone", "Btn_EsStart", "Btn_EsStop", "Btn_RlMDockHdr_1"):
        if '"%s"' % n not in ui.split("M.NAMES")[1].split("\n}")[0]: pr.append(n + " not in M.NAMES")
    for pat in ('UI.bind_button(rtp, "Btn_RlHAddStep"', '"Btn_RtClose", "Btn_RtOutside", "Btn_RtDone"', 'UI.bind_button(rtp, "Btn_RlHClear"'):
        if pat not in bd: pr.append("bind lacks " + pat)
    if "FS.haul_route_save" not in lua_body(ui, "function M.onClose("): pr.append("onClose must flush a dirty route")
    # model: wait default 10, debounce 1/s
    m2 = HaulModel(); m2.add(); m2.act(1, "wait")
    if m2.steps[0]["amt"] != 10: pr.append("model: wait default 10")
    m2.act(1, "load")
    if m2.steps[0]["amt"] != 0: pr.append("model: leaving wait resets the amount")
    if [m2.save(0.0), m2.save(0.5), m2.save(1.2)] != [True, False, True]: pr.append("model: debounce")
    rule = lambda a: (a in ("load", "unload"), a in ("load", "unload", "wait"))   # (item shown, amount shown)
    if [rule(a) for a in ("load", "wait", "refuel", "park")] != [(True, True), (False, True), (False, False), (False, False)]: pr.append("visibility model")
    report("r4_haul_ui", pr)


def check_r4_removed_names():
    pr = []
    ui, w, core = read(FLEET), read(FLEET_WIN), read(CORE)
    names = ui.split("M.NAMES")[1].split("\n}")[0]
    for n in ("Row_RlHItem_", "Img_RlHItemImg_", "Txt_RlHItemTxt_", "Txt_RlHItemAmt_", "Btn_RlHItemDel_", "Row_RlHRule_", "Chk_RlHRuleOn_", "Txt_RlHRuleTxt_", "Btn_RlHRuleUp", "Btn_RlHRuleDn",
              "Btn_RlHRuleDel", "Sel_RlHAddItem", "Edt_RlHAddAmount", "Btn_RlHAddRow", "Sel_RlHRItem", "Sel_RlHRScope", "Sel_RlHROp", "Sel_RlHRAct", "Edt_RlHRN", "Edt_RlHRTarget",
              "Btn_RlHRAdd", "Sz_RlHRActItem", "Sel_RlHFrom", "Sel_RlHTo", "Txt_RlMDocksHdr", "Txt_RlMOpHdr", "Txt_RlMFuelHdr"):
        if n in names: pr.append("removed name still in M.NAMES: " + n)
        for lbl, t in (("fleet_ui.lua", ui), ("fleet_win.lua", w), ("ui_core.lua", core)):
            if n in t: pr.append("removed name still in %s: %s" % (lbl, n))
    report("r4_removed_names", pr)


def check_r4_roles_ui():
    pr = []
    ui = read(FLEET)
    # model: engine Mine wins; None + stored role -> stored role; apply/save/prune only on user action
    role_of = lambda eng, ur: ur if (ur and eng == "None") else eng
    if (role_of("Mine", "Haul"), role_of("None", "Haul"), role_of("None", None), role_of("None", "Escort")) != ("Mine", "Haul", "None", "Escort"): pr.append("role display model")
    def apply(roles, live, ids, role, saves):
        for i in ids: roles[i] = role if role not in ("Mine", "None") else None
        for i in [k for k, v in roles.items() if v is None]: del roles[i]
        if live:
            for i in [k for k in roles if k not in live]: del roles[i]
        saves.append(dict(roles))
    r, sv = {"9": "Haul", "1": "Haul"}, []
    apply(r, set(), ["2"], "Escort", sv)
    if r != {"9": "Haul", "1": "Haul", "2": "Escort"}: pr.append("model: empty ship list must not prune")
    apply(r, {"1", "2"}, ["1"], "Mine", sv)
    if r != {"2": "Escort"} or len(sv) != 2: pr.append("model: Mine clears, prune on user action %r" % (r,))
    re_ = lua_body(ui, "local function rolesEnsure()")
    if not re_ or "prune" in re_ or "live" in re_ or "FS.roles_save" in re_ or "pcall(FS.roles_load)" not in re_: pr.append("rolesEnsure must only load (no prune, no save)")
    sn = lua_body(ui, "local function shipsNow(")
    if "local ur = rolesEnsure()[id]" not in sn or 'if ur and (role == "None" or ur == "Clean") then role = ur end' not in sn: pr.append("shipsNow role merge")
    rc = lua_body(ui, "local function rolesCommit(")
    if "if #ships > 0 then" not in rc or "FS.roles_save" not in rc : pr.append("rolesCommit: prune only with a non-empty list, save")
    ar = lua_body(ui, "local function applyRole(")
    if ar.count("rolesCommit()") != 2 or 'rolesSet(ids, role ~= "None" and role or nil)' not in ar or "rolesSet(ids, nil)" not in ar: pr.append("applyRole sets/clears and commits")
    if "roles = nil" not in lua_body(ui, "local function fresh("): pr.append("fresh() roles")
    ea, er = lua_body(ui, "local function escAssign("), lua_body(ui, "local function escRemove(")
    if 'rolesEnsure()[id] = "Escort"' not in ea or "rolesSave()" not in ea or 'if not EG.groupOf(groups, id) and rolesEnsure()[id] == "Escort" then rolesEnsure()[id] = nil end' not in er or "rolesSave()" not in er: pr.append("escort add/remove roles")
    bd = lua_body(ui, "function M.bind(")
    if "escRemove(r.item.id)" not in bd or 'UI.bind_button(pe, "Btn_FlEscNew"' not in bd: pr.append("Empty group removes every member via escRemove; Btn_FlEscNew bound")
    prow = lua_body(ui, "local function paintRow(")
    if "tostring(s.role)" not in prow or 'K.ROLE_COL[s.role]' not in prow: pr.append("paintRow signature/chip role")
    if "api.groupList(ships, function(s) return s.role end" not in ui: pr.append("groupsOf groups by role")
    # footer / card actions: shared engine commands through the stubs only, no Lua-side stop_all
    # action buttons go through act(): nothing selected -> reason box "Select ships first" (L3c)
    for pat in ('cmd(pb, "Btn_FlEmergencyStop", FS.emergency_stop)', 'FS.emergency_stop(selIds())', 'rcmd("Btn_RlRecall", FS.recall)', 'rcmd("Btn_RlHold", FS.hold)', 'act(pb, "Btn_FlStart", function(ids)',
                'act(pb, "Btn_FlUndock", FS.undock)', 'act(pb, "Btn_FlRefuel", FS.refuel)', 'cmd(pb, "Btn_FlDockBtn", dockModal)', 'act(pb, "Btn_FlHold2", FS.hold)', 'act(pb, "Btn_FlRecall", FS.recall)',
                'api.modalSelect{ title = "Dock at"', 'FS.dock_to(ids, did)', 'local function escDefault()', 'escRemove(tostring(id))'):
        if pat not in ui: pr.append("footer binding lacks " + pat)
    if ui.count('UI.bind_button(pr, "Btn_RlEmergencyStop"') != 1 or ui.count('UI.bind_button(pe, "Btn_EsEmergencyStop"') != 1: pr.append("Rl / Es emergency stop bound once each")
    if re.search(r'"stop_all"|send_all|MiningCmd', ui): pr.append("fleet_ui.lua must not send engine commands itself")
    report("r4_roles_ui", pr)


def check_d1_session_pager_items():
    ui, core = read(FLEET), read(CORE)
    pr = []
    fr = lua_body(ui, "local function fresh(")
    if "SESSION" in fr: pr.append("SESSION must not be in fresh()")
    m = re.search(r"^K\.SESSION = \{\}", ui, re.M)
    if not m or ui.find("local function fresh(") > m.start(): pr.append("SESSION must be a module-level table after fresh()")
    for pat in ("function M.restore()", "function M.startTab()", "M.saveSession = saveSession", "SE.snapshot(S, K.SESSION)", "SE.restore(S, K.SESSION)"):
        if pat not in ui: pr.append("missing " + pat)
    if not re.search(r'saveSession\(\)\s+step\("repaint end "', ui): pr.append("saveSession before repaint end step in repaintBody")
    if "saveSession()" not in lua_body(ui, "local function repaintSelBody("): pr.append("saveSession in repaintSelBody")
    oc = lua_body(ui, "function M.onClose(")
    if "saveSession()" not in oc or oc.find("saveSession()") > oc.find("S = fresh()"): pr.append("saveSession before S = fresh() in onClose")
    if re.search(r"SESSION\.\w+ *= *(pf|pr|pe|api\.w|UI\.index)", ui): pr.append("widget handle stored in SESSION")
    if "S.fpage = 1" not in lua_body(ui, "local function setFilter("): pr.append("setFilter resets S.fpage")
    rf = lua_body(ui, "local function repaintFleet(")
    for pat in ("LU.pages(full, S.fN)", "S.rowsF = slice", "paintPager(pf, full, pgs)", "LU.clamp(S.fpage, #pgs)"):
        if pat not in rf: pr.append("repaintFleet lacks " + pat)
    bd = lua_body(ui, "function M.bind(")
    for n in ("Btn_FlPgPrev", "Btn_FlPgNext"):
        if 'UI.bind_button(pf, "%s"' % n not in bd: pr.append(n + " not bound")
    if not bd.rstrip().splitlines()[-1].strip().startswith("itemsNow()"): pr.append("M.bind prefetches itemsNow()")
    if "tostring(S.page) .. ':' .. tostring(S.fpage)" not in lua_body(ui, "function M.tick("): pr.append("tick signature includes S.fpage")
    if "S.items == nil and S.itemTries < 40" not in lua_body(ui, "function M.tick("): pr.append("tick items pump")
    if "local function itemsLoading()" not in ui or ui.count("itemsLoading") < 3: pr.append("itemsLoading wiring")
    if "pending = pending" not in ui or "pending = spec.pending" not in core or "optionsFn = spec.options" not in core: pr.append("modal pending/optionsFn wiring")
    nm = ui[ui.find("M.NAMES = {"):]
    for n in ("Row_FlListScroll", "Btn_FlPgPrev", "Btn_FlPgNext", "Txt_FlPgInfo", "Btn_FlPgPrev_Sz", "Btn_FlPgNext_Sz", "Sz_FlPgInfo"):
        if '"%s"' % n not in nm[:nm.find("}")]: pr.append("NAMES lacks " + n)
    report("d1_session_pager_items", pr)


def check_d2_pill_menu():
    ui, stubs = read(FLEET), read(STUBS)
    pr = []
    nm = ui[ui.find("M.NAMES = {"):]
    nm = nm[:nm.find("}")]
    for n in ("Btn_FlPill1", "Btn_FlPill2", "Pnl_PillMenu", "Btn_PmOutside", "Txt_PmTitle", "Btn_PmClose", "Txt_PmHint", "Txt_PmEmpty", "Col_PmRows",
              "Row_PmRow_1", "Txt_PmName_1", "Btn_PmDel_1", "Img_PmDelImg_1", "Row_PmRow_12", "Txt_PmName_12", "Btn_PmDel_12", "Img_PmDelImg_12"):
        if '"%s"' % n not in nm: pr.append("NAMES lacks " + n)
    be = lua_body(ui, "local function bindFleetEntry(")
    if 'for _, pn in ipairs({ "Btn_FlPill1", "Btn_FlPill2" })' not in be or "S.rowsF[idx()]" not in be or "pmOpen(r.item.id)" not in be: pr.append("pill buttons not bound with the row ship id")
    if "armCapture()" not in be: pr.append("'+' does not arm capture")
    if "K.PM_N = 12" not in ui: pr.append("PM_N = 12")
    po = lua_body(ui, "local function pmOpen(")
    if "modalUp()" not in po or "armCapture()" not in po or "S.pm = { ship = shipId }" not in po: pr.append("pmOpen: exclusivity/capture/S.pm")
    mu = lua_body(ui, "local function modalUp(")
    for pat in ("S.cd", "Pnl_Modal", "Pnl_Sector"):
        if pat not in mu: pr.append("modalUp lacks " + pat)
    ac = lua_body(ui, "local function armCapture(")
    if "if captureArmed then return end" not in ac or "FS.fleet_capture, true" not in ac or "capture armed ok=" not in ac: pr.append("armCapture once/log")
    if ui.count("local captureArmed") != 1: pr.append("captureArmed must be module level")
    pd = lua_body(ui, "local function pmDelete(")
    if "pmShipFleets(pm.ship)[i]" not in pd or "FS.fleet_remove_ship, ship, f.id" not in pd: pr.append("trash must use the row's fleet id")
    if "pillmenu interim popup" not in pd or "api.popupFlow" not in pd or "FS.fleet_open_assign(ship)" not in pd or pd.find("pmClose()") > pd.find("popupFlow"): pr.append("interim path: pmClose then popupFlow(fleet_open_assign)")
    pp = lua_body(ui, "local function paintPill(")
    if "S.painted.pm == sg" not in pp or "Fleets of " not in pp or "Click the fleet in the game window to remove it" not in pp or "This ship is in no fleet." not in pp: pr.append("paintPill signature/texts")
    if "for i = 1, K.PM_N do" not in pp: pr.append("paintPill pooled rows")
    bd = lua_body(ui, "function M.bind(")
    if 'for _, n in ipairs({ "Btn_PmClose", "Btn_PmOutside" }) do UI.bind_button(pp, n, pmClose) end' not in ui or 'UI.bind_button(pp, "Btn_PmDel_" .. i' not in ui: pr.append("modal buttons not bound")
    if "if S.pm then paintPill() end" not in lua_body(ui, "local function repaintBody("): pr.append("repaintBody lacks paintPill")
    if "pm = nil" not in lua_body(ui, "local function fresh("): pr.append("S.pm not in fresh()")
    for n in ("fleet_capture", "fleet_remove_ship"):
        if "function fleet.%s(" % n not in stubs: pr.append("stub lacks " + n)
    if "pcall(function() return MSF and type(MSF.capture)" not in stubs: pr.append("capture stub not guarded")
    report("d2_pill_menu", pr)


def check_popup_detect():  # popup close detection: IsVisible + diagnostics
    w = read(FLEET_WIN)
    pr = []
    if "IsVisible()" not in w: pr.append("popupUp must check IsVisible()")
    if "STEP popup first seen" not in w: pr.append("missing 'STEP popup first seen' diagnostic")
    report("popup_detect", pr)


def check_escort_r2():  # escort fixes 2 slice R2: EscortState.txt doing text, Q popup patterns
    stubs, ui, win = read(STUBS), read(FLEET), read(FLEET_WIN)
    pr = []
    for pat in ('EscortState.txt', 'esc = es[r[1]]'):
        if pat not in stubs: pr.append("fleet_stubs.lua lacks " + pat)
    for pat in ('local function escortText(g, e, names)', 'Escorting ', '"Captain" .. (tn and (" (" .. tn .. ")") or "")', 'paused (press Start)'):
        if pat not in ui: pr.append("fleet_ui.lua lacks " + pat)
    sn = lua_body(ui, "local function shipsNow(")
    if 'local gi = (role == "Escort") and EG.groupOf(escEnsure(), id) or nil' not in sn or "escortText(escEnsure()[gi], s.esc, names)" not in sn: pr.append("shipsNow escort doing text")
    if "owner = s.owner" not in sn: pr.append("shipsNow drops owner")
    for pat in ('POPUP_CLASSES', 'WBP_RenamePopup_C', 'if tid == 0 then', 'gone >= 2 and os.clock() > grace'):
        if pat not in win: pr.append("fleet_win.lua lacks " + pat)
    if 'rdlines("ShipDist.txt")' not in stubs or "dist = dist[r[1]]" not in stubs: pr.append("fleet_stubs.lua: ShipDist.txt distance not parsed")
    if "dist = s.dist" not in sn or 'UI.text(f("Txt_FeDist"), distText(s))' not in ui: pr.append("escort Distance cell not painted from s.dist")
    report("escort_r2", pr)


def check_escort_s3():  # auto-undock slice S3: refuel/undock/blocked states + detail column
    stubs, ui = read(STUBS), read(FLEET)
    pr = []
    for pat in ('detail = r[4]',):
        if pat not in stubs: pr.append("fleet_stubs.lua lacks " + pat)
    for pat in ('Refuelling before escort', 'Undocking to escort ', 'Escort blocked: ', 'Following '):
        if pat not in ui: pr.append("fleet_ui.lua lacks " + pat)
    report("escort_s3", pr)


def m_save_general(lines, vals):  # model of mine_cfg.lua M.save_general: top-level patch, then drop the same keys from every [ship.*] section
    m_patch(lines, None, vals, list(vals))
    in_ship, i = False, 0
    while i < len(lines):
        h = re.match(r"^\s*\[(.+)\]\s*$", lines[i])
        if h: in_ship = h.group(1).startswith("ship.")
        k = re.match(r"^\s*(\w+)\s*=", lines[i]) if in_ship else None
        if k and k.group(1) in vals: del lines[i]
        else: i += 1
    return lines


def m_fleet_log(rows, sid, n):  # model of fleet.log (fleet_stubs.lua): newest first, rows of sid, "hh:mm:ss text"
    out = []
    for q in reversed([r.split("|") for r in rows]):
        if len(out) >= n: break
        if q[0] == sid: out.append((q[1] if len(q) > 1 else "") + " " + "|".join(q[2:]))
    return out


def check_slice_t():  # fleet actions slice T: targets, general fields, save_general, hull text, log rows, warp specials
    mc, ui, stubs = read(MINECFG), read(FLEET), read(STUBS)
    sec = read(os.path.join(SCR, "sectors.lua"))
    pr = []
    ids = re.findall(r'\{ id = "(\w+)", label = "[^"]+", key = "[^"]+", tag = "\w+"', mc)
    if ids != ["titanium", "nickel", "cobalt", "iridium", "waterice", "silica", "graphite", "lonsdaleite", "strangematter", "misc", "park", "refuel"]: pr.append("TARGETS order: %r" % (ids,))
    if len(ids) != 12 or "nitrogen" in ids: pr.append("12 targets, no nitrogen")
    fields = {m.group(2): m.group(3) for m in re.finditer(r'\{ w = "(\w+)", k = "(\w+)", sc = "(ship|global)"', mc)}
    for k in ("wait_seconds", "dock_hold_limit", "idle_seconds", "warp_trip_km"):
        if fields.get(k) != "global": pr.append("FIELDS sc must be global: " + k)
    if fields.get("radius") != "ship": pr.append("Radius stays ship")
    # save_general: top level 120; ship 5 loses dock_hold_limit, keeps radius
    lines = ["dock_hold_limit=300", "[ship.5]", "dock_hold_limit=60", "radius=2km"]
    out = m_save_general(lines, {"dock_hold_limit": "120"})
    if out != ["dock_hold_limit=120", "[ship.5]", "radius=2km"]: pr.append("save_general model: %r" % (out,))
    if "function M.save_general(vals)" not in mc or "M.patch(lines, nil, vals, M.keys(vals))" not in mc: pr.append("save_general missing in mine_cfg.lua")
    # hull / shield text: real numbers, '--' when unknown (L3a)
    def hs(h, s): return "H " + ("%s%%" % h if h is not None else "--") + "  S " + ("%s%%" % s if s is not None else "--")
    if hs(100, 100) != "H 100%  S 100%" or hs(None, None) != "H --  S --": pr.append("hsPct model")
    if 'local function hsPct(s) return "H " .. (s.hull and (s.hull .. "%") or "--") .. "  S " .. (s.shield and (s.shield .. "%") or "--") end' not in ui: pr.append("hsPct source")
    # per-ship Log: newest first, own ship only, 2 lines
    rows = ["5|10:00:01|a", "5|10:00:02|b", "6|10:00:03|c"]
    if m_fleet_log(rows, "5", 2) != ["10:00:02 b", "10:00:01 a"]: pr.append("fleet.log model")
    if 'out[#out + 1] = (q[2] or "") .. " " .. table.concat(q, "|", 3)' not in stubs: pr.append("fleet.log source")
    # warp specials: pinned first; label text
    if 'M.WARP_SPECIALS = { { id = "pinned", text = "Pinned sector (from the map)" } }' not in sec or 'pinned = "Pinned sector"' not in sec: pr.append("WARP_SPECIALS / pinned label")
    got, err = run_lua(SLICE_T_SEC_DRIVER, os.path.join(SCR, ""))   # the real sectors.lua, when lua.exe is present
    if got is None: print("info slice_t: lua.exe not found, sectors run skipped")
    elif got[:2] != ["first pinned | Pinned sector (from the map)", "label Pinned sector"]: pr.append("sectors.lua run: %r (%s)" % (got[:2], err))
    report("slice_t_py", pr)


SLICE_T_SEC_DRIVER = r"""local SEC = dofile(arg[1] .. "sectors.lua")
local o = SEC.options({}, nil, SEC.WARP_SPECIALS)
print("first " .. o[1].id .. " | " .. o[1].text)
print("label " .. SEC.label("pinned", {}))
"""


BLOCK_LUA_DRIVER = r"""local dir = arg[1]
local status = arg[2]
local real_open = io.open
io.open = function(n, m)
  n = tostring(n)
  local body
  if n:find("FleetShips.txt", 1, true) then body = "7|Standalone Miner|1|1|0|mining|100|100|10|" .. string.char(10) .. "8|Free Ship|1|0|0|-|100|100|10|" .. string.char(10)
  elseif n:find("FleetStatus.txt", 1, true) then body = status ~= "none" and status or nil end
  if body then
    return { lines = function() return (body .. string.char(10)):gmatch("(.-)" .. string.char(10)) end, close = function() end }
  end
  if n:find("MSFleet/dlls/", 1, true) == nil and n:find("FleetStatus", 1, true) == nil then return real_open(n, m) end
  return nil
end
local FS = dofile(dir .. "fleet_stubs.lua")
local st = FS.get_state()
local ids = {}
for _, s in ipairs(st.ships) do ids[#ids + 1] = s.id .. ":" .. s.owner end
print(table.concat(ids, ",") .. " blocked=" .. tostring(FS.mine_blocked()))
"""


ROLE_FILE_DRIVER = r"""local dir = arg[1]
local files = {}
local real_open = io.open
ExecuteWithDelay = function() end
local NL, BS = string.char(10), string.char(92)
local function base(n) return (tostring(n):match("([^/" .. BS .. "]+)$")) end
io.open = function(n, m)
  n = tostring(n)
  if n:find("MSFleet/dlls/", 1, true) == nil then return real_open(n, m) end
  local b = base(n)
  if m and m:find("w") then
    local buf = {}
    return { write = function(self, t) buf[#buf + 1] = t; return self end, close = function() files[b] = table.concat(buf) end, flush = function() end, setvbuf = function() end }
  end
  if files[b] then
    local body = files[b]
    return { lines = function() return body:gmatch("([^" .. NL .. "]*)" .. NL) end, read = function() return body end, close = function() end }
  end
  return nil
end
-- role setup is stored in userConfig.json (sections attack / defend): a temp store, read back through the choke point (no legacy file is written)
local US = dofile(dir .. "uc_store.lua")
local UP = (os.getenv("TEMP") or ".") .. "/ucrf_" .. os.time() .. ".json"
os.remove(UP)
US.init(UP, { wait_import = false })
local FS = dofile(dir .. "fleet_stubs.lua")
local function dump(tag, n) print(tag .. " " .. (US.read_text(n):gsub(NL, ";"))) end
FS.attack_set({ "7" }, { fight = true, flee = 0 })
FS.attack_set({ "7", "9" }, { search = "hold", searchKm = 40 })
FS.defend_set({ "7" }, { anchor = "ship:3", R = 20 })
FS.defend_set({ "7" }, { ["return"] = true })
dump("A", "FleetAttack.txt"); dump("D", "FleetDefend.txt")
FS.atk_clear({ "7" })
dump("A2", "FleetAttack.txt"); dump("D2", "FleetDefend.txt")
os.remove(UP)
"""


def check_role_files():  # FleetAttack.txt / FleetDefend.txt written by the stubs, merged per key
    pr = []
    ui, stubs = read(FLEET), read(STUBS)
    for want in ("FleetAttack.txt", "FleetDefend.txt", "function fleet.atk_clear"):
        if want not in stubs: pr.append("stubs missing " + want)
    for bad in ('stub("attack_set"', 'stub("defend_set"'):
        if bad in stubs: pr.append("still a stub: " + bad)
    for want in ('"ship:" .. tostring(s.id)', '"dock:" .. tostring(d.id)', "FS.atk_clear(ids)", 'FS.attack_set(ids, stubVals("Attack"))', 'FS.defend_set(ids, stubVals("Defend"))'):
        if want not in ui: pr.append("fleet_ui missing " + want)
    if 'id = "hold"' not in read(os.path.join(SCR, "sectors.lua")): pr.append("ATTACK_SPECIALS hold missing")
    got, err = run_lua(ROLE_FILE_DRIVER, os.path.join(SCR, ""))
    if got is None: print("info role_files: lua.exe not found, run skipped")
    else:
        want = ["A 7|hold|40|closest|0|hold|1|0|return|0|0|0|0;9|hold|40|closest|30|hold|1|0|return|0|0|0|0;", "D 7|ship:3|20|25|30|closest|1|hold|0|0;",
                "A2 9|hold|40|closest|30|hold|1|0|return|0|0|0|0;", "D2 "]
        if got[-4:] != want: pr.append("role files run: %r (%s)" % (got, err))
    report("role_files", pr)


def check_mine_blocked_ui():  # standalone online: Mine role refused, owner 'mining' ships stay visible and followable
    pr = []
    ui, stubs = read(FLEET), read(STUBS)
    i = ui.find("local function applyRole(ids, role, vals)")
    body = ui[i:i + 1400]
    g = body.find('if role == "Mine" and FS.mine_blocked() then S.msg = M.MINE_BLOCKED_TEXT; S.hint = true; M.repaint(); return end')
    if i < 0 or g < 0 or g > body.find("local bad = {}"): pr.append("applyRole must refuse Mine before any write when blocked")
    if 'M.MINE_BLOCKED_TEXT = "Mining mod is handling mining"' not in ui: pr.append("blocked text")
    if 'dim(pr("Btn_RlTabMine"), not FS.mine_blocked())' not in ui: pr.append("Mine sub-tab button not greyed")
    if 'api.setVis(pr("Ovl_MineBlock"), (on and FS.mine_blocked()) and 0 or 1)' not in ui: pr.append("Ovl_MineBlock not toggled by mine_blocked + active Miner tab")
    if 'enable(pr("Btn_RlDefault"), not (S.rlRole == "Mine" and FS.mine_blocked()))' not in ui: pr.append("Set as default not disabled while blocked")
    if 'M.MINE_BLOCKED_TEXT or (S.hint' in ui: pr.append("gold title bar still shows the blocked text")
    asr = open(os.path.join(UE, "add_role_pages.py"), encoding="utf-8").read()
    for pat in ("'Ovl_MineBlock'", "'Txt_MineBlock'", "U.SlateVisibility.VISIBLE", "'Ov_RlCards'", "NAMES[role]", "'Mine': 'Miner', 'Haul': 'Hauler', 'Defend': 'Defender', 'Attack': 'Attacker'"):
        if pat not in asr: pr.append("add_role_pages missing " + pat)
    for pat in ('RNAME = { Mine = "Miner", Haul = "Hauler", Defend = "Defender", Attack = "Attacker", Clean = "Cleaner" }', 'rname(s.role)', 'rname(ship.role)', 'function(k) return rname(k) end'):
        if pat not in ui: pr.append("display name missing " + pat)
    if "S.rowsT = {}" not in ui or "for _, s in ipairs(ships) do o[#o + 1] = { id = s.id, text = s.name } end" not in ui: pr.append("escort rows / follow options must list every ship (owner never filters)")
    if '"FleetStatus.txt"' not in stubs or 'r[1] == "mine_blocked=1"' not in stubs: pr.append("stubs do not read FleetStatus.txt")
    for want_blocked, status in ((True, "mine_blocked=1"), (False, "mine_blocked=0"), (False, "none")):
        got, err = run_lua(BLOCK_LUA_DRIVER, os.path.join(SCR, ""), status)
        if got is None: print("info mine_blocked: lua.exe not found, run skipped"); break
        want = "7:mining,8:-" + " blocked=" + ("true" if want_blocked else "false")
        if got[-1:] != [want]: pr.append("stubs run %r: %r (%s)" % (status, got, err))
    report("mine_blocked_ui", pr)


def check_mining_owned_role():  # owner 'mining' ships: read-only role 'Mining mod', virtual chip, client-side refusals
    pr = []
    ui = read(FLEET)
    for want in ('M.OWNER_MINING = "mining"', 'M.OWNED_TEXT = "Owned by the standalone Mining mod"', 'K.MINING_ROLE = "Mining mod"',
                 'if owned then role = K.MINING_ROLE end', 'name = K.MINING_ROLE, ships = mids, virtual = true',
                 'return "Run by the Mining mod"', 'if ownedRefuse(ids) then return end'):
        if want not in ui: pr.append("missing: " + want)
    if ui.count('== "mining"') != 0: pr.append("owner token must live in one constant only")
    i = ui.find("local function applyRole(ids, role, vals)")
    if i < 0 or ui.find("if ownedRefuse(ids) then return end", i) > i + 120: pr.append("applyRole must refuse owned ships first")
    j = ui.find("local function shipsNow()"); k = ui.find("local function idsOf")
    if "rolesSet(" in ui[j:k] or "roles_save" in ui[j:k]: pr.append("Mining mod role must never be written to FleetRoles.txt")
    if ui.count("ownedRefuse(") < 8: pr.append("refusal not wired to every write path")
    if 'cmd(pb, "Btn_FlEmergencyStop", FS.emergency_stop)' not in ui: pr.append("e-stop binding must stay unguarded")
    eg = read(os.path.join(SCR, "escort_groups.lua"))
    if "Mining mod" in eg or "OFFER_ROLE = { None = true, Defend = true, Attack = true, Escort = true }" not in eg: pr.append("Mining mod must not be offered to escort")
    got, err = run_lua(BLOCK_LUA_DRIVER, os.path.join(SCR, ""), "none")
    if got is not None and got[-1:] != ["7:mining,8:- blocked=false"]: pr.append("stubs owner column: %r (%s)" % (got, err))
    report("mining_owned_role", pr)


def check_holo_prewarm():  # 2026-11-21: whole list in one paint, holograms prewarmed while the window is closed, cache hits unthrottled
    pr = []
    ui, win = read(FLEET), read(FLEET_WIN)
    for bad in ("HOLO_GAP", "holoAskAt", "FLEET_CHUNK", "fShown", "fMore", "fAbort", "tick chunk"):
        if bad in ui: pr.append("chunked paint leftover: " + bad)
    for want in ("local function holo(img, id)", "S.holoPending and 0.25 or 1",
                 'step(string.format("first paint done ms=%d rows=%d"', "function M.shipIds()",
                 "if not okl then step(\"fleet paint failed"):
        if want not in ui: pr.append("fleet_ui missing: " + want)
    if "not S.fleetPainted then return end" in ui: pr.append("holo() must not wait for a first paint")
    for want in ("local PW_DELAY, PW_GAP, PW_POLL, PW_FAILS, PW_PENDS, PW_LOOP = 10, 0.7, 3, 3, 10, 700",
                 "local function pwTick()", "if M.closing or REOPEN then return end", "if not MSC or PW.off or M.isOpen() then return end", "now - PW.readyAt < PW_DELAY", "now - PW.askAt < PW_GAP",
                 "IsGamePaused", "not PW.warm[id]", "(PW.fail[id] or 0) < PW_FAILS", "if ok(PW.host) then return PW.host end",
                 "if ok(PW.host) then return end", "shipHolo = shipHolo, holoWarm = holoWarm", "pcall(startPrewarm)", "FLEET.shipIds()"):
        if want not in win: pr.append("fleet_win missing: " + want)
    if win.find("local REOPEN") > win.find("local function pwTick"): pr.append("REOPEN must be declared before pwTick")
    ui_p = lua_body(ui, "local function paintRow(")
    for call in ("start", "setVis", "text", "chip", "bar", "holo", "tint"):
        if 'st("%s")' % call not in ui_p: pr.append("paintRow step missing: " + call)
    if not re.search(r"^K\.DBG = dofile\(SRC \.\. \"fleet_config\.lua\"\)\.debug\(\)", ui, re.M): pr.append("DBG default changed")
    report("holo_prewarm", pr)


def check_window_persist():  # 2026-11-21: window instance kept alive, close hides, reopen = diff repaint, hidden pre-build
    pr = []
    ui, win = read(FLEET), read(FLEET_WIN)
    for want in ("local PERSIST, PERSIST_OFF = true, false", "window_persist%s*=%s*0", "local function PERSIST_ON()",
                 "local function hide()", "setVis(S.root, 1)", "local function showPersisted(t0)", "local function persistAlive()",
                 "local function destroy()", 'persistFail("hide"', 'persistFail("show"', "window persist OFF",
                 'step(string.format("window show ms=%d"', 'step(string.format("window persist build ms=%d"',
                 "prebuildTick = function()", "pwSettled()", "PACE = 2", "st.partial = cap < sp.n", "PB.drop = destroy"):
        if want not in win: pr.append("fleet_win missing: " + want)
    cl = lua_body(win, "function M.close(")
    if "pcall(hide)" not in cl or "destroy()" not in cl: pr.append("M.close: hide with fallback to destroy")
    sp = lua_body(win, "local function showPersisted(")
    for bad in ("buildMap", "build(", "UI.reset"):
        if bad in sp: pr.append("show must not rebuild/walk: " + bad)
    for want in ("M.setTab(", "FLEET.onShow", "applyInput()", "startLoop()", "S.gen = S.gen + 1"):
        if want not in sp: pr.append("showPersisted missing: " + want)
    hd = lua_body(win, "local function hide(")
    if "S.gen = S.gen + 1" not in hd or "FLEET.onHide" not in hd or "RemoveFromParent" in hd: pr.append("hide: gen bump + onHide, never RemoveFromParent")
    if "S.map" in hd or "BTN = {}" in hd: pr.append("hide must keep map and click table")
    op = lua_body(win, "function M.open(")
    if "showPersisted" not in op or "persistAlive()" not in op: pr.append("M.open: persisted path missing")
    if win.count("RegisterHook") != 1: pr.append("ForceLayoutPrepass hook must be registered from one place only")
    if "if not hookIds then" not in win: pr.append("hook registered once guard missing")
    ah = lua_body(win, "local function armHooks(")
    if "S.fleetPainted" in ah or "RegisterHook" not in ah or ah.count("RegisterHook") != 1: pr.append("armHooks: one RegisterHook, no S.fleetPainted (separate S table in fleet_win)")
    if "S.anyPainted = true" not in ui or "if S.anyPainted then api.armHooks()" not in ui: pr.append("hooks must arm after ANY successful paint (S.anyPainted)")
    if "RegisterHook" in lua_body(win, "local function onClick("): pr.append("onClick must not register the hook")
    if "hook deferred until first paint" not in win: pr.append("deferred-hook log missing")
    for want in ("function M.onHide()", "function M.onShow()", "pcall(fleetsRefresh, true)"):
        if want not in ui: pr.append("fleet_ui missing: " + want)
    if "S = fresh()" in lua_body(ui, "function M.onHide("): pr.append("onHide must not reset state")
    if "walk" in lua_body(ui, "function M.onShow("): pr.append("onShow must not walk")
    report("window_persist", pr)


EG_STANCE_DRIVER = r"""local EG = dofile(arg[1] .. "escort_groups.lua")
local function ln(s) return (s:gsub("\n", "")) end
local old = EG.parse("captain|300|diamond|1,2\n")
local new = EG.parse("captain|300|diamond|1,2|break\n")
local bad = EG.parse("captain|300|diamond|1,2|x\n")
print("old=" .. old[1].stance .. " ids=" .. #old[1].ids)
print("new=" .. new[1].stance .. " ids=" .. #new[1].ids)
print("bad=" .. bad[1].stance)
print("ser=" .. ln(EG.serialize(new)))
print("rt=" .. EG.parse(EG.serialize(new))[1].stance)
"""


def check_escort_stance():  # stance field: optional 5th FleetEscort field stay|break, old 4-field lines stay, round trip
    pr = []
    got, err = run_lua(EG_STANCE_DRIVER, os.path.join(SCR, ""))
    want = ["old=stay ids=2", "new=break ids=2", "bad=stay", "ser=captain|300|diamond|1,2|break", "rt=break"]
    if got is None: pr.append("lua not run: " + err)
    elif got[:len(want)] != want: pr.append("stance parse/serialize: %r (%s)" % (got, err))
    report("escort_stance", pr)


def check_escort_stance_ui():  # Sel_FlStance block in fleet_ui.lua (widget pending): guarded by api.ok, STANCE_OPTS present
    pr = []
    src = open(os.path.join(SCR, "fleet_ui.lua"), encoding="utf-8").read()
    for s in ('UI.sel_field(pe, "Sel_FlStance"', "STANCE_OPTS"):
        if s not in src: pr.append("fleet_ui.lua missing: " + s)
    for s in ('UI.sel_field(pe, "Sel_FlFlee"', "M.FLEE_OPTS", 'UI.sel_field(pe, "Sel_FlLite"', "M.LITE_OPTS", 'setG("lite", v)'):
        if s not in src: pr.append("fleet_ui.lua missing: " + s)
    for s in ('UI.sel_field(pe, "Sel_FlWarp"', "M.WARP_OPTS", "MC.set_warpkm"):
        if s not in src: pr.append("fleet_ui.lua missing: " + s)
    mc = open(os.path.join(SCR, "mine_cfg.lua"), encoding="utf-8").read()
    for s in ('M.WARPKM = { k = "warp_trip_km", w = "WarpKm", sc = "ship"', "function M.get_warpkm(id)", "function M.set_warpkm(ids, n)"):
        if s not in mc: pr.append("mine_cfg.lua missing: " + s)
    gt = open(os.path.join(SCR, "group_tabs.lua"), encoding="utf-8").read()
    if 'k = "coop", kind = "sel", opts = "coop"' not in gt or "K.COOP_OPTS" not in src: pr.append("group_tabs.lua / fleet_ui.lua coop select missing")
    if gt.count('k = "warpkm", kind = "sel", opts = "warp"') != 2: pr.append("group_tabs.lua warpkm field must be in A and D")
    for s in ("Sel_GpA_warpkm", "Sel_GpD_warpkm", "set_warpkm"):
        if s not in gt: pr.append("group_tabs.lua missing: " + s)
    report("escort_stance_ui", pr)


def check_modal_guards():  # crash 2026-11-22: stance selector click AV; modal natives journaled + guarded, cycle fallback
    pr = []
    fw = open(os.path.join(SCR, "fleet_win.lua"), encoding="utf-8").read()
    uc = open(os.path.join(SCR, "ui_core.lua"), encoding="utf-8").read()
    i = fw.find("local function modalSelect(a)")
    j = fw.find("local function modalOff()")
    ms = fw[i:j] if 0 <= i < j else ""
    k = fw.find("local function modalPaint()")
    mp = fw[k:fw.find("local function modalWatch()")] if k >= 0 else ""
    if not ms: pr.append("modalSelect block not found")
    for s in ('nat("modal ', "modal abort ", "PROBE modal resolve", "buildMap()", '"Pnl_Modal", "Panel"', "pcall(function()   -- UE4SS v4", "g and g.GetLocalSize and g:GetLocalSize()", "Sz minh", "watch start", "paint rows"):
        if s not in ms: pr.append("modalSelect missing: " + s)
    if "paintRow" not in mp or 'nat("modal paint row' not in mp: pr.append("modalPaint rows not journaled")
    if "i % 10 == 0" not in mp: pr.append("modalPaint: every 10th row not journaled")
    # every native-looking call in modalSelect sits inside run(...) (nat) or is a guarded helper
    pc_at = ms.find("pcall(function()   -- UE4SS v4")   # panel-geometry read: guarded pcall block, natives inside it are allowed
    pc_blk = ms[pc_at:ms.find("end)", pc_at) + 4] if pc_at >= 0 else ""
    for ln in ms.splitlines():
        if pc_blk and ln.strip() and ln.strip() in pc_blk: continue
        if re.search(r":(SetText|GetCachedGeometry|SetMinDesiredHeight|SetMaxDesiredHeight)\(", ln) and "run(" not in ln and "function()" not in ln and not ln.strip().startswith(("local h =", "run(")) and "sl:Set" not in ln:
            pr.append("unwrapped native in modalSelect: " + ln.strip())
    if "click done" not in fw or "gok" not in fw: pr.append("click done not logged after pcall")
    if "CHK[o]" not in fw or "w stale" not in fw: pr.append("w() lacks stale-pointer validation")
    for s in ("function C.cycle", "FAILS[name]", "api.modalOff", "pcall(api.modalSelect"):
        if s not in uc: pr.append("ui_core.lua missing: " + s)
    # modal is the DEFAULT: cycle only behind the fail-safe condition, no option-count rule
    if "#opts <=" in uc: pr.append("ui_core.lua: option-count cycle rule must be gone")
    cyc = [ln for ln in uc.splitlines() if "C.cycle(find" in ln and "function" not in ln]
    cond = [ln for ln in uc.splitlines() if "#opts >= 2 and" in ln]
    if len(cyc) != 1 or len(cond) != 1 or 'FAILS[name] == "off"' not in cond[0] or "api.modalOff()" not in cond[0]: pr.append("cycle must be guarded by FAILS off / modal_off.txt only")
    if "C.cycle(" in re.sub(r"function C\.cycle\(.*", "", uc.split('if #opts >= 2 and', 1)[0]): pr.append("cycle called before the fail-safe condition")
    for s in ('N("text"', 'N("color"', 'N("cur vis"', 'tostring(o.text or o.id or "")'):
        if s not in mp: pr.append("modalPaint per-native NAT / nil-safe text missing: " + s)
    for o in re.findall(r"local (?:STANCE|FORM)_OPTS = \{(.*?)\n", read(os.path.join(SCR, "fleet_ui.lua"))):
        if "text =" not in o: pr.append("option list entry without text")
    if "modal_off.txt" not in fw: pr.append("modal_off.txt not honoured in fleet_win.lua")
    report("modal_guards", pr)


# ---- S7 pool rows: python models of mine_cfg.lua pool functions (same algorithm) ----
POOL_BELTS = (60, 120, 180)


def m_num(x):
    try:
        return float(x)
    except ValueError:
        return None


def m_pool_parse(s):
    rows = []
    for item in s.split(";"):
        if item == "":
            continue
        p = [t.strip() for t in item.split(":")]
        if len(p) < 7 or p[0] == "":
            continue
        n = [m_num(x) for x in p[1:7]]
        if None in n or n[0] <= 0:
            continue
        dock, rate, auto, kind, ports, belt = n
        rows.append(dict(ore=p[0], dock=dock, rate=rate, auto=auto, kind=kind if kind in (1, 2) else 0,
                         ports=ports, belt=belt if belt in POOL_BELTS else 180))
    return rows


def m_fmt_int(v):
    return str(int(v)) if float(v).is_integer() else str(v)


def m_pool_encode(rows):
    return ";".join(":".join([r["ore"], m_fmt_int(r["dock"]), m_fmt_int(r["rate"]), m_fmt_int(r["auto"]), m_fmt_int(r["kind"]),
                              m_fmt_int(r["ports"]), m_fmt_int(r["belt"])]) for r in rows)


def m_pool_kind_eff(kind, det):
    return kind if kind in (1, 2) else (1 if det == 1 else 2)


def m_pool_port_cap(k):
    return 8 if k == 1 else 2


def m_pool_ports_eff(r, det):
    cap = m_pool_port_cap(m_pool_kind_eff(r["kind"], det))
    return min(r["ports"], cap) if r["ports"] > 0 else cap


def m_pool_max(r, det):
    return m_pool_ports_eff(r, det) * r["belt"]


def m_pool_clamp_rate(r, det, n):
    if n <= 0:
        return 0
    return min(n, m_pool_max(r, det))


def m_pool_cycle_kind(k):
    return (k + 1) % 3


def m_pool_cycle_belt(b):
    return {60: 120, 120: 180, 180: 60}.get(b, 60)


def m_pool_text(r, det, real):
    rt = "-"
    if real is not None and real["ships"] != 0 and real["rate"] > 0:
        rt = "%d/min" % real["rate"]
        if real.get("learned", 0) <= 0:
            rt = "~%s (est.)" % rt
    return "MAX %d/min | REAL %s" % (m_pool_max(r, det), rt)


def check_s7_pool():
    mc, ui, stubs = read(MINECFG), read(FLEET), read(STUBS)
    pr = []
    rows = m_pool_parse("nickel:12:800:0:1:8:180;cobalt:15:0:1:0:6:120;bad;x:0:1:1:1:1:60")
    if len(rows) != 2: pr.append("parse count %d" % len(rows))
    if m_pool_encode(rows) != "nickel:12:800:0:1:8:180;cobalt:15:0:1:0:6:120": pr.append("encode round trip")
    ind = dict(ore="nickel", dock=12, rate=800, auto=0, kind=1, ports=8, belt=180)
    nor = dict(ore="cobalt", dock=15, rate=0, auto=1, kind=2, ports=0, belt=60)
    k0 = dict(ore="cobalt", dock=15, rate=0, auto=1, kind=0, ports=6, belt=120)
    k9 = dict(ore="cobalt", dock=15, rate=0, auto=1, kind=0, ports=9, belt=180)
    if m_pool_max(ind, -1) != 1440: pr.append("max industrial")
    if m_pool_max(nor, -1) != 120: pr.append("max normal 2x60")
    if m_pool_max(k0, 1) != 720: pr.append("max kind0 detected1")
    if m_pool_max(k9, -1) != 360: pr.append("max kind0 detected-1 ports9 capped to 2")
    if m_pool_clamp_rate(ind, -1, 5000) != 1440: pr.append("clamp rate")
    if m_pool_cycle_kind(2) != 0: pr.append("cycle kind 2>0")
    if m_pool_cycle_belt(180) != 60 or m_pool_cycle_belt(60) != 120 or m_pool_cycle_belt(120) != 180: pr.append("cycle belt")
    if m_pool_text(ind, -1, None) != "MAX 1440/min | REAL -": pr.append("text no real")
    if m_pool_text(k0, 1, {"rate": 830, "ships": 2, "learned": 3}) != "MAX 720/min | REAL 830/min": pr.append("text real")
    if m_pool_text(k0, 1, {"rate": 830, "ships": 2, "learned": 0}) != "MAX 720/min | REAL ~830/min (est.)": pr.append("text estimate")
    if m_pool_text(k0, 1, {"rate": 0, "ships": 2, "learned": 0}) != "MAX 720/min | REAL -": pr.append("text no estimate")
    if m_pool_text(k0, 1, {"rate": 830, "ships": 0}) != "MAX 720/min | REAL -": pr.append("text ships 0")
    for w, lo, hi in (("DockRetrySeconds", 1, 300), ("RefuelStallSeconds", 10, 600)):
        if not re.search(r'\{ w = "%s", k = "\w+", sc = "global", gen = true, kind = "int"[^}]*min = %d, max = %d' % (w, lo, hi), mc):
            pr.append("FIELDS " + w)
    for pat in ("M.BELTS", "M.KIND_TEXT", "function M.pool_parse(s)", "function M.pool_encode(rows)", "function M.pool_get(rows, ore, dock)",
                "function M.pool_kind_eff(kind, detected)", "function M.pool_port_cap(k)", "function M.pool_ports_eff(row, detected)",
                "function M.pool_belt_eff(b)", "function M.pool_max(row, detected)", "function M.pool_clamp_rate(row, detected, n)",
                "function M.pool_set(ore, dock, field, value, detected)", "function M.pool_cycle_kind(k)", "function M.pool_cycle_belt(b)",
                "function M.pool_text(row, detected, real)", 'M.patch(lines, nil, { pool_rows = M.pool_encode(rows) }, { "pool_rows" })'):
        if pat not in mc: pr.append("mine_cfg lacks " + pat)
    for pat in ("function fleet.pool_real()", "PoolReal.txt", 'kind = tonumber(trim(p[8] or "")) or -1'):
        if pat not in stubs: pr.append("fleet_stubs lacks " + pat)
    for pat in ("Row_RlMDockCfg_", "Btn_RlMDockEdit_", "Txt_RlMDockKindLbl_", "Edt_DeRate", "Edt_DePorts", "Chk_DeAuto", "Btn_DeBelt", "local function deSave(de)", "deSave(de)", "Btn_RlMDockPrev", "Btn_RlMDockNext", "function M.openDockEdit(",
                "function M.deApply()", "function M.deDelete()", "function M.deRepick()", "function M.dePoll()", "M.bindDockEdit()", "UI.R.queue(\"dock\"", "MC.dock_move_save(", "RN.confirm(key, r.name)",
                "Txt_RlMDockMax_", "MC.pool_text(", "MC.pool_set(",
                'UI.bind_button(pg, "Btn_RlMDockEdit_" .. i', "FS.pool_real()"):
        if pat not in ui: pr.append("fleet_ui lacks " + pat)
    # 2026-11-22: rate/auto/ports/belt moved from the dock card into the edit panel; the name is plain text
    for pat in ('"Btn_RlMDockName_"', '"Edt_RlMDockRate_', '"Edt_RlMDockPorts_', '"Chk_RlMDockAuto_"', '"Btn_RlMDockBelt_', 'poolClick', 'setPD'):
        if pat in ui: pr.append("fleet_ui still has " + pat)
    de_ = lua_body(ui, "local function deSave(de)")
    for pat in ('de.dk ~= "ore" and de.dk ~= "fuel"', 'set("ports"', 'if de.dk ~= "ore" then return end', 'set("belt"', 'set("rate"', 'set("auto"'):
        if pat not in de_: pr.append("deSave lacks " + pat)
    if de_.find('set("ports"') > de_.find('set("rate"'): pr.append("deSave: ports/belt must be written before the rate (clamp)")
    if 'api.setVis(pp("Row_DeRate"), ore and 0 or 1)' not in ui or 'api.setVis(pp("Row_DePorts"), (ore or fuel) and 0 or 1)' not in ui: pr.append("edit panel rows not per dock type")
    if 'vis("Row_RlMDockCfg_" .. i, ore)' not in ui: pr.append("card MAX line not ore only")
    report("s7_pool_rows", pr)


DOCKSTALE_DRIVER = r"""local MC = dofile(arg[1] .. "mine_cfg.lua")
local glob = { unload_docks_nickel = "5,7", unload_docks_cobalt = "9" }
local tags = { nickel = { "3" } }
local function ids(r) local t = {} for _, x in ipairs(r) do t[#t + 1] = x.target .. ":" .. x.dock end return table.concat(t, ",") end
print(ids(MC.rows(glob, tags, {}, { ["5"] = true, ["9"] = true })))   -- 7 removed, tagged 3 kept
print(ids(MC.rows(glob, tags, {}, nil)))                             -- no docks.json: nothing hidden
local pr = { { ore = "nickel", dock = 5 }, { ore = "nickel", dock = 7 } }
print(#MC.pool_known(pr, { ["5"] = true }) .. "," .. #MC.pool_known(pr, nil))
"""


def check_docks_stale():
    pr = []
    got, err = run_lua(DOCKSTALE_DRIVER, os.path.join(SCR, ""))
    want = ["nickel:3,nickel:5,cobalt:9", "nickel:3,nickel:5,nickel:7,cobalt:9", "1,2"]
    if got is None: print("info docks_stale: lua.exe not found, skipped")
    elif got != want: pr.append("rows/pool filter: %r != %r (%s)" % (got, want, err))
    ui = read(FLEET)
    if "K.knownDocks()" not in ui or "MC.pool_known(" not in ui: pr.append("fleet_ui not wired to knownDocks/pool_known")
    report("docks_stale", pr)


def check_s6_jobs():  # S6: Mining jobs panel (read-only) + role-group header checkbox
    ui, ap = read(FLEET), read(os.path.join(UE, "add_fleet_window.py"))
    pr = []
    nm = ui[ui.find("M.NAMES = {"):]
    nm = nm[:nm.find("\n}")]
    for n in ("Chk_FgSelect", "Txt_FgSelLbl"):
        if '"%s"' % n not in nm: pr.append(n + " not in M.NAMES")
    for n in ("Pnl_FlJobs", "Btn_FlJob_1", "Txt_FlJobA_1"):
        if '"%s"' % n in nm: pr.append(n + " still in M.NAMES")
    if "'Chk_FgSelect'" not in ap: pr.append("add_fleet_window lacks 'Chk_FgSelect'")
    if "Pnl_FlJobs" in ap: pr.append("add_fleet_window still has Pnl_FlJobs")
    for pat in ('UI.JM = dofile(SRC .. "jobs_model.lua")', "function M.fgPoll()", "M.fgPoll()",
                'UI.check_field(f, "Chk_FgSelect", r.allsel)', 'UI.read_check(f, "Chk_FgSelect")', "UI.JM.to_change(r.ids, S.sel, v)", "UI.JM.role_ids(ships)", "UI.JM.all_sel(r.ids, S.sel)"):
        if pat not in ui: pr.append("fleet_ui lacks " + pat)
    for pat in ("function M.jobsPaint", "function M.bindJobs"):
        if pat in ui: pr.append("fleet_ui still has " + pat)
    if "tostring(r.allsel)" not in lua_body(ui, "local function paintRow("): pr.append("header signature lacks allsel")
    if "local " in ui[ui.find("function M.fgPoll()"):].split("\n")[0]: pr.append("fgPoll must be a field, not a local")
    report("s6_jobs_and_role_select", pr)


def check_role_pending_and_ui_fixes():  # 2026-11-22: optimistic role for every role, jobs panel always shown, header checkbox left
    ui, ap = read(FLEET), read(os.path.join(ROOT, "ue", "MiningUnitUI", "scripts", "add_fleet_window.py"))
    pr = []
    for pat in ("{ role = role, t = tPick }", 'pd.from = pd.from or role', 'pd.role ~= "Mine" and pd.from == "Mine" and role ~= "Mine"'):
        if pat not in ui: pr.append("fleet_ui lacks " + pat)
    if "lead_chk='Chk_FgSelect'" not in ap or "label='select all'" in ap: pr.append("group header checkbox not at left")
    report("role_pending_and_ui_fixes", pr)


def check_dock_paint_calls():  # 2026-11-22: setPD(pg, name, text) hit a 2-arg local -> paint died in row 1
    ui, mc, ap = read(FLEET), read(os.path.join(os.path.dirname(FLEET), "mine_cfg.lua")), read(os.path.join(ROOT, "ue", "MiningUnitUI", "scripts", "add_role_pages.py"))
    pr = []
    if "setPD" in ui: pr.append("setPD is gone (rate/ports boxes moved to the edit panel)")
    if 'probe("dock row " .. i .. " paint error' not in ui: pr.append("row paint not pcall-wrapped")
    mx = re.search(r"M\.PAGE_N = (\d+)", mc); dn = re.search(r"^DOCK_N = (\d+)", ap, re.M)
    if not (mx and dn and mx.group(1) == dn.group(1)): pr.append("PAGE_N != DOCK_N")
    sh, lh = re.search(r"^DOCK_SLOT_H = (\d+)", ap, re.M), re.search(r"^MINE_LIST_H = (\d+)", ap, re.M)
    if not (sh and lh and dn and int(sh.group(1)) * int(dn.group(1)) == int(lh.group(1))): pr.append("DOCK_N * DOCK_SLOT_H != MINE_LIST_H (a full page must fill the panel)")
    report("dock_paint_calls", pr)


def check_painting_guard():  # onPrepass must bail while Lua paints (re-entrant prepass hook crash 2026-11-22)
    w, ui = read(FLEET_WIN), read(FLEET)
    pr = []
    if not re.search(r"^local PAINTING = false", w, re.M): pr.append("PAINTING flag missing")
    pp = lua_body(w, "local function onPrepass(")
    if "if PAINTING or next(BTN) == nil or not S.shown then return end" not in pp: pr.append("onPrepass PAINTING guard missing")
    if "setPainting = setPainting" not in w: pr.append("setPainting not exported in api")
    ps = lua_body(w, "local function paintScope(")
    if "setPainting(true)" not in ps or "setPainting(prev)" not in ps or "pcall(fn" not in ps: pr.append("paintScope helper must set, pcall and restore PAINTING")
    if "paintScope" not in lua_body(w, "local function dynList("): pr.append("dynList row pass not wrapped in paintScope")
    if "api.paintScope" not in lua_body(ui, "function M.repaint(") or "api.paintScope(repaintFleet, ships)" not in ui: pr.append("M.repaint / repaintFleet not wrapped in paintScope")
    if "api.armHooks()" not in lua_body(ui, "function M.repaint("): pr.append("armHooks not called after paint")
    if "nat = nat" not in w or "function C.nat(" not in read(os.path.join(SCR, "ui_core.lua")): pr.append("api.nat missing")
    for want in ("nat(\"box:Reset", "nat(\"BP_CreateEntry", "nat(\"deepFind", "nat(\"bind "): 
        if want not in w: pr.append("dynList native not journaled: " + want)
    if "api.nat(\"GetCachedGeometry" not in ui or "if S.fleetPainted then api.nat(" not in ui: pr.append("GetCachedGeometry must use api.nat and wait for S.fleetPainted")
    report("painting_guard", pr)

def check_loader_overlay():  # 2026-11-22: loading overlay until the first Fleet paint
    ui, g = read(FLEET), "".join(read(f) for f in PY_FILES)
    pr = []
    for n in ("Pnl_FlLoading", "Txt_FlLoading"):
        if "'%s'" % n not in g: pr.append(n + " not generated")
        if '"%s"' % n not in ui: pr.append(n + " not in Lua")
    if '"Pnl_FlLoading", "Txt_FlLoading",' not in ui.split("M.NAMES")[1].split("}")[0]: pr.append("overlay names not in M.NAMES")
    rp = lua_body(ui, "function M.repaint(")
    if 'api.setVis(api.w("Pnl_FlLoading"), 1)' not in rp or "S.fleetPainted" not in rp: pr.append("hide call missing in M.repaint")
    if "Fleet failed to load. See UE4SS.log" not in rp or 'api.setVis(api.w("Pnl_FlLoading"), 0)' not in rp: pr.append("failure label/show missing in M.repaint")
    if '"Loading Fleet" .. string.rep(' not in lua_body(ui, "function M.tick("): pr.append("dots missing in M.tick")
    report("loader_overlay", pr)

def check_details_fit():  # 2026-11-23: ship details head text cut to fit the 156 px column (Lua stopgap, no pak)
    ui = read(FLEET)
    pr = []
    for pat in ("local function detFit(t, n)", "if #t <= n then return t end", 'detFit(ship.name, 22)', 'detFit("Doing: " .. doingText(ship), 48)'):
        if pat not in ui: pr.append("fleet_ui.lua lacks " + pat)
    report("details_fit", pr)


def check_crash_guard():  # FleetUI crash guard (early F5): calm gate, paced first build, entry revalidation, NAT journal
    ui, win = read(FLEET), read(FLEET_WIN)
    pr = []
    if "local calm = S.gStable >= 3 and os.clock() - S.gOpenAt >= 2" not in ui or "nShips == 0 or" in next(ln for ln in ui.splitlines() if "local calm =" in ln): pr.append("calm gate missing")
    if "function M.calmReset()" not in ui or "FLEET.calmReset" not in win: pr.append("calm reset missing")
    if "PACE or ((#st.ents < sp.n) and 3 or nil)" not in win: pr.append("paced first build missing")
    if 'if type(el) == "table" and el.partial then S.sig = nil end' not in ui: pr.append("partial repaint missing")
    if "entryLive(r.w)" not in win or "skip stale entry" not in win: pr.append("entry revalidation missing")
    if "trace_deep.txt" not in win or "deepFind START" not in win: pr.append("deepFind journal missing")
    i = ui.find("local calm = S.gStable")
    blk = ui[i:i + 700] if i >= 0 else ""
    if "S.gateHold = true" not in blk or "S.sig = nil" not in blk: pr.append("calm gate must null S.sig so the 1 s tick repaints an empty fleet")
    if "if sig ~= S.sig then" not in ui or "if os.clock() - S.tAt < (S.holoPending and 0.25 or 1) then return end" not in ui: pr.append("tick must repaint on sig change at 1 s")
    report("crash_guard", pr)


def check_defend_picker():  # 2026-11-26: Defend picker lists player stations only (same list as the Docks picker), anchors joined by id
    gt = read(os.path.join(SCR, "group_tabs.lua"))
    pr = []
    if "pcall(FS.dock_stations)" not in gt: pr.append("stationsNow must use FS.dock_stations (player list)")
    if "anchors[tostring(p.id)]" not in gt or "for _, s in ipairs(FS.stations())" not in gt: pr.append("stationsNow must join StationAnchors (FS.stations) by id for at")
    if "for _, st in ipairs(stationsNow())" not in gt: pr.append("Defend picker must read stationsNow")
    report("defend_picker", pr)


def check_sector_selector():  # 2026-11-30: one generic sector selector for all roles; Defend modal dropped; ores only on the miner belt
    pr = []
    gt = read(os.path.join(SCR, "group_tabs.lua"))
    ui = read(os.path.join(SCR, "fleet_ui.lua"))
    fw = read(os.path.join(SCR, "fleet_win.lua"))
    ot = gt[gt.index("local function openTarget(r)"):gt.index("local function statusText(")] if "local function openTarget(r)" in gt and "local function statusText(" in gt else ""
    if not ot: pr.append("openTarget block not found")
    if "api.modalSelect" in ot or "Defend which station" in gt: pr.append("group_tabs Defend must not use api.modalSelect")
    if 'X.openSectors(specials, cur, onPick, { ref = ref })' not in ot or '"station:" .. st.id' not in ot or '"none"' not in ot: pr.append("Defend must use openSectors with none + station:<id> specials")
    if "X.openSectors(SEC.ATTACK_SPECIALS, g.target, onPick, { ref = ref })" not in ot or "X.openSectors(SEC.CLEAN_SPECIALS, g.target, onPick, { ref = ref })" not in ot: pr.append("Attack/Clean must pass ref")
    if ui.count("ores = true") != 1 or "openSectors(SEC.MINE_SPECIALS, mineBelt(), mineSetBelt, { ores = true, ore = FS.mine_ore(selIds()[1]) })" not in ui: pr.append("ores=true must be passed only by the miner belt")
    for line in ui.splitlines():
        if ("openSectors(SEC.ATTACK_SPECIALS" in line or "openSectors(SEC.WARP_SPECIALS" in line) and "ores" in line: pr.append("attack/warp openSectors must not pass ores")
    if "FS.sector_danger()" not in ui or "FS.stations()" not in ui: pr.append("openSectors must read danger + stations on each open")
    if "Defend which station" in fw: pr.append("stale Defend string in fleet_win")
    report("sector_selector", pr)


def check_sector_overflow_and_defend_ids():  # 2026-11-30 tester gap: ">26" overflow message, Defend sector id mapping + cur highlight
    pr = []
    gt = read(os.path.join(SCR, "group_tabs.lua"))
    fw = read(os.path.join(SCR, "fleet_win.lua"))
    if 'msg = "Showing " .. SN .. " of " .. #matched .. ". Type to search."' not in fw: pr.append("overflow message text changed")
    if 'setText(w("Txt_SecEmpty"), msg or " ")' not in fw: pr.append("overflow message not painted in Txt_SecEmpty")
    if 'if r == "Defend" and v:match("^%d+$") then v = "sector:" .. v end' not in gt: pr.append("Defend bare sector id must map to sector:<id>")
    if 'tostring(g.target or ""):match("^sector:(.+)$") or g.target' not in gt: pr.append("Defend sector highlight must strip sector: prefix")
    report("sector_overflow_defend_ids", pr)


def check_top_locals():  # 2026-11-26: Lua main chunk limit is 200 locals (fleet_ui hit it); keep every FleetUI script <= 190 top-level locals
    pr = []
    for fn in sorted(os.listdir(SCR)):
        if not fn.endswith(".lua"): continue
        n = 0
        for line in read(os.path.join(SCR, fn)).splitlines():
            if not line.startswith("local "): continue
            if line.startswith("local function "): n += 1; continue
            n += len([x for x in line[6:].split("=", 1)[0].split(",") if x.strip()])   # `local a, b = ...` counts 2
        if n > 150: print("warn %s: %d top-level locals (over 150, limit 200)" % (fn, n))
        if n > 190: pr.append("%s: %d top-level locals (limit 200, keep <= 190; use M.<name> fields)" % (fn, n))
    report("top_locals", pr)


def check_tick_shipsnow_once():  # 2026-12-01 lag: M.tick calls shipsNow at most once per 1 s, shared by ST.tick + SN.tick
    tk = lua_body(read(FLEET), "function M.tick(")
    ok = tk.count("tc.sn = shipsNow()") == 1 and "os.clock() - tc.at >= 1" in tk and tk.count("UI.ST.tick, snNow") == 1 and tk.count("UI.SN.tick(snNow") == 1 and "shipsNow" not in tk.split("tc.sn = shipsNow()")[1].split("\n")[0].replace("shipsNow()", "", 1) and "ST.tick, shipsNow" not in tk
    report("tick_shipsnow_once", [] if ok else ["M.tick must read shipsNow() once per 1 s (tc.sn) and pass snNow to ST.tick and SN.tick"])


if __name__ == "__main__":
    for chk in (check_tick_shipsnow_once, check_loader_overlay, check_role_pending_and_ui_fixes, check_dock_paint_calls, check_painting_guard, check_s7_pool, check_docks_stale, check_s6_jobs,check_escort_stance, check_escort_stance_ui, check_modal_guards, check_window_persist, check_holo_prewarm, check_mining_owned_role, check_mine_blocked_ui, check_role_files, check_slice_t, check_escort_s3, check_escort_r2,check_holo_host, check_slice_l, check_role_opts, check_a1, check_g1b, check_g1a, check_f2, check_details, check_select_all, check_pool, check_demo_flag, check_no_game_paths, check_stub_calls, check_stub_log,
                check_fleet_main, check_close_name, check_fleet_win, check_dock_filter, check_gt_loops, check_tex_lifetime,
                check_img_guard, check_img_icons, check_details_fit, check_names_in_py, check_no_secrets, check_engine_hooks, check_fleets, check_role_tab, check_r3a, check_r3b, check_mine_cfg, check_mine_fix, check_assign_doing, check_r4_sectors, check_r4_route, check_r4_roles, check_r4_stubs, check_s2_role_avail, check_actions, check_r4_clamp, check_r4_sector_modal, check_r4_warp, check_r4_haul_ui, check_r4_removed_names, check_r4_roles_ui, check_d1_session_pager_items, check_d2_pill_menu, check_popup_detect, check_crash_guard, check_defend_picker, check_sector_selector, check_sector_overflow_and_defend_ids, check_top_locals):
        try:
            chk()
        except Exception as e:  # a crashed check is a failure, never a silent pass
            report(chk.__name__, ["exception: %r" % (e,)])
    sys.exit(1 if FAILS else 0)
