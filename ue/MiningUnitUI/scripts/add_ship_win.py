"""Per-ship settings window /Game/FleetUI/WBP_FleetShipSettings (own asset, independent of WBP_FleetWindow; widgets only, Lua binds by name).
Tree: Root > Btn_SwOutside (backdrop) ; Sc_TextSize (ScaleBox) > Bx_Sw > Bx_Sw_In { Sz_SwHdr > Bdr_SwHdr > Row_SwHdr { Txt_SwTitle ; Sz_SwX > Btn_SwClose } ; Sz_SwW(900) > Sz_SwSb(fixed h 640) > Sb_Sw > Col_Sw { Pnl_Main { Sz_Menu_<m> > Btn_Menu_<m> > Row_Menu_<m> { Txt_Menu_<m> ; Sz_Dot_<m> > Dot_Menu_<m> ; Txt_Chev_<m> } for m in MENU (Fuel Move Docks Auto Role Dg) ; Btn_SsReset } ; Pnl_Role { Row_PageHdr_Role { Btn_Back_Role ; Txt_PageTitle_Role } ; same menu rows for ROLEMENU (Mine Haul Atk Def Clean Esc) } ; one Pnl_<cap> per PAGES2 { Row_PageHdr_<cap> { Btn_Back_<cap> ; Txt_PageTitle_<cap> } + rows } } } ; above the scroll in Bx_Sw_In: Txt_SwMsg (collapsed at build, Lua shows it when there is a message).Lua switches Visibility of Pnl_* only (Pnl_Main visible, rest Collapsed at build).
Row/field names equal shipset_model.lua M.names(f) (same as old modal add_ship_settings.py).
Run (editor closed): UnrealEditor-Cmd.exe <repo>\\ue\\MiningUnitUI\\MiningUnitUI.uproject -ExecutePythonScript=<repo>\\ue\\MiningUnitUI\\scripts\\add_ship_win.py -unattended -nullrhi
Manifest only (no engine): python -I add_ship_win.py -> writes tests/data/ship_win_widgets.txt"""
import sys, os

