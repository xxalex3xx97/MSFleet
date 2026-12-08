"""Standalone Fleet window /Game/FleetUI/WBP_FleetWindow (replaces add_fleet_tab.py), composed ONLY from uicomp factories; widget names = fleet-ui-widget-spec.md + plan 2026-11-20-fleet-window-plan.md.
Builds: row WBPs WBP_FleetShipRow / WBP_FleetEscortRow / WBP_FleetTargetRow (Border > HBox, no Button wrapper), then WBP_FleetWindow:
Root CanvasPanel > Panel (transparent Border, anchors 0.18/0.12-0.82/0.88) > Col_Centre { TitleBar (game header: Txt_FlTitle, Btn_FlClose) ; flat dark body > Row_TabBar + PageSwitcher (Pnl_PageFleet / Pnl_PageRole / Pnl_PageEscort / Pnl_PageGeneral / Pnl_PageCombat / Pnl_PageGroups); tabs Fleet, Miners, Haulers, Attackers, Defenders, Cleaners, Escort, Docks, Combat (built collapsed) }; NO side panels,
plus collapsed modal Pnl_Modal. Every ancestor of Row_FlListScroll has fill 1. Finally imports add_role_pages (role cards + escort page).
Row WBPs (Ship/Escort/Target) rebuilt every run (new_wbp deletes the old asset), every other part skipped when its name exists. Never deletes widgets.
HEADER: Bdr_FlTitleCap > Row_FlCapBtns { Sz_FlCog > Btn_Cog (Cv_Cog = cog drawn from Border shapes, no texture, no Img_Cog) ; Sz_FlClose > Btn_FlClose }.
SECTOR SELECTOR Pnl_Sector (Collapsed, after Pnl_Modal, before Pnl_Settings; SEC_N=26 rows): Btn_SecOutside ; Bx_Sec > Bx_Sec_In { Sz_SecHdr(22) > Bdr_SecHdr > Row_SecHdr { Txt_SecTitle ; Sz_SecX > Btn_SecClose > Txt_SecClose } ; Sz_SecW(600) > Col_SecBody { Sz_SecSearch > Edt_SecSearch ; Row_SecColHead { Sz_SecHdSector(fill) > Txt_SecHdSector ; Sz_SecHdId(60) > Txt_SecHdId ; Sz_SecHdDist(80) > Txt_SecHdDist ; Sz_SecHdRisk(95) > Txt_SecHdRisk } ; Txt_SecEmpty ; Sz_SecList > Sb_SecScroll > Opt_Sec_i > Ov_Sec_i { Bdr_SecCur_i ; Col_SecRow_i { Row_SecCols_i { Sz_SecName_i(fill) > Txt_SecName_i ; Sz_SecId_i(60) > Txt_SecId_i ; Sz_SecDist_i(80) > Txt_SecDist_i ; Sz_SecRisk_i(95) > Txt_SecRisk_i } ; Row_SecOres_i { Txt_SecNone_i ; (Sz_SecOre_i_k > Img_SecOre_i_k (22 px) ; Txt_SecOre_i_k rock count) k=1..5 } ; Row_SecOres2_i { same k=6..9 } ; Txt_SecSt_i (stations, own line, left, dark grey, ellipsis) } } } }.
SETTINGS MODAL Pnl_Settings (LAST child of Root, Collapsed; Lua shows on Btn_Cog): Btn_StOutside (backdrop) ; Bx_St > Bx_St_In { Sz_StHdr(22) > Bdr_StHdr > Row_StHdr { Txt_StTitle 'Settings' ; Sz_StX(22x18) > Btn_StClose > Txt_StClose 'X' } ; Sz_StW(334) > Col_StList { Row_StTextSize + Row_StCombat } }. More settings = more Row_St<Key> rows in Col_StList (see comment in script).
MODAL (Pnl_Modal > Bx_Modal > Bx_Modal_In): Sz_ModalHdr(22) > Bdr_ModalHdr(gold) > Row_ModalHdr { Txt_ModalTitle (fill) ; Sz_ModalX(22x18) > Btn_ModalClose (DANGER, Txt_ModalClose 'X') } ; Sz_ModalW(334) > Col_ModalBody { Sz_ModalSearch(26) > Edt_ModalSearch ; Txt_ModalEmpty ; Sz_ModalList > Row_ModalScroll > Opt_Modal_1..90 }.
  Option row 36 px: Row_ModalOpt_i { Sz_ModalIcon_i (32x32, always) > Img_ModalIcon_i ; Txt_ModalC1_i (fill, ellipsis, 2 lines ok) }. REMOVED: old 52x18 'Close' button slot (Btn_ModalClose_Sz). Bx_Modal_HdrBdr/_HdrSz/_Line no longer exist.
FLEET ROW (WBP_FleetShipRow): cols Tog_FrSel, Img_FrHolo, Txt_FrName(fill), Bdr_FrChip, Row_FrDoing(fill), PB_FrHull, PB_FrCargo, Btn_FrDetails (90 cell, button right-aligned, header 'Action'), Btn_FrCog (30 cell, ship-settings cog, no header). REMOVED: Btn_FrRemove/Txt_FrRemove, Btn_FrGoto/Txt_FrGoto (+ _Cell/_Sz). Group header: Txt_FgArrow REMOVED -> Sz_FgArrowOpen > Img_FgArrowOpen (T_IconDown 14), Sz_FgArrowShut > Img_FgArrowShut (rotated -90, Collapsed by default), order Txt_FgName, Txt_FgSummary, arrows.
Run: UnrealEditor-Cmd <uproject> -ExecutePythonScript=<this file> -unattended -nullrhi (editor closed). Not run by the build."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uew; uew.OUT = '/Game/FleetUI'
from uicomp import *
from uicomp import _sel_btn, _edit, _setw, _find, _vb, _hb, _t, _sz, _img, _ship_img, _bdr, _btn, _collapse, _clear, tex_border, hazard_border, HDR_H, M_TAB, M_CAP, M_LINE

MODAL_N = 90  # must equal MN in fleet_win.lua
SEC_N = 26  # Sector Selector option rows Opt_Sec_1..SEC_N (must equal SN in fleet_win.lua)
CLASSES = ['All', 'Miner', 'Hauler', 'Fighter', 'Frigate', 'Capital']
# ship row columns (name, kind, fill[, extra[, px]]): used by WBP_FleetShipRow AND the column header (col_head)
FLEET_COLS = [  # Name + Doing stretch (fill) to the full window width, the rest fixed px; Details = right-aligned 'Action' column (c[6]=='right')
    ('Tog_FrSel', 'seltoggle', 0, None, 30), ('Img_FrHolo', 'img', 0, (44, 28), 44), ('Txt_FrName', 'namepill', 1.6, FONTS[0] + 1),
    ('Bdr_FrChip', 'rolechip', 0, (None, 'Txt_FrRole'), 70), ('Row_FrDoing', 'icontext', 1.4, ('Txt_FrState', 'Txt_FrDoing')),
    ('PB_FrHull', 'hull', 0, 'Txt_FrHullPct', 184), ('PB_FrCargo', 'cargo', 0, 'Txt_FrCargoPct', 140),
    ('Btn_FrLog', 'btn', 0, 'Txt_FrLog', 52, (44, 20), 'right'), ('Btn_FrDetails', 'btn', 0, 'Txt_FrDetails', 90, (52, 20), 'right'),
    ('Btn_FrCog', 'cog', 0, None, 30, (24, 20), 'right')]  # ship-settings cog, last column, no header label
FLEET_LABELS = {'Txt_FrName': 'Ship', 'Bdr_FrChip': 'Role', 'Row_FrDoing': 'Doing now', 'PB_FrHull': 'Hull', 'PB_FrCargo': 'Cargo', 'Btn_FrLog': 'Log', 'Btn_FrDetails': 'Action'}


def exists(n):
    return U.EditorAssetLibrary.does_asset_exist(uew.OUT + '/' + n)


def size(w, name, px):
    t = _find(w, name)
    f = t.get_editor_property('font')
    f.set_editor_property('size', px)
    t.set_editor_property('font', f)


def txt(main, name, parent, label, sz=FONTS[0], hex_=TEXT, var=False, **kw):
    return _t(main, name, parent, sz, hex_, var=var, label=label, **kw)


def _ell(t):
    """single-line ellipsis text (no wrap)"""
    t.set_editor_property('auto_wrap_text', False)
    try:
        t.set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)
    except Exception:
        pass
    return t


DET_TILE = 46  # cargo tile px incl. 2 px gap (right/bottom): 8 cols = 368 px


def anchor(w, x0, y0, x1, y1):
    """CanvasPanel child: anchors (x0,y0)-(x1,y1), zero offsets"""
    w.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(x0, y0), maximum=U.Vector2D(x1, y1)),
                                                           alignment=U.Vector2D(0, 0)))


# ---- 1. row WBPs FIRST
# WBP_FleetShipRow is rebuilt EVERY run (new_wbp deletes the old asset); everything else stays idempotent
if True:
    w = list_row_wbp('WBP_FleetShipRow', 'Fr_Root', 'Row_FrRow', FLEET_COLS,
                     group=dict(name='Fg_Root', hdr='Btn_FgHdr', arrow='Img_FgArrow', name_txt='Txt_FgName', summary='Txt_FgSummary', icon_arrow=True, lead_chk='Chk_FgSelect'), frame='Fr_RowFrame', hit='Btn_FrRowHit')  # role-group header checkbox at the LEFT, ship-row tick column (Lua polls it: no click event)
    _collapse(_t(w, 'Txt_FgSelLbl', 'Fg_Root', FONTS[1], DIM, label=''))  # kept (Lua name list), unused, no 'select all' text
    _t(w, 'Txt_FrNoCargo', 'PB_FrCargo_CellIn', FONTS[1], DIM, label='no cargo', v='Center'); _collapse(_find(w, 'Txt_FrNoCargo'))
    _t(w, 'Txt_FrLostHint', 'Fr_Root', FONTS[1], DIM); _collapse(_find(w, 'Txt_FrLostHint'))
    # clicks must reach Btn_FrRowHit: every non-interactive row widget is SelfHitTestInvisible (checkbox rim, Btn_FrGoto/Remove/Details stay Visible)
    for c in FLEET_COLS:
        if c[1] in ('btn', 'seltoggle', 'rolechip', 'cog'):
            continue
        for suf in ('', '_Cell', '_CellIn', '_Sz', '_Row'):
            x = _find(w, c[0] + suf)
            if x:
                x.set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    for c in FLEET_COLS:
        if c[1] in ('btn', 'seltoggle', 'cog'):
            for suf in ('_Cell', '_CellIn', '_Sz', '_Box', '_Rim'):
                x = _find(w, c[0] + suf)
                if x:
                    x.set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    for n in ('Row_FrNameCell', 'Sz_FlPill1', 'Bdr_FlPill1', 'Txt_FlPill1', 'Sz_FlPill2', 'Bdr_FlPill2', 'Txt_FlPill2'):
        _find(w, n).set_editor_property('visibility', U.SlateVisibility.COLLAPSED if n.startswith('Sz_') else U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)  # pills start Collapsed; Lua shows them
    _find(w, 'Bdr_FrSelOff').set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    for n in ('Row_FrRow', 'Ov_Fr_RowFrame', 'Txt_FrState', 'Txt_FrDoing', 'Txt_FrRole', 'Txt_FrHullPct', 'Txt_FrCargoPct', 'Txt_FrHullPct_Sz', 'Txt_FrCargoPct_Sz', 'Txt_FrNoCargo', 'Txt_FrName', 'PB_FrHull', 'PB_FrCargo', 'Img_FrHolo', 'Bdr_FrChip', 'Row_FrDoing'):
        x = _find(w, n)
        if x:
            x.set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    _hit = _find(w, 'Btn_FrRowHit')  # inert: Tog_FrSel / Btn_FrRole are the clickables; kept so the name stays valid
    _hit.set_editor_property('widget_style', button_style(round_brush(lin('FFFFFF', 0.0), 3.0), round_brush(lin('FFFFFF', 0.0), 3.0), round_brush(lin('FFFFFF', 0.0), 3.0)))
    _hit.set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    print('RB FrCog vis', _find(w, 'Btn_FrCog').get_editor_property('visibility'))  # readback: must be Visible (cog click-through regression)
    print('RB FrDetails vis', _find(w, 'Btn_FrDetails').get_editor_property('visibility'))
    save(w)
if True:  # rebuilt every run
    list_row_wbp('WBP_FleetEscortRow', 'Fe_Root', 'Row_FeRow', [
        ('Img_FeHolo', 'img', 0, (36, 24), 40), ('Txt_FeName', 'text', 1.1, FONTS[0] + 1, None, None, None, 60), ('Bdr_FeChip', 'chip', 0, (None, 'Txt_FeRole'), 76),
        ('Row_FeDoing', 'icontext', 1.7, ('Txt_FeState', 'Txt_FeDoing'), None, None, None, 80), ('PB_FeHull', 'hull', 0, 'Txt_FeHullPct', 140),
        ('Txt_FeDist', 'text', 0, None, 60), ('Btn_FeLog', 'btn', 0, 'Txt_FeLog', 46, (40, 20)), ('Btn_FeAction', 'btn', 0, 'Txt_FeAction', 90, (84, 20)), ('Btn_FeCog', 'cog', 0, None, 30, (24, 20), 'right')],  # fixed px = 482 (= LU.LISTS.esc in listutil.lua; tests/test_fleet_columns.py compares)
        root_kind='border', root_pad=(0, 0, 8, 0))  # right margin 8: '- Remove' no longer touches the scroll edge
if True:  # rebuilt every run: miners tab row (620 px fixed cells + fills; header = add_role_pages MN_HEAD)
    list_row_wbp('WBP_FleetMinerRow', 'Fm_Root', 'Row_FmRow', [
        ('Img_FmHolo', 'img', 0, (44, 28), 44), ('Txt_FmName', 'text', 1.0, FONTS[0] + 1), ('Btn_FmOre', 'btn', 0, 'Txt_FmOre', 72, (68, 20)),
        ('Row_FmDoing', 'icontext', 1.2, ('Txt_FmState', 'Txt_FmDoing')), ('PB_FmCargo', 'hull', 0, 'Txt_FmCargoPct', 80), ('Txt_FmFuel', 'text', 0, None, 80),
        ('PB_FmHull', 'hull', 0, 'Txt_FmHullPct', 84), ('Txt_FmDist', 'text', 0, None, 56), ('Btn_FmLog', 'btn', 0, 'Txt_FmLog', 48, (42, 20)), ('Btn_FmRestart', 'btn', 0, 'Txt_FmRestart', 80, (74, 20)),
        ('Btn_FmDocks', 'btn', 0, 'Txt_FmDocks', 56, (50, 20)),
        ('Btn_FmAction', 'btn', 0, 'Txt_FmAction', 80, (74, 20)), ('Btn_FmCog', 'cog', 0, None, 30, (24, 20), 'right')],
        root_kind='border', root_pad=(0, 0, 8, 0))
if True:  # rebuilt every run: escort group list row (30 high): Bdr_EgRoot > Row_EgRow { Btn_EgPick (fill) > Txt_EgName ; Btn_EgDel 24x22 > Txt_EgDel 'X' }
    w = new_wbp('WBP_FleetEscGroupRow')
    _bdr(w, 'Bdr_EgRoot', '', INSET, (0, 1, 0, 1), var=True)
    _hb(w, 'Row_EgRow', 'Bdr_EgRoot', var=True, h='Fill', v='Fill')
    _btn(w, 'Btn_EgPick', 'Row_EgRow', BUTTON, fill=1.0, h='Fill', v='Fill', pad=(0, 0, 4, 0))
    _ell(_t(w, 'Txt_EgName', 'Btn_EgPick', FONTS[0], TEXT, pad=(8, 6, 8, 6), h='Left', v='Center'))
    _sz(w, 'Sz_EgDel', 'Row_EgRow', 24, 22, v='Center')
    _btn(w, 'Btn_EgDel', 'Sz_EgDel', DANGER, h='Fill', v='Fill')
    _t(w, 'Txt_EgDel', 'Btn_EgDel', FONTS[0], 'FFFFFF', label='X', h='Center', v='Center')
    save(w)
if not exists('WBP_FleetCargoRow'):
    list_row_wbp('WBP_FleetCargoRow', 'Fc_Root', 'Row_FcRow', [('Img_FcIcon', 'img', 0, (24, 24), 24), ('Txt_FcName', 'text', 1.0), ('Txt_FcAmt', 'text', 0, None, 80)], root_kind='border')
if True:  # rebuilt every run
    list_row_wbp('WBP_FleetTargetRow', 'Ft_Root', 'Row_FtRow', [
        ('Img_FtHolo', 'img', 0, (44, 28), 44), ('Txt_FtName', 'text', 1.0), ('Btn_FtPick', 'btn', 0, 'Txt_FtPick', 70, (62, 20))], root_kind='border')

WIN_W, WIN_H = 1400, 750   # FIXED window px at 1920x1080 for ALL tabs (= LU.DESIGN_W/DESIGN_H in listutil.lua; test_fleet_window compares)
main = new_wbp('WBP_FleetWindow')  # rebuilt from scratch every run (new_wbp deletes the old asset): layout changes apply; add_role_pages re-adds its parts

# ---- 2. shell: Root > Panel (transparent) > Col_Centre { TitleBar (Header_L tab + Header_Bar + Header_R cap with X) ; Bdr_CentreBody (flat dark) > Col_CentreIn { Row_TabBar ; PageSwitcher } }. ONE window, no side panels.
if not _find(main, 'Root'):
    add(main, U.CanvasPanel, 'Root', '', var=False)
if not _find(main, 'Panel'):
    # Panel = the widest the window may get (0.05-0.95 of the screen); Box_WinW (SizeBox, centred) is the REAL window width: Lua sets SetMinDesiredWidth/SetMaxDesiredWidth on it from the configured
    # resolution (fleet_ui.lua M.applyWinWidth; same setters as Sz_ModalList height). Default here = 0.64 x 1920 = 1228 px (old look at 1920) when Lua sets nothing.
    anchor(_clear(_bdr(main, 'Panel', 'Root', '000000', (0, 0, 0, 0), var=True)), 0.02, 0.02, 0.98, 0.98)
    _sz(main, 'Box_WinW', 'Panel', None, None, h='Center', v='Center')
    _bw = _find(main, 'Box_WinW')
    _bw.set_editor_property('clipping', U.WidgetClipping.CLIP_TO_BOUNDS)   # nothing draws outside the fixed window
    for _q, _qv in (('min_desired_width', WIN_W), ('max_desired_width', WIN_W), ('min_desired_height', WIN_H), ('max_desired_height', WIN_H)):
        _bw.set_editor_property(_q, float(_qv))
        for _fl in ('b_override_' + _q, 'override_' + _q):
            try:
                _bw.set_editor_property(_fl, True)
                break
            except Exception:
                pass
    # Sc_TextSize: ScaleBox between Box_WinW and Ov_Win = the "Text size" setting. Stretch UserSpecified, scale 1.0 here; Lua sets SetUserSpecifiedScale(S) (S = 0.8..1.5). All Fleet text scales together; the window box keeps its width.
    _sc = add(main, U.ScaleBox, 'Sc_TextSize', 'Box_WinW', True)
    for _p, _v in (('stretch', U.Stretch.USER_SPECIFIED), ('user_specified_scale', 1.0)):
        try:
            _sc.set_editor_property(_p, _v)
        except Exception as _e:
            print('TEXTSIZE ScaleBox', _p, 'FAILED', _e)
    slot(_sc, h='Fill', v='Fill')
    # Sz_WinVirt: fixed W x H box INSIDE the ScaleBox (Lua sets W/S x H/S) -> scaled content is exactly the fixed window, any tab, any text size; page content scrolls/clips inside
    _sz(main, 'Sz_WinVirt', 'Sc_TextSize', WIN_W, WIN_H, h='Fill', v='Fill')
    add(main, U.Overlay, 'Ov_Win', 'Sz_WinVirt', False)
    _vb(main, 'Col_Centre', 'Ov_Win', var=True, h='Fill', v='Fill')
    _clear(_bdr(main, 'TitleBar', 'Col_Centre', '000000', (0, 0, 0, 0), var=True, h='Fill'))
    _hb(main, 'Row_Title', 'TitleBar')
    _sz(main, 'Sz_FlTitleTab', 'Row_Title', None, HDR_H, v='Fill')
    tex_border(main, 'Bdr_FlTitleTab', 'Sz_FlTitleTab', 'Header_L', M_TAB, (22, 0, 22, 0), h='Fill', v='Fill')
    txt(main, 'Txt_FlTitle', 'Bdr_FlTitleTab', 'Fleet', FONTS[2], TEXT, var=True, v='Center')
    tex_border(main, 'Bdr_FlTitleLine', 'Row_Title', 'Header_Bar', M_LINE, fill=1.0, h='Fill', v='Fill')
    tex_border(main, 'Bdr_FlTitleCap', 'Row_Title', 'Header_R', M_CAP, (14, 2, 8, 4), h='Fill', v='Fill')
    _hb(main, 'Row_FlCapBtns', 'Bdr_FlTitleCap', h='Fill', v='Fill')  # cog + X side by side (cog immediately left of X)
    _sz(main, 'Sz_FlCog', 'Row_FlCapBtns', 24, None, pad=(0, 0, 4, 0), v='Fill')
    gb = _btn(main, 'Btn_Cog', 'Sz_FlCog', BUTTON, h='Fill', v='Fill')
    gb.set_editor_property('widget_style', button_style(round_brush(lin('FFFFFF', 0.0), 2.0), round_brush(lin('FFFFFF', 0.25), 2.0), round_brush(lin('000000', 0.25), 2.0)))
    _sz(main, 'Sz_FlCogArt', 'Btn_Cog', 16, 16, h='Center', v='Center')  # cog drawn from shapes (no gear texture exists): 4 bars through the centre = 8 teeth, dark ring body, gold hole
    add(main, U.CanvasPanel, 'Cv_Cog', 'Sz_FlCogArt', False)
    for n_, wd_, ht_, ang_, hx_, r_ in (('Cog_B0', 15, 3, 0, DARKTXT, 0), ('Cog_B1', 15, 3, 45, DARKTXT, 0), ('Cog_B2', 15, 3, 90, DARKTXT, 0), ('Cog_B3', 15, 3, 135, DARKTXT, 0),
                                        ('Cog_Body', 11, 11, 0, DARKTXT, 5.5), ('Cog_Hole', 5, 5, 0, GOLD, 2.5)):
        cg = _bdr(main, n_, 'Cv_Cog', hx_, (0, 0, 0, 0))
        if r_:
            cg.set_editor_property('background', round_brush(lin(hx_), r_))
            cg.set_editor_property('brush_color', lin('FFFFFF'))
        cg.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, wd_, ht_), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))
        if ang_:
            cg.set_editor_property('render_transform', U.WidgetTransform(translation=U.Vector2D(0, 0), scale=U.Vector2D(1, 1), shear=U.Vector2D(0, 0), angle=float(ang_)))
    for n_ in ('Sz_FlCogArt', 'Cv_Cog', 'Cog_B0', 'Cog_B1', 'Cog_B2', 'Cog_B3', 'Cog_Body', 'Cog_Hole'):
        _find(main, n_).set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    _sz(main, 'Sz_FlClose', 'Row_FlCapBtns', 24, None, v='Fill')
    cb = _btn(main, 'Btn_FlClose', 'Sz_FlClose', BUTTON, h='Fill', v='Fill')
    cb.set_editor_property('widget_style', button_style(round_brush(lin('FFFFFF', 0.0), 2.0), round_brush(lin('FFFFFF', 0.25), 2.0), round_brush(lin('000000', 0.25), 2.0)))
    txt(main, 'Txt_FlClose', 'Btn_FlClose', 'X', FONTS[2], DARKTXT, var=True, h='Center', v='Center')
    _bdr(main, 'Bdr_CentreBody', 'Col_Centre', '262626', (6, 6, 6, 6), fill=1.0, h='Fill', v='Fill')
    _vb(main, 'Col_CentreIn', 'Bdr_CentreBody', h='Fill', v='Fill')
    _hb(main, 'Row_TabBar', 'Col_CentreIn', var=True, h='Fill', pad=(0, 0, 0, 6))
    for i, (bn, tn, lb) in enumerate((('Btn_TabFleet', 'Txt_TabFleet', 'Fleet'), ('Btn_TabRole', 'Txt_TabRole', 'Miners'), ('Btn_TabHaul', 'Txt_TabHaul', 'Haulers'), ('Btn_TabAttack', 'Txt_TabAttack', 'Attackers'), ('Btn_TabDefend', 'Txt_TabDefend', 'Defenders'), ('Btn_TabClean', 'Txt_TabClean', 'Cleaners'), ('Btn_TabEscort', 'Txt_TabEscort', 'Escort'), ('Btn_TabGeneral', 'Txt_TabGeneral', 'Docks'), ('Btn_TabCombat', 'Txt_TabCombat', 'Combat'))):
        if 0 < i < 8:  # no spacer before Combat (built collapsed)
            _sz(main, 'Sp_Tab%d' % i, 'Row_TabBar', 8, None)
        tab(main, bn, tn, lb, parent='Row_TabBar', clone=None, hex=GOLD if i == 0 else BUTTON, txt_hex=DARKTXT if i == 0 else TEXT)
        slot(_find(main, bn), pad=(0, 0, 0, 0), fill=1.0, h='Fill', v='Fill')
    _find(main, 'Btn_TabCombat').set_editor_property('visibility', U.SlateVisibility.COLLAPSED)  # Combat moved to the Cog (Btn_Cog -> TAB_CMB)
    sw = add(main, U.WidgetSwitcher, 'PageSwitcher', 'Col_CentreIn', True)
    slot(sw, fill=1.0, h='Fill', v='Fill')
    page(main, 'Pnl_PageFleet'); page(main, 'Pnl_PageRole'); page(main, 'Pnl_PageEscort'); page(main, 'Pnl_PageGeneral'); page(main, 'Pnl_PageCombat'); page(main, 'Pnl_PageGroups')  # Combat page content: add_role_pages.combat_page; role + escort + general content: add_role_pages.py; groups (Attack/Defend/Clean/Haul) = add_role_pages.group_page
    # loader overlay: 2nd child of Ov_Win (drawn over Col_Centre, below every modal), covers the window body only (top pad = title bar, so the close X stays reachable; follows Box_WinW width); Visible Border = swallows clicks. Lua collapses it after the first Fleet paint
    ld = _bdr(main, 'Pnl_FlLoading', 'Ov_Win', '000000', (0, 0, 0, 0), var=True)
    ld.set_editor_property('brush_color', lin('000000', 0.72))
    slot(ld, pad=(0, HDR_H, 0, 0), h='Fill', v='Fill')
    txt(main, 'Txt_FlLoading', 'Pnl_FlLoading', 'Loading Fleet...', FONTS[2], TEXT, var=True, h='Center', v='Center')

# ---- 6. Fleet page (every ancestor of Row_FlListScroll has fill 1: Panel > Body > Row_Cols > Col_Centre > PageSwitcher > Pnl_PageFleet > Bx_FlMain > _Col > _Body > _In)
if not _find(main, 'Bx_FlMain'):
    box(main, 'Bx_FlMain', 'Pnl_PageFleet', 'Fleet Control - 0 selected', 'Txt_FlMainTitle', fill=True)
    slot(_find(main, 'Bx_FlMain'), fill=1.0, h='Fill', v='Fill')
    P = 'Bx_FlMain_In'
    _hb(main, 'Row_FlStrip', P, var=True, h='Fill', pad=(0, 0, 0, 4))
    class_strip(main, 'FlCls', 'Row_FlStrip', CLASSES)
    _sz(main, 'Sp_FlStrip', 'Row_FlStrip', None, None, fill=1.0)
    field(main, 'FlGroup', 'Row_FlStrip', 'Group', 'select', row='Row_FlGroup', lbl='Txt_FlGroupLbl', ctl='Sel_FlGroup', txt='Txt_SelFlGroup', sel_px=140)
    slot(_find(main, 'Row_FlGroup'), v='Center')
    icon_button(main, 'Btn_FlFleetsWin', 'Row_FlStrip', None, None, 'Txt_FlFleetsWin', 'Fleets window', 12, '333333', h_px=24, pad=(6, 0, 0, 0), v='Center')
    _find(main, 'Txt_SelFlGroup').set_editor_property('text', U.Text('All ships'))
    # game-fleet chips (Lua fills + paints: inactive 333333 teal text, active gold fill dark text) and the active-fleet bar
    _sz(main, 'Sz_FlChips', P, None, 24, h='Fill', pad=(0, 0, 0, 4))
    _hb(main, 'Row_FlChips', 'Sz_FlChips', var=True, h='Fill', v='Fill')
    for bn_, tn_, lb_ in [('All', 'All', 'All ships'), ('None', 'None', 'No fleet')] + [('_%d' % k_, '_%d' % k_, '') for k_ in range(1, 11)] + [('More', 'More', '+k')]:
        _btn(main, 'Btn_FlChip' + bn_, 'Row_FlChips', 'FFFFFF', pad=(0, 0, 4, 0), v='Fill')
        _t(main, 'Txt_FlChip' + tn_, 'Btn_FlChip' + bn_, FONTS[1], '9FD8E8', label=lb_, pad=(8, 2, 8, 2), h='Center', v='Center')
    _collapse(_find(main, 'Sz_FlChips'))
    _sz(main, 'Sz_FlBar', P, None, 26, h='Fill', pad=(0, 0, 0, 2))
    _bdr(main, 'Bdr_FlBar', 'Sz_FlBar', INSET, (6, 1, 6, 1), var=True, h='Fill', v='Fill')
    _hb(main, 'Row_FlBar', 'Bdr_FlBar', var=True, h='Fill', v='Center')
    _t(main, 'Txt_FlBarTitle', 'Row_FlBar', FONTS[0], TEXT, label='', fill=1.0, h='Fill', v='Center')
    _sz(main, 'Sz_FlBarName', 'Row_FlBar', 180, 24, pad=(0, 0, 4, 0), v='Center')
    _edit(main, 'Edt_FlBarName', 'Sz_FlBarName')
    _collapse(_find(main, 'Sz_FlBarName'))
    _btn(main, 'Btn_FlBarOk', 'Row_FlBar', GOLD, pad=(0, 0, 4, 0), v='Center')  # no SizeBox: Lua toggles the button itself (~40x24 from the label padding)
    _t(main, 'Txt_FlBarOk', 'Btn_FlBarOk', FONTS[1], DARKTXT, label='OK', pad=(12, 4, 12, 4), h='Center', v='Center')
    _collapse(_find(main, 'Btn_FlBarOk'))
    sized_button(main, 'Btn_FlBarDelete', 'Row_FlBar', 'Txt_FlBarDelete', 'Delete', 70, 24, DANGER, FONTS[1], pad=(0, 0, 4, 0), v='Center')
    sized_button(main, 'Btn_FlBarAdd', 'Row_FlBar', 'Txt_FlBarAdd', 'Add selected ships', 182, 24, BUTTON, FONTS[1], pad=(0, 0, 4, 0), v='Center')
    sized_button(main, 'Btn_FlBarRemove', 'Row_FlBar', 'Txt_FlBarRemove', 'Remove selected from fleet', 256, 24, BUTTON, FONTS[1], v='Center')
    _collapse(_find(main, 'Sz_FlBar'))
    _collapse(txt(main, 'Txt_FlBarNote', P, "Manage fleets in the game's fleet menu.", FONTS[1], DIM, var=True, pad=(0, 0, 0, 4)))
    col_head(main, P, FLEET_COLS, FLEET_LABELS, row='Row_FlColHead')
    sb = add(main, U.ScrollBox, 'Row_FlListScroll', P, True)
    slot(sb, fill=1.0, h='Fill', v='Fill')
    try:
        sb.set_editor_property('consume_mouse_wheel', U.ConsumeMouseWheel.NEVER)
    except Exception as e:
        print('SCROLL consume_mouse_wheel fail', e)
    try:
        sb.set_editor_property('scroll_bar_visibility', U.SlateVisibility.COLLAPSED)
    except Exception as e:
        print('SCROLL scroll_bar_visibility fail', e)
    dyn_list(main, 'Dyn_FlList', 'Row_FlListScroll', 'WBP_FleetShipRow', spacing=2.0)
    _collapse(_vb(main, 'Pnl_FlEmpty', P, var=True, h='Fill'))
    box(main, 'Bx_FlEmpty', 'Pnl_FlEmpty', 'Empty fleet', 'Txt_FlEmptyHdr')
    _sz(main, 'Sz_FlEmptyHolo', 'Bx_FlEmpty_In', 90, 60, h='Center')
    _ship_img(main, 'Img_FlEmptyHolo', 'Sz_FlEmptyHolo', 60)
    txt(main, 'Txt_FlEmptyTitle', 'Bx_FlEmpty_In', 'No ships yet', FONTS[2], var=True, h='Center')
    t = txt(main, 'Txt_FlEmptyHint', 'Bx_FlEmpty_In', 'Build a ship at a station and it appears here.', FONTS[1], DIM, var=True)
    t.set_editor_property('auto_wrap_text', True)
    selection_bar(main, 'Bdr_FlSelBar', 'Row_FlSelBar', P, 'Txt_FlSelCount', None, '', None, None,
                  [('Btn_FlSelAll', 'Txt_FlSelAll', 'Select all', False), ('Btn_FlUnselAll', 'Txt_FlUnselAll', 'Unselect all', False)])
    slot(_find(main, 'Bdr_FlSelBar'), pad=(0, 4, 0, 0), h='Fill')
    sized_button(main, 'Btn_FlPgPrev', 'Row_FlSelBar', 'Txt_FlPgPrev', '<', 28, 22, BUTTON, FONTS[0], pad=(8, 0, 4, 0), v='Center')
    _sz(main, 'Sz_FlPgInfo', 'Row_FlSelBar', 130, None, pad=(0, 0, 4, 0), v='Center')
    _pi = _t(main, 'Txt_FlPgInfo', 'Sz_FlPgInfo', FONTS[0], TEXT, label='', h='Center', v='Center')
    _pi.set_editor_property('justification', U.TextJustify.CENTER)
    sized_button(main, 'Btn_FlPgNext', 'Row_FlSelBar', 'Txt_FlPgNext', '>', 28, 22, BUTTON, FONTS[0], v='Center')
    slot(_find(main, 'Txt_FlSelCount'), pad=(0, 0, 8, 0), fill=1.0, h='Fill', v='Center')
    action_bar(main, 'Bdr_FlActionBar', 'Row_FlActionBar', 'Col_CentreIn')  # ONE shared footer below PageSwitcher (all tabs); items added below (e-stop first)
    R = 'Row_FlActionBar'
    # E-stop (left end): Sz_FlEstop 150x32 > hazard frame Row_FlEstopFrame > yellow rim > red button (same shape as the Rl/Es footers)
    estop(main, 'Fl', R, pad=(0, 0, 12, 0))
    for i, it in enumerate([
            ('Btn_FlRecall', 'Txt_FlRecall', 'Recall to me', 'T_IconPin', 'Img_FlRecall'),
            ('Btn_FlStart', 'Txt_FlStart', 'Start', None, None), ('Btn_FlHold2', 'Txt_FlHold2', 'Stop', 'T_IconPause', 'Img_FlHold2'),
            ('Btn_FlDockBtn', 'Txt_FlDockBtn', 'Dock', 'T_IconStDocking', 'Img_FlDockBtn'), ('Btn_FlUndock', 'Txt_FlUndock', 'Undock', None, None),
            ('Btn_FlRefuel', 'Txt_FlRefuel', 'Refuel', None, None), ('Btn_FlUnload', 'Txt_FlUnload', 'Unload', None, None),
            ('Btn_FlPark', 'Txt_FlPark', 'Park', None, None), ('Btn_FlWarpSector', 'Txt_FlWarpSector', 'Warp to sector', None, None),
            ('Btn_FlSend', 'Txt_FlSend', 'Send ship', 'T_IconUp', 'Img_FlSend'), None]):
        if it is None:
            _sz(main, '%s_Sp%d' % (R, i), R, None, None, fill=1.0)
            continue
        if it[0] == 'Btn_FlRecall':  # 1 px #555 divider before the commands
            dn = 'Sz_FlDiv1'
            _sz(main, dn, R, 1, 24, pad=(0, 0, 8, 0), v='Center')
            _bdr(main, dn + '_Ln', dn, '555555', (0, 0, 0, 0), h='Fill', v='Fill')
        icon_button(main, it[0], R, it[3], it[4] if it[3] else None, it[1], it[2], 12, '333333', h_px=32, pad=(0, 0, 6, 0), v='Center')
        fit(main, it[0], 0.5 + 0.1 * len(it[2]))  # crowded bar: Fill slots share the width, labels ellipsise, no overlap with the Warp box
        if it[0] == 'Btn_FlWarpSector':  # WARP / Abort appear only once a sector is picked (Lua toggles the buttons themselves, no SizeBox)
            icon_button(main, 'Btn_FlWarpGo', R, None, None, 'Txt_FlWarpGo', 'WARP', 12, GOLD, pad=(0, 0, 6, 0), v='Center'); fit(main, 'Btn_FlWarpGo', 0.8)
            icon_button(main, 'Btn_FlWarpAbort', R, None, None, 'Txt_FlWarpAbort', 'Abort', 12, DANGER, pad=(0, 0, 6, 0), v='Center'); fit(main, 'Btn_FlWarpAbort', 0.8)
            _collapse(_find(main, 'Btn_FlWarpGo')); _collapse(_find(main, 'Btn_FlWarpAbort'))

# ---- 7. modal (collapsed; Lua pools Opt_Modal_1..MODAL_N): full-canvas dim button + centred box
if not _find(main, 'Pnl_Modal'):
    m = add(main, U.CanvasPanel, 'Pnl_Modal', 'Root', True)
    anchor(m, 0.0, 0.0, 1.0, 1.0)
    dim = _btn(main, 'Btn_ModalOutside', 'Pnl_Modal', '000000')
    dim.set_editor_property('widget_style', button_style(round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0)))
    anchor(dim, 0.0, 0.0, 1.0, 1.0)
    box(main, 'Bx_Modal', 'Pnl_Modal', None, None, fill=False, pad=6)  # no standard header: custom bar below
    _bm = _find(main, 'Bx_Modal')  # content-sized, centred in the Fleet window
    _bm.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)),
                                                             alignment=U.Vector2D(0.5, 0.5)))
    _bm.slot.set_editor_property('auto_size', True)
    _sz(main, 'Sz_ModalHdr', 'Bx_Modal_In', None, 22, pad=(0, 0, 0, 4), h='Fill')  # gold bar 22 px: title (fill) + X close
    _bdr(main, 'Bdr_ModalHdr', 'Sz_ModalHdr', GOLD, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
    _hb(main, 'Row_ModalHdr', 'Bdr_ModalHdr', h='Fill', v='Center')
    _t(main, 'Txt_ModalTitle', 'Row_ModalHdr', FONTS[2], DARKTXT, label='Select', fill=1.0, h='Fill', v='Center', pad=(6, 0, 0, 0))
    _sz(main, 'Sz_ModalX', 'Row_ModalHdr', 22, 18, pad=(0, 0, 2, 0), v='Center')
    icon_button(main, 'Btn_ModalClose', 'Sz_ModalX', None, None, 'Txt_ModalClose', 'X', hex=DANGER, h='Fill', v='Fill')
    size(main, 'Txt_ModalClose', FONTS[0])
    _find(main, 'Txt_ModalClose').set_editor_property('color_and_opacity', slate_color(lin('FFFFFF')))
    slot(_find(main, 'Txt_ModalClose'), pad=(0, 0, 0, 0), h='Center', v='Center')
    _sz(main, 'Sz_ModalW', 'Bx_Modal_In', 334, None, h='Fill')
    _vb(main, 'Col_ModalBody', 'Sz_ModalW', h='Fill', v='Fill')
    _sz(main, 'Sz_ModalSearch', 'Col_ModalBody', None, 26, pad=(0, 0, 0, 4), h='Fill')  # search box on EVERY modal (Lua filters + clears on open)
    _se = _edit(main, 'Edt_ModalSearch', 'Sz_ModalSearch')
    try:
        _se.set_editor_property('hint_text', U.Text('Search...'))
    except Exception as e:
        print('HINT FAILED', e)
    _collapse(txt(main, 'Txt_ModalEmpty', 'Col_ModalBody', '', FONTS[0], DIM, var=True, pad=(4, 6, 4, 6)))
    _find(main, 'Txt_ModalEmpty').set_editor_property('auto_wrap_text', True)
    _sz(main, 'Sz_ModalList', 'Col_ModalBody', None, None, h='Fill')
    sb = add(main, U.ScrollBox, 'Row_ModalScroll', 'Sz_ModalList', True)
    slot(sb, h='Fill', v='Fill')
    _SHT = U.SlateVisibility.SELF_HIT_TEST_INVISIBLE
    for i in range(1, MODAL_N + 1):  # option row 36 px: Button(#111, hover #202020) > Overlay { Bdr_ModalCur_i gold 25% ; Sz_ModalBar_i 3px > Bdr_ModalBar_i gold ; Row_ModalOpt_i { Sz_ModalIcon_i 32x32 > Img ; text (fill, ellipsis) } }. Lua shows Cur + Bar (vis 4) on the current option
        _btn(main, 'Opt_Modal_%d' % i, 'Row_ModalScroll', '111111', h='Fill', pad=(0, 0, 0, 2))
        _find(main, 'Opt_Modal_%d' % i).set_editor_property('widget_style', button_style(round_brush(lin('111111'), 0.0), round_brush(lin('202020'), 0.0), round_brush(lin('2A2A2A'), 0.0)))
        add(main, U.Overlay, 'Ov_ModalOpt_%d' % i, 'Opt_Modal_%d' % i, False)
        cur = _bdr(main, 'Bdr_ModalCur_%d' % i, 'Ov_ModalOpt_%d' % i, 'F2B01E', (0, 0, 0, 0), var=True, h='Fill', v='Fill')
        cur.set_editor_property('brush_color', lin('F2B01E', 0.25))
        _sz(main, 'Sz_ModalBar_%d' % i, 'Ov_ModalOpt_%d' % i, 3, None, h='Left', v='Fill')
        _bdr(main, 'Bdr_ModalBar_%d' % i, 'Sz_ModalBar_%d' % i, 'F2B01E', (0, 0, 0, 0), var=True, h='Fill', v='Fill')
        _hb(main, 'Row_ModalOpt_%d' % i, 'Ov_ModalOpt_%d' % i, h='Fill', v='Center')
        _sz(main, 'Sz_ModalIcon_%d' % i, 'Row_ModalOpt_%d' % i, 32, 32, pad=(8, 2, 0, 2), v='Center')  # ALWAYS 32x32 (never collapsed): row = 36 px
        _ship_img(main, 'Img_ModalIcon_%d' % i, 'Sz_ModalIcon_%d' % i, 32)
        _mt = _t(main, 'Txt_ModalC1_%d' % i, 'Row_ModalOpt_%d' % i, FONTS[0], TEXT, label='', pad=(8, 2, 10, 2), fill=1.0, h='Fill', v='Center')
        try:
            _mt.set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)
        except Exception:
            pass
        _mt.set_editor_property('auto_wrap_text', False)
        for n_ in ('Ov_ModalOpt_%d', 'Sz_ModalBar_%d', 'Row_ModalOpt_%d', 'Sz_ModalIcon_%d'):
            _find(main, n_ % i).set_editor_property('visibility', _SHT)
        _collapse(cur); _collapse(_find(main, 'Bdr_ModalBar_%d' % i))
    _collapse(m)

# ---- 7b. Sector Selector modal Pnl_Sector (collapsed; Lua pools Opt_Sec_1..SEC_N): same look as the Mining mod's Sector Selector. After Pnl_Modal, before Pnl_Settings (Settings stays last)
if not _find(main, 'Pnl_Sector'):
    sc_ = add(main, U.CanvasPanel, 'Pnl_Sector', 'Root', True)
    anchor(sc_, 0.0, 0.0, 1.0, 1.0)
    sdim = _btn(main, 'Btn_SecOutside', 'Pnl_Sector', '000000')
    sdim.set_editor_property('widget_style', button_style(round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0)))
    anchor(sdim, 0.0, 0.0, 1.0, 1.0)
    box(main, 'Bx_Sec', 'Pnl_Sector', None, None, fill=False, pad=6)
    _bx = _find(main, 'Bx_Sec')
    _bx.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))
    _bx.slot.set_editor_property('auto_size', True)
    _sz(main, 'Sz_SecHdr', 'Bx_Sec_In', None, 22, pad=(0, 0, 0, 4), h='Fill')
    _bdr(main, 'Bdr_SecHdr', 'Sz_SecHdr', GOLD, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
    _hb(main, 'Row_SecHdr', 'Bdr_SecHdr', h='Fill', v='Center')
    _t(main, 'Txt_SecTitle', 'Row_SecHdr', FONTS[2], DARKTXT, label='Sector Selector', fill=1.0, h='Fill', v='Center', pad=(6, 0, 0, 0))
    _sz(main, 'Sz_SecX', 'Row_SecHdr', 22, 18, pad=(0, 0, 2, 0), v='Center')
    icon_button(main, 'Btn_SecClose', 'Sz_SecX', None, None, 'Txt_SecClose', 'X', hex=DANGER, h='Fill', v='Fill')
    size(main, 'Txt_SecClose', FONTS[0])
    _find(main, 'Txt_SecClose').set_editor_property('color_and_opacity', slate_color(lin('FFFFFF')))
    slot(_find(main, 'Txt_SecClose'), pad=(0, 0, 0, 0), h='Center', v='Center')
    _sz(main, 'Sz_SecW', 'Bx_Sec_In', 600, None, h='Fill')  # fixed modal width (round 2)
    _vb(main, 'Col_SecBody', 'Sz_SecW', h='Fill', v='Fill')
    _sz(main, 'Sz_SecSearch', 'Col_SecBody', None, 26, pad=(0, 0, 0, 4), h='Fill')
    _ss = _edit(main, 'Edt_SecSearch', 'Sz_SecSearch')
    try:
        _ss.set_editor_property('hint_text', U.Text('Search...'))
    except Exception as e:
        print('HINT FAILED', e)
    _hb(main, 'Row_SecColHead', 'Col_SecBody', var=True, h='Fill', pad=(8, 2, 8, 2))
    # columns: Sector fill, ID 60, Distance 80 (right-aligned), Risk 95; every cell a SizeBox, text fills it with ellipsis. Same geometry as the rows (header pad 8 = row pad 8)
    _sz(main, 'Sz_SecHdSector', 'Row_SecColHead', None, None, fill=1.0, h='Fill', v='Center')
    _ell(_t(main, 'Txt_SecHdSector', 'Sz_SecHdSector', FONTS[1], ACCENT, label='Sector', h='Fill', v='Center'))
    _sz(main, 'Sz_SecHdId', 'Row_SecColHead', 60, None, v='Center')
    _ell(_t(main, 'Txt_SecHdId', 'Sz_SecHdId', FONTS[1], ACCENT, label='ID', h='Fill', v='Center'))
    _sz(main, 'Sz_SecHdDist', 'Row_SecColHead', 80, None, v='Center')
    _ell(_t(main, 'Txt_SecHdDist', 'Sz_SecHdDist', FONTS[1], ACCENT, label='Distance', h='Fill', v='Center', pad=(0, 0, 6, 0))).set_editor_property('justification', U.TextJustify.RIGHT)
    _sz(main, 'Sz_SecHdRisk', 'Row_SecColHead', 95, None, v='Center')
    _ell(_t(main, 'Txt_SecHdRisk', 'Sz_SecHdRisk', FONTS[1], ACCENT, label='Risk', h='Fill', v='Center'))
    _collapse(txt(main, 'Txt_SecEmpty', 'Col_SecBody', '', FONTS[0], DIM, var=True, pad=(4, 6, 4, 6)))
    _find(main, 'Txt_SecEmpty').set_editor_property('auto_wrap_text', True)
    _sz(main, 'Sz_SecList', 'Col_SecBody', None, None, h='Fill')
    _szl = _find(main, 'Sz_SecList')  # default max height 400, Lua sets the real one
    _szl.set_editor_property('max_desired_height', 400.0)
    for _fl in ('override_max_desired_height', 'b_override_max_desired_height', 'b_override_max_desired_height_override'):
        try:
            _szl.set_editor_property(_fl, True)
            break
        except Exception:
            pass
    sb = add(main, U.ScrollBox, 'Sb_SecScroll', 'Sz_SecList', True)
    slot(sb, h='Fill', v='Fill')
    for i in range(1, SEC_N + 1):  # row ~40 px: Opt button (D9D9D9, hover EBEBEB, pressed C8C8C8) > Overlay { Bdr_SecCur_i gold ; Col_SecRow_i { Row_SecCols_i { name, id, dist } ; Row_SecOres_i { 6 x (Sz_SecOre_i_k 22x22 > Img_SecOre_i_k) } } }
        o_ = _btn(main, 'Opt_Sec_%d' % i, 'Sb_SecScroll', SELBG, h='Fill', pad=(0, 0, 0, 2))
        o_.set_editor_property('widget_style', button_style(round_brush(lin('D9D9D9'), 3.0), round_brush(lin('EBEBEB'), 3.0), round_brush(lin('C8C8C8'), 3.0)))
        slot(add(main, U.Overlay, 'Ov_Sec_%d' % i, 'Opt_Sec_%d' % i, False), h='Fill', v='Fill')  # Fill: the Button content slot is centred by default -> row shrank + texts overflowed
        _bdr(main, 'Bdr_SecCur_%d' % i, 'Ov_Sec_%d' % i, GOLD, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
        _vb(main, 'Col_SecRow_%d' % i, 'Ov_Sec_%d' % i, pad=(8, 4, 8, 4), h='Fill', v='Fill')
        _hb(main, 'Row_SecCols_%d' % i, 'Col_SecRow_%d' % i, h='Fill')
        # cells: Sz_SecName_i fill (sector), Sz_SecId_i 60, Sz_SecDist_i 80 (right-aligned), Sz_SecRisk_i 95; each SizeBox clips its text with ellipsis
        _sz(main, 'Sz_SecName_%d' % i, 'Row_SecCols_%d' % i, None, None, fill=1.0, h='Fill', v='Center')
        _ell(_t(main, 'Txt_SecName_%d' % i, 'Sz_SecName_%d' % i, FONTS[0] + 1, '000000', h='Fill', v='Center'))
        _sz(main, 'Sz_SecId_%d' % i, 'Row_SecCols_%d' % i, 60, None, v='Center')
        _ell(_t(main, 'Txt_SecId_%d' % i, 'Sz_SecId_%d' % i, FONTS[0] + 1, '000000', h='Fill', v='Center'))
        _sz(main, 'Sz_SecDist_%d' % i, 'Row_SecCols_%d' % i, 80, None, v='Center')
        _ell(_t(main, 'Txt_SecDist_%d' % i, 'Sz_SecDist_%d' % i, FONTS[0] + 1, '000000', h='Fill', v='Center', pad=(0, 0, 6, 0))).set_editor_property('justification', U.TextJustify.RIGHT)
        _sz(main, 'Sz_SecRisk_%d' % i, 'Row_SecCols_%d' % i, 95, None, v='Center')
        _ell(_t(main, 'Txt_SecRisk_%d' % i, 'Sz_SecRisk_%d' % i, FONTS[0] + 1, '000000', h='Fill', v='Center'))
        # ore strip: live rock count right of each icon. Row_SecOres_i { Txt_SecNone_i ('no rocks') ; slots 1..5 } ; Row_SecOres2_i { slots 6..9 } ; slot = Sz_SecOre_i_k 22x22 > Img_SecOre_i_k, then Txt_SecOre_i_k (count)
        for r_, ks_ in (('Row_SecOres_%d', range(1, 6)), ('Row_SecOres2_%d', range(6, 10))):
            _hb(main, r_ % i, 'Col_SecRow_%d' % i, var=True, h='Fill', pad=(0, 2, 0, 0))
            if ks_[0] == 1:
                _t(main, 'Txt_SecNone_%d' % i, r_ % i, FONTS[0], '555555', h='Left', v='Center', pad=(0, 0, 6, 0))
            for k_ in ks_:
                _sz(main, 'Sz_SecOre_%d_%d' % (i, k_), r_ % i, 22, 22, pad=(0, 0, 3, 0), v='Center')
                _ship_img(main, 'Img_SecOre_%d_%d' % (i, k_), 'Sz_SecOre_%d_%d' % (i, k_), 22)
                _t(main, 'Txt_SecOre_%d_%d' % (i, k_), r_ % i, FONTS[0] + 1, '333333', h='Left', v='Center', pad=(0, 0, 12, 0))
        # stations text on its own line under the ore strip (never overlaps an icon): left, dark grey, ellipsis
        _ell(_t(main, 'Txt_SecSt_%d' % i, 'Col_SecRow_%d' % i, FONTS[0], '555555', h='Fill', v='Center', pad=(0, 2, 0, 0)))
        for n_ in ['Ov_Sec_%d', 'Bdr_SecCur_%d', 'Col_SecRow_%d', 'Row_SecCols_%d', 'Sz_SecName_%d', 'Sz_SecId_%d', 'Sz_SecDist_%d', 'Sz_SecRisk_%d', 'Txt_SecRisk_%d', 'Row_SecOres_%d', 'Row_SecOres2_%d', 'Txt_SecNone_%d', 'Txt_SecSt_%d'] + ['Sz_SecOre_%%d_%d' % k_ for k_ in range(1, 10)] + ['Img_SecOre_%%d_%d' % k_ for k_ in range(1, 10)] + ['Txt_SecOre_%%d_%d' % k_ for k_ in range(1, 10)]:
            _find(main, n_ % i).set_editor_property('visibility', _SHT)
        _collapse(_find(main, 'Bdr_SecCur_%d' % i))
    _collapse(sc_)

# ---- 7c. Condition modal Pnl_Cond (collapsed; Lua pools Row_CdRow_1..CD_N). Same shell as Pnl_Sector; z_order 5 (below the item pickers Pnl_Modal/Pnl_Sector 10 and Pnl_Settings 20, set at the end)
CD_N = 20
if not _find(main, 'Pnl_Cond'):
    cd_ = add(main, U.CanvasPanel, 'Pnl_Cond', 'Root', True)
    anchor(cd_, 0.0, 0.0, 1.0, 1.0)
    cdim = _btn(main, 'Btn_CdOutside', 'Pnl_Cond', '000000')
    cdim.set_editor_property('widget_style', button_style(round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0)))
    anchor(cdim, 0.0, 0.0, 1.0, 1.0)
    box(main, 'Bx_Cd', 'Pnl_Cond', None, None, fill=False, pad=6)
    _bc = _find(main, 'Bx_Cd')
    _bc.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))
    _bc.slot.set_editor_property('auto_size', True)
    _sz(main, 'Sz_CdHdr', 'Bx_Cd_In', None, 22, pad=(0, 0, 0, 4), h='Fill')
    _bdr(main, 'Bdr_CdHdr', 'Sz_CdHdr', GOLD, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
    _hb(main, 'Row_CdHdr', 'Bdr_CdHdr', h='Fill', v='Center')
    _t(main, 'Txt_CdTitle', 'Row_CdHdr', FONTS[2], DARKTXT, label='Conditions - step 1', fill=1.0, h='Fill', v='Center', pad=(6, 0, 0, 0))
    _sz(main, 'Sz_CdX', 'Row_CdHdr', 22, 18, pad=(0, 0, 2, 0), v='Center')
    icon_button(main, 'Btn_CdClose', 'Sz_CdX', None, None, 'Txt_CdClose', 'X', hex=DANGER, h='Fill', v='Fill')
    size(main, 'Txt_CdClose', FONTS[0])
    _find(main, 'Txt_CdClose').set_editor_property('color_and_opacity', slate_color(lin('FFFFFF')))
    slot(_find(main, 'Txt_CdClose'), pad=(0, 0, 0, 0), h='Center', v='Center')
    _sz(main, 'Sz_CdW', 'Bx_Cd_In', 720, None, h='Fill')
    _vb(main, 'Col_CdBody', 'Sz_CdW', h='Fill', v='Fill')
    txt(main, 'Txt_CdHelp', 'Col_CdBody', '', FONTS[1], DIM, var=True, pad=(0, 0, 0, 4)).set_editor_property('auto_wrap_text', True)
    txt(main, 'Txt_CdSummary', 'Col_CdBody', '', FONTS[0], ACCENT, var=True, pad=(0, 0, 0, 6)).set_editor_property('auto_wrap_text', True)
    _collapse(txt(main, 'Txt_CdEmpty', 'Col_CdBody', '', FONTS[0], DIM, var=True, pad=(4, 6, 4, 6)))
    _find(main, 'Txt_CdEmpty').set_editor_property('auto_wrap_text', True)
    _sz(main, 'Sz_CdList', 'Col_CdBody', None, None, h='Fill')
    _szl = _find(main, 'Sz_CdList')
    _szl.set_editor_property('max_desired_height', 300.0)
    for _fl in ('override_max_desired_height', 'b_override_max_desired_height', 'b_override_max_desired_height_override'):
        try:
            _szl.set_editor_property(_fl, True)
            break
        except Exception:
            pass
    slot(add(main, U.ScrollBox, 'Sb_CdScroll', 'Sz_CdList', True), h='Fill', v='Fill')
    _vb(main, 'Col_CdRows', 'Sb_CdScroll', var=True)
    for i in range(1, CD_N + 1):
        r_ = 'Row_CdRow_%d' % i
        _hb(main, r_, 'Col_CdRows', var=True, h='Fill', pad=(0, 2, 0, 2))
        _sz(main, 'Sz_CdConn_%d' % i, r_, 52, 26, pad=(0, 0, 2, 0), v='Center')
        _btn(main, 'Btn_CdConn_%d' % i, 'Sz_CdConn_%d' % i, BUTTON, h='Fill', v='Fill')
        txt(main, 'Txt_CdConn_%d' % i, 'Btn_CdConn_%d' % i, 'IF', FONTS[1], TEXT, var=True, h='Center', v='Center')
        sel_z(main, 'CdSubj_%d' % i, r_, 170, 'Subject')
        _sel_btn(main, 'Sel_CdItem_%d' % i, 'Txt_SelCdItem_%d' % i, r_, 'Item', img_name='Img_CdItemImg_%d' % i, pad=(0, 0, 2, 0), fill=1.0, h='Fill', v='Fill')
        sel_z(main, 'CdOp_%d' % i, r_, 64, '<')
        _sz(main, 'Sz_CdVal_%d' % i, r_, 64, 28, pad=(0, 0, 2, 0), v='Center')
        _edit(main, 'Edt_CdVal_%d' % i, 'Sz_CdVal_%d' % i)
        _sz(main, 'Sz_CdUnit_%d' % i, r_, 34, None, pad=(2, 0, 4, 0), v='Center')
        txt(main, 'Txt_CdUnit_%d' % i, 'Sz_CdUnit_%d' % i, '', FONTS[1], DIM, var=True, v='Center')
        icon_only(main, 'Sz_CdDel_%d' % i, 'Btn_CdDel_%d' % i, 'Img_CdDelImg_%d' % i, r_, 'T_IconTrash', pad=(0, 0, 0, 0))
        _collapse(_find(main, r_))
    _hb(main, 'Row_CdAddBar', 'Col_CdBody', var=True, h='Fill', pad=(0, 4, 0, 4))
    sized_button(main, 'Btn_CdAdd', 'Row_CdAddBar', 'Txt_CdAdd', '+ Add condition', 168, 28, GOLD, FONTS[0], DARKTXT, v='Center')
    txt(main, 'Txt_CdCount', 'Row_CdAddBar', '0 / %d' % CD_N, FONTS[1], DIM, var=True, pad=(10, 0, 0, 0), v='Center')
    _hb(main, 'Row_CdFalse', 'Col_CdBody', var=True, h='Fill', pad=(0, 4, 0, 2))
    txt(main, 'Txt_CdFalseLbl', 'Row_CdFalse', 'When the conditions are false:', FONTS[0], TEXT, var=True, pad=(0, 0, 8, 0), v='Center')
    sel_z(main, 'CdMode', 'Row_CdFalse', 220, 'Wait until true')
    _hb(main, 'Row_CdMin', 'Col_CdBody', var=True, h='Fill', pad=(0, 2, 0, 6))
    txt(main, 'Txt_CdMinLbl', 'Row_CdMin', 'Always wait at least', FONTS[0], TEXT, var=True, pad=(0, 0, 8, 0), v='Center')
    _sz(main, 'Sz_CdMin', 'Row_CdMin', 64, 28, v='Center')
    _edit(main, 'Edt_CdMin', 'Sz_CdMin')
    txt(main, 'Txt_CdMinUnit', 'Row_CdMin', 's', FONTS[1], DIM, var=True, pad=(4, 0, 0, 0), v='Center')
    _hb(main, 'Row_CdFoot', 'Col_CdBody', var=True, h='Fill')
    _sz(main, 'Row_CdFoot_Sp', 'Row_CdFoot', None, None, fill=1.0)
    sized_button(main, 'Btn_CdCancel', 'Row_CdFoot', 'Txt_CdCancel', 'Cancel', 90, 28, BUTTON, FONTS[1], pad=(0, 0, 6, 0), v='Center')
    sized_button(main, 'Btn_CdSave', 'Row_CdFoot', 'Txt_CdSave', 'Save', 90, 28, GOLD, FONTS[1], DARKTXT, v='Center')
    _collapse(cd_)

# ---- 8. ship detail panel (collapsed; Lua fills Bx_Detail_In widgets)
if not _find(main, 'Pnl_Detail'):
    d = add(main, U.CanvasPanel, 'Pnl_Detail', 'Root', True)
    anchor(d, 0.0, 0.0, 1.0, 1.0)
    ddim = _btn(main, 'Btn_DetOutside', 'Pnl_Detail', '000000')  # click-outside backdrop (black 45%), under the box
    ddim.set_editor_property('widget_style', button_style(round_brush(lin('000000', 0.45), 0.0), round_brush(lin('000000', 0.45), 0.0), round_brush(lin('000000', 0.45), 0.0)))
    anchor(ddim, 0.0, 0.0, 1.0, 1.0)
    box(main, 'Bx_Detail', 'Pnl_Detail', 'Ship details', 'Txt_DetTitle', fill=True)
    _find(main, 'Bx_Detail').slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 720, 460), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))  # centred 720x460
    _find(main, 'Bx_Detail_Body').set_editor_property('padding', U.Margin(16, 12, 16, 12))
    D = 'Bx_Detail_In'
    sized_button(main, 'Btn_DetClose', D, 'Txt_DetClose', 'Close', 66, 24, DANGER, FONTS[0], pad=(0, 0, 0, 4), h='Right')
    _hb(main, 'Row_DetTop', D, var=True, h='Fill', pad=(0, 0, 0, 6))
    _sz(main, 'Sz_DetHolo', 'Row_DetTop', 96, 130, pad=(0, 0, 12, 0), v='Center')  # fixed hologram box 96x130: 1 px #555 rim, #262626 fill, ship centred
    _bdr(main, 'Bdr_DetHoloRim', 'Sz_DetHolo', '555555', (1, 1, 1, 1), h='Fill', v='Fill')
    _bdr(main, 'Bdr_DetHoloBg', 'Bdr_DetHoloRim', '262626', (4, 4, 4, 4), h='Fill', v='Fill')
    sc = add(main, U.ScaleBox, 'Sc_DetHolo', 'Bdr_DetHoloBg', False)  # keeps the texture aspect
    try:
        sc.set_editor_property('stretch', U.Stretch.SCALE_TO_FIT)
        print('HOLO ScaleBox stretch=ScaleToFit')
    except Exception as e:
        print('HOLO ScaleBox stretch FAILED', e)
    _ship_img(main, 'Img_DetHolo', 'Sc_DetHolo', 160)
    _vb(main, 'Col_DetHead', 'Row_DetTop', var=True, fill=1.0, h='Fill', v='Center')  # takes the free width; bars column keeps its 250 px
    _sz(main, 'Sz_DetBars', 'Row_DetTop', 250, None, pad=(14, 0, 0, 0), v='Center')  # bars column 250 px wide
    _vb(main, 'Col_DetBars', 'Sz_DetBars', var=True, h='Fill', v='Center')
    txt(main, 'Txt_DetName', 'Col_DetHead', '', FONTS[2] + 8, TEXT, var=True, h='Left')
    _hb(main, 'Row_DetRoleLine', 'Col_DetHead', pad=(0, 5, 0, 0), h='Left')  # role chip + speed on ONE line
    chip(main, 'Bdr_DetChip', 'Row_DetRoleLine', 'Txt_DetRole')
    for n, pd in (('Txt_DetSpeed', (8, 0, 0, 0)), ('Txt_DetDoing', (0, 5, 0, 0))):  # speed beside the chip, Doing below; height 18 (owner text removed)
        _sz(main, 'Sz_' + n[4:], 'Row_DetRoleLine' if n == 'Txt_DetSpeed' else 'Col_DetHead', None, 18, pad=pd, **({'v': 'Center'} if n == 'Txt_DetSpeed' else {'h': 'Fill'}))
        txt(main, n, 'Sz_' + n[4:], '', FONTS[0], DIM, var=True, v='Center', h='Left')
    for key, lbl, col, pn in (('Power', 'Power', ACCENT, 'Txt_DetPowerPct'), ('Hull', 'Hull', '2563EB', 'Txt_DetHullPct'),
                              ('Shield', 'Shield', '22B8CF', 'Txt_DetShieldPct'), ('Cargo', 'Cargo', '22C55E', 'Txt_DetCargoPct')):
        _hb(main, 'Row_Det' + key, 'Col_DetBars', h='Fill', pad=(0, 3, 0, 3))  # row = 20 px
        _sz(main, 'Sz_Det%sLbl' % key, 'Row_Det' + key, 56, None, v='Center')
        txt(main, 'Txt_Det%sLbl' % key, 'Sz_Det%sLbl' % key, lbl, FONTS[0], DIM, v='Center')
        bar(main, 'PB_Det' + key, 'Row_Det' + key, col, 6, pn)
        slot(_find(main, pn + '_Sz'), pad=(6, 0, 0, 0), v='Center')
        _setw(_find(main, pn + '_Sz'), 84)  # value column 84, right aligned
        _find(main, pn).set_editor_property('justification', U.TextJustify.RIGHT)
        if key == 'Power':
            _collapse(txt(main, 'Txt_DetLowPower', 'Row_DetPower', 'LOW POWER', FONTS[1], 'E04040', var=True, pad=(8, 0, 0, 0), v='Center'))
    _collapse(txt(main, 'Txt_DetFuel', 'Col_DetBars', '', FONTS[0], DIM, var=True, pad=(0, 3, 0, 0)))  # warp/hydrogen line, Lua fills it (hidden until data)
    txt(main, 'Txt_DetCargoHdr', D, 'CARGO CONTENTS', FONTS[1], ACCENT, pad=(0, 6, 0, 2))
    sb = add(main, U.ScrollBox, 'Row_DetCargoScroll', D, True)
    slot(sb, fill=1.0, h='Fill', v='Fill')
    for _p, _v in (('always_show_scrollbar', False), ('scroll_bar_visibility', U.SlateVisibility.COLLAPSED),
                   ('scrollbar_thickness', U.Vector2D(4.0, 4.0)), ('always_show_scrollbar_track', False)):
        try:
            sb.set_editor_property(_p, _v)
            print('SCROLL set', _p, _v)
        except Exception as e:
            print('SCROLL FAILED', _p, e)
    # pooled 6x8 tile grid like the game inventory: tile DET_TILE incl 2 px gap (right/bottom), 8 cols, centred
    _vb(main, 'Col_DetGrid', 'Row_DetCargoScroll', h='Center')
    _SHT = U.SlateVisibility.SELF_HIT_TEST_INVISIBLE
    for r in range(1, 7):
        _hb(main, 'Row_DetG_%d' % r, 'Col_DetGrid', h='Left')  # rows are 8 tiles wide
        for c_ in range(1, 9):
            i = (r - 1) * 8 + c_
            _sz(main, 'Til_DetC_%d' % i, 'Row_DetG_%d' % r, DET_TILE, DET_TILE).set_editor_property('visibility', U.SlateVisibility.VISIBLE)
            _bdr(main, 'Bdr_DetCS_%d' % i, 'Til_DetC_%d' % i, '2B2B2B', (2, 2, 2, 2), var=True, h='Fill', v='Fill')
            _find(main, 'Bdr_DetCS_%d' % i).slot.set_editor_property('padding', U.Margin(0, 0, 2, 2))
            add(main, U.Overlay, 'Ov_DetC_%d' % i, 'Bdr_DetCS_%d' % i, False)
            sc_ = add(main, U.ScaleBox, 'Sc_DetCI_%d' % i, 'Ov_DetC_%d' % i, False)
            sc_.set_editor_property('stretch', U.Stretch.SCALE_TO_FIT)
            slot(sc_, h='Fill', v='Fill')
            im = _ship_img(main, 'Img_DetCI_%d' % i, 'Sc_DetCI_%d' % i, 40)
            ta = txt(main, 'Txt_DetCA_%d' % i, 'Ov_DetC_%d' % i, '', FONTS[1], 'FFFFFF', var=True, h='Right', v='Bottom', pad=(0, 0, 2, 0))
            size(main, 'Txt_DetCA_%d' % i, 12)
            try:
                ta.set_editor_property('shadow_offset', U.Vector2D(1.0, 1.0))
                ta.set_editor_property('shadow_color_and_opacity', U.LinearColor(0, 0, 0, 0.9))
                _f = ta.get_editor_property('font')
                _o = _f.get_editor_property('outline_settings')
                _o.set_editor_property('outline_size', 1)
                _o.set_editor_property('outline_color', U.LinearColor(0, 0, 0, 1))
                _f.set_editor_property('outline_settings', _o)
                ta.set_editor_property('font', _f)
            except Exception as e:
                print('AMOUNT shadow/outline FAILED', e)
            for _n in ('Bdr_DetCS_%d', 'Ov_DetC_%d', 'Sc_DetCI_%d', 'Img_DetCI_%d', 'Txt_DetCA_%d'):
                _find(main, _n % i).set_editor_property('visibility', _SHT)
    _collapse(txt(main, 'Txt_DetNoCargo', D, 'empty', FONTS[1], DIM, var=True))
    _vb(main, 'Col_DetLog', D, var=True, h='Fill')
    _sz(main, 'Sz_DetLogBar', 'Col_DetLog', None, 28, pad=(0, 6, 0, 0), h='Fill')  # log header 28 px pinned at the bottom
    _bdr(main, 'Bdr_DetLogBar', 'Sz_DetLogBar', '3A2E00', (8, 0, 8, 0), var=True, h='Fill', v='Fill')
    add(main, U.Overlay, 'Ov_DetLogBar', 'Bdr_DetLogBar', False)
    _hb(main, 'Row_DetLogBar', 'Ov_DetLogBar', h='Fill', v='Center')
    txt(main, 'Txt_DetLogHdr', 'Row_DetLogBar', 'NEXT STEPS / LOG', FONTS[1], ACCENT, fill=1.0, v='Center')
    txt(main, 'Txt_DetLogChev', 'Row_DetLogBar', '^', FONTS[0], ACCENT, var=True, h='Right', v='Center')
    _find(main, 'Row_DetLogBar').set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    _tb = _btn(main, 'Btn_DetLogToggle', 'Ov_DetLogBar', 'FFFFFF', h='Fill', v='Fill')  # transparent, on top of the bar content: whole bar clickable
    _tb.set_editor_property('widget_style', button_style(round_brush(lin('FFFFFF', 0.0), 2.0), round_brush(lin('FFFFFF', 0.10), 2.0), round_brush(lin('FFFFFF', 0.20), 2.0)))
    txt(main, 'Txt_DetLog_1', 'Col_DetLog', '', FONTS[1], DIM, var=True, pad=(0, 3, 0, 0)).set_editor_property('auto_wrap_text', True)
    _vb(main, 'Col_DetLogBody', 'Col_DetLog', var=True, h='Fill')
    for i in range(2, 11):
        txt(main, 'Txt_DetLog_%d' % i, 'Col_DetLogBody', '', FONTS[1], DIM, var=True).set_editor_property('auto_wrap_text', True)
    _collapse(_find(main, 'Col_DetLogBody'))
    _collapse(d)

# detail card fix-up (always runs, idempotent): wider card, narrower bars column, no log bar
_find(main, 'Bx_Detail').slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 720, 460), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))
_setw(_find(main, 'Sz_DetBars'), 250)
_collapse(_find(main, 'Col_DetLog'))
_ell(_find(main, 'Txt_DetName'))
_ell(_find(main, 'Txt_DetDoing'))

# persistent always-in-tree host for MSCore's hidden hologram widgets (GC guard): LAST child of Root, empty, collapsed, zero size
if not _find(main, 'Pnl_HoloHost'):
    hh = add(main, U.CanvasPanel, 'Pnl_HoloHost', 'Root', True)
    hh.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(0, 0), maximum=U.Vector2D(0, 0)), alignment=U.Vector2D(0, 0)))
    hh.slot.set_editor_property('auto_size', True)
    _collapse(hh)

# ---- 7d. Fleet pill menu Pnl_PillMenu (collapsed; Lua pools Row_PmRow_1..PM_N, PM_N = 12 in Lua too). Same shell as Pnl_Cond; z_order 10
PM_N = 12
if not _find(main, 'Pnl_PillMenu'):
    pm_ = add(main, U.CanvasPanel, 'Pnl_PillMenu', 'Root', True)
    anchor(pm_, 0.0, 0.0, 1.0, 1.0)
    pdim = _btn(main, 'Btn_PmOutside', 'Pnl_PillMenu', '000000')
    pdim.set_editor_property('widget_style', button_style(round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0)))
    anchor(pdim, 0.0, 0.0, 1.0, 1.0)
    box(main, 'Bx_Pm', 'Pnl_PillMenu', None, None, fill=False, pad=6)
    _bp = _find(main, 'Bx_Pm')
    _bp.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))
    _bp.slot.set_editor_property('auto_size', True)
    _sz(main, 'Sz_PmHdr', 'Bx_Pm_In', None, 22, pad=(0, 0, 0, 4), h='Fill')
    _bdr(main, 'Bdr_PmHdr', 'Sz_PmHdr', GOLD, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
    _hb(main, 'Row_PmHdr', 'Bdr_PmHdr', h='Fill', v='Center')
    _t(main, 'Txt_PmTitle', 'Row_PmHdr', FONTS[2], DARKTXT, label='Fleets of', fill=1.0, h='Fill', v='Center', pad=(6, 0, 0, 0))
    _sz(main, 'Sz_PmX', 'Row_PmHdr', 22, 18, pad=(0, 0, 2, 0), v='Center')
    icon_button(main, 'Btn_PmClose', 'Sz_PmX', None, None, 'Txt_PmClose', 'X', hex=DANGER, h='Fill', v='Fill')
    size(main, 'Txt_PmClose', FONTS[0])
    _find(main, 'Txt_PmClose').set_editor_property('color_and_opacity', slate_color(lin('FFFFFF')))
    slot(_find(main, 'Txt_PmClose'), pad=(0, 0, 0, 0), h='Center', v='Center')
    _sz(main, 'Sz_PmW', 'Bx_Pm_In', 360, None, h='Fill')
    _vb(main, 'Col_PmBody', 'Sz_PmW', h='Fill', v='Fill')
    txt(main, 'Txt_PmHint', 'Col_PmBody', 'Click the fleet in the game window to remove it', FONTS[1], DIM, var=True, pad=(0, 0, 0, 6)).set_editor_property('auto_wrap_text', True)
    _collapse(txt(main, 'Txt_PmEmpty', 'Col_PmBody', 'This ship is in no fleet.', FONTS[0], DIM, var=True, pad=(4, 6, 4, 6)))
    _sz(main, 'Sz_PmList', 'Col_PmBody', None, None, h='Fill')
    _szp = _find(main, 'Sz_PmList')
    _szp.set_editor_property('max_desired_height', 300.0)
    for _fl in ('override_max_desired_height', 'b_override_max_desired_height', 'b_override_max_desired_height_override'):
        try:
            _szp.set_editor_property(_fl, True)
            break
        except Exception:
            pass
    slot(add(main, U.ScrollBox, 'Sb_PmScroll', 'Sz_PmList', True), h='Fill', v='Fill')
    _vb(main, 'Col_PmRows', 'Sb_PmScroll', var=True)
    for i in range(1, PM_N + 1):
        r_ = 'Row_PmRow_%d' % i
        _hb(main, r_, 'Col_PmRows', var=True, h='Fill', pad=(0, 2, 0, 2))
        _ell(_t(main, 'Txt_PmName_%d' % i, r_, FONTS[0] + 1, TEXT, fill=1.0, h='Fill', v='Center', pad=(6, 0, 6, 0)))
        icon_only(main, 'Sz_PmDel_%d' % i, 'Btn_PmDel_%d' % i, 'Img_PmDelImg_%d' % i, r_, 'T_IconTrash', pad=(0, 0, 0, 0))
        _find(main, 'Btn_PmDel_%d' % i).set_editor_property('widget_style', button_style(round_brush(lin(DANGER), 3.0), round_brush(lin(GOLD), 3.0), round_brush(lin(ACCENT), 3.0)))
        _collapse(_find(main, r_))
    _collapse(pm_)

# ---- 7e. Reason modal Pnl_Reason (collapsed; Lua fills Txt_RsLine_1..RS_N when an action is refused). Same shell as Pnl_PillMenu; z_order 10
RS_N = 8
if not _find(main, 'Pnl_Reason'):
    rs_ = add(main, U.CanvasPanel, 'Pnl_Reason', 'Root', True)
    anchor(rs_, 0.0, 0.0, 1.0, 1.0)
    rdim = _btn(main, 'Btn_RsOutside', 'Pnl_Reason', '000000')
    rdim.set_editor_property('widget_style', button_style(round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0)))
    anchor(rdim, 0.0, 0.0, 1.0, 1.0)
    box(main, 'Bx_Rs', 'Pnl_Reason', None, None, fill=False, pad=6)
    _brs = _find(main, 'Bx_Rs')
    _brs.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))
    _brs.slot.set_editor_property('auto_size', True)
    _sz(main, 'Sz_RsHdr', 'Bx_Rs_In', None, 22, pad=(0, 0, 0, 4), h='Fill')
    _bdr(main, 'Bdr_RsHdr', 'Sz_RsHdr', GOLD, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
    _hb(main, 'Row_RsHdr', 'Bdr_RsHdr', h='Fill', v='Center')
    _t(main, 'Txt_RsTitle', 'Row_RsHdr', FONTS[2], DARKTXT, label='Cannot do that', fill=1.0, h='Fill', v='Center', pad=(6, 0, 0, 0))
    _sz(main, 'Sz_RsW', 'Bx_Rs_In', 360, None, h='Fill')
    _vb(main, 'Col_RsBody', 'Sz_RsW', h='Fill', v='Fill')
    for i in range(1, RS_N + 1):
        _collapse(txt(main, 'Txt_RsLine_%d' % i, 'Col_RsBody', '', FONTS[0], TEXT, var=True, pad=(0, 0, 0, 4)))
        _find(main, 'Txt_RsLine_%d' % i).set_editor_property('auto_wrap_text', True)
    sized_button(main, 'Btn_RsClose', 'Col_RsBody', 'Txt_RsClose', 'OK', 90, 28, GOLD, FONTS[1], pad=(0, 6, 0, 0), h='Right')
    _collapse(rs_)

# ---- 7f. Log dialog Pnl_Log (collapsed; Lua fills Txt_LgLine_1..LG_N from the per-ship Log button). Same shell as Pnl_PillMenu; z_order 10
LG_N = 30
if not _find(main, 'Pnl_Log'):
    lg_ = add(main, U.CanvasPanel, 'Pnl_Log', 'Root', True)
    anchor(lg_, 0.0, 0.0, 1.0, 1.0)
    ldim = _btn(main, 'Btn_LgOutside', 'Pnl_Log', '000000')
    ldim.set_editor_property('widget_style', button_style(round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0)))
    anchor(ldim, 0.0, 0.0, 1.0, 1.0)
    box(main, 'Bx_Lg', 'Pnl_Log', None, None, fill=False, pad=6)
    _blg = _find(main, 'Bx_Lg')
    _blg.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 520, 360), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))  # fixed 520x360, centred
    _sz(main, 'Sz_LgHdr', 'Bx_Lg_In', None, 22, pad=(0, 0, 0, 4), h='Fill')
    _bdr(main, 'Bdr_LgHdr', 'Sz_LgHdr', GOLD, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
    _hb(main, 'Row_LgHdr', 'Bdr_LgHdr', h='Fill', v='Center')
    _t(main, 'Txt_LgTitle', 'Row_LgHdr', FONTS[2], DARKTXT, label='Log', fill=1.0, h='Fill', v='Center', pad=(6, 0, 0, 0))
    _sz(main, 'Sz_LgX', 'Row_LgHdr', 22, 18, pad=(0, 0, 2, 0), v='Center')
    icon_button(main, 'Btn_LgClose', 'Sz_LgX', None, None, 'Txt_LgClose', 'X', hex=DANGER, h='Fill', v='Fill')
    size(main, 'Txt_LgClose', FONTS[0])
    _find(main, 'Txt_LgClose').set_editor_property('color_and_opacity', slate_color(lin('FFFFFF')))
    slot(_find(main, 'Txt_LgClose'), pad=(0, 0, 0, 0), h='Center', v='Center')
    _sz(main, 'Sz_LgBody', 'Bx_Lg_In', None, 252, h='Fill')
    slot(add(main, U.ScrollBox, 'Sb_LgBody', 'Sz_LgBody', True), h='Fill', v='Fill')
    for i in range(1, LG_N + 1):  # one line per log entry, newest first, no wrap
        _collapse(txt(main, 'Txt_LgLine_%d' % i, 'Sb_LgBody', '', FONTS[1], DIM, var=True))
    _collapse(lg_)

# ---- 7g. Dock edit panel Pnl_RlMDockEdit (collapsed; Lua opens it from Btn_RlMDockName_i, polls the Chk_De* boxes). Same shell as Pnl_Reason; z_order 10
DE_ORES = ('Titanium', 'Nickel', 'Cobalt', 'Iridium', 'Water ice', 'Silica', 'Graphite', 'Lonsdaleite', 'Strange Matter')  # order = MC.TARGETS ore rows (Lua sets the same labels)
def _de_check(name, lbl_name, parent, label, pad=(0, 0, 14, 0)):
    slot(add(main, U.CheckBox, name, parent, True), v='Center', pad=(0, 0, 4, 0))
    _t(main, lbl_name, parent, FONTS[1], TEXT, label=label, v='Center', pad=pad)
if not _find(main, 'Pnl_RlMDockEdit'):
    de_ = add(main, U.CanvasPanel, 'Pnl_RlMDockEdit', 'Root', True)
    anchor(de_, 0.0, 0.0, 1.0, 1.0)
    ddim = _btn(main, 'Btn_DeOutside', 'Pnl_RlMDockEdit', '000000')
    ddim.set_editor_property('widget_style', button_style(round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0)))
    anchor(ddim, 0.0, 0.0, 1.0, 1.0)
    box(main, 'Bx_De', 'Pnl_RlMDockEdit', None, None, fill=False, pad=6)
    _bde = _find(main, 'Bx_De')
    _bde.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))
    _bde.slot.set_editor_property('auto_size', True)
    _sz(main, 'Sz_DeHdr', 'Bx_De_In', None, 22, pad=(0, 0, 0, 4), h='Fill')
    _bdr(main, 'Bdr_DeHdr', 'Sz_DeHdr', GOLD, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
    _hb(main, 'Row_DeHdr', 'Bdr_DeHdr', h='Fill', v='Center')
    _t(main, 'Txt_DeTitle', 'Row_DeHdr', FONTS[2], DARKTXT, label='Edit dock', fill=1.0, h='Fill', v='Center', pad=(6, 0, 0, 0))
    _sz(main, 'Sz_DeX', 'Row_DeHdr', 22, 18, pad=(0, 0, 2, 0), v='Center')
    icon_button(main, 'Btn_DeClose', 'Sz_DeX', None, None, 'Txt_DeClose', 'X', hex=DANGER, h='Fill', v='Fill')
    size(main, 'Txt_DeClose', FONTS[0])
    _find(main, 'Txt_DeClose').set_editor_property('color_and_opacity', slate_color(lin('FFFFFF')))
    slot(_find(main, 'Txt_DeClose'), pad=(0, 0, 0, 0), h='Center', v='Center')
    _sz(main, 'Sz_DeW', 'Bx_De_In', 460, None, h='Fill')
    _vb(main, 'Col_DeBody', 'Sz_DeW', h='Fill', v='Fill')
    _t(main, 'Txt_DeCur', 'Col_DeBody', FONTS[1], DIM, label='', pad=(0, 0, 0, 6))
    _t(main, 'Txt_DeOreHdr', 'Col_DeBody', FONTS[0], GOLD, var=False, label='Ore (several allowed)', pad=(0, 0, 0, 2))
    for r in range(3):
        _hb(main, 'Row_DeOre_%d' % (r + 1), 'Col_DeBody', pad=(0, 0, 0, 2))
        for c in range(3):
            k = r * 3 + c + 1
            _de_check('Chk_DeOre_%d' % k, 'Txt_DeOreLbl_%d' % k, 'Row_DeOre_%d' % (r + 1), DE_ORES[k - 1])
    _t(main, 'Txt_DeOtherHdr', 'Col_DeBody', FONTS[0], GOLD, var=False, label='Other (one of these, or an ore)', pad=(0, 4, 0, 2))
    _hb(main, 'Row_DeOther', 'Col_DeBody', pad=(0, 0, 0, 2))
    _de_check('Chk_DeMisc', 'Txt_DeMiscLbl', 'Row_DeOther', 'MISC')
    _de_check('Chk_DePark', 'Txt_DeParkLbl', 'Row_DeOther', 'PARKING')
    _de_check('Chk_DeRefuel', 'Txt_DeRefuelLbl', 'Row_DeOther', 'REFUEL')
    _t(main, 'Txt_DeFuelHdr', 'Col_DeBody', FONTS[0], GOLD, var=False, label='Fuel (needs REFUEL)', pad=(0, 4, 0, 2))
    _hb(main, 'Row_DeFuel', 'Col_DeBody', pad=(0, 0, 0, 2))
    _de_check('Chk_DeHydrogen', 'Txt_DeHydrogenLbl', 'Row_DeFuel', 'HYDROGEN')
    _de_check('Chk_DeDeuterium', 'Txt_DeDeuteriumLbl', 'Row_DeFuel', 'DEUTERIUM')
    _de_check('Chk_DeWarp', 'Txt_DeWarpLbl', 'Row_DeFuel', 'WARP')
    _hb(main, 'Row_DeAuto', 'Col_DeBody', pad=(0, 4, 0, 4))
    _de_check('Chk_DeAutoFilter', 'Txt_DeAutoFilterLbl', 'Row_DeAuto', 'AUTO-FILTER (ore docks only)')
    # pool settings (7g2): ore docks Row_DeRate (Edt_DeRate + Chk_DeAuto) + Row_DePorts (Edt_DePorts + Btn_DeBelt); refuel docks Row_DePorts only (belt button/label hidden by Lua); parking/misc none (Lua collapses Txt_DeCfgHdr + both rows)
    _t(main, 'Txt_DeCfgHdr', 'Col_DeBody', FONTS[0], GOLD, label='Settings', pad=(0, 4, 0, 2))
    _hb(main, 'Row_DeRate', 'Col_DeBody', var=True, pad=(0, 0, 0, 2))
    _t(main, 'Txt_DeRateLbl', 'Row_DeRate', FONTS[1], DIM, var=False, label='Rate (/min, blank or 0 = off)', pad=(0, 0, 6, 0), v='Center')
    _sz(main, 'Sz_DeRate', 'Row_DeRate', 64, 22, pad=(0, 0, 14, 0), v='Center')
    _edit(main, 'Edt_DeRate', 'Sz_DeRate')
    _de_check('Chk_DeAuto', 'Txt_DeAutoLbl', 'Row_DeRate', 'Auto (wins over the rate)')
    _hb(main, 'Row_DePorts', 'Col_DeBody', var=True, pad=(0, 0, 0, 2))
    _t(main, 'Txt_DePortsLbl', 'Row_DePorts', FONTS[1], DIM, label='Unload ports', pad=(0, 0, 6, 0), v='Center')
    _sz(main, 'Sz_DePorts', 'Row_DePorts', 40, 22, pad=(0, 0, 14, 0), v='Center')
    _edit(main, 'Edt_DePorts', 'Sz_DePorts')
    _t(main, 'Txt_DeBeltLbl', 'Row_DePorts', FONTS[1], DIM, label='Belt', pad=(0, 0, 6, 0), v='Center')
    sized_button(main, 'Btn_DeBelt', 'Row_DePorts', 'Txt_DeBelt', 'mk3 180/min', 118, 22, BUTTON, FONTS[1], v='Center')
    _t(main, 'Txt_DeNew', 'Col_DeBody', FONTS[1], TEXT, label='', pad=(0, 2, 0, 6))
    _find(main, 'Txt_DeNew').set_editor_property('auto_wrap_text', True)
    sized_button(main, 'Btn_DeAdv', 'Col_DeBody', 'Txt_DeAdv', 'Advanced >', 108, 22, BUTTON, FONTS[1], pad=(0, 0, 0, 4), h='Left')
    _hb(main, 'Row_DeAdvBody', 'Col_DeBody', var=True, pad=(0, 0, 0, 4))
    _t(main, 'Txt_DeKindLbl', 'Row_DeAdvBody', FONTS[1], DIM, var=False, label='Kind override', pad=(0, 0, 8, 0), v='Center')
    sized_button(main, 'Btn_DeKind', 'Row_DeAdvBody', 'Txt_DeKind', 'Auto', 150, 22, BUTTON, FONTS[1], v='Center')
    _hb(main, 'Row_DeBtns', 'Col_DeBody', pad=(0, 6, 0, 0), h='Fill')
    sized_button(main, 'Btn_DeApply', 'Row_DeBtns', 'Txt_DeApply', 'Apply', 70, 28, GOLD, FONTS[1], pad=(0, 0, 6, 0), v='Center')
    sized_button(main, 'Btn_DeCancel', 'Row_DeBtns', 'Txt_DeCancel', 'Cancel', 70, 28, BUTTON, FONTS[1], pad=(0, 0, 6, 0), v='Center')
    sized_button(main, 'Btn_DeRepick', 'Row_DeBtns', 'Txt_DeRepick', 'Re-pick dock', 126, 28, BUTTON, FONTS[1], pad=(0, 0, 6, 0), v='Center')
    _sz(main, 'Sz_DeSpacer', 'Row_DeBtns', None, None, fill=1.0, h='Fill')
    sized_button(main, 'Btn_DeDelete', 'Row_DeBtns', 'Txt_DeDelete', 'Delete', 110, 28, DANGER, FONTS[1], v='Center')
    _collapse(_find(main, 'Row_DeAdvBody'))
    _collapse(de_)

# ---- settings modal Pnl_Settings: same shell as Pnl_Modal, LAST child of Root (draws above everything), collapsed; Lua shows it on Btn_Cog
sm = add(main, U.CanvasPanel, 'Pnl_Settings', 'Root', True)
anchor(sm, 0.0, 0.0, 1.0, 1.0)
sd = _btn(main, 'Btn_StOutside', 'Pnl_Settings', '000000')
sd.set_editor_property('widget_style', button_style(round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0)))
anchor(sd, 0.0, 0.0, 1.0, 1.0)
box(main, 'Bx_St', 'Pnl_Settings', None, None, fill=False, pad=6)
_bs = _find(main, 'Bx_St')
_bs.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))
_bs.slot.set_editor_property('auto_size', True)
_sz(main, 'Sz_StHdr', 'Bx_St_In', None, 22, pad=(0, 0, 0, 4), h='Fill')
_bdr(main, 'Bdr_StHdr', 'Sz_StHdr', GOLD, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
_hb(main, 'Row_StHdr', 'Bdr_StHdr', h='Fill', v='Center')
_t(main, 'Txt_StTitle', 'Row_StHdr', FONTS[2], DARKTXT, label='Settings', fill=1.0, h='Fill', v='Center', pad=(6, 0, 0, 0))
_sz(main, 'Sz_StX', 'Row_StHdr', 22, 18, pad=(0, 0, 2, 0), v='Center')
icon_button(main, 'Btn_StClose', 'Sz_StX', None, None, 'Txt_StClose', 'X', hex=DANGER, h='Fill', v='Fill')
size(main, 'Txt_StClose', FONTS[0])
_find(main, 'Txt_StClose').set_editor_property('color_and_opacity', slate_color(lin('FFFFFF')))
slot(_find(main, 'Txt_StClose'), pad=(0, 0, 0, 0), h='Center', v='Center')
_sz(main, 'Sz_StW', 'Bx_St_In', 334, None, h='Fill')
# SETTINGS LIST: to add a setting, append a row to Col_StList like Row_StTextSize: HBox Row_St<Key> { Chk_St<Key> (CheckBox, var) + Txt_St<Key>Lbl (11 px label) }, then bind it in Lua
_vb(main, 'Col_StList', 'Sz_StW', var=True, h='Fill')
# Text size row (80-150 %, step 5): label + [-] value [+] (stepper buttons: the builder has no Slider factory); Lua binds Btn_StTsMinus/Plus, writes Txt_StTsVal
_hb(main, 'Row_StTextSize', 'Col_StList', var=True, h='Fill', pad=(0, 2, 0, 2))
_t(main, 'Txt_StTsLbl', 'Row_StTextSize', FONTS[0], TEXT, label='Text size', fill=1.0, v='Center', pad=(6, 0, 6, 0))
sized_button(main, 'Btn_StTsMinus', 'Row_StTextSize', 'Txt_StTsMinus', '-', 26, 22, BUTTON, FONTS[0], v='Center')
_t(main, 'Txt_StTsVal', 'Row_StTextSize', FONTS[0], TEXT, label='100%', v='Center', h='Center', pad=(8, 0, 8, 0))
sized_button(main, 'Btn_StTsPlus', 'Row_StTextSize', 'Txt_StTsPlus', '+', 26, 22, BUTTON, FONTS[0], v='Center', pad=(0, 0, 6, 0))
# the cog used to open the Combat page directly: keep that reachable from the settings modal
_hb(main, 'Row_StCombat', 'Col_StList', var=True, h='Fill', pad=(0, 2, 0, 2))
sized_button(main, 'Btn_StCombat', 'Row_StCombat', 'Txt_StCombat', 'Combat settings', 168, 22, BUTTON, FONTS[0], v='Center', pad=(6, 0, 6, 0))
_collapse(sm)

for _pn, _z in (('Pnl_Cond', 5), ('Pnl_PillMenu', 10), ('Pnl_Modal', 10), ('Pnl_Sector', 10), ('Pnl_Reason', 10), ('Pnl_Log', 10), ('Pnl_RlMDockEdit', 10), ('Pnl_Settings', 20)):  # item pickers opened from the cond modal draw above it; Settings above all
    _find(main, _pn).slot.set_editor_property('z_order', _z)
dyn_box(main, 'Dyn_FlList', 'Row_FlListScroll', 'WBP_FleetShipRow', 2.0)  # row asset was rebuilt: re-point the entry class
save(main)
# ---- verify (read back from the saved assets)
_row = U.load_asset(uew.OUT + '/WBP_FleetShipRow')
def _wd(w, n):
    x = _find(w, n)
    if x is None:
        return None
    try:
        return x.get_editor_property('width_override')
    except Exception:
        return 'fill %s' % x.slot.get_editor_property('size').get_editor_property('value')
for c in FLEET_COLS:
    print('COLW %-12s header=%s cell=%s' % (c[0], _wd(main, 'Hd_' + c[0] + '_Cell'), _wd(_row, c[0] + '_Cell')))
_ld = _find(main, 'Bx_Detail').slot.get_editor_property('layout_data')
print('DETAIL anchors min=%s max=%s offsets=%s' % (_ld.anchors.minimum, _ld.anchors.maximum, _ld.offsets))
import add_role_pages  # role cards + escort page into the same WBP (loads it, saves it)
import add_ship_settings  # per-ship settings button, hub modal, cog checks (idempotent; loads and saves the WBP)
import add_dev_settings  # own WBP WBP_FleetDevSettings (independent asset)
import add_ship_win  # own WBP WBP_FleetShipSettings
_m = U.load_asset(uew.OUT + '/WBP_FleetWindow')
print('RB detail body padding', _find(_m, 'Bx_Detail_Body').get_editor_property('padding'))
for n in ('Txt_DetPowerPct', 'Txt_DetHullPct', 'Txt_DetShieldPct', 'Txt_DetCargoPct'):
    print('RB valuebox', n, _find(_m, n + '_Sz').get_editor_property('width_override'))
for n in ('Til_DetC_48', 'Til_DetC_49', 'Txt_DetCN_1', 'Row_DetG_6', 'Row_DetG_7', 'Txt_ModalEmpty', 'Sz_ModalList', 'Sz_ModalW', 'Row_ModalScroll', 'Opt_Modal_90', 'Opt_Modal_91', 'Img_ModalIcon_90', 'Row_RlHStep_12', 'Row_RlHStep_13', 'Opt_Sec_26', 'Opt_Sec_27', 'Img_SecOre_26_6', 'Sec_RlMWarp', 'Sec_RlHRoute', 'Pnl_RlHCond', 'Row_RlMDock_20', 'Row_RlMDock_21', 'Edt_RlASearchKm', 'Bdr_ModalCur_90', 'Txt_FlEscEmpty', 'Btn_RlEmergencyStop', 'Btn_EsUnselectTarget', 'Sel_RlHFrom', 'Sel_RlHStepAct_12', 'Sz_RlHStepAct_12', 'Sz_Sel_RlMBelt', 'Sz_RlMBelt', 'Chk_RlDFight', 'Chk_RlAFight', 'Pnl_Settings', 'Btn_Cog', 'Btn_StClose', 'Btn_StOutside', 'Sz_StX', 'Txt_FlAssignedTitle', 'Txt_EsMsg', 'Sz_RlDiv', 'Btn_RlRecall', 'Btn_RlHold', 'Btn_RlDefault', 'Img_RlMFuelWarp', 'Btn_RlHAddStep', 'Txt_RlHaulNote', 'Txt_RlDefendNote', 'Txt_RlAttackNote', 'Txt_RlEscortNote', 'Panel'):
    print('RB exists', n, _find(_m, n) is not None)
_ld = _find(_m, 'Bx_Modal').slot.get_editor_property('layout_data')
print('RB modal anchors', _ld.anchors.minimum, _ld.anchors.maximum, 'align', _ld.alignment, 'auto_size', _find(_m, 'Bx_Modal').slot.get_editor_property('auto_size'))
_r = U.load_asset(uew.OUT + '/WBP_FleetShipRow')
print('RB row: Bdr_FrSelOn', _find(_r, 'Bdr_FrSelOn') is not None, 'Chk_FrSel', _find(_r, 'Chk_FrSel') is not None, 'Tog_FrSel_Box', _find(_r, 'Tog_FrSel_Box') is not None)
print('RB MISSING rowlog', [n for n in ('Btn_FrLog', 'Txt_FrLog', 'Btn_FrLog_Cell') if _find(_r, n) is None])
_ta = _find(_m, 'Txt_DetCA_1'); _t1 = _find(_m, 'Til_DetC_1')
print('RB tile', _t1.get_editor_property('width_override'), _t1.get_editor_property('height_override'), _t1.get_editor_property('visibility'))
print('RB amount font size', _ta.get_editor_property('font').get_editor_property('size'), 'shadow', _ta.get_editor_property('shadow_offset'), _ta.get_editor_property('shadow_color_and_opacity'),
      'outline', _ta.get_editor_property('font').get_editor_property('outline_settings').get_editor_property('outline_size'))
_sb = _find(_m, 'Row_DetCargoScroll')
for _p in ('always_show_scrollbar', 'scroll_bar_visibility', 'scrollbar_thickness'):
    try:
        print('RB scroll', _p, _sb.get_editor_property(_p))
    except Exception as e:
        print('RB scroll n/a', _p)
print('RB rows', sum(1 for r in range(1, 20) if _find(_m, 'Row_DetG_%d' % r)))
def _kids(w, n):
    p = _find(w, n)
    if p is None:
        return None   # diagnostic prints only: a missing widget must not end the run with an AttributeError
    return [p.get_child_at(i).get_name() for i in range(p.get_children_count())]
print('RB Row_DetTop children', _kids(_m, 'Row_DetTop'))
print('RB Col_DetBars exists', _find(_m, 'Col_DetBars') is not None, _kids(_m, 'Col_DetBars'))
print('RB DET tile', DET_TILE, 'Til_48', _find(_m, 'Til_DetC_48') is not None, 'Til_49', _find(_m, 'Til_DetC_49') is not None)
print('RB grid slot h align', _find(_m, 'Col_DetGrid').slot.get_editor_property('horizontal_alignment'))
print('RB scroll vis', _find(_m, 'Row_DetCargoScroll').get_editor_property('scroll_bar_visibility'))
print('RB Col_DetLog children', _kids(_m, 'Col_DetLog'))
print('RB log exists', [(n, _find(_m, n) is not None) for n in ('Btn_DetLogToggle', 'Txt_DetLogChev', 'Col_DetLogBody')], 'body vis', _find(_m, 'Col_DetLogBody').get_editor_property('visibility'))
_hh = _find(_m, 'Pnl_HoloHost'); _rt = _find(_m, 'Root')
print('RB HoloHost exists', _hh is not None, _hh.get_class().get_name(), 'parent', _hh.get_parent().get_name(), 'vis', _hh.get_editor_property('visibility'), 'last of root', _rt.get_child_at(_rt.get_children_count() - 1).get_name(), 'auto_size', _hh.slot.get_editor_property('auto_size'), 'children', _hh.get_children_count())
for _rn, _bs in (('WBP_FleetEscortRow', ('Btn_FeCog_Cell', 'Btn_FeAction_Cell')), ('WBP_FleetTargetRow', ('Btn_FtPick_Cell',))):
    _rw = U.load_asset(uew.OUT + '/' + _rn)
    for _b in _bs:
        print('RB rowbtn', _rn, _b, _wd(_rw, _b), 'txt var', _find(_rw, _b.replace('Btn_', 'Txt_').replace('_Cell', '')) is not None)
print('RB Formation label', _find(_m, 'Txt_RlESlotLbl').get_editor_property('text'), '| Escort title', _find(_m, 'Txt_RlEscortTitle').get_editor_property('text'))
def _count(wd):
    n = 0
    def walk(x):
        nonlocal n
        n += 1
        if hasattr(x, 'get_children_count'):
            for i in range(x.get_children_count()):
                walk(x.get_child_at(i))
    walk(_find(wd, 'Root'))
    return n
print('RB NODECOUNT WBP_FleetWindow', _count(_m))
def _vis(n):
    x = _find(_m, n)
    return None if x is None else str(x.get_editor_property('visibility'))
print('RB subtabs', _kids(_m, 'Row_RlSubTabs'), 'cards', _kids(_m, 'Row_RoleCards'), 'page role', _kids(_m, 'Pnl_PageRole'), 'page esc', _kids(_m, 'Pnl_PageEscort'))
print('RB card vis', [(r, _vis('Pnl_Rl' + r)) for r in ('Mine', 'Haul', 'Defend', 'Attack', 'Escort')])
print('RB dock rows', [_find(_m, 'Row_RlMDock_%d' % i) is not None for i in (1, 9, 10)], 'Edt_RlASearchKm', _find(_m, 'Edt_RlASearchKm') is not None, 'text', _find(_m, 'Edt_RlASearchKm').get_editor_property('text'))
print('RB Sz_DetBars', _find(_m, 'Sz_DetBars').get_editor_property('width_override'), 'holo', _find(_m, 'Sz_DetHolo').get_editor_property('width_override'), _find(_m, 'Sz_DetHolo').get_editor_property('height_override'),
      'logbar h', _find(_m, 'Sz_DetLogBar').get_editor_property('height_override'), 'footer h', _find(_m, 'Sz_RlFooter').get_editor_property('height_override'), 'subtabs h', _find(_m, 'Sz_RlSubTabs').get_editor_property('height_override'))
print('RB maxh', [(n, _find(_m, n).get_editor_property('max_desired_height')) for n in ('Sz_RlHSteps', 'Sz_SecList')], 'Mine list h', _find(_m, 'Sz_RlMDocks').get_editor_property('height_override'))
print('RB FLEET_COLS', [(c[0], _wd(_r2 if False else U.load_asset(uew.OUT + '/WBP_FleetShipRow'), c[0] + '_Cell')) for c in FLEET_COLS])
print('RB footers', _kids(_m, 'Row_RlFooter'), _kids(_m, 'Row_EsFooter'), 'tabs', _kids(_m, 'Row_TabBar'), 'pages', _kids(_m, 'PageSwitcher'), 'cap', _kids(_m, 'Row_FlCapBtns'))
print('RB settings', 'root children tail', _kids(_m, 'Root')[-3:], _kids(_m, 'Col_StList'), _kids(_m, 'Row_StTextSize'))
def _sz2(n):
    x = _find(_m, n)
    return None if x is None else (x.get_editor_property('width_override'), x.get_editor_property('height_override'))
print('RB estop boxes 150x32', [(n, _sz2(n)) for n in ('Sz_RlEstop', 'Sz_EsEstop', 'Sz_FlEstop')], 'Fl chain', _kids(_m, 'Sz_FlEstop'), _kids(_m, 'Row_FlEstopFrame'), _kids(_m, 'Row_FlEstopRim'))
print('RB estop frame pad', _find(_m, 'Bdr_RlEstopFrame').get_editor_property('padding'), 'rim', _find(_m, 'Bdr_RlEstopRim').get_editor_property('padding'), 'txt just', _find(_m, 'Txt_RlEmergencyStop').get_editor_property('justification'), 'font', _find(_m, 'Txt_RlEmergencyStop').get_editor_property('font').get_editor_property('typeface_font_name'))
print('RB Pnl_Sector order in Root', _kids(_m, 'Root'), 'Opt_Sec_26', _find(_m, 'Opt_Sec_26') is not None, 'Opt_Sec_27', _find(_m, 'Opt_Sec_27') is not None)
print('RB Sec title/children', _kids(_m, 'Sec_RlMWarp'), _kids(_m, 'Sec_RlMWarp_Col'), _kids(_m, 'Sec_RlMWarp_In'), 'line pad', _find(_m, 'Sec_RlMWarp_Line').get_editor_property('padding'))
print('RB Row_RlMBelt', _kids(_m, 'Row_RlMBelt'), _kids(_m, 'Sz_RlMBelt'), _sz2('Sz_RlMBelt'), 'arrow img', _find(_m, 'Sel_RlMBelt_V').get_class().get_name(), _kids(_m, 'Sel_RlMBelt_Row'), 'Txt_SelRlMBelt', _find(_m, 'Txt_SelRlMBelt').get_editor_property('text'))
print('RB mine sections', _kids(_m, 'Col_RlMDocks'), _kids(_m, 'Col_RlMOp'), 'Op', _kids(_m, 'Sec_RlMOp_In'), 'Fuel', _kids(_m, 'Sec_RlMFuel_In'))
print('RB other sections', [(c, _kids(_m, c)) for c in ('Col_RlDefendL', 'Col_RlDefendR', 'Col_RlAttackL', 'Col_RlAttackR', 'Col_RlEscortL', 'Col_RlEscortR', 'Col_RlHaulBody')])
print('RB haul route', _kids(_m, 'Sec_RlHRoute_In'), 'step pool', [_find(_m, 'Row_RlHStep_%d' % i) is not None for i in (1, 12, 13)], 'Row_RlHStep_1', _kids(_m, 'Row_RlHStep_1'), 'Cond', _kids(_m, 'Pnl_RlHCond'), _kids(_m, 'Row_RlHCond1'), 'Options', _kids(_m, 'Sec_RlHOptions_In'), 'old haul gone', [n for n in ('Txt_RlHCargoHdr', 'Row_RlHRuleForm', 'Sz_RlHItems', 'Sel_RlHFrom', 'Row_RlHFrom') if _find(_m, n)])
_er = U.load_asset(uew.OUT + '/WBP_FleetEscortRow')
print('RB escort row cells cog/act', _wd(_er, 'Btn_FeCog_Cell'), _wd(_er, 'Btn_FeCog_Sz'), _wd(_er, 'Btn_FeAction_Cell'), _wd(_er, 'Btn_FeAction_Sz'), 'root pad', _find(_er, 'Fe_Root').get_editor_property('padding'), 'head', [(k, _wd(_m, 'Sz_FlAsgH' + k)) for k in ('Hull', 'Cog', 'Act')])
print('RB Fleet action bar btn h', [(n, _sz2(n + '_Sz')) for n in ('Btn_FlRecall', 'Btn_FlUndock', 'Btn_FlSelAll')], 'footers', [(n, _sz2(n)) for n in ('Btn_RlDefault_Sz', 'Btn_RlRecall_Sz', 'Btn_EsUnselectTarget_Sz')])
print('RB cog cell', _wd(U.load_asset(uew.OUT + '/WBP_FleetEscortRow'), 'Btn_FeCog_Cell'), _wd(U.load_asset(uew.OUT + '/WBP_FleetEscortRow'), 'Btn_FeCog_Sz'))
print('RB modal w', _find(_m, 'Sz_ModalW').get_editor_property('width_override'), 'close', _find(_m, 'Sz_ModalX').get_editor_property('width_override'), _find(_m, 'Sz_ModalX').get_editor_property('height_override'),
      'hdr h', _find(_m, 'Sz_ModalHdr').get_editor_property('height_override'), 'search h', _find(_m, 'Sz_ModalSearch').get_editor_property('height_override'),
      'icon', _find(_m, 'Sz_ModalIcon_1').get_editor_property('width_override'), _find(_m, 'Sz_ModalIcon_1').get_editor_property('height_override'), 'Edt_ModalSearch', _find(_m, 'Edt_ModalSearch') is not None)
print('RB help left', [n for n in ('Txt_RlDAnchorHelp', 'Txt_RlHFromHelp') if _find(_m, n)])
_g = _find(_m, 'Art_RlMine_Gem')  # gone with the Mine card rebuild (miners tab)
if _g: print('RB render_transform', _g.get_editor_property('render_transform'))
print('RB hdr h', _find(_m, 'Bx_FlAssigned_HdrSz').get_editor_property('height_override'))
_r2 = U.load_asset(uew.OUT + '/WBP_FleetShipRow')
print('RB hull', _wd(_r2, 'PB_FrHull_Sz'), _wd(_r2, 'Txt_FrHullPct_Sz'), 'details btn', _wd(_r2, 'Btn_FrDetails_Sz'), 'tick', _find(_r2, 'Bdr_FrTickB') is not None)
_need = ['Pnl_FlLoading', 'Txt_FlLoading', 'Sz_SecName_1', 'Sz_SecId_26', 'Txt_SecOre_1_1', 'Txt_SecOre_26_9', 'Txt_SecNone_26', 'Row_SecOres2_26', 'Img_SecOre_26_9',  'Sz_SecHdSector', 'Sz_SecHdId', 'Col_RlHStepCol_1', 'Col_RlHStepCol_12', 'Txt_RlHStepSum_12', 'Btn_RlHPgUp', 'Btn_RlHPgDn', 'Txt_RlHPage', 'Pnl_RlHCond',
         'Pnl_Cond', 'Btn_CdOutside', 'Bx_Cd', 'Txt_CdTitle', 'Btn_CdClose', 'Txt_CdHelp', 'Txt_CdSummary', 'Txt_CdEmpty', 'Sz_CdList', 'Sb_CdScroll', 'Col_CdRows', 'Btn_CdAdd', 'Txt_CdCount', 'Sel_CdMode', 'Txt_SelCdMode',
         'Edt_CdMin', 'Txt_CdMinUnit', 'Btn_CdCancel', 'Btn_CdSave', 'Row_CdRow_20', 'Btn_CdConn_20', 'Txt_CdConn_20', 'Sel_CdSubj_20', 'Txt_SelCdSubj_20', 'Sel_CdItem_20', 'Txt_SelCdItem_20', 'Img_CdItemImg_20',
         'Sel_CdOp_20', 'Txt_SelCdOp_20', 'Edt_CdVal_20', 'Txt_CdUnit_20', 'Btn_CdDel_20', 'Img_CdDelImg_20',
         'Edt_FlTgtSearch', 'Btn_FlTgtPrev', 'Btn_FlTgtNext', 'Txt_FlTgtPage', 'Dyn_FlEscGroups', 'Btn_FlEscNew', 'Bx_FlEscGroups', 'Sel_FlForm', 'Txt_SelFlForm', 'Row_FlStance', 'Txt_FlStanceLbl', 'Sel_FlStance', 'Txt_SelFlStance', 'Row_FlFlee', 'Txt_FlFleeLbl', 'Sel_FlFlee', 'Txt_SelFlFlee', 'Row_FlLite', 'Txt_FlLiteLbl', 'Sel_FlLite', 'Txt_SelFlLite', 'Row_FlWarp', 'Sel_GpA_warpkm', 'Sel_GpD_warpkm', 'Row_GpA_coop', 'Sel_GpA_coop', 'Txt_SelGpA_coop', 'Row_GpA_emer', 'Sel_GpA_emer', 'Txt_SelGpA_emer', 'Txt_AtkEmergency', 'Txt_FlWarpLbl', 'Sel_FlWarp', 'Txt_SelFlWarp', 'Btn_FlStopAll', 'Dyn_FlTargets', 'Dyn_FlAssigned', 'Dyn_FlFree', 'Row_FlFStrip',
         'Sz_FlChips', 'Row_FlChips', 'Btn_FlChipAll', 'Txt_FlChipAll', 'Btn_FlChipNone', 'Txt_FlChipNone', 'Btn_FlChip_1', 'Txt_FlChip_10', 'Btn_FlChipMore', 'Txt_FlChipMore',
         'Sz_FlBar', 'Bdr_FlBar', 'Row_FlBar', 'Txt_FlBarTitle', 'Sz_FlBarName', 'Edt_FlBarName', 'Btn_FlBarOk', 'Btn_FlBarDelete', 'Btn_FlBarAdd', 'Btn_FlBarRemove', 'Txt_FlBarNote', 'Row_FlGroup', 'Sel_FlGroup', 'Btn_FlFleetsWin', 'Txt_FlFleetsWin', 'Btn_FlSelAll', 'Btn_FlUnselAll', 'Btn_RlHClear', 'Txt_RlHClear',
         'Pnl_PillMenu', 'Btn_PmOutside', 'Txt_PmTitle', 'Btn_PmClose', 'Txt_PmHint', 'Txt_PmEmpty', 'Col_PmRows', 'Row_PmRow_12', 'Txt_PmName_12', 'Btn_PmDel_12', 'Img_PmDelImg_12', 'Btn_FlPgPrev', 'Btn_FlPgNext', 'Txt_FlPgInfo', 'Sz_FlPgInfo', 'Row_FlListScroll',
         'Btn_TabGeneral', 'Pnl_PageGeneral', ] + [l.strip() for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'MiningUnitUI', 'COMBAT_PAGE_NAMES.txt')) if l.strip()] + ['Btn_FlUnload', 'Btn_FlPark', 'Pnl_Reason', 'Txt_RsLine_8', 'Pnl_Log', 'Txt_LgLine_30', 'Btn_FlWarpSector', 'Btn_FlWarpGo', 'Btn_FlWarpAbort', 'Btn_DetOutside', 'Pnl_RlMDockEdit', 'Btn_DeOutside', 'Txt_DeTitle', 'Btn_DeClose', 'Txt_DeCur', 'Txt_DeNew', 'Chk_DeOre_1', 'Chk_DeOre_9', 'Txt_DeOreLbl_1', 'Txt_DeOreLbl_9', 'Chk_DeMisc', 'Chk_DePark', 'Chk_DeRefuel', 'Chk_DeHydrogen', 'Chk_DeDeuterium', 'Chk_DeWarp', 'Chk_DeAutoFilter', 'Txt_DeCfgHdr', 'Row_DeRate', 'Row_DePorts', 'Edt_DeRate', 'Edt_DePorts', 'Chk_DeAuto', 'Btn_DeBelt', 'Btn_DeBelt_Sz', 'Txt_DeBelt', 'Txt_DeBeltLbl', 'Txt_DePortsLbl', 'Btn_DeAdv', 'Row_DeAdvBody', 'Btn_DeKind', 'Txt_DeKind', 'Btn_DeApply', 'Btn_DeCancel', 'Btn_DeRepick', 'Btn_DeDelete', 'Txt_DeDelete', 'Txt_DeAdv']
print('RB MISSING main', [n for n in _need if _find(_m, n) is None])
print('RB GONE (expect all True)', [(n, _find(_m, n) is None) for n in ('Btn_FlSelect', 'Img_FlSelect', 'Txt_FlSelect')])
print('RB MISSING docks', [n % i for i in (1, 10) for n in ('Txt_RlMDockHdr_%d', 'Bdr_RlMDockBg_%d', 'Row_RlMDock_%d', 'Row_RlMDockCfg_%d', 'Btn_RlMDockName_%d', 'Txt_RlMDockName_%d', 'Txt_RlMDockKindLbl_%d', 'Img_RlMDockChipB_%d', 'Img_RlMDockChipC_%d', 'Btn_RlMDockDel_%d', 'Btn_RlMDockEdit_%d', 'Txt_RlMDockMax_%d') if _find(_m, n % i) is None] + [n for n in ('Btn_RlMDockPrev', 'Btn_RlMDockNext', 'Txt_RlMDockPage', 'Btn_RlMAddDock', 'Row_RlMDockLegend') if _find(_m, n) is None], 'no Btn_RlMDockKind:', _find(_m, 'Btn_RlMDockKind_1') is None, 'no ScrollBox:', _find(_m, 'Sb_RlMDocks') is None)
_rw = U.load_asset(uew.OUT + '/WBP_FleetShipRow')
print('RB MISSING shiprow', [n for n in ('Row_FrNameCell', 'Txt_FrName', 'Sz_FlPill1', 'Bdr_FlPill1', 'Txt_FlPill1', 'Sz_FlPill2', 'Bdr_FlPill2', 'Txt_FlPill2', 'Sz_FlAdd', 'Btn_FlAdd', 'Txt_FlAdd', 'Btn_FlPill1', 'Btn_FlPill2', 'Ov_FlPill1', 'Ov_FlPill2', 'Btn_FrSel', 'Btn_FrRole', 'Ov_FrSel', 'Ov_FrRole', 'Btn_FrRowHit', 'Chk_FgSelect', 'Txt_FgSelLbl') if _find(_rw, n) is None])
_eg = U.load_asset(uew.OUT + '/WBP_FleetEscGroupRow')
print('RB MISSING escgrouprow', [n for n in ('Bdr_EgRoot', 'Row_EgRow', 'Btn_EgPick', 'Txt_EgName', 'Btn_EgDel', 'Txt_EgDel') if _find(_eg, n) is None])
print('RB z', [(n, _find(_m, n).slot.get_editor_property('z_order')) for n in ('Pnl_Cond', 'Pnl_PillMenu', 'Pnl_Modal', 'Pnl_Sector', 'Pnl_Settings')])
print('SAVED')
