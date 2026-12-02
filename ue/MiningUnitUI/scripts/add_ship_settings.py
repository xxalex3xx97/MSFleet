"""Per-ship settings UI for the Fleet window /Game/FleetUI/WBP_FleetWindow (widgets only, NO logic; Lua binds by name). Runs AFTER add_fleet_window.py (imported at its end, after add_role_pages) or alone.
Idempotent (each block is skipped when its root widget exists; factories return existing widgets). Missing parents -> printed and skipped.
Run (editor closed):  F:\\UE_5.7\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe <repo>\\ue\\MiningUnitUI\\MiningUnitUI.uproject -ExecutePythonScript=<repo>\\ue\\MiningUnitUI\\scripts\\add_ship_settings.py -unattended -nullrhi
Manifest only (no engine):  python -I add_ship_settings.py   -> writes tests/data/ship_settings_widgets.txt (also rewritten on every engine run, then every name is looked up in the WBP; MISSING is printed).

WIDGETS:
 1 Btn_FlSettings 'Settings' (+Btn_FlSettings_Sz, Txt_FlSettings) in Row_FlActionBar after Btn_FlSend, before the spacer. Lua dims it unless a ship is selected and the ship window (ship_win.lua, WBP_FleetShipSettings) is available.
 2 Cog: Row_StAutoLoad { Chk_SsAutoLoad (checked) ; Txt_SsAutoLoadLbl 'Auto start on load' }, Row_StAutoRole { Chk_SsAutoRole (checked, tooltip) ; Txt_SsAutoRoleLbl 'Auto start on role change' } in Col_StList of Pnl_Settings.
 The per-ship settings window itself is add_ship_win.py (own WBP)."""
import sys, os

# ---------------- spec (pure python: also feeds the manifest) ----------------
def manifest():
    """[(widget name, kind)] of everything Lua may bind or the test checks"""
    return [('Btn_FlSettings', 'button'), ('Chk_SsAutoLoad', 'control'), ('Chk_SsAutoRole', 'control'), ('Row_StAutoLoad', 'row'), ('Row_StAutoRole', 'row'),
            ('Txt_SsAutoLoadLbl', 'label'), ('Txt_SsAutoRoleLbl', 'label'), ('Row_StTags', 'row'), ('Chk_SsTags', 'control'), ('Txt_SsTagsLbl', 'label')]


def write_manifest():
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.normpath(os.path.join(here, '..', '..', '..', 'tests', 'data', 'ship_settings_widgets.txt'))
    seen, lines = set(), []
    for n, k in manifest():
        if n not in seen:
            seen.add(n); lines.append('%s\t%s' % (n, k))
    with open(out, 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    print('MANIFEST', out, len(lines))


write_manifest()
try:
    import unreal  # noqa: F401
except ImportError:
    sys.exit(0)  # plain python: manifest only

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uew; uew.OUT = '/Game/FleetUI'
from uicomp import *
from uicomp import _find, _hb, _vb, _sz, _bdr, _t, _edit, _btn, _sel_btn, _collapse

def checked(chk, on=True):
    chk.set_editor_property('checked_state', U.CheckBoxState.CHECKED if on else U.CheckBoxState.UNCHECKED)


# ---- 1. Btn_FlSettings in the Fleet-tab action bar (after Btn_FlSend, before the spacer) ----
def fl_button(w):
    if _find(w, 'Btn_FlSettings'):
        return
    if not _find(w, 'Row_FlActionBar'):
        print('MISSING Row_FlActionBar'); return
    icon_button(w, 'Btn_FlSettings', 'Row_FlActionBar', None, None, 'Txt_FlSettings', 'Settings', 12, '333333', h_px=32, pad=(0, 0, 6, 0), v='Center')
    fit(w, 'Btn_FlSettings', 1.0)
    row = _find(w, 'Row_FlActionBar')
    for c in row.get_all_children():  # the filler goes back to the end
        if c.get_name().startswith('Row_FlActionBar_Sp'):
            row.remove_child(c); row.add_child_to_horizontal_box(c)
            slot(c, fill=1.0)


# ---- 2. Cog checks ----
def cog_checks(w):
    if not _find(w, 'Col_StList'):
        print('MISSING Col_StList'); return
    for row, chk, lbl, label, tip in (('Row_StAutoLoad', 'Chk_SsAutoLoad', 'Txt_SsAutoLoadLbl', 'Auto start on load', None),
                                      ('Row_StAutoRole', 'Chk_SsAutoRole', 'Txt_SsAutoRoleLbl', 'Auto start on role change', 'Miners only; other roles start by their role'),
                                      ('Row_StTags', 'Chk_SsTags', 'Txt_SsTagsLbl', 'Write role/ore tags in ship names',
                                       'Fleet adds [ROLE] and [ORE] tags to ship names for display only. Off: Fleet removes its own tags. Never affects ship behaviour.')):
        if _find(w, row):
            continue
        _hb(w, row, 'Col_StList', var=True, h='Fill', pad=(0, 2, 0, 2))
        c = add(w, U.CheckBox, chk, row, True)
        slot(c, pad=(6, 0, 0, 0), v='Center')
        checked(c)
        _t(w, lbl, row, FONTS[0], TEXT, label=label, pad=(8, 0, 6, 0), fill=1.0, v='Center')
        if tip:
            for n in (chk, lbl):
                try:
                    _find(w, n).set_editor_property('tool_tip_text', U.Text(tip))
                except Exception as e:
                    print('TOOLTIP FAILED', n, e)


# ---- 3. modal ----
def main_build():
    main = U.load_asset(uew.OUT + '/WBP_FleetWindow')
    fl_button(main)
    cog_checks(main)
    save(main)
    chk = U.load_asset(uew.OUT + '/WBP_FleetWindow')
    miss = [n for n, k in manifest() if not _find(chk, n)]
    print('SHIPSET missing', len(miss), miss)


main_build()