# mirror of shipset_model.lua FIELDS (also add_ship_settings.py ROWS) - add new fields here AND in the lua model
PAGES = [('Fuel', 'Fuel'), ('Move', 'Movement'), ('Dock', 'Docks'), ('Combat', 'Combat'), ('Role', 'Role'), ('Gen', 'General')]
DG_ROLES = ['Mine', 'Haul', 'Atk', 'Def', 'Clean', 'Esc']
# page -> [(Key, label, type, lo, hi)]   type: b bool 3-state, n number + inherit check, e enum select
ROWS = {
    'Fuel': [('Thruster', 'Thruster fuel', 'e', None, None),
             ('H2On', 'Use Hydrogen', 'b', None, None), ('H2Below', 'min', 'n', 0, 5000), ('H2Upto', 'max', 'n', 0, 5000),
             ('WarpOn', 'Use Warp fuel', 'b', None, None), ('WarpBelow', 'min', 'n', 0, 5000), ('WarpUpto', 'max', 'n', 0, 5000),
             ('D2On', 'Use Deuterium', 'b', None, None), ('D2Below', 'min', 'n', 0, 5000), ('D2Upto', 'max', 'n', 0, 5000)],
    'Move': [('AllowWarp', 'Allow warp', 'b', None, None), ('WarpTripKm', 'Warp for trips longer than (km)', 'n', 1, 100),
             ('WarpTripKmAtk', 'Warp trip km', 'n', 1, 100), ('WarpTripKmDef', 'Warp trip km', 'n', 1, 100), ('WarpTripKmEsc', 'Warp trip km', 'n', 1, 100)],   # Atk/Def/Esc = second widget set for the SAME key move.warp_trip_km (ship_win.lua alias)
    'Mine': [('Radius', 'Radius km (0 = unlimited)', 'n', 0, 100000), ('Mdist', 'Mining distance m', 'n', 1, 5000), ('Wrange', 'Warp range km', 'n', 1, 100000), ('Belt', 'Sector Selector (warp target)', 'e', None, None)],
    'Dock': [('Repair', 'Repair to full after refuel', 'b', None, None), ('HoldLimit', 'Max time at dock (s)', 'n', 30, 3600), ('Refuel', 'Refuel dock', 'e', None, None), ('Park', 'Park dock', 'e', None, None), ('Wait', 'Wait at dock after orders (s)', 'n', 0, 300)],
    'Combat': [('Fight', 'Fight hostiles', 'b', None, None), ('Flee', 'Flee when targeted', 'b', None, None),
               ('RetreatHull', 'Retreat below hull %', 'n', 1, 99), ('BigAvoid', 'Avoid big targets', 'b', None, None),
               ('AtkKm', 'Attack: search km', 'n', 1, 1000), ('AtkPick', 'Attack: pick target', 'e', None, None), ('AtkFight', 'Attack: fight to the end', 'b', None, None),
               ('AtkFlee', 'Attack: flee at hull %', 'n', 0, 100), ('AtkIdle', 'Attack: when no enemies', 'e', None, None), ('AtkWarp', 'Attack: warp to the area', 'b', None, None),
               ('AtkCoop', 'Attack: help teammates', 'b', None, None), ('AtkEmer', 'Attack: answer SOS calls', 'b', None, None),
               ('DefR', 'Defend: radius km', 'n', 1, 1000), ('DefGiveup', 'Defend: give up km', 'n', 1, 1000), ('DefFight', 'Defend: fight to the end', 'b', None, None),
               ('DefFlee', 'Defend: flee at hull %', 'n', 0, 100), ('DefPick', 'Defend: pick target', 'e', None, None), ('DefRet', 'Defend: return to anchor', 'b', None, None),
               ('DefLoiter', 'Defend: when idle at anchor', 'e', None, None), ('DefLkm', 'Defend: loiter radius km (0 = auto)', 'n', 0, 100),
               ('HaulSpacing', 'Haul: spacing m', 'n', 0, 9999), ('EscFlee', 'Escort: flee at hull %', 'n', 0, 100),
               ('DgAvoid', 'Danger: avoid dangerous sectors', 'b', None, None), ('DgLevel', 'Danger: avoid from level', 'e', None, None),
               ('EscDist', 'Escort: keep distance m', 'n', 0, 9999), ('EscStance', 'Escort: when enemies come', 'e', None, None), ('EscLite', 'Escort: lite flee distance km (0 = off)', 'n', 0, 100)]
               + [('Dg%s%s' % (k, r), 'Danger: avoid dangerous sectors' if k == 'Avoid' else 'Danger: avoid from level', 'b' if k == 'Avoid' else 'e', None, None) for r in DG_ROLES for k in ('Avoid', 'Level')],   # Dg<Avoid|Level><Role> = alias rows of combat.dg_avoid / dg_level on each role page
    'Role': [], 'Gen': [('AutostartLoad', 'Auto start on load', 'b', None, None), ('AutostartRole', 'Auto start on role change', 'b', None, None)],
}
# vertical menu: main entries (Cap, label) ; Combat sub-menu entries
MENU = [('Fuel', 'Fuel'), ('Move', 'Movement'), ('Docks', 'Docks'), ('Auto', 'Autostart'), ('Role', 'Role'), ('Dg', 'Danger')]
SUBMENU = [('Mine', 'Miner'), ('Haul', 'Hauler'), ('Atk', 'Attackers'), ('Def', 'Defenders'), ('Clean', 'Cleaners'), ('Esc', 'Escort')]   # Role sub-menu


def _pre(*pf):
    return lambda k: k.startswith(pf)


def _dg(r):
    return lambda k: k in ('DgAvoid' + r, 'DgLevel' + r)


