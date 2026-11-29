"""Combat tab Lua side (plain CPython + the real lua.exe, no UE).

  python tests\\test_combat_page.py     "ok name" / "FAIL name: detail" per check, exit 1 on any FAIL

combat_page.lua is plain Lua with injected widget deps, so the REAL module runs here against fake widgets (tables of texts / boxes / visibility).
Checked: display/from_input/clamp per kind (int, dec, chk), lo/hi pair rule, section -> pooled-row mapping, write-on-change paint cache,
queue/flush (1 write/s, 3 s retry, give up after 5), reset buttons, the pooled edit box chip-switch hazard (no cross-key write), widgets missing.
"""
import shutil
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCR = os.path.join(ROOT, "mods", "FleetUI", "Scripts")
FAILS = 0


def read(p):
    with open(p, "rb") as fh:
        return fh.read().decode("utf-8", "replace")


def report(name, problems):
    global FAILS
    if problems:
        FAILS += 1
        print("FAIL %s: %s" % (name, "; ".join(problems[:8])))
    else:
        print("ok %s" % name)


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


DRIVER = r'''
local SRC = ARGS_SRC
local CP = dofile(SRC .. "combat_page.lua")
local MC = dofile(SRC .. "mine_cfg.lua")
local CD = dofile(SRC .. "combat_settings.lua")
local out = {}
local function P(k, v) out[#out + 1] = k .. "=" .. tostring(v) end
local KEY = {}
for _, r in ipairs(CD.ROWS) do KEY[r.k] = r end

-- ---- fake widget world: a widget is just its name ----
local W
local function world(opts)
  W = { t = 0, text = {}, edit = {}, chk = {}, vis = {}, bg = {}, tint = {}, tip = {}, focus = {}, ini = {}, saves = {}, saveOk = true, writes = 0, missing = opts and opts.missing }
  local d = {
    find = function() if W.nofind then return nil end return function(n) if W.missing then return nil end return n end end,
    read = function() local g = {}; for k, v in pairs(W.ini) do g[k] = v end; return g end,
    save = function(v)
      local c = {}; for k, x in pairs(v) do c[k] = x end
      W.saves[#W.saves + 1] = c
      if W.saveOk then for k, x in pairs(v) do W.ini[k] = x end end
      return W.saveOk
    end,
    clock = function() return W.t end,
    text = function(o, s) if o then W.text[o] = s; W.writes = W.writes + 1 end end,
    tip = function(o, s) if o then W.tip[o] = s end end,
    vis = function(o, v) if o then W.vis[o] = v end end,
    bg = function(o, h) if o then W.bg[o] = h end end,
    tint = function(o, h) if o then W.tint[o] = h end end,
    edit = function(f, n, s) if f(n) then W.edit[n] = s; W.writes = W.writes + 1 end end,
    read_edit = function(f, n) if f(n) then return W.edit[n] end end,
    focused = function(f, n) return W.focus[n] == true end,
    check = function(f, n, on) if f(n) then W.chk[n] = on; W.writes = W.writes + 1 end end,
    read_check = function(f, n) if f(n) then return W.chk[n] end end,
    chunks = function() return W.chunks end,
  }
  return CP.new(d)
end
local function sorted(t) local o = {} for k in pairs(t) do o[#o + 1] = k end table.sort(o) return o end
local function keys(t) return table.concat(sorted(t), ",") end
local function lastsave()
  local s = W.saves[#W.saves]
  if not s then return "-" end
  local o = {}
  for _, k in ipairs(sorted(s)) do o[#o + 1] = k .. ":" .. s[k] end
  return table.concat(o, ",")
end
local function slot(st, k) for i, r in ipairs(st.shown) do if r.k == k then return i end end end
local function E(n, i) return "Edt_CbVal_" .. n end

-- ---- A. value model ----
local lead, gate, turn, band, recall = KEY.esc_lead_t_max_s, KEY.esc_fire_gate_deg, KEY.esc_turn_rate_pct, KEY.escort_band_m, KEY.esc_recall_mult_x10
P("disp_dec_07", MC.display(lead, "0.7"))
P("disp_dec_def", MC.display(gate, "4"))
P("disp_dec_junk", MC.display(lead, "abc") == "")
P("disp_int", MC.display(band, "60"))
P("disp_learn", MC.display(KEY.esc_bullet_learn, "1"))
P("disp_sweep", MC.display(KEY.esc_lead_sweep_pct, "25"))
P("disp_chk", MC.display(KEY.escort_on, "1") .. MC.display(KEY.escort_on, "0") .. MC.display(KEY.escort_on, nil))
local function FI(f, n) local i, v = MC.from_input(f, n); return i .. "/" .. v end
P("fi_dec_max", FI(lead, 11))
P("fi_dec_keep", FI(lead, 0.7))
P("fi_dec_min", FI(lead, -1))
P("fi_dec_nofloor", FI(gate, 4.5))
P("fi_int_keep", FI(turn, 150))
P("fi_int_max", FI(band, 9999))
P("fi_int_min", FI(recall, 3))
P("fi_sweep_max", FI(KEY.esc_lead_sweep_pct, 150))
P("fi_sweep_min", FI(KEY.esc_lead_sweep_pct, -5))
local DIST = { kind = "dist", unit = "km", min = 100, max = 100000, zero = true }
P("legacy_dist", (MC.from_input(DIST, 5)) .. "|" .. MC.display(DIST, "5km") .. "|" .. (MC.from_input({ kind = "int", min = 30, max = 3600, zero = true }, 0)))

-- ---- B. mapping ----
for s = 1, #CD.SECTIONS do
  local ks = {}
  for _, r in ipairs(CP.rows(s)) do ks[#ks + 1] = r.k end
  P("sec" .. s, #ks .. ":" .. table.concat(ks, ","))
end
P("pool", CP.N)

-- ---- C. paint ----
local st = world()
W.ini.escort_band_m = "80"
W.chunks = { "12", "3", "4" }
CP.paint(st)
P("c_title", W.text.Txt_CbTitle)
local tints = {}
for s = 1, #CD.SECTIONS do tints[#tints + 1] = tostring(W.tint["Txt_CbSec_" .. s]) end
P("c_chip_tint", table.concat(tints, ","))
P("c_note", W.text.Txt_CbNote)
P("c_chunks", W.text.Txt_CbChunks)
P("c_chip", W.text.Txt_CbSec_1 .. "/" .. W.text.Txt_CbSec_8 .. "/" .. W.bg.Btn_CbSec_1 .. "/" .. W.bg.Btn_CbSec_2)
P("c_row1", W.text.Txt_CbLbl_1 .. "|" .. tostring(W.vis.Row_CbRow_1) .. "|" .. tostring(W.vis.Edt_CbVal_1) .. "|" .. tostring(W.vis.Chk_CbVal_1) .. "|" .. tostring(W.chk.Chk_CbVal_1))
local sb = slot(st, "escort_band_m")
P("c_band", sb .. "|" .. W.edit["Edt_CbVal_" .. sb] .. "|" .. W.text["Txt_CbRange_" .. sb] .. "|" .. W.text["Txt_CbUnit_" .. sb] .. "|" .. tostring(W.vis["Edt_CbVal_" .. sb]) .. "|" .. tostring(W.vis["Chk_CbVal_" .. sb]) .. "|" .. tostring(W.vis["Edt_CbVal_" .. sb .. "_Sz"]))
P("c_tip", tostring(W.tip["Txt_CbLbl_" .. sb] == band.tip and W.tip["Edt_CbVal_" .. sb] == band.tip))
P("c_unused", tostring(W.vis.Row_CbRow_16) .. tostring(W.vis.Row_CbRow_12))
local w0 = W.writes
CP.paint(st)
P("c_repaint_writes", W.writes - w0)
st.vals.escort_band_m = "100"; W.focus["Edt_CbVal_" .. sb] = true   -- a focused box is not overwritten by a repaint
CP.paint(st)
P("c_focus_kept", W.edit["Edt_CbVal_" .. sb])
W.focus["Edt_CbVal_" .. sb] = nil
CP.paint(st)
P("c_focus_after", W.edit["Edt_CbVal_" .. sb])

-- ---- D. edits, clamp, flush ----
st = world(); W.ini.escort_band_m = "80"
CP.paint(st)
sb = slot(st, "escort_band_m")
W.edit["Edt_CbVal_" .. sb] = "200"
W.t = 10; CP.poll(st)
P("d_save", lastsave() .. "|" .. W.text.Txt_CbMsg)
P("d_nopend", next(st.pend) == nil)
W.edit["Edt_CbVal_" .. sb] = "9999"; W.t = 11.5; CP.poll(st)
P("d_clamp", W.edit["Edt_CbVal_" .. sb] .. "|" .. lastsave() .. "|" .. W.text.Txt_CbMsg)
local nsave = #W.saves
W.edit["Edt_CbVal_" .. sb] = "500"; W.t = 13; CP.poll(st)   -- same as stored: nothing
P("d_same_nowrite", #W.saves == nsave)
W.edit["Edt_CbVal_" .. sb] = "5x"; W.t = 14; CP.poll(st)
P("d_junk_back", W.edit["Edt_CbVal_" .. sb])
W.edit["Edt_CbVal_" .. sb] = ""; W.t = 15; CP.poll(st)
P("d_empty_back", W.edit["Edt_CbVal_" .. sb])
W.focus["Edt_CbVal_" .. sb] = true; W.edit["Edt_CbVal_" .. sb] = "3"; W.t = 16; nsave = #W.saves; CP.poll(st)   -- below min while typing: waits
P("d_wait_focus", #W.saves == nsave and W.edit["Edt_CbVal_" .. sb] == "3")
W.focus["Edt_CbVal_" .. sb] = nil; W.t = 17; CP.poll(st)
P("d_min_after_focus", W.edit["Edt_CbVal_" .. sb] .. "|" .. lastsave())
local so = slot(st, "escort_on")
W.chk["Chk_CbVal_" .. so] = false; W.t = 20; CP.poll(st)
P("d_chk", lastsave())
W.chk["Chk_CbVal_" .. so] = true; W.t = 20.4; nsave = #W.saves; CP.poll(st)   -- one write per second
P("d_rate_limit", #W.saves == nsave and next(st.pend) ~= nil)
W.t = 21.5; CP.poll(st)
P("d_rate_ok", #W.saves == nsave + 1)

-- ---- E. pairs ----
st = world(); W.ini.esc_fight_range_hi_m = "450"
CP.paint(st); CP.setSec(st, 2); W.t = 1
local sl, sh = slot(st, "esc_fight_range_lo_m"), slot(st, "esc_fight_range_hi_m")
W.edit["Edt_CbVal_" .. sl] = "440"; W.t = 5; CP.poll(st)   -- first tick after the chip change is skipped
W.t = 6; CP.poll(st)
P("e_lo_raises_hi", lastsave() .. "|" .. W.edit["Edt_CbVal_" .. sh])
W.edit["Edt_CbVal_" .. sh] = "100"; W.t = 8; CP.poll(st)
P("e_hi_below", W.edit["Edt_CbVal_" .. sh] .. "|" .. lastsave())
W.edit["Edt_CbVal_" .. sh] = "700"; W.t = 10; CP.poll(st)
P("e_hi_ok", lastsave())
W.edit["Edt_CbVal_" .. sl] = "1990"; W.t = 12; CP.poll(st)
P("e_hi_cap", lastsave())

-- ---- F. dec ----
st = world(); CP.paint(st); CP.setSec(st, 3); W.t = 1; CP.poll(st)
local sd, sg = slot(st, "esc_lead_t_max_s"), slot(st, "esc_fire_gate_deg")
P("f_defaults", W.edit["Edt_CbVal_" .. sd] .. "|" .. W.edit["Edt_CbVal_" .. sg] .. "|" .. W.text["Txt_CbRange_" .. sd])
W.edit["Edt_CbVal_" .. sd] = "11"; W.t = 5; CP.poll(st)
P("f_max", W.edit["Edt_CbVal_" .. sd] .. "|" .. lastsave())
W.edit["Edt_CbVal_" .. sd] = "1.5"; W.t = 7; CP.poll(st)
P("f_keep", W.edit["Edt_CbVal_" .. sd] .. "|" .. lastsave())
W.edit["Edt_CbVal_" .. sg] = "4.5"; W.t = 9; CP.poll(st)
P("f_gate", W.edit["Edt_CbVal_" .. sg] .. "|" .. lastsave())

-- ---- G. chip change with pooled boxes: no cross-key write ----
st = world(); W.ini.escort_band_m = "80"; W.ini.esc_evade_hull_pct = "55"
CP.paint(st); W.t = 1
sb = slot(st, "escort_band_m")
W.edit["Edt_CbVal_" .. sb] = "200"      -- typed, not polled yet
W.focus["Edt_CbVal_" .. sb] = true
CP.setSec(st, 5)                          -- Safety
local bad = {}
local function scan() for _, sv in ipairs(W.saves) do for k in pairs(sv) do if k ~= "escort_band_m" then bad[#bad + 1] = k end end end end
scan()
P("g_flushed_old", #W.saves == 1 and W.saves[1].escort_band_m == "200")
P("g_painted_new", tostring(W.edit["Edt_CbVal_" .. slot(st, "esc_evade_hull_pct")]) .. "|" .. W.text.Txt_CbTitle)
P("g_skip", tostring(st.skip))
W.focus["Edt_CbVal_" .. sb] = nil
W.t = 5; CP.poll(st); W.t = 7; CP.poll(st); W.t = 9; CP.poll(st)
scan()
P("g_cross_key", #bad == 0 and "none" or table.concat(bad, ","))
P("g_skip_cleared", tostring(st.skip))
-- a value typed into the pooled box after the switch belongs to the key now in that slot, never to the old one
st = world(); CP.paint(st); W.t = 1
sb = slot(st, "escort_band_m")
CP.setSec(st, 5)
W.edit["Edt_CbVal_" .. sb] = "40"
W.t = 5; CP.poll(st); W.t = 7; CP.poll(st)
local k5 = st.shown[sb].k
P("g_slot_key", (#W.saves == 1 and W.saves[1][k5] ~= nil and W.saves[1].escort_band_m == nil) and "own" or lastsave())
CP.setSec(st, 1); W.t = 9; CP.poll(st); W.t = 11; CP.poll(st)   -- chip back: first section's stored values are painted again
P("g_back", W.edit["Edt_CbVal_" .. sb] .. "|" .. tostring(st.vals.escort_band_m))

-- ---- H. write failures ----
st = world(); CP.paint(st); W.t = 1; W.saveOk = false
sb = slot(st, "escort_band_m")
W.edit["Edt_CbVal_" .. sb] = "200"; W.t = 5; CP.poll(st)
P("h_retry_msg", W.text.Txt_CbMsg .. "|" .. #W.saves)
W.t = 6; CP.poll(st); P("h_wait3", #W.saves)
W.t = 8.2; CP.poll(st); W.t = 11.5; CP.poll(st); W.t = 15; CP.poll(st); W.t = 19; CP.poll(st)
P("h_giveup", W.text.Txt_CbMsg .. "|" .. #W.saves .. "|" .. tostring(next(st.pend) == nil))

-- ---- I. reset, kill switch ----
st = world(); W.ini.escort_band_m = "80"
CP.paint(st); W.t = 1
sb = slot(st, "escort_band_m")
CP.resetRow(st, sb)
P("i_row", W.edit["Edt_CbVal_" .. sb] .. "|" .. st.pend.escort_band_m)
W.t = 5; CP.poll(st)
P("i_row_saved", lastsave())
CP.resetSection(st)
P("i_sec_msg", W.text.Txt_CbMsg)
local all = {}
for _, r in ipairs(CP.rows(1)) do all[#all + 1] = r.k end
table.sort(all)
P("i_sec_pend", keys(st.pend) == table.concat(all, ","))
st = world(); CP.paint(st); CP.setSec(st, 8); W.t = 5; CP.poll(st)
local sk = slot(st, "kill_switch")
W.chk["Chk_CbVal_" .. sk] = true; W.t = 7; CP.poll(st)
P("i_kill", W.text.Txt_CbMsg)
W.chk["Chk_CbVal_" .. sk] = false; W.t = 9; CP.poll(st)
P("i_kill_off", W.text.Txt_CbMsg)

-- ---- J. widgets missing / no finder ----
local okp = pcall(function()
  st = world({ missing = true }); CP.paint(st); CP.poll(st); CP.setSec(st, 3); CP.resetRow(st, 1); CP.resetSection(st); CP.poll(st)
  st = world(); W.nofind = true; CP.paint(st); CP.poll(st); CP.setSec(st, 4); CP.resetRow(st, 1); CP.resetSection(st)
end)
P("j_missing_ok", tostring(okp))
print(table.concat(out, "\n"))
'''


