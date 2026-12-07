"""Dev settings window /Game/FleetUI/WBP_FleetDevSettings (own asset, independent of WBP_FleetWindow; widgets only, Lua binds by name).
Tree: Root > Btn_DvOutside (backdrop) ; Sc_TextSize (ScaleBox) > Bx_Dv > Bx_Dv_In { Sz_DvHdr > Bdr_DvHdr > Row_DvHdr { Txt_DvTitle ; Sz_DvX > Btn_DvClose } ; Sz_DvW(760) > Sz_DvSb(max h 760) > Sb_Dv > Col_Dv { Row_StTextSize ; Row_StAutoLoad ; Row_StAutoRole ; Pnl_PageCombat (combat page) } }.
Run (editor closed): UnrealEditor-Cmd.exe <repo>\\ue\\FleetUI\\FleetUI.uproject -ExecutePythonScript=<repo>\\ue\\MiningUnitUI\\scripts\\add_dev_settings.py -unattended -nullrhi
Manifest only (no engine): python -I add_dev_settings.py -> writes tests/data/dev_settings_widgets.txt"""
import sys, os

CB_N = 16  # pooled Combat rows (copy of add_role_pages.CB_N)
CB_ROW_H = 28
CB_SECS = ['Escort', 'Range', 'Aim', 'Drive', 'Safety', 'Attacker', 'Mining', 'Dev']
DV_W, DV_SB_H = 760, 760
TAGS_TIP = 'Fleet adds [ROLE] and [ORE] tags to ship names for display only. Off: Fleet removes its own tags. Never affects ship behaviour.'


def manifest():
    m = [('Btn_DvOutside', 'button'), ('Sc_TextSize', 'scale'), ('Txt_DvTitle', 'label'), ('Btn_DvClose', 'button'), ('Col_Dv', 'page'), ('Sb_Dv', 'page'),
         ('Row_StTextSize', 'row'), ('Txt_StTsLbl', 'label'), ('Btn_StTsMinus', 'button'), ('Txt_StTsVal', 'label'), ('Btn_StTsPlus', 'button'),
         ('Row_StAutoLoad', 'row'), ('Chk_SsAutoLoad', 'control'), ('Txt_SsAutoLoadLbl', 'label'),
         ('Row_StAutoRole', 'row'), ('Chk_SsAutoRole', 'control'), ('Txt_SsAutoRoleLbl', 'label'),
         ('Row_StTags', 'row'), ('Chk_SsTags', 'control'), ('Txt_SsTagsLbl', 'label'),
         ('Row_StSelfTest', 'page'), ('Row_StSelfBtns', 'row'), ('Btn_StSelfTest', 'button'), ('Btn_StSelfStop', 'button'), ('Btn_StSelfRestore', 'button'), ('Btn_StSelfResume', 'button'), ('Row_DvBodyTp', 'row'), ('Btn_DvBodyTp', 'button'), ('Txt_DvBodyTp', 'label'), ('Txt_StSelfResume', 'label'),
         ('Txt_StSelfShip', 'label'), ('Txt_StSelfProg', 'label'), ('Txt_StSelfSum', 'label'), ('Txt_StSelfPath', 'label'),
         ('Pnl_StSelfConfirm', 'page'), ('Txt_StSelfConfTitle', 'label'), ('Txt_StSelfConfBody', 'label'), ('Row_StSelfConfBtns', 'row'), ('Btn_StSelfConfRun', 'button'), ('Btn_StSelfConfCancel', 'button'),
         ('Pnl_PageCombat', 'page'), ('Txt_CbTitle', 'label'), ('Txt_CbNote', 'label'), ('Row_CbSecs', 'row'), ('Btn_CbSecReset', 'button'), ('Txt_CbSecReset', 'label'), ('Txt_CbMsg', 'label'),
         ('Txt_CbChunks', 'label'), ('Btn_CbChunkRefresh', 'button'), ('Sz_CbPool', 'page'), ('Col_CbRows', 'page')]
    for s in range(1, len(CB_SECS) + 1):
        m += [('Btn_CbSec_%d' % s, 'button'), ('Txt_CbSec_%d' % s, 'label')]
    for i in range(1, CB_N + 1):
        m += [('Row_CbRow_%d' % i, 'row'), ('Txt_CbLbl_%d' % i, 'label'), ('Edt_CbVal_%d' % i, 'control'), ('Edt_CbVal_%d_Sz' % i, 'page'), ('Chk_CbVal_%d' % i, 'control'),
              ('Txt_CbUnit_%d' % i, 'label'), ('Txt_CbRange_%d' % i, 'label'), ('Btn_CbReset_%d' % i, 'button')]
    return m