# static pages Pnl_<cap>: (cap, title, [(ROWS page, key predicate)])
PAGES2 = [('Fuel', 'Fuel', [('Fuel', lambda k: True)]), ('Move', 'Movement', [('Move', lambda k: not k.endswith(('Atk', 'Def', 'Esc')))]), ('Docks', 'Docks', [('Dock', lambda k: True)]),
          ('Auto', 'Autostart', [('Gen', lambda k: True)]), ('Dg', 'Danger', [('Combat', lambda k: k in ('DgAvoid', 'DgLevel'))]),
          ('Mine', 'Miner', [('Mine', lambda k: True), ('Combat', _dg('Mine'))]), ('Haul', 'Hauler', [('Combat', _pre('Haul')), ('Combat', _dg('Haul'))]),
          ('Atk', 'Attackers', [('Combat', _pre('Atk', 'BigAvoid')), ('Move', lambda k: k == 'WarpTripKmAtk'), ('Combat', _dg('Atk'))]),
          ('Def', 'Defenders', [('Combat', _pre('Def')), ('Move', lambda k: k == 'WarpTripKmDef'), ('Combat', _dg('Def'))]),
          ('Clean', 'Cleaners', [('Combat', _dg('Clean'))]), ('Esc', 'Escort', [('Combat', _pre('Esc', 'Fight', 'Flee', 'RetreatHull')), ('Move', lambda k: k == 'WarpTripKmEsc'), ('Combat', _dg('Esc'))])]
ROLE_ROWS = [('Group', 'Group')]  # Row_SsRole<Key>: selector (Escort page; the role-change selector is gone)
SW_W, SW_SB_H = 900, 640  # window width / fixed scroll height (same for every page)
ORES = [('titanium', 'Titanium'), ('nickel', 'Nickel'), ('cobalt', 'Cobalt'), ('iridium', 'Iridium'), ('waterice', 'Water ice'), ('silica', 'Silica'), ('graphite', 'Graphite'), ('lonsdaleite', 'Lonsdaleite'), ('strangematter', 'Strange Matter Crystal')]  # mirror of MC.TARGETS ore ids
KINDS = [('ores', 'Ores'), ('shards', 'Relic shards'), ('cores', 'Relic cores')]
FUEL_ICON = {'FuelH2On': 'Hydrogen', 'FuelWarpOn': 'Warp', 'FuelD2On': 'Deuterium'}  # Img_SsIcon<row> -> MC.FUEL_ITEMS key (Lua binds the texture)


def manifest():
    m = [('Btn_SwOutside', 'button'), ('Sc_TextSize', 'scale'), ('Txt_SwTitle', 'label'), ('Btn_SwClose', 'button'), ('Col_Sw', 'page'), ('Sb_Sw', 'page'), ('Sz_SwW', 'row'), ('Sz_SwSb', 'row'),
         ('Txt_SwMsg', 'label'), ('Btn_SsReset', 'button'), ('Txt_SsReset', 'label')]
    m += [('Pnl_Main', 'page'), ('Pnl_Role', 'page'), ('Row_PageHdr_Role', 'row'), ('Btn_Back_Role', 'button'), ('Txt_PageTitle_Role', 'label')]
    for cap, _ in MENU + SUBMENU:
        m += [('Btn_Menu_' + cap, 'button'), ('Txt_Menu_' + cap, 'label'), ('Dot_Menu_' + cap, 'image')]
    for cap, _, srcs in PAGES2:
        m += [('Pnl_' + cap, 'page'), ('Btn_Back_' + cap, 'button'), ('Txt_PageTitle_' + cap, 'label')]
        for p, pred in srcs:
            for k, lab, t, lo, hi in ROWS[p]:
                if not pred(k):
                    continue
                n = p + k
                if p == 'Fuel' and k.endswith('Upto'):  # max shares the Below row (fuel_reserve)
                    m += [('Txt_SsLbl' + n, 'label')]
                else:
                    m += [('Row_Ss' + n, 'row'), ('Txt_SsLbl' + n, 'label')]
                if n in FUEL_ICON:
                    m.append(('Img_SsIcon' + n, 'image'))
                if t == 'n':
                    m += [('Edt_Ss' + n, 'control'), ('Txt_SsRng' + n, 'label'), ('Chk_SsInh' + n, 'control'), ('Txt_SsInhLbl' + n, 'label')]
                else:
                    m += [('Sel_Ss' + n, 'control'), ('Txt_SelSs' + n, 'label')]
    for k, lab in ROLE_ROWS:
        m += [('Row_SsRole' + k, 'row'), ('Txt_SsLblRole' + k, 'label'), ('Sel_SsRole' + k, 'control'), ('Txt_SelSsRole' + k, 'label')]
    m += [('Row_SsRoleBtns', 'row'), ('Btn_SsCopyGroup', 'button'), ('Btn_SsResetGroup', 'button')]
    for col, hdr, items, pfx, icons in (('Col_SsOres', 'Txt_SsOresHdr', ORES, 'Ore', True), ('Col_SsKinds', 'Txt_SsKindsHdr', KINDS, 'Kinds', False)):
        m += [(col, 'page'), (hdr, 'label')]
        for i, _ in items:
            m += [('Row_Ss%s_%s' % (pfx, i), 'row'), ('Chk_Ss%s_%s' % (pfx, i), 'control'), ('Txt_Ss%sLbl_%s' % (pfx, i), 'label')]
            if icons:
                m += [('Sz_SsOreIcon_' + i, 'row'), ('Img_SsOreIcon_' + i, 'image')]
    return m