def run_lua():
    lua = find_lua()
    if not lua:
        return None, "lua.exe not found"
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w") as fh:
            fh.write(DRIVER.replace("ARGS_SRC", '"' + SCR.replace("\\", "/") + '/"'))
        r = subprocess.run([lua, drv], capture_output=True, text=True, timeout=60)
    res = {}
    for l in r.stdout.splitlines():
        if "=" in l and not l.startswith("["):
            k, v = l.rstrip("\r").split("=", 1)
            res[k] = v
    return res, (r.stderr.strip()[:600] if r.returncode else "")


def check(name, res, want):
    report(name, ["%s: got %r want %r" % (k, res.get(k), v) for k, v in want.items() if res.get(k) != v])


def main():
    cp, cs = read(os.path.join(SCR, "combat_page.lua")), read(os.path.join(SCR, "combat_settings.lua"))
    mc, ui, win = read(os.path.join(SCR, "mine_cfg.lua")), read(os.path.join(SCR, "fleet_ui.lua")), read(os.path.join(SCR, "fleet_win.lua"))
    res, err = run_lua()
    if res is None or err or "j_missing_ok" not in res:
        report("lua_driver_ran", ["driver failed: %s" % err])
        return

    check("value_model", res, {
        "disp_dec_07": "0.7", "disp_dec_def": "4.0", "disp_dec_junk": "true", "disp_int": "60", "disp_learn": "1", "disp_sweep": "25", "fi_sweep_max": "100/100", "fi_sweep_min": "0/0", "disp_chk": "100",
        "fi_dec_max": "10.0/10.0", "fi_dec_keep": "0.7/0.7", "fi_dec_min": "0.0/0.0", "fi_dec_nofloor": "4.5/4.5",
        "fi_int_keep": "150/150", "fi_int_max": "500/500", "fi_int_min": "12/12", "legacy_dist": "5km|5|0"})

    # mapping: per section the Lua rows equal the table rows of that section in order, all <= pool, every key shown exactly once
    secs = ["escort", "range", "aim", "drive", "safety", "attacker", "mining", "dev"]
    py = re.findall(r'\{ k = "(\w+)".*?sec = "(\w+)"', cs)
    pr, seen, pool = [], [], int(res.get("pool", "0"))
    if len(py) != len(re.findall(r'\{ k = "', cs)):
        pr.append("row parse mismatch")
    for i, s in enumerate(secs, 1):
        got = [x for x in res.get("sec%d" % i, "0:").partition(":")[2].split(",") if x]
        if got != [k for k, sc in py if sc == s]:
            pr.append("section %s rows differ" % s)
        if len(got) > pool:
            pr.append("section %s has %d rows > %d pooled" % (s, len(got), pool))
        seen += got
    if sorted(seen) != sorted(k for k, _ in py):
        pr.append("keys not shown exactly once")
    report("section_mapping", pr)

    check("paint_pooled_rows", res, {
        "c_title": "Escort", "c_note": "Changes apply within about a second; Dev chip probes need a game restart.",
        "c_chip": "Escort/Dev/#C38800/#2A2A2A", "c_row1": "Escort on|0|1|0|true", "c_band": "5|80|10-500 m|m|0|1|0", "c_tip": "true",
        "c_unused": "11", "c_chunks": "Chunks loaded: 12 (4 ships)", "c_repaint_writes": "0", "c_focus_kept": "80", "c_focus_after": "100"})
    check("edit_clamp_flush", res, {
        "d_save": "escort_band_m:200|Saved", "d_nopend": "true", "d_clamp": "500|escort_band_m:500|Out of range, clamped to 500", "d_same_nowrite": "true",
        "d_junk_back": "500", "d_empty_back": "500", "d_wait_focus": "true", "d_min_after_focus": "10|escort_band_m:10", "d_chk": "escort_on:0",
        "d_rate_limit": "true", "d_rate_ok": "true"})
    check("pair_rule", res, {
        "e_lo_raises_hi": "esc_fight_range_hi_m:490,esc_fight_range_lo_m:440|490", "e_hi_below": "490|esc_fight_range_hi_m:490,esc_fight_range_lo_m:440",
        "e_hi_ok": "esc_fight_range_hi_m:700", "e_hi_cap": "esc_fight_range_hi_m:2000,esc_fight_range_lo_m:1990"})
    check("dec_kind_page", res, {"f_defaults": "0.0|4.0|0.0-10.0 s", "f_max": "10.0|esc_lead_t_max_s:10.0", "f_keep": "1.5|esc_lead_t_max_s:1.5", "f_gate": "4.5|esc_fire_gate_deg:4.5"})
    row = re.search(r'\{ k = "esc_bullet_learn", label = [^\n]*kind = "chk", def = 1,[^\n]*sec = "aim"', cs)
    report("bullet_learn_row", [] if row else ["esc_bullet_learn: no aim chk row with def 1"])
    row = re.search(r'\{ k = "esc_lead_sweep_pct", label = "Lead sweep \(0 = off\)", unit = "%", kind = "int", def = 25, min = 0, max = 100, .*sec = "aim"', cs)
    report("lead_sweep_row", [] if row else ["esc_lead_sweep_pct: no aim int row (label Lead sweep (0 = off), def 25, 0-100)"])
    check("chip_white_text", res, {"c_chip_tint": ",".join(["#FFFFFF"] * len(secs))})
    check("chip_switch_no_cross_write", res, {
        "g_flushed_old": "true", "g_painted_new": "55|Safety", "g_skip": "true", "g_cross_key": "none", "g_skip_cleared": "false", "g_slot_key": "own", "g_back": "60|nil"})
    check("write_failure_retry", res, {"h_retry_msg": "Could not write the INI (retrying)|1", "h_wait3": "1", "h_giveup": "Could not write the INI|5|true"})
    check("reset_kill_missing_widgets", res, {
        "i_row": "60|60", "i_row_saved": "escort_band_m:60", "i_sec_msg": "Section reset to defaults", "i_sec_pend": "true",
        "i_kill": "Kill switch ON: the mod stops until set back to 0", "i_kill_off": "Saved", "j_missing_ok": "true"})

    # ---- source asserts ----
    pr = []
    names_f = os.path.join(ROOT, "ue", "MiningUnitUI", "COMBAT_PAGE_NAMES.txt")
    if os.path.exists(names_f):
        names = set(read(names_f).split())
        for n in re.findall(r'"((?:Btn|Txt|Edt|Chk|Row|Pnl)_(?:Cb|PageCombat|TabCombat)\w*)"', cp + ui + win):
            if not n.endswith("_") and n not in names:   # names ending in _ are the pooled prefixes, checked below
                pr.append("not in COMBAT_PAGE_NAMES.txt: " + n)
        for p in set(re.findall(r'"((?:Btn|Txt|Edt|Chk|Row)_Cb\w*_)" \.\.', cp + ui)):   # pooled name prefixes: every index must exist
            top = 8 if p.startswith(("Btn_CbSec_", "Txt_CbSec_")) else 16
            for i in range(1, top + 1):
                if p + str(i) not in names:
                    pr.append("not in COMBAT_PAGE_NAMES.txt: " + p + str(i))
        for n in ("Edt_CbVal_1_Sz", "Txt_CbMsg", "Txt_CbNote", "Txt_CbTitle", "Btn_CbSecReset", "Txt_CbSecReset", "Pnl_PageCombat", "Btn_TabCombat", "Txt_TabCombat", "Txt_CbChunks", "Btn_CbChunkRefresh", "Txt_CbChunkRefresh"):
            if n not in names:
                pr.append("frozen name missing: " + n)
    else:
        print("info COMBAT_PAGE_NAMES.txt not present: name file check skipped")
    report("widget_names", pr)

    pr = []
    if "local TAB_FLEET, TAB_ROLE, TAB_ESC, TAB_GEN, TAB_CMB = 1, 2, 3, 4, 5" not in ui: pr.append("TAB_CMB not 5")
    if not re.search(r"M = \{ TAB = 5,", cp): pr.append("combat_page TAB != TAB_CMB")
    if not re.search(r'TABS = \{[^}]*"Btn_TabGeneral", "Btn_TabCombat", "Btn_TabHaul", "Btn_TabAttack", "Btn_TabDefend", "Btn_TabClean" \}', win): pr.append("Btn_TabCombat must follow Btn_TabGeneral in fleet_win TABS (PageSwitcher index 4); group tabs 6-9 follow")
    if "api.setTab(TAB_CMB)" not in ui: pr.append("cog must open TAB_CMB (Combat page)")
    for pat in ('UI.CBP = dofile(SRC .. "combat_page.lua")', "elseif S.page == TAB_CMB then UI.paintCombat()", "if S.page == TAB_CMB then n = n + UI.CBP.poll(UI.cbp()) end",
                "if i == TAB_CMB then UI.CBP.reset(UI.cbp()) end", "UI.bindCombat()", "UI.CBP.flush, S.cbp, true"):
        if pat not in ui: pr.append("fleet_ui.lua lacks " + pat)
    report("tab_registered", pr)

    pr = []
    if mc.count('f.kind == "dec"') != 2: pr.append("mine_cfg dec kind must be in display and from_input")
    dec_in = mc.split('if f.kind == "dec" then   -- decimal')[1].split("  end")[0] if 'if f.kind == "dec" then   -- decimal' in mc else ""
    if not dec_in or "math.floor" in dec_in: pr.append("dec from_input missing or floors")
    report("mine_cfg_dec", pr)

    pr = []
    for n, t in (("combat_page.lua", cp), ("fleet_ui.lua", ui), ("fleet_win.lua", win), ("mine_cfg.lua", mc)):
        if "\r\n" not in t or re.search(r"(?<!\r)\n", t):
            pr.append(n + " is not pure CRLF")
    if "Pnl_Settings" in cp or 'UI.index("Pnl_Settings")' in ui: pr.append("Lua drives Pnl_Settings")
    report("crlf_and_no_settings_modal", pr)


main()
print("FAILS: %d" % FAILS)
sys.exit(1 if FAILS else 0)