def write_manifest():
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.normpath(os.path.join(here, '..', '..', '..', 'tests', 'data', 'dev_settings_widgets.txt'))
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


def anchor(w, x0, y0, x1, y1):
    w.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(x0, y0), maximum=U.Vector2D(x1, y1)), alignment=U.Vector2D(0, 0)))


def maxh(sz, px):
    sz.set_editor_property('max_desired_height', float(px))
    for flag in ('override_max_desired_height', 'b_override_max_desired_height', 'b_override_max_desired_height_override'):
        try:
            sz.set_editor_property(flag, True)
            return
        except Exception:
            pass
    print('MAXH flag not found for', sz.get_name())


def checked(chk, on=True):
    chk.set_editor_property('checked_state', U.CheckBoxState.CHECKED if on else U.CheckBoxState.UNCHECKED)


def combat_page(w):  # copy of add_role_pages.combat_page (parent Pnl_PageCombat)
    _t(w, 'Txt_CbTitle', 'Pnl_PageCombat', FONTS[2], GOLD, label='Combat settings', pad=(0, 0, 0, 2))
    _t(w, 'Txt_CbNote', 'Pnl_PageCombat', FONTS[1], DIM, label='', pad=(0, 0, 0, 6))
    _hb(w, 'Row_CbSecs', 'Pnl_PageCombat', var=True, h='Fill', pad=(0, 0, 0, 6))
    for s, nm in enumerate(CB_SECS, 1):
        tab(w, 'Btn_CbSec_%d' % s, 'Txt_CbSec_%d' % s, nm, parent='Row_CbSecs', clone=None, hex=GOLD if s == 1 else BUTTON, txt_hex=DARKTXT if s == 1 else TEXT)
        slot(_find(w, 'Btn_CbSec_%d' % s), pad=(0, 0, 4, 0), v='Fill')
        slot(_find(w, 'Txt_CbSec_%d' % s), pad=(14, 3, 14, 3), h='Center', v='Center')
    sized_button(w, 'Btn_CbSecReset', 'Row_CbSecs', 'Txt_CbSecReset', 'Reset section', 136, 22, pad=(16, 0, 0, 0), v='Center')
    _t(w, 'Txt_CbMsg', 'Pnl_PageCombat', FONTS[1], 'E0A040', label='', pad=(0, 0, 0, 4))
    _hb(w, 'Row_CbChunks', 'Pnl_PageCombat', var=True, h='Fill', pad=(0, 0, 0, 6))
    _t(w, 'Txt_CbChunks', 'Row_CbChunks', FONTS[1], DIM, label='', fill=1.0, h='Left', v='Center')
    sized_button(w, 'Btn_CbChunkRefresh', 'Row_CbChunks', 'Txt_CbChunkRefresh', 'Refresh chunks', 146, 22, v='Center')
    _sz(w, 'Sz_CbPool', 'Pnl_PageCombat', None, CB_N * CB_ROW_H, h='Fill')
    _vb(w, 'Col_CbRows', 'Sz_CbPool', var=True, h='Fill')
    for i in range(1, CB_N + 1):
        r = 'Row_CbRow_%d' % i
        _hb(w, r, 'Col_CbRows', var=True, h='Fill', pad=(0, 3, 0, 3))
        _t(w, 'Txt_CbLbl_%d' % i, r, FONTS[0], TEXT, label='', pad=(0, 0, 8, 0), fill=1.0, h='Left', v='Center')
        _sz(w, 'Edt_CbVal_%d_Sz' % i, r, 80, 22, v='Center')
        _edit(w, 'Edt_CbVal_%d' % i, 'Edt_CbVal_%d_Sz' % i)
        slot(add(w, U.CheckBox, 'Chk_CbVal_%d' % i, r, True), v='Center')
        _t(w, 'Txt_CbUnit_%d' % i, r, FONTS[1], DIM, label='', pad=(6, 0, 0, 0), v='Center')
        _t(w, 'Txt_CbRange_%d' % i, r, FONTS[1], DIM, label='', pad=(10, 0, 8, 0), v='Center')
        sized_button(w, 'Btn_CbReset_%d' % i, r, 'Txt_CbReset_%d' % i, 'Reset', 62, 20, v='Center')