def write_manifest():
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.normpath(os.path.join(here, '..', '..', '..', 'tests', 'data', 'ship_win_widgets.txt'))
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
from uicomp import _img, _find, _hb, _vb, _sz, _bdr, _t, _edit, _btn, _sel_btn, _collapse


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


def fixh(sz, px):
    sz.set_editor_property('height_override', float(px))
    for flag in ('override_height', 'b_override_height', 'b_override_height_override'):
        try:
            sz.set_editor_property(flag, True)
            return
        except Exception:
            pass
    print('FIXH flag not found for', sz.get_name())


def checked(chk, on=True):
    chk.set_editor_property('checked_state', U.CheckBoxState.CHECKED if on else U.CheckBoxState.UNCHECKED)


def wired_row(w, parent, p, k, label, t, lo, hi):  # copy of add_ship_settings.wired_row
    n = p + k
    if t == 'n':
        field(w, n, parent, label, 'number', row='Row_Ss' + n, lbl='Txt_SsLbl' + n, ctl='Edt_Ss' + n, w_px=70)
        r = 'Row_Ss' + n
        _t(w, 'Txt_SsRng' + n, r, FONTS[1], DIM, label='%d-%d' % (lo, hi), pad=(8, 0, 0, 0), v='Center')
        c = add(w, U.CheckBox, 'Chk_SsInh' + n, r, True)
        slot(c, pad=(12, 0, 0, 0), v='Center')
        checked(c)
        _t(w, 'Txt_SsInhLbl' + n, r, FONTS[1], DIM, label='Inherit', pad=(4, 0, 0, 0), v='Center')
    elif n in FUEL_ICON:  # same as field(select) plus a 20x20 icon before the label
        r = 'Row_Ss' + n
        _hb(w, r, parent, var=True, pad=(0, 3, 0, 3), h='Fill')
        _sz(w, 'Sz_SsIcon' + n, r, 20, 20, pad=(0, 0, 6, 0), v='Center')
        _img(w, 'Img_SsIcon' + n, 'Sz_SsIcon' + n, 'T_IconShip', 20, 'FFFFFF')  # placeholder brush, Lua swaps in the item texture
        ellipsize(_t(w, 'Txt_SsLbl' + n, r, FONTS[0], TEXT, var=False, label=label, pad=(0, 0, 8, 0), fill=1.0, h='Fill', v='Center'))
        _sz(w, 'Sz_SsSel' + n, r, 170, 22, v='Center')
        _sel_btn(w, 'Sel_Ss' + n, 'Txt_SelSs' + n, 'Sz_SsSel' + n, h='Fill', v='Fill')
        _find(w, 'Txt_SelSs' + n).set_editor_property('text', U.Text('Inherit'))
    else:
        field(w, n, parent, label, 'select', row='Row_Ss' + n, lbl='Txt_SsLbl' + n, ctl='Sel_Ss' + n, txt='Txt_SelSs' + n, sel_px=170)
        _find(w, 'Txt_SelSs' + n).set_editor_property('text', U.Text('Inherit'))


def fuel_sep(w, pnl, K):
    """1px dim line between fuel kinds, 6px above and below"""
    s = 'Sz_FuelSep' + K
    _sz(w, s, pnl, None, 1, pad=(0, 6, 0, 6), h='Fill')
    _bdr(w, 'Bdr_FuelSep' + K, s, DIM, (0, 0, 0, 0), var=True, h='Fill', v='Fill')


def fuel_reserve(w, pnl, K, lo, hi):
    """ONE row 'Fuel reserve  min [Edt Below] - max [Edt Upto]  Inherit [Chk] Inherit [Chk]' (K = H2/Warp/D2).
    Row_SsFuel<K>Below is the row (Lua paints by Below key); Upto widgets sit inside it. Names unchanged."""
    n = 'Fuel' + K
    r = 'Row_Ss' + n + 'Below'
    _hb(w, r, pnl, var=True, pad=(0, 3, 0, 3), h='Fill')
    _t(w, 'Txt_SsRes' + n, r, FONTS[0], TEXT, var=False, label='Fuel reserve', pad=(0, 0, 10, 0), v='Center')
    for side in ('Below', 'Upto'):
        if side == 'Upto':
            _t(w, 'Txt_SsDash' + n, r, FONTS[0], TEXT, var=False, label='-', pad=(8, 0, 8, 0), v='Center')
        e = 'Edt_Ss' + n + side
        _t(w, 'Txt_SsLbl' + n + side, r, FONTS[0], TEXT, var=False, label='min' if side == 'Below' else 'max', pad=(0, 0, 4, 0), v='Center')
        _sz(w, e + '_Sz', r, 70, 22, v='Center')
        _edit(w, e, e + '_Sz')
        _t(w, 'Txt_SsRng' + n + side, r, FONTS[1], DIM, label='%d-%d' % (lo, hi), pad=(6, 0, 0, 0), v='Center')
        c = add(w, U.CheckBox, 'Chk_SsInh' + n + side, r, True)
        slot(c, pad=(10, 0, 0, 0), v='Center')
        checked(c)
        _t(w, 'Txt_SsInhLbl' + n + side, r, FONTS[1], DIM, label='Inherit', pad=(4, 0, 0, 0), v='Center')


def set_block(w, par, col, hdr, title, items, pfx, icons):  # csv set (role.ores / role.clean_kinds): header + one checkbox row per item; Lua shows the block only for the matching role
    _vb(w, col, par, var=True, h='Fill', pad=(0, 6, 0, 0))
    _t(w, hdr, col, FONTS[0], TEXT, label=title, pad=(0, 0, 0, 2))
    for i, label in items:
        r = 'Row_Ss%s_%s' % (pfx, i)
        _hb(w, r, col, var=True, pad=(0, 2, 0, 2), h='Fill')
        c = add(w, U.CheckBox, 'Chk_Ss%s_%s' % (pfx, i), r, True)
        slot(c, pad=(0, 0, 6, 0), v='Center')
        checked(c)
        if icons:
            _sz(w, 'Sz_SsOreIcon_' + i, r, 20, 20, pad=(0, 0, 6, 0), v='Center')
            _img(w, 'Img_SsOreIcon_' + i, 'Sz_SsOreIcon_' + i, 'T_IconShip', 20, 'FFFFFF')  # placeholder brush, Lua swaps in the ore texture
        _t(w, 'Txt_Ss%sLbl_%s' % (pfx, i), r, FONTS[0], TEXT, var=True, label=label, fill=1.0, h='Left', v='Center')