def main_build():
    w = new_wbp('WBP_FleetDevSettings')
    add(w, U.CanvasPanel, 'Root', '', var=False)
    dim = _btn(w, 'Btn_DvOutside', 'Root', '000000')
    dim.set_editor_property('widget_style', button_style(round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0)))
    anchor(dim, 0.0, 0.0, 1.0, 1.0)
    sc = add(w, U.ScaleBox, 'Sc_TextSize', 'Root', True)
    for p, v in (('stretch', U.Stretch.USER_SPECIFIED), ('user_specified_scale', 1.0)):
        try:
            sc.set_editor_property(p, v)
        except Exception as e:
            print('TEXTSIZE ScaleBox', p, 'FAILED', e)
    sc.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))
    sc.slot.set_editor_property('auto_size', True)
    box(w, 'Bx_Dv', 'Sc_TextSize', None, None, fill=False, pad=6)
    _sz(w, 'Sz_DvHdr', 'Bx_Dv_In', None, 22, pad=(0, 0, 0, 4), h='Fill')
    _bdr(w, 'Bdr_DvHdr', 'Sz_DvHdr', GOLD, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
    _hb(w, 'Row_DvHdr', 'Bdr_DvHdr', h='Fill', v='Center')
    _t(w, 'Txt_DvTitle', 'Row_DvHdr', FONTS[2], DARKTXT, label='Settings', fill=1.0, h='Fill', v='Center', pad=(6, 0, 0, 0))
    _sz(w, 'Sz_DvX', 'Row_DvHdr', 22, 18, pad=(0, 0, 2, 0), v='Center')
    icon_button(w, 'Btn_DvClose', 'Sz_DvX', None, None, 'Txt_DvClose', 'X', hex=DANGER, h='Fill', v='Fill')
    x = _find(w, 'Txt_DvClose'); f = x.get_editor_property('font'); f.set_editor_property('size', FONTS[0]); x.set_editor_property('font', f)
    x.set_editor_property('color_and_opacity', slate_color(lin('FFFFFF')))
    slot(x, pad=(0, 0, 0, 0), h='Center', v='Center')
    _sz(w, 'Sz_DvW', 'Bx_Dv_In', DV_W, None, h='Fill')
    _sz(w, 'Sz_DvSb', 'Sz_DvW', None, None, h='Fill')
    maxh(_find(w, 'Sz_DvSb'), DV_SB_H)
    add(w, U.ScrollBox, 'Sb_Dv', 'Sz_DvSb', True)
    _vb(w, 'Col_Dv', 'Sb_Dv', var=True, h='Fill')
    _hb(w, 'Row_StTextSize', 'Col_Dv', var=True, h='Fill', pad=(0, 2, 0, 2))
    _t(w, 'Txt_StTsLbl', 'Row_StTextSize', FONTS[0], TEXT, label='Text size', fill=1.0, v='Center', pad=(6, 0, 6, 0))
    sized_button(w, 'Btn_StTsMinus', 'Row_StTextSize', 'Txt_StTsMinus', '-', 26, 22, BUTTON, FONTS[0], v='Center')
    _t(w, 'Txt_StTsVal', 'Row_StTextSize', FONTS[0], TEXT, label='100%', v='Center', h='Center', pad=(8, 0, 8, 0))
    sized_button(w, 'Btn_StTsPlus', 'Row_StTextSize', 'Txt_StTsPlus', '+', 26, 22, BUTTON, FONTS[0], v='Center', pad=(0, 0, 6, 0))
    for row, chk, lbl, label in (('Row_StAutoLoad', 'Chk_SsAutoLoad', 'Txt_SsAutoLoadLbl', 'Auto start on load'),
                                 ('Row_StAutoRole', 'Chk_SsAutoRole', 'Txt_SsAutoRoleLbl', 'Auto start on role change'),
                                 ('Row_StTags', 'Chk_SsTags', 'Txt_SsTagsLbl', 'Write role/ore tags in ship names')):
        _hb(w, row, 'Col_Dv', var=True, h='Fill', pad=(0, 2, 0, 2))
        c = add(w, U.CheckBox, chk, row, True)
        slot(c, pad=(6, 0, 0, 0), v='Center')
        checked(c)
        _t(w, lbl, row, FONTS[0], TEXT, label=label, pad=(8, 0, 6, 0), fill=1.0, v='Center')
        if chk == 'Chk_SsTags':
            for n in (chk, lbl):
                _find(w, n).set_editor_property('tool_tip_text', U.Text(TAGS_TIP))
    # self-test block (S5b): plain rows like the ones above; Lua binds by name; confirm panel starts Collapsed
    _vb(w, 'Row_StSelfTest', 'Col_Dv', var=True, h='Fill', pad=(0, 4, 0, 4))
    _hb(w, 'Row_StSelfBtns', 'Row_StSelfTest', var=True, h='Fill')
    sized_button(w, 'Btn_StSelfTest', 'Row_StSelfBtns', 'Txt_StSelfTestLbl', 'Run self-test', 150, 22, BUTTON, FONTS[1], pad=(0, 0, 6, 0), v='Center')
    sized_button(w, 'Btn_StSelfStop', 'Row_StSelfBtns', 'Txt_StSelfStopLbl', 'Stop', 60, 22, DANGER, FONTS[1], txt_hex='FFFFFF', pad=(0, 0, 6, 0), v='Center')
    sized_button(w, 'Btn_StSelfRestore', 'Row_StSelfBtns', 'Txt_StSelfRestoreLbl', 'Restore now', 130, 22, BUTTON, FONTS[1], pad=(0, 0, 6, 0), v='Center')
    sized_button(w, 'Btn_StSelfResume', 'Row_StSelfBtns', 'Txt_StSelfResumeLbl', 'Resume self-test', 170, 22, BUTTON, FONTS[1], v='Center')
    _t(w, 'Txt_StSelfResume', 'Row_StSelfTest', FONTS[1], DIM, label='', pad=(0, 4, 0, 0), h='Left')
    _t(w, 'Txt_StSelfShip', 'Row_StSelfTest', FONTS[1], TEXT, label='', pad=(0, 4, 0, 0), h='Left')
    _t(w, 'Txt_StSelfProg', 'Row_StSelfTest', FONTS[1], DIM, label='', pad=(0, 2, 0, 0), h='Left')
    _t(w, 'Txt_StSelfSum', 'Row_StSelfTest', FONTS[1], TEXT, label='', pad=(0, 2, 0, 0), h='Left')
    _t(w, 'Txt_StSelfPath', 'Row_StSelfTest', FONTS[1], DIM, label='', pad=(0, 2, 0, 0), h='Left')
    for n in ('Txt_StSelfSum', 'Txt_StSelfPath'):
        _find(w, n).set_editor_property('auto_wrap_text', True)
    _vb(w, 'Pnl_StSelfConfirm', 'Row_StSelfTest', var=True, h='Fill', pad=(0, 6, 0, 0))
    _t(w, 'Txt_StSelfConfTitle', 'Pnl_StSelfConfirm', FONTS[2], GOLD, label='', pad=(0, 0, 0, 4), h='Left')
    _t(w, 'Txt_StSelfConfBody', 'Pnl_StSelfConfirm', FONTS[1], TEXT, label='', pad=(0, 0, 0, 6), h='Left')
    _find(w, 'Txt_StSelfConfBody').set_editor_property('auto_wrap_text', True)
    _hb(w, 'Row_StSelfConfBtns', 'Pnl_StSelfConfirm', var=True, h='Fill')
    sized_button(w, 'Btn_StSelfConfRun', 'Row_StSelfConfBtns', 'Txt_StSelfConfRunLbl', 'Run', 90, 22, GOLD, FONTS[1], txt_hex=DARKTXT, pad=(0, 0, 6, 0), v='Center')
    sized_button(w, 'Btn_StSelfConfCancel', 'Row_StSelfConfBtns', 'Txt_StSelfConfCancelLbl', 'Cancel', 90, 22, BUTTON, FONTS[1], v='Center')
    _collapse(_find(w, 'Pnl_StSelfConfirm'))
    # body teleport (dev, F9 twin): plain row like Resume; Lua (dev_win.lua) fills Txt_DvBodyTp
    _hb(w, 'Row_DvBodyTp', 'Col_Dv', var=True, h='Fill', pad=(0, 4, 0, 4))
    sized_button(w, 'Btn_DvBodyTp', 'Row_DvBodyTp', 'Txt_DvBodyTpLbl', 'Teleport body to camera (F9)', 280, 22, BUTTON, FONTS[1], pad=(0, 0, 6, 0), v='Center')
    _t(w, 'Txt_DvBodyTp', 'Row_DvBodyTp', FONTS[1], DIM, label='', pad=(0, 0, 0, 0), h='Left', v='Center')
    _vb(w, 'Pnl_PageCombat', 'Col_Dv', var=True, h='Fill')
    combat_page(w)
    save(w)
    chk = U.load_asset(uew.OUT + '/WBP_FleetDevSettings')

    def count(x):
        return 1 + sum(count(x.get_child_at(i)) for i in range(x.get_children_count())) if hasattr(x, 'get_children_count') else 1
    print('RB NODECOUNT WBP_FleetDevSettings', count(_find(chk, 'Root')))
    miss = [n for n, k in manifest() if not _find(chk, n)]
    print('DEVSET missing', len(miss), miss)


main_build()