def page_hdr(w, cap, title):
    """Row_PageHdr_<cap> { Btn_Back_<cap> ; Txt_PageTitle_<cap> } at the top of Pnl_<cap>"""
    r = 'Row_PageHdr_' + cap
    _hb(w, r, 'Pnl_' + cap, var=True, h='Fill', pad=(0, 4, 0, 8))
    sized_button(w, 'Btn_Back_' + cap, r, 'Txt_Back_' + cap, '< Back', 80, 26, BUTTON, FONTS[0], v='Center', pad=(0, 0, 10, 0))
    _t(w, 'Txt_PageTitle_' + cap, r, FONTS[2], GOLD, label=title, fill=1.0, h='Fill', v='Center')


def menu_rows(w, parent, items):
    """big flat rows: Sz_Menu_<m>(h 38) > Btn_Menu_<m> > Row_Menu_<m> { Txt_Menu_<m> (fill) ; Sz_Dot_<m> > Dot_Menu_<m> (green 8x8, hidden, Lua shows) ; Txt_Chev_<m> }"""
    for cap, title in items:
        _sz(w, 'Sz_Menu_' + cap, parent, None, 38, pad=(0, 0, 0, 4), h='Fill')
        _btn(w, 'Btn_Menu_' + cap, 'Sz_Menu_' + cap, BUTTON, h='Fill', v='Fill')
        _hb(w, 'Row_Menu_' + cap, 'Btn_Menu_' + cap, h='Fill', v='Fill')
        _t(w, 'Txt_Menu_' + cap, 'Row_Menu_' + cap, FONTS[2], TEXT, label=title, pad=(14, 0, 8, 0), fill=1.0, h='Fill', v='Center')
        _sz(w, 'Sz_Dot_' + cap, 'Row_Menu_' + cap, 8, 8, pad=(0, 0, 10, 0), v='Center')
        _bdr(w, 'Dot_Menu_' + cap, 'Sz_Dot_' + cap, BARGREEN, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
        _find(w, 'Dot_Menu_' + cap).set_editor_property('visibility', U.SlateVisibility.COLLAPSED)
        _t(w, 'Txt_Chev_' + cap, 'Row_Menu_' + cap, FONTS[2], DIM, var=False, label='>', pad=(0, 0, 14, 0), v='Center')


def main_build():
    w = new_wbp('WBP_FleetShipSettings')
    add(w, U.CanvasPanel, 'Root', '', var=False)
    dim = _btn(w, 'Btn_SwOutside', 'Root', '000000')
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
    box(w, 'Bx_Sw', 'Sc_TextSize', None, None, fill=False, pad=6)
    _sz(w, 'Sz_SwHdr', 'Bx_Sw_In', None, 22, pad=(0, 0, 0, 4), h='Fill')
    _bdr(w, 'Bdr_SwHdr', 'Sz_SwHdr', GOLD, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
    _hb(w, 'Row_SwHdr', 'Bdr_SwHdr', h='Fill', v='Center')
    _t(w, 'Txt_SwTitle', 'Row_SwHdr', FONTS[2], DARKTXT, label='Ship settings', fill=1.0, h='Fill', v='Center', pad=(6, 0, 0, 0))
    _sz(w, 'Sz_SwX', 'Row_SwHdr', 22, 18, pad=(0, 0, 2, 0), v='Center')
    icon_button(w, 'Btn_SwClose', 'Sz_SwX', None, None, 'Txt_SwClose', 'X', hex=DANGER, h='Fill', v='Fill')
    x = _find(w, 'Txt_SwClose'); f = x.get_editor_property('font'); f.set_editor_property('size', FONTS[0]); x.set_editor_property('font', f)
    x.set_editor_property('color_and_opacity', slate_color(lin('FFFFFF')))
    slot(x, pad=(0, 0, 0, 0), h='Center', v='Center')
    # fixed header above the scroll: message, category buttons (+dot), footer
    _t(w, 'Txt_SwMsg', 'Bx_Sw_In', FONTS[1], 'E0A040', label='', pad=(0, 0, 0, 4))
    _find(w, 'Txt_SwMsg').set_editor_property('visibility', U.SlateVisibility.COLLAPSED)  # Lua shows it only when there is a message
    # one shared scroll, one static panel per category
    _sz(w, 'Sz_SwW', 'Bx_Sw_In', SW_W, None, h='Fill')
    _sz(w, 'Sz_SwSb', 'Sz_SwW', None, None, h='Fill')
    fixh(_find(w, 'Sz_SwSb'), SW_SB_H)
    add(w, U.ScrollBox, 'Sb_Sw', 'Sz_SwSb', True)
    _vb(w, 'Col_Sw', 'Sb_Sw', var=True, h='Fill')
    _vb(w, 'Pnl_Main', 'Col_Sw', var=True, h='Fill')
    menu_rows(w, 'Pnl_Main', MENU)
    sized_button(w, 'Btn_SsReset', 'Pnl_Main', 'Txt_SsReset', 'Reset all to group', 200, 28, DANGER, FONTS[0], 'FFFFFF', h='Left', pad=(0, 12, 0, 0))
    _vb(w, 'Pnl_Role', 'Col_Sw', var=True, h='Fill')
    page_hdr(w, 'Role', 'Role')
    menu_rows(w, 'Pnl_Role', SUBMENU)
    for cap, title, srcs in PAGES2:
        pnl = 'Pnl_' + cap
        _vb(w, pnl, 'Col_Sw', var=True, h='Fill')
        page_hdr(w, cap, title)
        for p, pred in srcs:
            for k, label, t, lo, hi in ROWS[p]:
                if not pred(k):
                    continue
                if p == 'Fuel' and k.endswith('On'):
                    fuel_sep(w, pnl, k[:-2])  # line between fuel kinds
                if p == 'Fuel' and k.endswith('Upto'):
                    continue  # built inside the Below row
                if p == 'Fuel' and k.endswith('Below'):
                    fuel_reserve(w, pnl, k[:-5], lo, hi)
                    continue
                wired_row(w, pnl, p, k, label, t, lo, hi)
        if cap == 'Mine':
            set_block(w, pnl, 'Col_SsOres', 'Txt_SsOresHdr', 'Allowed ores', ORES, 'Ore', True)
        elif cap == 'Clean':
            set_block(w, pnl, 'Col_SsKinds', 'Txt_SsKindsHdr', 'Cleaner collects', KINDS, 'Kinds', False)
        elif cap == 'Esc':  # moved 1:1 from the old Role page
            for k, label in ROLE_ROWS:
                field(w, 'Role' + k + 'Sel', pnl, label, 'select', row='Row_SsRole' + k, lbl='Txt_SsLblRole%s' % k, ctl='Sel_SsRole' + k, txt='Txt_SelSsRole' + k, sel_px=170)
            _hb(w, 'Row_SsRoleBtns', pnl, var=True, h='Fill', pad=(0, 4, 0, 4))
            sized_button(w, 'Btn_SsCopyGroup', 'Row_SsRoleBtns', 'Txt_SsCopyGroup', 'Copy to group', 150, 24, BUTTON, FONTS[0], v='Center', pad=(0, 0, 6, 0))
            sized_button(w, 'Btn_SsResetGroup', 'Row_SsRoleBtns', 'Txt_SsResetGroup', 'Reset to group', 160, 24, BUTTON, FONTS[0], v='Center')
    for cap in ['Role'] + [c for c, _, _ in PAGES2]:  # only the main list shows at start; Lua flips Visibility
        _find(w, 'Pnl_' + cap).set_editor_property('visibility', U.SlateVisibility.COLLAPSED)
    save(w)
    chk =U.load_asset(uew.OUT + '/WBP_FleetShipSettings')

    def count(x):
        return 1 + sum(count(x.get_child_at(i)) for i in range(x.get_children_count())) if hasattr(x, 'get_children_count') else 1
    print('RB NODECOUNT WBP_FleetShipSettings', count(_find(chk, 'Root')))
    miss = [n for n, k in manifest() if not _find(chk, n)]
    print('SHIPWIN missing', len(miss), miss)


main_build()
