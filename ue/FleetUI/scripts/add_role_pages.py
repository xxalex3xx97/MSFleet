"""Role page + Escort page content for the Fleet window /Game/FleetUI/WBP_FleetWindow. Runs AFTER add_fleet_window.py (imported by it at the end; tabs, Pnl_PageRole, Pnl_PageEscort, row WBPs).
Only composes uicomp.py factories. Idempotent (factories return existing widgets). Missing widgets -> printed and skipped.
Run: normally via add_fleet_window.py (UnrealEditor-Cmd <uproject> -ExecutePythonScript=add_fleet_window.py -unattended -nullrhi, editor closed). Not run by the build.

ROLE PAGE (Pnl_PageRole = VBox): Sz_RlSubTabs(22) > Row_RlSubTabs { Btn_RlTab<Role> + Txt_RlTab<Role> } | Ov_RlCards (Overlay, fill 1) { Row_RoleCards { Pnl_Rl<Role> x5 } ; Ovl_MineBlock (Border black a0.7, Visible, default Collapsed) > Txt_MineBlock (red, bold 28, centred) } | Sz_RlFooter(44) > Bdr_RlFooter > Row_RlFooter { Sz_RlEstop > Btn_RlEmergencyStop + Txt_RlEmergencyStop ; Sz_RlDiv (1x24 divider) ; Btn_RlRecall (Img_RlRecall, Txt_RlRecall 'Recall to me') ; Btn_RlHold (Img_RlHold, Txt_RlHold) ; spacer ; Btn_RlDefault (gold, Txt_RlDefault 'Set as default') }
  <Role> in order: Mine Haul Defend Attack Escort. Pnl_RlMine visible, the other four Collapsed by default (Lua toggles Pnl_Rl<Role> visibility + paints Btn_RlTab<Role>).
  Escort page footer (Pnl_PageEscort, below Row_FlEscBody): Sz_EsFooter(44) > Bdr_EsFooter > Row_EsFooter { Btn_EsEmergencyStop + Txt_EsEmergencyStop, spacer, Txt_EsMsg (var, 10 px E0A040, message), Btn_EsUnselectTarget + Txt_EsUnselectTarget }.
  The shared Bdr_FlActionBar is NOT touched: Lua hides it on the Role + Escort tabs and shows it on the Fleet tab.
CARD (every role; c = 'Rl'+Role, Mine: c='RlMine'): Pnl_<c> (VBox, var) > Bx_<c> box (Txt_<c>Title) > Bx_<c>_In { Sz_<c>Art(120) > Bdr_<c>Art(#121212) > Cv_<c>Art (art shapes Art_<c>_*) ; Sb_<c> (ScrollBox, fill) > Col_<c>Body }. Recall/Hold/Default are in the page footer.
  Sections (uicomp.section: Border OUTLINE > Border _Fill 3A3A3A > VBox _Col { Txt _Title gold ; Border _Line 3 px ; VBox _In }) named Sec_Rl<letter><Name>. Body: Txt_<c>Note, then Row_<c>Grid { Col_<c>L fill .5, Col_<c>R fill .5 } (Haul: no grid, sections directly in Col_RlHaulBody). Rows via field(): 28 px, label left / control right, Row_Rl<L><Key>, Txt_Rl<L><Key>Lbl, Sel_/Edt_/Chk_Rl<L><Key> (+ Txt_SelRl<L><Key>, select in SizeBox Sz_Rl<L><Key>).
  (fleet-integ: Haul card has no sections; Mine Operation = Radius, MiningDistance only.)
  Defend D: Sec_RlDGuard (Anchor Radius GiveUp Return) | Sec_RlDCombat (Pick Fight Flee) ; Attack A: Sec_RlATarget (Search SearchKm) | Sec_RlACombat (Pick Fight Flee Idle) ; Escort E: Sec_RlEEscort (Follow Slot Dist Warp) | empty ; Haul H: Sec_RlHRoute + Sec_RlHOptions (Chk_RlHRepeat 'Repeat route').
  HAUL ROUTE (now modal Pnl_Route, route_modal(): Sz_RtW > Col_RtBody, names unchanged; Chk_RlHRepeat and Btn_RtDone in it): Row_RlHHead (Txt_RlHHd<No|Dock|Act|Item|Amt|If|Sum>, Sz_RlHHdBtns spacer) ; Sz_RlHSteps (max 360) > Sb_RlHSteps > Col_RlHSteps > Bdr_RlHStepBg_i > Row_RlHStep_i (i=1..STEP_N=12, 28 px, Collapsed) { Sz_RlHStepNo_i(24) > Txt_RlHStepNo_i ; Sel_RlHStepDock_i (+Txt_SelRlHStepDock_i, fill 1.4) ; Sz_RlHStepAct_i(120) > Sel_RlHStepAct_i (+Txt_SelRlHStepAct_i) ; Sel_RlHStepItem_i (+Img_RlHStepItemImg_i 24, Txt_SelRlHStepItem_i, fill 1.0) ; Sz_RlHStepAmt_i(64x28) > Edt_RlHStepAmt_i ; Sz_RlHStepIf_i(64x28) > Btn_RlHStepIf_i > Txt_RlHStepIf_i ; Txt_RlHStepSum_i (fill 1.2) ; Sz_RlHStepUp_i/Dn_i/Del_i (28x28) > Btn_RlHStepUp_i/Dn_i/Del_i > Img_RlHStepUp_i / Img_RlHStepDn_i / Img_RlHStepDelImg_i (T_IconUp / T_IconDown / T_IconTrash 12) } ; Row_RlHStepOpt { Btn_RlHAddStep (Txt_RlHAddStep) ; Txt_RlHStepCount } ; Pnl_RlHCond (Collapsed): Txt_RlHCondTitle, Row_RlHCond1 { Chk_RlHCondOn, Txt_RlHCondOnLbl, Sz_RlHCondScope > Sel_RlHCondScope, Sel_RlHCondItem (+Img_RlHCondItemImg), Sz_RlHCondOp > Sel_RlHCondOp, Sz_RlHCondN > Edt_RlHCondN }, Row_RlHCond2 { Txt_RlHCondModeLbl, Sz_RlHCondMode > Sel_RlHCondMode }. Select text widgets: Txt_Sel<name without Sel_>.
  REMOVED (fleet-integ): Sec_RlHRoute/Sec_RlHOptions from the Haul card (moved to Pnl_Route); Mine RlMMaxRadius/RlMEnabled/RlMRepeat; Txt_RlMDockHdr_i is now inside Btn_RlMDockHdr_i in Sz_RlMDockHdr_i (collapsible).
  REMOVED: old Haul cargo/rules editor (Txt_RlHCargoHdr, Row_RlHAddCargo, Sz/Sb/Col_RlHItems, Row_RlHItem_i, Txt_RlHRulesHdr, Row_RlHRuleForm, Sz/Sb/Col_RlHRules, Row_RlHRule_i + children), Sel_RlHFrom/To (+Row_), Txt_RlMDocksHdr/OpHdr/FuelHdr (now section titles), Row_RlMWarpRange/WarpTripKm moved into Sec_RlMWarp.
MINE CARD (letter M): Row_RlMineCols { Col_RlMDocks (Sec_RlMDocks: Sz_RlMDocks (FIXED height MINE_LIST_H) > Col_RlMDockList > per slot i=1..DOCK_N(9): Txt_RlMDockHdr_i | Bdr_RlMDockBg_i > Row_RlMDock_i { Img_RlMDockOre_i, ChipB_i, ChipC_i ; Txt_RlMDockOre_i ; Btn_RlMDockName_i (inert plain-text holder, no background) > Txt_RlMDockName_i ; Txt_RlMDockKindLbl_i ; Btn_RlMDockDel_i ; Btn_RlMDockEdit_i } ; legend Row_RlMDockLegend ; Row_RlMDockPager { Btn_RlMDockPrev, Txt_RlMDockPage, Btn_RlMDockNext, Btn_RlMAddDock }) | Col_RlMOp (Sec_RlMOp: Row_RlM<F> + Edt_RlM<F> + Txt_RlM<F>Unit for Radius MiningDistance MaxRadius IdleSeconds WaitSeconds DockHoldLimit, Chk_RlMEnabled, Chk_RlMRepeat ; Sec_RlMFuel: Row_RlMFuel<G> (Hydrogen Warp Deuterium) + Txt_RlMNote ; Sec_RlMWarp: Row_RlMBelt (Sz_RlMBelt > Sel_RlMBelt + Txt_SelRlMBelt 'AUTO'), Row_RlMWarpRange, Row_RlMWarpTripKm, Row_RlMBeltBtns { Btn_RlMBeltPinned, Btn_RlMBeltWarp }) }.
MINERS TAB (Pnl_RlMine, replaces the Mine card body; names per planner SPECS NAME CONTRACT): Row_MnBody > Row_MnLeft > Sb_MnLeft > Col_MnLeft { Bx_MnJobs (Sz_MnJobs > Sb_MnJobs > Col_MnJobs > Bdr_MnJob_i i=1..9 > Col_MnJobCol_i {Row_MnJobHd_i [Txt_MnJobName_i, Btn_MnJobMinus_i, Btn_MnJobPlus_i], Txt_MnJobRate_i, Txt_MnJobSub_i, Txt_MnJobDock_i}; Row_MnJobsFoot [Btn_MnRebalance, Txt_MnJobsMsg]; Txt_MnJobsEmpty), Col_RlMOp, Col_RlMWarp } | Row_MnRight { Bx_MnMiners (Row_MnSummary [Txt_MnSummary, Txt_MnStuck], Row_MnChips [Btn_MnChip_1..8], Row_MnMHead, Dyn_MnMiners = WBP_FleetMinerRow, Txt_MnNoShips) ; Bx_MnFree (Row_MnFreeHead, Dyn_MnFree = WBP_FleetEscortRow) }. Footer: Btn_RlStartAll.
POOLED DOCK LINE 2 (General > Docks, per i=1..DOCK_N, under Row_RlMDock_i): Row_RlMDockCfg_i { Txt_RlMDockMax_i } (MAX/REAL; rate/auto/ports/belt moved to the dock edit panel, see add_fleet_window.py 7g) ; Docking settings Edt_RlMDockRetrySeconds, Edt_RlMRefuelStallSeconds.
ESCORT PAGE extras: Txt_FlEscEmpty (Collapsed; Lua shows when no ships escort), Txt_FlAssignedTitle (header text of 'Escorting you - N ships'), Btn_FlStopAll 238x24, rows Btn_FeAction 72x20 (cell 80), Btn_FeCog 24x20 (cell 30, last column; replaced the Select pin button), row root right margin 8, Btn_FtPick 52x20 (see add_fleet_window)."""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uew; uew.OUT = '/Game/FleetUI'
from uicomp import *
from uicomp import cap, fit, ellipsize, _clip, _collapse, _find, _hb, _vb, _sz, _img, _ship_img, _bdr, _t, _edit, _btn, _sel_btn, section

KINDS = {'sel': ('select', 'Sel_'), 'edit': ('number', 'Edt_'), 'check': ('check', 'Chk_')}
# role -> (letter, [(key, label, kind)]); widget names: Sel_/Edt_/Chk_Rl<letter><key>, Row_Rl<letter><key>, Txt_Rl<letter><key>Lbl, Txt_SelRl<letter><key>
ROLES = [
    ('Haul', 'H', [('Repeat', 'Repeat route', 'check')]),
    ('Defend', 'D', [('Anchor', 'Anchor', 'sel'), ('Radius', 'Engage radius R (km)', 'edit'), ('GiveUp', 'Give up past (km)', 'edit'),
                     ('Fight', 'Fight till the end', 'check'), ('Flee', 'Flee at hull below (%)', 'edit'), ('Pick', 'Pick target', 'sel'), ('Return', 'Return to anchor when clear', 'check')]),
    ('Attack', 'A', [('Search', 'Search area', 'sel'), ('SearchKm', 'Range (km)', 'edit'), ('Pick', 'Pick target', 'sel'), ('Fight', 'Fight till the end', 'check'), ('Flee', 'Flee at hull below (%)', 'edit'),
                     ('Idle', 'When no enemies', 'sel')]),
    ('Escort', 'E', [('Follow', 'Follow', 'sel'), ('Slot', 'Formation', 'sel'), ('Dist', 'Distance (m)', 'edit'), ('Warp', 'Warp with target', 'check')]),
]
ORDER = ['Mine', 'Haul', 'Defend', 'Attack', 'Escort']
NAMES = {'Mine': 'Miner', 'Haul': 'Hauler', 'Defend': 'Defender', 'Attack': 'Attacker', 'Escort': 'Escort'}  # display names; ids/widget names keep Mine/Haul/...
TITLES = {'General': 'General', 'Mine': 'Role: Miner','Defend': 'Role: Defender', 'Haul': 'Role: Hauler', 'Attack': 'Role: Attacker', 'Escort': 'Role: Escort (set up on the Escort tab)'}
# Mine operation fields (name suffix, label, unit suffix, kind)
MINE_OPS = [('Radius', 'Radius', 'm or km'), ('MiningDistance', 'Mining distance', 'm or km')]
WARP_OPS = [('WarpRange', 'Warp range', 'm or km')]  # in Sec_RlMWarp
GEN_DOCK_OPS = [('WaitSeconds', 'Wait seconds', 's'), ('DockHoldLimit', 'Dock hold limit', 's'), ('IdleSeconds', 'Idle seconds', 's'),
                ('WarpTripKm', 'Inside sector warp threshold', 'km'), ('DockRetrySeconds', 'Dock retry seconds', 's'),
                ('RefuelStallSeconds', 'Refuel stall seconds', 's')]  # in Sec_RlMDock (General tab)
MINE_CHECKS = []  # Mine Enabled/Repeat checks removed (loop in mine_card kept, runs zero times)
FUELS = ['Hydrogen', 'Warp', 'Deuterium']
DOCK_N = 10   # pooled dock slots per page = MINE_LIST_H // DOCK_SLOT_H (every slot, header or dock, is exactly DOCK_SLOT_H px tall so a full page fills the panel); = MC.PAGE_N
DOCK_SLOT_H = 52
MINE_LIST_H = 520  # Mine dock list fixed height px (estimate): Add dock button lines up with the bottom of the right column (Operation + Fuel + Warp ~610 px)
STEP_N = 12  # pooled Haul route step rows (must equal the Lua pool)
# role -> [(column L/R/None=full width, section name, title, [field keys])]; section widget = Sec_Rl<letter><name>
SECS = {'Defend': [('L', 'Guard', 'Guard', ['Anchor', 'Radius', 'GiveUp', 'Return']), ('R', 'Combat', 'Combat', ['Pick', 'Fight', 'Flee'])],
        'Attack': [('L', 'Target', 'Target area', ['Search', 'SearchKm']), ('R', 'Combat', 'Combat', ['Pick', 'Fight', 'Flee', 'Idle'])],
        'Escort': [('L', 'Escort', 'Escort', ['Follow', 'Slot', 'Dist', 'Warp'])],
        'Haul': []}  # Haul route + Repeat live in the Pnl_Route modal (route_modal), not in the Haul card
CLASSES = ['All', 'Miner', 'Hauler', 'Fighter', 'Frigate', 'Capital']
# icon textures that exist in Content/MiningUnitUI (no triangle texture exists: art uses rotated squares + thin lines); i_call/i_home/i_sel have no texture yet -> nearest existing
# escort list header cells: (key, label, px or None, fill)
ESC_HEAD = [('Holo', '', 40, None), ('Name', 'Ship', None, 1.1), ('Role', 'Role', 76, None), ('Doing', 'Doing now', None, 1.7),
            ('Hull', 'Hull', 140, None), ('Dist', 'Distance', 60, None), ('Log', '', 46, None), ('Act', '', 90, None), ('Cog', '', 30, None)]  # must equal the WBP_FleetEscortRow px (add_fleet_window.py)
# miners tab header cells (Row_MnMHead, same cell rule as ESC_HEAD); row = WBP_FleetMinerRow
MN_HEAD = [('Holo', '', 44, None), ('Name', 'Ship', None, 1.0), ('Ore', 'Ore', 72, None), ('Doing', 'Doing now', None, 1.2), ('Cargo', 'Cargo', 80, None),
           ('Fuel', 'Fuel/Warp', 80, None), ('Hull', 'Hull', 84, None), ('Dist', 'Dist', 56, None), ('Log', '', 48, None), ('Act', '', 246, None)]  # Act = Restart 80 + Docks 56 + Action 80 + Cog 30
MN_JOB_N = 9  # pooled mining job rows (= MN_JOB_N in miners_tab.lua)


def _ell(t):
    """single-line ellipsis text (no wrap), same as add_fleet_window._ell"""
    t.set_editor_property('auto_wrap_text', False)
    try:
        t.set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)
    except Exception:
        pass
    return t


ART_BG, ART_GOLD, ART_A = '121212', 'F2B01E', 0.8


# header cells of OPTIONAL columns (opt= in LU.LISTS, listutil.lua): var=True so Lua collapses them with their row cells; same names in the *.NAMES lists
OPT_HEAD = ('Sz_MnHCargo', 'Sz_MnHFuel', 'Sz_MnHHull', 'Sz_MnHDist', 'Sz_MnFreeHHull', 'Sz_MnFreeHDist', 'Sz_GpAsgHHull', 'Sz_GpAsgHDist',
            'Sz_GpFreeHHull', 'Sz_GpFreeHDist', 'Sz_AtkSecHdAge', 'Sz_FlAsgHHull', 'Sz_FlAsgHDist', 'Sz_FlFreeHHull', 'Sz_FlFreeHDist')


def head(w, row, parent, prefix, cols=None):
    """column header row (10 AAAAAA) with the same widths as WBP_FleetEscortRow (cols=MN_HEAD for the miners row)"""
    _hb(w, row, parent, var=True, pad=(6, 0, 14, 2), h='Fill')  # right 14 = row 6 + root right margin 8
    for k, label, px, fill in cols or ESC_HEAD:
        if px:
            _sz(w, 'Sz_%s%s' % (prefix, k), row, px, None, var='Sz_%s%s' % (prefix, k) in OPT_HEAD)  # same px as the row cell, no gap (rows have none)
            _t(w, 'Txt_%s%s' % (prefix, k), 'Sz_%s%s' % (prefix, k), FONTS[1], 'AAAAAA', var=False, label=label)
        else:
            _t(w, 'Txt_%s%s' % (prefix, k), row, FONTS[1], 'AAAAAA', var=False, label=label, pad=(0, 0, 8, 0), fill=fill, h='Fill')


def maxh(sz, px):
    """SizeBox max desired height px (override flag name differs per build: try them all, print which stuck)"""
    sz.set_editor_property('max_desired_height', float(px))
    for flag in ('override_max_desired_height', 'b_override_max_desired_height', 'b_override_max_desired_height_override'):
        try:
            sz.set_editor_property(flag, True)
            return
        except Exception:
            pass
    print('MAXH flag not found for', sz.get_name())


def font_px(w, name, px):
    t = _find(w, name)
    f = t.get_editor_property('font'); f.set_editor_property('size', px); t.set_editor_property('font', f)


# ---- art primitives: Borders in a CanvasPanel, centred anchors, optional RenderTransform angle ----
def shape(w, name, cv, cx, cy, wd, ht, ang=0.0, hex=ART_GOLD, a=ART_A, r=0.0, pad=0):
    b = _bdr(w, name, cv, hex, (pad,) * 4)
    if r:
        b.set_editor_property('background', round_brush(lin(hex, a), r))
        b.set_editor_property('brush_color', lin('FFFFFF'))
    else:
        b.set_editor_property('brush_color', lin(hex, a))
    b.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(cx, cy, wd, ht), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)),
                                                           alignment=U.Vector2D(0.5, 0.5)))
    if ang:
        b.set_editor_property('render_transform', U.WidgetTransform(translation=U.Vector2D(0, 0), scale=U.Vector2D(1, 1), shear=U.Vector2D(0, 0), angle=float(ang)))
    return b


def ring(w, name, cv, cx, cy, wd, ht, ang=0.0, rim=2, r=0.0):
    """outlined shape: gold outer Border (pad rim) + dark inner Border"""
    shape(w, name, cv, cx, cy, wd, ht, ang, r=r, pad=rim)
    i = _bdr(w, name + '_In', name, ART_BG, (0, 0, 0, 0), h='Fill', v='Fill')
    if r > rim:
        i.set_editor_property('background', round_brush(lin(ART_BG), r - rim))
        i.set_editor_property('brush_color', lin('FFFFFF'))


def line(w, name, cv, cx, cy, ln, th, ang=0.0, a=ART_A):
    return shape(w, name, cv, cx, cy, ln, th, ang, a=a)


def seg(w, name, cv, x0, y0, x1, y1, th=2):
    """thin line from (x0,y0) to (x1,y1)"""
    line(w, name, cv, (x0 + x1) / 2.0, (y0 + y1) / 2.0, math.hypot(x1 - x0, y1 - y0), th, math.degrees(math.atan2(y1 - y0, x1 - x0)))


def chevron(w, name, cv, ax, ay, ln, th):
    """up-pointing chevron with apex (ax, ay): two arms at 45 deg"""
    a = ln / 2.0 * 0.7071
    line(w, name + 'L', cv, ax - a, ay + a, ln, th, -45)
    line(w, name + 'R', cv, ax + a, ay + a, ln, th, 45)


def art_mine(w, cv, c):
    ring(w, 'Art_%s_Gem' % c, cv, 35, 0, 40, 40, 45)
    shape(w, 'Art_%s_GemCore' % c, cv, 35, 0, 14, 14, 45)
    for k, d in enumerate((-26, 0, 26)):  # beams: from the left, converging on the gem's left corner (7, 0)
        seg(w, 'Art_%s_Beam%d' % (c, k + 1), cv, -85, d, 7, 0)


def art_haul(w, cv, c):
    ring(w, 'Art_%s_Box' % c, cv, -40, 4, 56, 44, 0, rim=2, r=3)
    line(w, 'Art_%s_Lid' % c, cv, -40, -6, 56, 2)
    line(w, 'Art_%s_Tape' % c, cv, -40, -14, 2, 10)
    line(w, 'Art_%s_Shaft' % c, cv, 38, 4, 56, 3)
    line(w, 'Art_%s_HeadU' % c, cv, 60, -2, 20, 3, 40)
    line(w, 'Art_%s_HeadD' % c, cv, 60, 10, 20, 3, -40)


def art_defend(w, cv, c):
    shape(w, 'Art_%s_Top' % c, cv, 0, -12, 52, 40, r=8)
    shape(w, 'Art_%s_Tip' % c, cv, 0, 8, 37, 37, 45)
    shape(w, 'Art_%s_TopIn' % c, cv, 0, -12, 46, 34, hex=ART_BG, a=1.0, r=5)
    shape(w, 'Art_%s_TipIn' % c, cv, 0, 8, 31, 31, 45, hex=ART_BG, a=1.0)
    shape(w, 'Art_%s_Mark' % c, cv, 0, -4, 12, 12, 45)


def art_attack(w, cv, c):
    ring(w, 'Art_%s_Ring' % c, cv, 0, 0, 60, 60, 0, rim=2, r=30)
    ring(w, 'Art_%s_Ring2' % c, cv, 0, 0, 28, 28, 0, rim=2, r=14)
    shape(w, 'Art_%s_Dot' % c, cv, 0, 0, 6, 6, r=3)
    for n, (x, y, ww, hh) in (('TickT', (0, -33, 2, 20)), ('TickB', (0, 33, 2, 20)), ('TickL', (-33, 0, 20, 2)), ('TickR', (33, 0, 20, 2))):
        shape(w, 'Art_%s_%s' % (c, n), cv, x, y, ww, hh)


def art_escort(w, cv, c):
    chevron(w, 'Art_%s_Lead' % c, cv, 0, -30, 56, 4)
    chevron(w, 'Art_%s_Lead2' % c, cv, 0, -14, 56, 4)
    for n, (x, y) in (('A', (-42, 6)), ('B', (42, 6)), ('C', (-76, 26)), ('D', (76, 26))):
        chevron(w, 'Art_%s_W%s' % (c, n), cv, x, y, 24, 3)


ART = {'Mine': art_mine, 'Haul': art_haul, 'Defend': art_defend, 'Attack': art_attack, 'Escort': art_escort}


def art_band(w, parent, role):
    c = 'Rl' + role if role != 'Mine' else 'RlMine'
    _sz(w, 'Sz_%sArt' % c, parent, None, 120, h='Fill', pad=(0, 0, 0, 6))
    _bdr(w, 'Bdr_%sArt' % c, 'Sz_%sArt' % c, ART_BG, (0, 0, 0, 0), h='Fill', v='Fill')
    add(w, U.CanvasPanel, 'Cv_%sArt' % c, 'Bdr_%sArt' % c, False)
    ART[role](w, 'Cv_%sArt' % c, c)


def card_shell(w, parent, role):
    """Pnl_<c> > Bx_<c> > In { art ; Sb_<c> > Col_<c>Body }; returns (c, body name). Recall/Hold/Default now live in the page footer (footer())."""
    c = 'Rl' + role
    _vb(w, 'Pnl_' + c, parent, var=True, fill=1.0, h='Fill', v='Fill')
    slot(box(w, 'Bx_' + c, 'Pnl_' + c, TITLES[role], 'Txt_%sTitle' % c, INSET, 5, fill=True), fill=1.0, h='Fill', v='Fill')
    inn = 'Bx_%s_In' % c
    if role in ART:  # General card has no art band
        art_band(w, inn, role)
    sb = add(w, U.ScrollBox, 'Sb_' + c, inn, True)
    slot(sb, fill=1.0, h='Fill', v='Fill')
    _vb(w, 'Col_%sBody' % c, 'Sb_' + c)
    return c, 'Col_%sBody' % c


def route_editor(w, R, steps_h=520):
    """Haul route editor inside R (route_modal passes Col_RtBody): Row_RlHHead ; Sz_RlHSteps > Sb_RlHSteps > Col_RlHSteps > Bdr_RlHStepBg_i > Row_RlHStep_i (1..STEP_N, Collapsed) ; Row_RlHStepOpt ; Pnl_RlHCond (collapsed)"""
    h = 'Row_RlHHead'
    _hb(w, h, R, var=True, h='Fill', pad=(0, 0, 0, 2))
    for k, label, wd, fill in (('No', '#', 24, None), ('Dock', 'Target dock', None, 1.4), ('Act', 'Action', 120, None), ('Item', 'Item', None, 1.0), ('Amt', 'Amount', 64, None), ('If', 'Condition', 64, None), ('Btns', '', 88, None)):  # no Sum column: the summary sentence is the 2nd line of each step
        if wd:
            _sz(w, 'Sz_RlHHd' + k, h, wd, None, pad=(0, 0, 2, 0))
            _t(w, 'Txt_RlHHd' + k, 'Sz_RlHHd' + k, FONTS[1], 'AAAAAA', var=False, label=label, pad=(8 if k == 'Act' else 0, 0, 0, 0))
        else:
            _t(w, 'Txt_RlHHd' + k, h, FONTS[1], 'AAAAAA', var=False, label=label, pad=(8, 0, 2, 0), fill=fill, h='Fill')
    _sz(w, 'Sz_RlHSteps', R, None, None, h='Fill')
    maxh(_find(w, 'Sz_RlHSteps'), steps_h)
    add(w, U.ScrollBox, 'Sb_RlHSteps', 'Sz_RlHSteps', True)
    _vb(w, 'Col_RlHSteps', 'Sb_RlHSteps', var=True)
    for i in range(1, STEP_N + 1):  # 28 px pooled rows, Lua shows with vis 0; Bdr_RlHStepBg_i is tinted 33291A by Lua on the selected step
        bg = _bdr(w, 'Bdr_RlHStepBg_%d' % i, 'Col_RlHSteps', '33291A', (0, 0, 0, 0), var=True, h='Fill')
        bg.set_editor_property('brush_color', lin('33291A', 0.0))
        r = 'Row_RlHStep_%d' % i
        _vb(w, 'Col_RlHStepCol_%d' % i, 'Bdr_RlHStepBg_%d' % i, var=True, h='Fill')  # two lines: the step row, then its plain-language summary
        _hb(w, r, 'Col_RlHStepCol_%d' % i, var=True, h='Fill')
        _sz(w, 'Sz_RlHStepNo_%d' % i, r, 24, None, pad=(0, 0, 2, 0), v='Center')
        _t(w, 'Txt_RlHStepNo_%d' % i, 'Sz_RlHStepNo_%d' % i, FONTS[0], DIM, label=str(i), h='Left', v='Center')
        _sel_btn(w, 'Sel_RlHStepDock_%d' % i, 'Txt_SelRlHStepDock_%d' % i, r, 'Dock (Station)', pad=(0, 0, 2, 0), fill=1.4, h='Fill', v='Fill')
        sel_z(w, 'RlHStepAct_%d' % i, r, 120, 'Action')
        _sel_btn(w, 'Sel_RlHStepItem_%d' % i, 'Txt_SelRlHStepItem_%d' % i, r, 'Item', img_name='Img_RlHStepItemImg_%d' % i, pad=(0, 0, 2, 0), fill=1.0, h='Fill', v='Fill')
        _sz(w, 'Sz_RlHStepAmt_%d' % i, r, 64, 28, pad=(0, 0, 2, 0), v='Center')
        _edit(w, 'Edt_RlHStepAmt_%d' % i, 'Sz_RlHStepAmt_%d' % i).set_editor_property('text', U.Text('0'))
        _sz(w, 'Sz_RlHStepIf_%d' % i, r, 64, 28, pad=(0, 0, 2, 0), v='Center')
        _btn(w, 'Btn_RlHStepIf_%d' % i, 'Sz_RlHStepIf_%d' % i, BUTTON, h='Fill', v='Fill')
        _t(w, 'Txt_RlHStepIf_%d' % i, 'Btn_RlHStepIf_%d' % i, FONTS[1], DIM, label='IF +', h='Center', v='Center')
        for k, icon in (('Up', 'T_IconUp'), ('Dn', 'T_IconDown'), ('Del', 'T_IconTrash')):
            icon_only(w, 'Sz_RlHStep%s_%d' % (k, i), 'Btn_RlHStep%s_%d' % (k, i), 'Img_RlHStep%s_%d' % (k, i) if k != 'Del' else 'Img_RlHStepDelImg_%d' % i, r, icon, pad=(0, 0, 0 if k == 'Del' else 2, 0))
        sm_ = _t(w, 'Txt_RlHStepSum_%d' % i, 'Col_RlHStepCol_%d' % i, FONTS[1], DIM, label='', pad=(30, 0, 4, 3), h='Fill')
        sm_.set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)
        sm_.set_editor_property('auto_wrap_text', False)
        _collapse(_find(w, r))
        _collapse(sm_)  # shown by Lua together with Row_RlHStep_i (an empty visible line would leave a gap on unused pool rows)
    o = 'Row_RlHStepOpt'
    _hb(w, o, R, var=True, h='Fill', pad=(0, 6, 0, 0))
    sized_button(w, 'Btn_RlHAddStep', o, 'Txt_RlHAddStep', 'Add step', 110, 28, GOLD, FONTS[0], DARKTXT, v='Center')
    sized_button(w, 'Btn_RlHClear', o, 'Txt_RlHClear', 'Remove all steps', 178, 28, DANGER, FONTS[0], 'FFFFFF', pad=(8, 0, 0, 0), v='Center')
    _t(w, 'Txt_RlHStepCount', o, FONTS[1], DIM, label='0 / %d' % STEP_N, pad=(10, 0, 0, 0), v='Center')
    for k_, icon_ in (('Up', 'T_IconUp'), ('Dn', 'T_IconDown')):  # step pages (Lua pages the pooled rows)
        _sz(w, 'Sz_RlHPg%s' % k_, o, 24, 28, pad=(10 if k_ == 'Up' else 2, 0, 0, 0), v='Center')
        _btn(w, 'Btn_RlHPg%s' % k_, 'Sz_RlHPg%s' % k_, BUTTON, h='Fill', v='Fill')
        slot(_img(w, 'Img_RlHPg%s' % k_, 'Btn_RlHPg%s' % k_, icon_, 12), h='Center', v='Center')
    _t(w, 'Txt_RlHPage', o, FONTS[1], DIM, label='', pad=(8, 0, 0, 0), v='Center')
    # condition editor of the step whose IF is pressed (Lua shows it)
    P = 'Pnl_RlHCond'
    _vb(w, P, R, var=True, h='Fill', pad=(0, 8, 0, 0))
    _t(w, 'Txt_RlHCondTitle', P, FONTS[0], ACCENT, label='Condition for step 1', pad=(0, 0, 0, 4))
    _hb(w, 'Row_RlHCond1', P, h='Fill', pad=(0, 2, 0, 2))
    c1 = 'Row_RlHCond1'
    slot(add(w, U.CheckBox, 'Chk_RlHCondOn', c1, True), v='Center')
    _t(w, 'Txt_RlHCondOnLbl', c1, FONTS[0], TEXT, label='Only if', pad=(6, 0, 8, 0), v='Center')
    sel_z(w, 'RlHCondScope', c1, 150, 'Scope')
    _sel_btn(w, 'Sel_RlHCondItem', 'Txt_SelRlHCondItem', c1, 'Item', img_name='Img_RlHCondItemImg', pad=(0, 0, 2, 0), fill=1.0, h='Fill', v='Center')
    sel_z(w, 'RlHCondOp', c1, 130, '<')
    _sz(w, 'Sz_RlHCondN', c1, 70, 28, v='Center')
    _edit(w, 'Edt_RlHCondN', 'Sz_RlHCondN').set_editor_property('text', U.Text('100'))
    _hb(w, 'Row_RlHCond2', P, h='Fill', pad=(0, 2, 0, 2))
    _t(w, 'Txt_RlHCondModeLbl', 'Row_RlHCond2', FONTS[0], TEXT, label='When false', pad=(0, 0, 8, 0), v='Center')
    sel_z(w, 'RlHCondMode', 'Row_RlHCond2', 220, 'Skip step')
    _collapse(_find(w, P))


def anchor(w, x0, y0, x1, y1):
    """CanvasPanel child: anchors (x0,y0)-(x1,y1), zero offsets (local copy of add_fleet_window.anchor)"""
    w.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(x0, y0), maximum=U.Vector2D(x1, y1)),
                                                           alignment=U.Vector2D(0, 0)))


def route_modal(w):
    """Haul route editor as modal Pnl_Route (z 4, under Pnl_Cond 5), opened by Btn_GpRoute on the Groups page. Same shell as Pnl_Cond.
    Body: Col_RtBody = route_editor (old Row_RlHHead/Sz_RlHSteps/Pnl_RlHCond names) + Chk_RlHRepeat ; Row_RtFoot { spacer, Btn_RtDone }. Idempotent."""
    if _find(w, 'Pnl_Route'):
        return
    rm = add(w, U.CanvasPanel, 'Pnl_Route', 'Root', True)
    anchor(rm, 0.0, 0.0, 1.0, 1.0)
    rdim = _btn(w, 'Btn_RtOutside', 'Pnl_Route', '000000')
    rdim.set_editor_property('widget_style', button_style(round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0), round_brush(lin('000000', 0.55), 0.0)))
    anchor(rdim, 0.0, 0.0, 1.0, 1.0)
    box(w, 'Bx_Rt', 'Pnl_Route', None, None, fill=False, pad=6)
    _bc = _find(w, 'Bx_Rt')
    _bc.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, 0, 0), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))
    _bc.slot.set_editor_property('auto_size', True)
    _sz(w, 'Sz_RtHdr', 'Bx_Rt_In', None, 22, pad=(0, 0, 0, 4), h='Fill')
    _bdr(w, 'Bdr_RtHdr', 'Sz_RtHdr', GOLD, (0, 0, 0, 0), var=True, h='Fill', v='Fill')
    _hb(w, 'Row_RtHdr', 'Bdr_RtHdr', h='Fill', v='Center')
    _t(w, 'Txt_RtTitle', 'Row_RtHdr', FONTS[2], DARKTXT, label='Convoy route', fill=1.0, h='Fill', v='Center', pad=(6, 0, 0, 0))
    _sz(w, 'Sz_RtX', 'Row_RtHdr', 22, 18, pad=(0, 0, 2, 0), v='Center')
    icon_button(w, 'Btn_RtClose', 'Sz_RtX', None, None, 'Txt_RtClose', 'X', hex=DANGER, h='Fill', v='Fill')
    font_px(w, 'Txt_RtClose', FONTS[0])
    _find(w, 'Txt_RtClose').set_editor_property('color_and_opacity', slate_color(lin('FFFFFF')))
    slot(_find(w, 'Txt_RtClose'), pad=(0, 0, 0, 0), h='Center', v='Center')
    _sz(w, 'Sz_RtW', 'Bx_Rt_In', 940, None, h='Fill')
    _vb(w, 'Col_RtBody', 'Sz_RtW', h='Fill', v='Fill')
    route_editor(w, 'Col_RtBody', 440)
    field(w, 'RlHRepeat', 'Col_RtBody', 'Repeat route', 'check', lbl='Txt_RlHRepeatLbl', ctl='Chk_RlHRepeat')
    _hb(w, 'Row_RtFoot', 'Col_RtBody', var=True, h='Fill', pad=(0, 6, 0, 0))
    _sz(w, 'Row_RtFoot_Sp', 'Row_RtFoot', None, None, fill=1.0)
    sized_button(w, 'Btn_RtDone', 'Row_RtFoot', 'Txt_RtDone', 'Done', 90, 28, GOLD, FONTS[1], DARKTXT, v='Center')
    _collapse(rm)
    rm.slot.set_editor_property('z_order', 4)


def role_card(w, parent, role, letter, fields):
    c, body = card_shell(w, parent, role)
    _t(w, 'Txt_%sNote' % c, body, FONTS[1], 'E0A040', var=False, label='%s orders are not active yet' % role, pad=(0, 0, 0, 4))
    if letter != 'H':  # two equal columns, gap 8; Haul = one full-width column
        _hb(w, 'Row_%sGrid' % c, body, h='Fill')
        _vb(w, 'Col_%sL' % c, 'Row_%sGrid' % c, pad=(0, 0, 4, 0), fill=0.5, h='Fill', v='Fill')
        _vb(w, 'Col_%sR' % c, 'Row_%sGrid' % c, pad=(4, 0, 0, 0), fill=0.5, h='Fill', v='Fill')
    fmap = dict((key, (label, kind)) for key, label, kind in fields)
    for col, nm, title, keys in SECS[role]:
        inn = section(w, 'Sec_Rl%s%s' % (letter, nm), body if col is None else 'Col_%s%s' % (c, col), title, pad=(0, 0, 0, 8), h='Fill')
        for key in keys:
            label, kind = fmap[key]
            k = 'Rl%s%s' % (letter, key)
            fk, pre = KINDS[kind]
            field(w, k, inn, label, fk, lbl='Txt_%sLbl' % k, ctl=pre + k, w_px=80)
        if letter == 'H' and nm == 'Route':
            route_editor(w, inn)
    if letter == 'A':
        _find(w, 'Edt_RlASearchKm').set_editor_property('text', U.Text('30'))
    return c


def num(w, k, label, unit, inn):  # number box + muted unit suffix
    field(w, k, inn, label, 'number', lbl='Txt_%sLbl' % k, ctl='Edt_' + k, w_px=80)
    _sz(w, 'Sz_%sUnit' % k, 'Row_' + k, 44, None, pad=(6, 0, 0, 0), v='Center')
    _t(w, 'Txt_%sUnit' % k, 'Sz_%sUnit' % k, FONTS[1], DIM, label=unit, v='Center')


def _plain(b):
    """Button -> plain text holder: no background (NoDraw), never hit-testable"""
    nb = U.SlateBrush(); nb.set_editor_property('draw_as', U.SlateBrushDrawType.NO_DRAW_TYPE)
    b.set_editor_property('widget_style', button_style(nb, nb, nb))
    b.set_editor_property('visibility', U.SlateVisibility.HIT_TEST_INVISIBLE)


def general_card(w, parent):
    c, body = card_shell(w, parent, 'General')
    _hb(w, 'Row_RlGenCols', body, h='Fill')
    _vb(w, 'Col_RlMDocks', 'Row_RlGenCols', pad=(0, 0, 4, 0), fill=0.5, h='Fill', v='Fill')
    _vb(w, 'Col_RlGenRight', 'Row_RlGenCols', pad=(4, 0, 0, 0), fill=0.5, h='Fill', v='Fill')
    # left: Docks section = dock per ore list + Add dock
    D = section(w, 'Sec_RlMDocks', 'Col_RlMDocks', 'Docks (dock per ore)', h='Fill')
    # legend line: swatch + short text per row colour (Lua paints Bdr_RlMDockBg_i with the same hexes)
    _hb(w, 'Row_RlMDockLegend', D, h='Fill', pad=(0, 0, 0, 4))
    for k, (hx, lab) in enumerate((('555A63', 'disabled (rate blank/0, Auto off)'), ('1F6B35', 'rate reached'), ('8A5A14', 'rate NOT reached'), ('2B2B2B', 'no rate'))):
        _sz(w, 'Sz_RlMDockLg%d' % k, 'Row_RlMDockLegend', 12, 12, pad=(0, 0, 4, 0), v='Center')
        _bdr(w, 'Bdr_RlMDockLg%d' % k, 'Sz_RlMDockLg%d' % k, hx, (0, 0, 0, 0))
        _t(w, 'Txt_RlMDockLg%d' % k, 'Row_RlMDockLegend', FONTS[1], DIM, var=False, label=lab, pad=(0, 0, 10, 0), v='Center')
    # paged pool (no ScrollBox): DOCK_N slots in a FIXED-height box; Lua fills them with group headers + docks (dock_model.lua pages)
    _sz(w, 'Sz_RlMDocks', D, None, MINE_LIST_H, h='Fill')
    _vb(w, 'Col_RlMDockList', 'Sz_RlMDocks', var=True)
    for i in range(1, DOCK_N + 1):
        _sz(w, 'Sz_RlMDockSlot_%d' % i, 'Col_RlMDockList', None, DOCK_SLOT_H, h='Fill')  # fixed-height slot: header text OR dock card, so DOCK_N slots fill the panel
        add(w, U.Overlay, 'Ov_RlMDockSlot_%d' % i, 'Sz_RlMDockSlot_%d' % i, False)
        _sz(w, 'Sz_RlMDockHdr_%d' % i, 'Ov_RlMDockSlot_%d' % i, None, 34, h='Fill', v='Bottom', pad=(0, 0, 0, 4))  # group header slot = collapsible button (Lua: vis 0 header / 1 dock)
        _btn(w, 'Btn_RlMDockHdr_%d' % i, 'Sz_RlMDockHdr_%d' % i, '3A3320', h='Fill', v='Fill')
        _t(w, 'Txt_RlMDockHdr_%d' % i, 'Btn_RlMDockHdr_%d' % i, FONTS[0], GOLD, h='Left', v='Center', pad=(8, 0, 0, 0))
        _collapse(_find(w, 'Sz_RlMDockHdr_%d' % i))
        bg = 'Bdr_RlMDockBg_%d' % i
        _bdr(w, bg, 'Ov_RlMDockSlot_%d' % i, '2B2B2B', (6, 2, 6, 2), var=True, h='Fill', v='Fill')
        slot(_find(w, bg), pad=(0, 0, 0, 4))  # 4 px gap under each card = separator gap
        _vb(w, 'Col_RlMDockBox_%d' % i, bg)
        r = 'Row_RlMDock_%d' % i  # line 1: ore chips (3 icons) + ore text, name (button = open edit), kind label, Del
        _hb(w, r, 'Col_RlMDockBox_%d' % i, var=True, h='Fill')
        for c, nm in enumerate(('Img_RlMDockOre_%d' % i, 'Img_RlMDockChipB_%d' % i, 'Img_RlMDockChipC_%d' % i)):
            _sz(w, 'Sz_RlMDockChip%d_%d' % (c, i), r, 24, 24, pad=(0, 0, 4, 0), v='Center')
            _ship_img(w, nm, 'Sz_RlMDockChip%d_%d' % (c, i), 24)
        _clip(_sz(w, 'Sz_RlMDockOreTxt_%d' % i, r, 70, None, v='Center'))
        _t(w, 'Txt_RlMDockOre_%d' % i, 'Sz_RlMDockOreTxt_%d' % i, FONTS[1], TEXT)
        _clip(_btn(w, 'Btn_RlMDockName_%d' % i, r, BUTTON, fill=1.0, h='Fill', v='Center', pad=(0, 0, 6, 0)))   # name = the fill column, clipped to its slot
        _ell(_t(w, 'Txt_RlMDockName_%d' % i, 'Btn_RlMDockName_%d' % i, FONTS[0], DIM, h='Left', v='Center'))
        _plain(_find(w, 'Btn_RlMDockName_%d' % i))  # the name is plain text now (the Edit button opens the edit panel)
        _clip(_sz(w, 'Sz_RlMDockKind_%d' % i, r, 130, None, pad=(0, 0, 6, 0), v='Center'))   # kind label: fixed 130 px cell, clipped (was auto width, overlapped the name)
        _ell(_t(w, 'Txt_RlMDockKindLbl_%d' % i, 'Sz_RlMDockKind_%d' % i, FONTS[1], DIM, label='', v='Center'))
        sized_button(w, 'Btn_RlMDockDel_%d' % i, r, 'Txt_RlMDockDelTxt_%d' % i, 'Del', 42, 20, v='Center')
        sized_button(w, 'Btn_RlMDockEdit_%d' % i, r, 'Txt_RlMDockEditTxt_%d' % i, 'Edit', 52, 20, pad=(4, 0, 0, 0), v='Center')
        r2 = 'Row_RlMDockCfg_%d' % i  # line 2 (ore docks): MAX / REAL text only
        _hb(w, r2, 'Col_RlMDockBox_%d' % i, var=True, h='Fill')
        _t(w, 'Txt_RlMDockMax_%d' % i, r2, FONTS[1], DIM, fill=1.0, h='Fill', v='Center', pad=(0, 0, 0, 0))
        _sz(w, 'Sz_RlMDockSep_%d' % i, 'Col_RlMDockBox_%d' % i, None, 1, pad=(0, 2, 0, 0), h='Fill')  # thin separator line at the bottom of each dock card
        _bdr(w, 'Bdr_RlMDockSep_%d' % i, 'Sz_RlMDockSep_%d' % i, '7A7F88', (0, 0, 0, 0))
        _collapse(_find(w, bg))
    _hb(w, 'Row_RlMDockPager', D, h='Fill', pad=(0, 6, 0, 0))
    sized_button(w, 'Btn_RlMDockPrev', 'Row_RlMDockPager', 'Txt_RlMDockPrev', '< Prev', 70, 28, v='Center')
    _t(w, 'Txt_RlMDockPage', 'Row_RlMDockPager', FONTS[1], DIM, label='', pad=(8, 0, 8, 0), v='Center')
    sized_button(w, 'Btn_RlMDockNext', 'Row_RlMDockPager', 'Txt_RlMDockNext', 'Next >', 70, 28, v='Center')
    sized_button(w, 'Btn_RlMAddDock', 'Row_RlMDockPager', 'Txt_RlMAddDock', '+ Add dock', 118, 28, GOLD, FONTS[0], DARKTXT, pad=(16, 0, 0, 0), v='Center')
    sized_button(w, 'Btn_RlMDockStation', 'Row_RlMDockPager', 'Txt_RlMDockStation', 'All stations', 126, 22, pad=(16, 0, 0, 0), v='Center')   # station selector (end of row: append-only, see main_build)
    # right: Docking (wait/hold/idle/trip) + Fuel
    G = section(w, 'Sec_RlMDock', 'Col_RlGenRight', 'Docking', pad=(0, 0, 0, 8), h='Fill')
    for key, label, unit in GEN_DOCK_OPS:
        num(w, 'RlM' + key, label, unit, G)
    _hb(w, 'Row_RlMPick', G, var=True, pad=(0, 3, 0, 3), h='Fill')  # global dock choice (Queue / Rotation / Least supplied / Manual)
    _t(w, 'Txt_RlMPickLbl', 'Row_RlMPick', FONTS[0], TEXT, var=False, label='Dock choice', fill=1.0, h='Left', v='Center')
    sized_button(w, 'Btn_RlMPickMode', 'Row_RlMPick', 'Txt_RlMPickMode', 'Rotation', 130, 22, v='Center')
    F = section(w, 'Sec_RlMFuel', 'Col_RlGenRight', 'Fuel', pad=(0, 0, 0, 8), h='Fill')
    for g in FUELS:
        k = 'RlMFuel' + g
        _hb(w, 'Row_' + k, F, var=True, pad=(0, 3, 0, 3), h='Fill')
        _sz(w, 'Sz_%sIco' % k, 'Row_' + k, 20, 20, pad=(0, 0, 6, 0), v='Center')
        _ship_img(w, 'Img_' + k, 'Sz_%sIco' % k, 20)
        _t(w, 'Txt_%sLbl' % k, 'Row_' + k, FONTS[0], TEXT, var=False, label=g, pad=(0, 0, 8, 0), fill=1.0, h='Left', v='Center')
        slot(add(w, U.CheckBox, 'Chk_%sOn' % k, 'Row_' + k, True), v='Center')
        for part, lab in (('Threshold', 'Threshold'), ('Amount', 'Amount')):
            _t(w, 'Txt_%s%sLbl' % (k, part), 'Row_' + k, FONTS[1], DIM, var=False, label=lab, pad=(10, 0, 4, 0), v='Center')
            _sz(w, 'Edt_%s%s_Sz' % (k, part), 'Row_' + k, 56, 22, v='Center')
            _edit(w, 'Edt_%s%s' % (k, part), 'Edt_%s%s_Sz' % (k, part))
    field(w, 'RlMRepair', F, 'Repair to full after refuel', 'check', lbl='Txt_RlMRepairLbl', ctl='Chk_RlMRepair')
    _t(w, 'Txt_RlMNote', F, FONTS[1], DIM, var=False, label='Tags in dock names and ship names keep working', pad=(0, 6, 0, 0))
    return c


def mine_card(w, parent):
    """Miners tab body (Pnl_RlMine, no card_shell). Layout + names: NAME CONTRACT in module docstring (MINERS TAB)."""
    _vb(w, 'Pnl_RlMine', parent, var=True, fill=1.0, h='Fill', v='Fill')
    _t(w, 'Txt_RlMineTitle', 'Pnl_RlMine', FONTS[2], GOLD, label='Role: Miner', pad=(0, 0, 0, 4))
    _hb(w, 'Row_MnBody', 'Pnl_RlMine', var=True, fill=1.0, h='Fill', v='Fill')
    # left column: one scroll = mining jobs + Operation + Warp management
    _vb(w, 'Row_MnLeft', 'Row_MnBody', var=True, pad=(0, 0, 12, 0), fill=0.32, h='Fill')
    slot(add(w, U.ScrollBox, 'Sb_MnLeft', 'Row_MnLeft', True), h='Fill', v='Fill')
    _vb(w, 'Col_MnLeft', 'Sb_MnLeft', var=True)
    # mining jobs: per-ore target rows (Lua fills MN_JOB_N rows), Rebalance, empty text
    box(w, 'Bx_MnJobs', 'Col_MnLeft', 'Mining jobs', 'Txt_MnJobsTitle')
    _sz(w, 'Sz_MnJobs', 'Bx_MnJobs_In', None, None, h='Fill')
    maxh(_find(w, 'Sz_MnJobs'), 250)
    slot(add(w, U.ScrollBox, 'Sb_MnJobs', 'Sz_MnJobs', True), h='Fill', v='Fill')
    _vb(w, 'Col_MnJobs', 'Sb_MnJobs', var=True)
    for i in range(1, MN_JOB_N + 1):
        bdr, c, r = 'Bdr_MnJob_%d' % i, 'Col_MnJobCol_%d' % i, 'Row_MnJobHd_%d' % i
        _bdr(w, bdr, 'Col_MnJobs', INSET, (6, 4, 6, 4), var=True, h='Fill')
        slot(_find(w, bdr), pad=(0, 0, 0, 3))  # gap between job cards
        _vb(w, c, bdr)
        _hb(w, r, c, h='Fill')
        _ell(_t(w, 'Txt_MnJobName_%d' % i, r, FONTS[0], TEXT, label='', fill=1.0, h='Fill', v='Center'))
        sized_button(w, 'Btn_MnJobMode_%d' % i, r, 'Txt_MnJobMode_%d' % i, 'Global', 96, 24, pad=(0, 0, 6, 0), v='Center')  # per-ore dock mode (cycles Global/Queue/Rotation/Least supplied/Manual)
        sized_button(w, 'Btn_MnJobMinus_%d' % i, r,'Txt_MnJobMinus_%d' % i, '-', 24, 22, v='Center')
        sized_button(w, 'Btn_MnJobPlus_%d' % i, r, 'Txt_MnJobPlus_%d' % i, '+', 24, 22, v='Center')
        _ell(_t(w, 'Txt_MnJobRate_%d' % i, c, FONTS[1], TEXT, label='', h='Fill'))
        _ell(_t(w, 'Txt_MnJobSub_%d' % i, c, FONTS[1], DIM, label='', h='Fill'))
        _ell(_t(w, 'Txt_MnJobDock_%d' % i, c, FONTS[1], DIM, label='', h='Fill'))
    _hb(w, 'Row_MnJobsFoot', 'Bx_MnJobs_In', var=True, h='Fill', pad=(0, 6, 0, 0))
    sized_button(w, 'Btn_MnRebalance', 'Row_MnJobsFoot', 'Txt_MnRebalance', 'Rebalance', 110, 28, GOLD, FONTS[0], DARKTXT, v='Center')
    _t(w, 'Txt_MnJobsMsg', 'Row_MnJobsFoot', FONTS[1], 'E0A040', label='', fill=1.0, h='Fill', v='Center', pad=(8, 0, 0, 0)).set_editor_property('auto_wrap_text', True)  # feedback line: up to 2 lines
    _t(w, 'Txt_MnRebHint', 'Bx_MnJobs_In', FONTS[1], DIM, var=False, label='Moves miners from spare ores to ores that are short. If nothing is short, spreads miners evenly over ores with docks.', pad=(0, 4, 0, 0), h='Fill').set_editor_property('auto_wrap_text', True)
    t = _t(w, 'Txt_MnJobsEmpty', 'Bx_MnJobs_In', FONTS[0], '9A9A9A', label='No mining jobs yet.', pad=(0, 8, 0, 8), h='Center')
    t.set_editor_property('justification', U.TextJustify.CENTER)
    _collapse(t)  # Lua shows it when there are no jobs
    # Operation (+ Enabled / Repeat), Warp management: same content as before, stacked under the jobs box
    _vb(w, 'Col_RlMOp', 'Col_MnLeft', h='Fill')
    O = section(w, 'Sec_RlMOp', 'Col_RlMOp', 'Operation', pad=(0, 0, 0, 8), h='Fill')
    for key, label, unit in MINE_OPS:
        num(w, 'RlM' + key, label, unit, O)
    for key, label in MINE_CHECKS:
        k = 'RlM' + key
        field(w, k, O, label, 'check', lbl='Txt_%sLbl' % k, ctl='Chk_' + k)
    _vb(w, 'Col_RlMWarp', 'Col_MnLeft', h='Fill')
    W = section(w, 'Sec_RlMWarp', 'Col_RlMWarp', 'Warp management', h='Fill')
    field(w, 'RlMBelt', W, 'Sector Selector', 'select', lbl='Txt_RlMBeltLbl', ctl='Sel_RlMBelt', txt='Txt_SelRlMBelt')
    _find(w, 'Txt_SelRlMBelt').set_editor_property('text', U.Text('AUTO'))
    for key, label, unit in WARP_OPS:
        num(w, 'RlM' + key, label, unit, W)
    # right column: miners table (summary, filter chips, header, rows) + free ships
    _vb(w, 'Row_MnRight', 'Row_MnBody', var=True, fill=0.68, h='Fill')
    box(w, 'Bx_MnMiners', 'Row_MnRight', 'Miners', 'Txt_MnMinersTitle')
    m = 'Bx_MnMiners_In'
    _hb(w, 'Row_MnSummary', m, var=True, h='Fill', pad=(0, 0, 0, 4))
    _t(w, 'Txt_MnSummary', 'Row_MnSummary', FONTS[0], TEXT, label='', fill=1.0, h='Fill', v='Center')
    _collapse(_t(w, 'Txt_MnStuck', 'Row_MnSummary', FONTS[0], 'E05050', label='', pad=(8, 0, 0, 0), v='Center'))  # Lua shows when stuck > 0
    _hb(w, 'Row_MnChips', m, var=True, h='Fill', pad=(0, 0, 0, 4))
    _t(w, 'Txt_MnChipLbl', 'Row_MnChips', FONTS[1], DIM, label='Filter', pad=(0, 0, 8, 0), v='Center')
    for i in range(1, 9):  # 8 pooled filter chips (Lua: all / problems / ores)
        sized_button(w, 'Btn_MnChip_%d' % i, 'Row_MnChips', 'Txt_MnChip_%d' % i, '', 70, 22, pad=(0, 0, 4, 0), v='Center')
    head(w, 'Row_MnMHead', m, 'MnH', cols=MN_HEAD)
    _gp_dyn(w, 'Dyn_MnMiners', m, 'WBP_FleetMinerRow')
    t = _t(w, 'Txt_MnNoShips', m, FONTS[0], '9A9A9A', label='No ships are mining. Add ships from the list below.', pad=(0, 16, 0, 16), h='Center')
    t.set_editor_property('justification', U.TextJustify.CENTER)
    _collapse(t)  # Lua shows it when there are no miners
    box(w, 'Bx_MnFree', 'Row_MnRight', 'Add to miners - free ships', 'Txt_MnFreeTitle')
    head(w, 'Row_MnFreeHead', 'Bx_MnFree_In', 'MnFreeH')
    _gp_dyn(w, 'Dyn_MnFree', 'Bx_MnFree_In', 'WBP_FleetEscortRow')
    return 'Pnl_RlMine'


def footer(w, pre, parent, extra=None, msg=None, role_btns=False, start_all=False):
    """44 px bar (pad 6): E-stop Sz_<pre>Estop 150x32 left; role_btns=True ('Rl'): 1x24 divider Sz_<pre>Div, Btn_<pre>Recall/Hold (icons, 32 high), start_all -> Btn_<pre>StartAll 'Start all' 96x32, spacer, Btn_<pre>Default (gold 110x32);
    extra=(btn, txt, label) -> spacer + [msg text widget (10, E0A040)] + button 130x32 on the right"""
    _sz(w, 'Sz_%sFooter' % pre, parent, None, 44, h='Fill')
    _bdr(w, 'Bdr_%sFooter' % pre, 'Sz_%sFooter' % pre, '262626', (8, 6, 8, 6), var=True, h='Fill', v='Fill')
    row = 'Row_%sFooter' % pre
    _hb(w, row, 'Bdr_%sFooter' % pre, var=True, h='Fill', v='Center')
    estop(w, pre, row, pad=(0, 0, 12 if role_btns else 0, 0))
    if role_btns:
        _sz(w, 'Sz_%sDiv' % pre, row, 1, 24, pad=(0, 0, 8, 0), v='Center')
        _bdr(w, 'Sz_%sDiv_Ln' % pre, 'Sz_%sDiv' % pre, '555555', (0, 0, 0, 0), h='Fill', v='Fill')
        for key, label, icon in (('Recall', 'Recall to me', 'T_IconUp'), ('Hold', 'Stop all', 'T_IconPause')):
            icon_button(w, 'Btn_%s%s' % (pre, key), row, icon, 'Img_%s%s' % (pre, key), 'Txt_%s%s' % (pre, key), label, 12, '333333', h_px=32, pad=(0, 0, 6, 0), v='Center')
            cap(w, 'Btn_%s%s' % (pre, key), 150)  # never wider than before; ellipsis + clipped
        if start_all:
            sized_button(w, 'Btn_%sStartAll' % pre, row, 'Txt_%sStartAll' % pre, 'Start all', 108, 32, '333333', FONTS[0], shrink=True, v='Center', pad=(0, 0, 6, 0))
        _sz(w, '%s_Sp' % row, row, None, None, fill=1.0)
        sized_button(w, 'Btn_%sDefault' % pre, row, 'Txt_%sDefault' % pre, 'Set as default', 158, 32, GOLD, FONTS[0], DARKTXT, shrink=True, v='Center')
    if extra:
        _sz(w, '%s_Sp' % row, row, None, None, fill=1.0)
        if msg:
            _t(w, msg, row, FONTS[1], 'E0A040', label='', pad=(0, 0, 12, 0), v='Center')
        sized_button(w, extra[0], row, extra[1], extra[2], 130, 32, '333333', FONTS[0], shrink=True, v='Center')


CB_N = 16  # pooled Combat rows = max section size in mods/FleetUI/Scripts/combat_settings.lua (largest 11 now; room for Tier A)
CB_ROW_H = 28
CB_SECS = ['Escort', 'Range', 'Aim', 'Drive', 'Safety', 'Attacker', 'Mining', 'Dev']


def combat_page(w):
    """Combat tab page Pnl_PageCombat (VBox): Txt_CbTitle, Txt_CbNote, Row_CbSecs { Btn_CbSec_s + Txt_CbSec_s (s=1..7) ; Btn_CbSecReset (Sz_CbSecReset) + Txt_CbSecReset }, Txt_CbMsg,
    Sz_CbPool(CB_N*28 px) > Col_CbRows > Row_CbRow_i (i=1..CB_N) { Txt_CbLbl_i (fill) ; Edt_CbVal_i_Sz(80x22) > Edt_CbVal_i ; Chk_CbVal_i ; Txt_CbUnit_i ; Txt_CbRange_i ; Sz_CbReset_i > Btn_CbReset_i > Txt_CbReset_i }.
    Generic pool: Lua fills/collapses rows from combat_settings.lua at runtime (all visible by default)."""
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


SEC_N = 5  # pooled Sectors rows on the Attackers tab (= SEC_N in group_tabs.lua)
SEC_HEAD = [('Name', 'Sector', None, 1.0), ('Cnt', 'Enemies', 60, None), ('Lvl', 'Danger', 90, None), ('Age', 'Age', 60, None), ('Scan', 'Scan', 52, None)]  # px = LU.LISTS.sec in listutil.lua (tests/test_fleet_columns.py compares)
GP_CL_N = 5  # pooled Clutter rows (= GP_CL_N in group_tabs.lua)
GP_FIELDS = [('A', 'km', 'Search km', 'number'), ('A', 'pick', 'Pick target', 'select'), ('A', 'fight', 'Fight till the end', 'check'),
             ('A', 'flee', 'Flee at hull %', 'number'), ('A', 'idle', 'When no enemies', 'select'),
             ('D', 'R', 'Radius km', 'number'), ('D', 'giveup', 'Give up km', 'number'), ('D', 'fight', 'Fight till the end', 'check'),
             ('D', 'flee', 'Flee at hull %', 'number'), ('D', 'pick', 'Pick target', 'select'), ('D', 'ret', 'Return to anchor', 'check'),
             ('H', 'sp', 'Spacing m', 'number'),
             ('A', 'warp', 'Warp to enemies', 'check'), ('D', 'loiter', 'When idle at anchor', 'select'), ('D', 'lkm', 'Loiter radius km (0 = auto)', 'number'),
             ('A', 'coop', 'Teammates', 'select'), ('A', 'emer', 'Emergency response', 'select'), ('A', 'warpkm', 'Warp trip km', 'select'), ('D', 'warpkm', 'Warp trip km', 'select'),
             ('C', 'ores', 'Collect ores', 'check'), ('C', 'shards', 'Collect relic shards', 'check'), ('C', 'cores', 'Collect relic cores', 'check')]


def _gp_dyn(w, dn, parent, row):
    if U.EditorAssetLibrary.does_asset_exist('%s/%s' % (uew.OUT, row)):
        dyn_list(w, dn, parent, row, spacing=2.0)
    else:
        print('MISSING row WBP:', row)


def sec_box(w):
    """Attackers 'Sectors' list (Bx_GpSectors in Row_GpLeft; Lua collapses it on the other tabs): header via head(), per-cell clipped slots, 5 pooled rows, pager"""
    box(w, 'Bx_GpSectors', 'Row_GpLeft', 'Sectors (enemy estimate)', 'Txt_GpSectorsTitle')
    c = 'Bx_GpSectors_In'
    # head() builds 'Sz_AtkSecHdAge' / 'Txt_AtkSecHdAge' (Lua hides the optional Age column + header cell)
    head(w, 'Row_AtkSecHead', c, 'AtkSecHd', SEC_HEAD)
    _vb(w, 'Col_AtkSecRows', c, var=True, h='Fill')
    for i in range(1, SEC_N + 1):
        r = 'Row_AtkSec_%d' % i
        _hb(w, r, 'Col_AtkSecRows', var=True, h='Fill', pad=(6, 2, 14, 2))
        _clip(_sz(w, 'Sz_AtkSecName_%d' % i, r, None, None, fill=1.0, h='Fill', v='Center'))
        _ell(_t(w, 'Txt_AtkSecName_%d' % i, 'Sz_AtkSecName_%d' % i, FONTS[0], TEXT, label='', h='Left', v='Center'))
        for k, px, hexc in (('Cnt', 60, TEXT), ('Lvl', 90, TEXT), ('Age', 60, DIM)):
            _clip(_sz(w, 'Sz_AtkSec%s_%d' % (k, i), r, px, None, v='Center'))
            _t(w, 'Txt_AtkSec%s_%d' % (k, i), 'Sz_AtkSec%s_%d' % (k, i), FONTS[0] if k != 'Age' else FONTS[1], hexc, label='', h='Left', v='Center')
        _clip(_sz(w, 'Sz_AtkSecScan_%d' % i, r, 52, None, v='Center'))
        sized_button(w, 'Btn_AtkSecScan_%d' % i, 'Sz_AtkSecScan_%d' % i, 'Txt_AtkSecScan_%d' % i, 'Scan', 52, 24, v='Center')
    _hb(w, 'Row_AtkSecPager', c, var=True, h='Fill', pad=(0, 6, 0, 0))
    sized_button(w, 'Btn_AtkSecPrev', 'Row_AtkSecPager', 'Txt_AtkSecPrev', '< Prev', 70, 28, v='Center')
    _t(w, 'Txt_AtkSecPage', 'Row_AtkSecPager', FONTS[1], DIM, label='1 / 1', pad=(8, 0, 8, 0), v='Center')
    sized_button(w, 'Btn_AtkSecNext', 'Row_AtkSecPager', 'Txt_AtkSecNext', 'Next >', 70, 28, v='Center')


# avoid-danger rows (Lua: danger_ui.lua): role -> parent box; Haul + Clean share Pnl_PageGroups (Lua shows the current tab's pair), rows are appended at the end of the box (after 'after' widgets)
DG_ROLES = [('Miner', 'Sec_RlMWarp_In', ()), ('Haul', 'Bx_GpSettings_In', ('Btn_GpRoute', 'Txt_GpStatus', 'Btn_GpEmpty')), ('Clean', 'Bx_GpSettings_In', ('Btn_GpRoute', 'Txt_GpStatus', 'Btn_GpEmpty')),
            ('Escort', 'Bx_FlFollowing_In', ('Btn_FlStopAll',))]
DG_KEYS = ['DgAvoid_Miner', 'DgLevel_Miner', 'DgAvoid_Haul', 'DgLevel_Haul', 'DgAvoid_Clean', 'DgLevel_Clean', 'DgAvoid_Escort', 'DgLevel_Escort']  # Row_/Chk_/Sel_/Txt_Sel<key>, label Txt_<key>_Lbl


def dg_rows(w):
    """Chk_DgAvoid_<Role> 'Avoid dangerous sectors' + Sel_DgLevel_<Role> 'Avoid at' per tab (idempotent)"""
    for role, parent, after in DG_ROLES:
        if parent == 'Bx_GpSettings_In' and _find(w, 'Sz_DgLevel_' + role):  # built at 130 before: match the 170 px sibling selectors
            _find(w, 'Sz_DgLevel_' + role).set_editor_property('width_override', 170.0)
        if not _find(w, parent):
            continue
        built = False
        if not _find(w, 'Row_DgAvoid_' + role):
            field(w, 'DgAvoid_' + role, parent, 'Avoid dangerous sectors', 'check')
            field(w, 'DgLevel_' + role, parent, 'Avoid at', 'select', sel_px=170 if parent == 'Bx_GpSettings_In' else 130)  # = sibling selectors of the box
            built = True
        if not _find(w, 'Txt_DgOwn_' + role):  # own-danger line + Clear button under the danger row (Lua danger_ui.lua sets the text / shows both; Collapsed by default)
            _collapse(_t(w, 'Txt_DgOwn_' + role, parent, FONTS[0], TEXT, label='', pad=(0, 2, 0, 2), h='Left'))
            sized_button(w, 'Btn_DgOwnClear_' + role, parent, 'Txt_DgOwnClear_' + role, 'Clear', 64, 24, pad=(0, 2, 0, 2), h='Left', v='Center')
            _collapse(_find(w, 'Btn_DgOwnClear_' + role))
            built = True
        if built:
            for n in after:
                uew.move_last(parent, w, n)


def wrap_left(w):
    """Attackers left column (Groups + 9 settings + Sectors) is taller than the fixed window: Row_GpLeft's children go into a ScrollBox Sb_GpLeft (idempotent; names unchanged)"""
    if _find(w, 'Sb_GpLeft') or not _find(w, 'Row_GpLeft'):
        return
    sb = add(w, U.ScrollBox, 'Sb_GpLeft', 'Row_GpLeft', True)
    slot(sb, fill=1.0, h='Fill', v='Fill')
    left = _find(w, 'Row_GpLeft')
    for n in ('Bx_GpGroups', 'Bx_GpSettings', 'Bx_GpClutter', 'Bx_GpSectors', 'Txt_AtkEmergency'):
        c = _find(w, n)
        if c:
            left.remove_child(c)
            sb.add_child(c)
            slot(c, pad=(0, 0, 8, 0), h='Fill')  # 8 right = scrollbar gutter


def group_page(w):
    """Groups page Pnl_PageGroups (Attackers/Defenders/Cleaners/Haulers share it; Lua paints per role). Left: Groups list + settings + Clutter (Cleaners); right: assigned + free ships; footer E-stop + Start + Hold."""
    P = 'Pnl_PageGroups'
    _hb(w, 'Row_GpBody', P, var=True, pad=(0, 6, 0, 0), fill=1.0, h='Fill', v='Fill')
    _vb(w, 'Row_GpLeft', 'Row_GpBody', var=True, pad=(0, 0, 16, 0), fill=0.4, h='Fill')
    _vb(w, 'Row_GpRight', 'Row_GpBody', var=True, fill=0.6, h='Fill')
    box(w, 'Bx_GpGroups', 'Row_GpLeft', 'Groups', 'Txt_GpGroupsTitle')
    _sz(w, 'Sz_GpGroups', 'Bx_GpGroups_In', None, None, h='Fill')
    maxh(_find(w, 'Sz_GpGroups'), 110)
    slot(add(w, U.ScrollBox, 'Sb_GpGroups', 'Sz_GpGroups', True), h='Fill', v='Fill')
    _gp_dyn(w, 'Dyn_GpGroups', 'Sb_GpGroups', 'WBP_FleetEscGroupRow')
    sized_button(w, 'Btn_GpNew', 'Bx_GpGroups_In', 'Txt_GpNew', '+ New group', 200, 28, GOLD, FONTS[0], DARKTXT, pad=(0, 4, 0, 0), h='Left')
    box(w, 'Bx_GpSettings', 'Row_GpLeft', 'Group settings', 'Txt_GpSetTitle')
    i = 'Bx_GpSettings_In'
    _t(w, 'Txt_GpTgtTitle', i, FONTS[1], DIM, label='', pad=(0, 0, 0, 2))      # Lua: "Hunting area" / "Anchor" / "Clean area" / "Route"
    field(w, 'GpTgt', i, 'Target', 'select', sel_px=170)                       # Row_GpTgt, Sel_GpTgt, Txt_SelGpTgt
    for L, k, label, kind in GP_FIELDS:                                        # Row_Gp<L>_<k>, Edt_/Sel_/Chk_Gp<L>_<k>, Txt_SelGp<L>_<k>
        field(w, 'Gp%s_%s' % (L, k), i, label, kind, sel_px=170)
    sized_button(w, 'Btn_GpRoute', i, 'Txt_GpRoute', 'Edit route', 238, 28, pad=(0, 4, 0, 0), h='Left')  # Haulers only (Lua); opens the route editor modal Pnl_Route (route_modal)
    _t(w, 'Txt_GpStatus', i, FONTS[1], DIM, label='', pad=(0, 4, 0, 0))        # live ship doing text (Attack/Defend) or convoy state (Haul)
    sized_button(w, 'Btn_GpEmpty', i, 'Txt_GpEmpty', 'Empty group', 238, 28, DANGER, FONTS[0], pad=(0, 4, 0, 0), h='Left')
    # Clutter box (Cleaners only; Lua collapses it): template = clean_clutter in cleaner-role-SPECS.md S5
    box(w, 'Bx_GpClutter', 'Row_GpLeft', 'Clutter (floating items per sector)', 'Txt_GpClutterTitle')
    c = 'Bx_GpClutter_In'
    _hb(w, 'Row_GpCHead', c, var=True, h='Fill', pad=(0, 0, 0, 4))
    _t(w, 'Txt_GpCHdName', 'Row_GpCHead', FONTS[1], DIM, label='Sector', fill=1.4, h='Left')
    _sz(w, 'Sz_GpCHdCnt', 'Row_GpCHead', 80, None)
    _t(w, 'Txt_GpCHdCnt', 'Sz_GpCHdCnt', FONTS[1], DIM, label='Floaters', h='Left')
    _sz(w, 'Sz_GpCHdDist', 'Row_GpCHead', 80, None)
    _t(w, 'Txt_GpCHdDist', 'Sz_GpCHdDist', FONTS[1], DIM, label='Distance', h='Left')
    _sz(w, 'Sz_GpCHdAct', 'Row_GpCHead', 90, None)  # header cell for the 90 px 'Clean here' button of each row
    _vb(w, 'Col_GpCRows', c, var=True, h='Fill')
    for n in range(1, GP_CL_N + 1):
        r = 'Row_GpCRow_%d' % n
        _hb(w, r, 'Col_GpCRows', var=True, h='Fill', pad=(0, 2, 0, 2))
        _t(w, 'Txt_GpCName_%d' % n, r, FONTS[0], TEXT, label='', fill=1.4, h='Left', v='Center')
        _sz(w, 'Sz_GpCCnt_%d' % n, r, 80, None, v='Center')
        _t(w, 'Txt_GpCCnt_%d' % n, 'Sz_GpCCnt_%d' % n, FONTS[0], TEXT, label='', h='Left', v='Center')
        _sz(w, 'Sz_GpCDist_%d' % n, r, 80, None, v='Center')
        _t(w, 'Txt_GpCDist_%d' % n, 'Sz_GpCDist_%d' % n, FONTS[1], DIM, label='', h='Left', v='Center')
        sized_button(w, 'Btn_GpCGo_%d' % n, r, 'Txt_GpCGo_%d' % n, 'Clean here', 108, 22, v='Center')
    _hb(w, 'Row_GpCPager', c, var=True, h='Fill', pad=(0, 6, 0, 0))
    sized_button(w, 'Btn_GpCPrev', 'Row_GpCPager', 'Txt_GpCPrev', '< Prev', 70, 28, v='Center')
    _t(w, 'Txt_GpCPage', 'Row_GpCPager', FONTS[1], DIM, label='1 / 1', pad=(8, 0, 8, 0), v='Center')
    sized_button(w, 'Btn_GpCNext', 'Row_GpCPager', 'Txt_GpCNext', 'Next >', 70, 28, v='Center')
    sized_button(w, 'Btn_GpCRefresh', 'Row_GpCPager', 'Txt_GpCRefresh', 'Refresh', 80, 28, pad=(12, 0, 0, 0), v='Center')
    _t(w, 'Txt_GpCEmpty', c, FONTS[1], 'E0A040', label='', pad=(0, 6, 0, 0))
    sec_box(w)
    box(w, 'Bx_GpAssigned', 'Row_GpRight', 'Group - 0 ships', 'Txt_GpAssignedTitle')
    head(w, 'Row_GpAsgHead', 'Bx_GpAssigned_In', 'GpAsgH')
    _gp_dyn(w, 'Dyn_GpAssigned', 'Bx_GpAssigned_In', 'WBP_FleetEscortRow')
    t = _t(w, 'Txt_GpNoShips', 'Bx_GpAssigned_In', FONTS[0], '9A9A9A', label='No ships in this group. Add ships from the list below.', pad=(0, 16, 0, 16), h='Center')
    t.set_editor_property('justification', U.TextJustify.CENTER)
    _collapse(t)  # Lua shows it when the group is empty
    box(w, 'Bx_GpFree', 'Row_GpRight', 'Add to group - free ships', 'Txt_GpFreeTitle')
    head(w, 'Row_GpFreeHead', 'Bx_GpFree_In', 'GpFreeH')
    _gp_dyn(w, 'Dyn_GpFree', 'Bx_GpFree_In', 'WBP_FleetEscortRow')
    footer(w, 'Gp', P, ('Btn_GpStart', 'Txt_GpStart', 'Start group'), msg='Txt_GpMsg')
    sized_button(w, 'Btn_GpHold', 'Row_GpFooter', 'Txt_GpHold', 'Stop group', 130, 32, '333333', FONTS[0], v='Center')


def main_build():
    main = U.load_asset(uew.OUT + '/WBP_FleetWindow')
    pr, pe = _find(main, 'Pnl_PageRole'), _find(main, 'Pnl_PageEscort')
    for n, x in (('Pnl_PageRole', pr), ('Pnl_PageEscort', pe)):
        if not x:
            print('MISSING (run add_fleet_window.py first):', n)

    if pr and not _find(main, 'Ov_RlCards'):
        _sz(main, 'Sz_RlSubTabs', 'Pnl_PageRole', None, 22, pad=(0, 0, 0, 6), h='Fill')
        _hb(main, 'Row_RlSubTabs', 'Sz_RlSubTabs', var=True, h='Fill', v='Fill')
        for i, role in enumerate(ORDER):
            tab(main, 'Btn_RlTab' + role, 'Txt_RlTab' + role, NAMES[role], parent='Row_RlSubTabs', clone=None, hex=GOLD if i == 0 else BUTTON, txt_hex=DARKTXT if i == 0 else TEXT)
            slot(_find(main, 'Btn_RlTab' + role), pad=(0, 0, 4, 0), v='Fill')
            slot(_find(main, 'Txt_RlTab' + role), pad=(14, 0, 14, 0), h='Center', v='Center')
        _ov = add(main, U.Overlay, 'Ov_RlCards', 'Pnl_PageRole', True); slot(_ov, fill=1.0, h='Fill', v='Fill')
        _hb(main, 'Row_RoleCards', 'Ov_RlCards', var=True, h='Fill', v='Fill')
        # MINE BLOCK overlay (Lua shows it while the standalone mining mod handles mining): covers every card, eats input (Visible), red centred text
        _bk = _bdr(main, 'Ovl_MineBlock', 'Ov_RlCards', '000000', (12, 12, 12, 12), var=True, h='Fill', v='Fill')
        _bk.set_editor_property('brush_color', U.LinearColor(0.0, 0.0, 0.0, 0.7))
        _bk.set_editor_property('visibility', U.SlateVisibility.VISIBLE)
        _bt = _t(main, 'Txt_MineBlock', 'Ovl_MineBlock', size=28, hex_='E01818', label='Mining mod is handling mining', h='Center', v='Center')
        _bt.set_editor_property('justification', U.TextJustify.CENTER)
        _bt.set_editor_property('auto_wrap_text', True)
        _f = _bt.get_editor_property('font')
        try:
            _f.set_editor_property('typeface_font_name', 'Bold')
        except Exception as e:
            print('BLOCK bold FAILED', e)
        _bt.set_editor_property('font', _f)
        _collapse(_bk)
        for role in ORDER:
            if role == 'Mine':
                mine_card(main, 'Row_RoleCards')
            else:
                letter, fields = next((l, f) for r, l, f in ROLES if r == role)
                role_card(main, 'Row_RoleCards', role, letter, fields)
                _collapse(_find(main, 'Pnl_Rl' + role))  # only the Mine card is visible by default
        footer(main, 'Rl', 'Pnl_PageRole', role_btns=True, start_all=True)

    pg = _find(main, 'Pnl_PageGeneral')
    if not pg:
        print('MISSING (run add_fleet_window.py first): Pnl_PageGeneral')
    elif not _find(main, 'Row_GeneralCards'):
        _hb(main, 'Row_GeneralCards', 'Pnl_PageGeneral', var=True, fill=1.0, h='Fill', v='Fill')
        general_card(main, 'Row_GeneralCards')
        footer(main, 'Gn', 'Pnl_PageGeneral')  # e-stop only

    if _find(main, 'Pnl_PageCombat') and not _find(main, 'Row_CbSecs'):
        combat_page(main)
    if _find(main, 'Pnl_PageCombat') and _find(main, 'Row_CbSecs') and not _find(main, 'Row_CbChunks'):   # page built before the chunk counter: append the row (bottom of the page)
        _hb(main, 'Row_CbChunks', 'Pnl_PageCombat', var=True, h='Fill', pad=(0, 6, 0, 0))
        _t(main, 'Txt_CbChunks', 'Row_CbChunks', FONTS[1], DIM, label='', fill=1.0, h='Left', v='Center')
        sized_button(main, 'Btn_CbChunkRefresh', 'Row_CbChunks', 'Txt_CbChunkRefresh', 'Refresh chunks', 146, 22, v='Center')
    if _find(main, 'Row_RlMDockPager') and not _find(main, 'Btn_RlMDockStation'):   # page built before the station selector: append it at the end of the dock pager row
        sized_button(main, 'Btn_RlMDockStation', 'Row_RlMDockPager', 'Txt_RlMDockStation', 'All stations', 126, 22, pad=(16, 0, 0, 0), v='Center')

    if pe and not _find(main, 'Row_FlEscBody'):
        _hb(main, 'Row_FlEscStrip', 'Pnl_PageEscort', var=True, h='Fill')
        class_strip(main, 'FlE', 'Row_FlEscStrip', CLASSES)
        _hb(main, 'Row_FlEscBody', 'Pnl_PageEscort', var=True, pad=(0, 6, 0, 0), fill=1.0, h='Fill', v='Fill')
        _vb(main, 'Row_FlEscLeft', 'Row_FlEscBody', var=True, pad=(0, 0, 16, 0), fill=0.3, h='Fill')
        _vb(main, 'Row_FlEscRight', 'Row_FlEscBody', var=True, fill=0.7, h='Fill')
        box(main, 'Bx_FlEscGroups', 'Row_FlEscLeft', 'Escort groups')  # own escort groups: pick one to edit its settings below
        _sz(main, 'Sz_FlEscGroups', 'Bx_FlEscGroups_In', None, None, h='Fill')
        maxh(_find(main, 'Sz_FlEscGroups'), 150)
        slot(add(main, U.ScrollBox, 'Sb_FlEscGroups', 'Sz_FlEscGroups', True), h='Fill', v='Fill')
        if U.EditorAssetLibrary.does_asset_exist('%s/WBP_FleetEscGroupRow' % uew.OUT):
            dyn_list(main, 'Dyn_FlEscGroups', 'Sb_FlEscGroups', 'WBP_FleetEscGroupRow', spacing=2.0)
        else:
            print('MISSING row WBP: WBP_FleetEscGroupRow')
        sized_button(main, 'Btn_FlEscNew', 'Bx_FlEscGroups_In', 'Txt_FlEscNew', '+ New escort group', 200, 28, GOLD, FONTS[0], DARKTXT, pad=(0, 4, 0, 0), h='Left')
        box(main, 'Bx_FlFollowing', 'Row_FlEscLeft', 'Following')
        i = 'Bx_FlFollowing_In'
        _bdr(main, 'Bdr_FlFollowCard', i, INSET, (0, 0, 6, 0), var=True, h='Fill')
        _hb(main, 'Row_FlFollowCard', 'Bdr_FlFollowCard')
        _sz(main, 'Sz_FlFollowStripe', 'Row_FlFollowCard', 3, None, v='Fill')
        _bdr(main, 'Bdr_FlFollowStripe', 'Sz_FlFollowStripe', 'EE66BB', (0, 0, 0, 0), h='Fill', v='Fill')
        _ship_img(main, 'Img_FlFollowHolo', 'Row_FlFollowCard', 28)
        _vb(main, 'Col_FlFollowCard', 'Row_FlFollowCard', pad=(8, 0, 0, 0))
        _t(main, 'Txt_FlFollowName', 'Col_FlFollowCard', FONTS[2], TEXT, label='You (Captain)')
        _t(main, 'Txt_FlFollowCount', 'Col_FlFollowCard', FONTS[1], 'AAAAAA')
        field(main, 'FlFollow', i, 'Follow who', 'select', row='Row_FlFollow', lbl='Txt_FlFollowWhoLbl', ctl='Sel_FlFollow', txt='Txt_SelFlFollow', sel_px=130)
        field(main, 'FlDist', i, 'Keep distance', 'select', row='Row_FlDist', lbl='Txt_FlDistLbl', ctl='Sel_FlDist', txt='Txt_SelFlDist', sel_px=130)
        field(main, 'FlForm', i, 'Formation', 'select', row='Row_FlForm', lbl='Txt_FlFormLbl', ctl='Sel_FlForm', txt='Txt_SelFlForm', sel_px=130)
        field(main, 'FlStance', i, 'Stance', 'select', row='Row_FlStance', lbl='Txt_FlStanceLbl', ctl='Sel_FlStance', txt='Txt_SelFlStance', sel_px=130)
        field(main, 'FlFlee', i, 'Flee below hull %', 'select', row='Row_FlFlee', lbl='Txt_FlFleeLbl', ctl='Sel_FlFlee', txt='Txt_SelFlFlee', sel_px=130)
        field(main, 'FlLite', i, 'Lite flee distance', 'select', row='Row_FlLite', lbl='Txt_FlLiteLbl', ctl='Sel_FlLite', txt='Txt_SelFlLite', sel_px=130)
        field(main, 'FlWarp', i, 'Warp when farther than', 'select', row='Row_FlWarp', lbl='Txt_FlWarpLbl', ctl='Sel_FlWarp', txt='Txt_SelFlWarp', sel_px=130)
        sized_button(main, 'Btn_FlStopAll', i, 'Txt_FlStopAll', 'Stop escorting all', 238, 28, DANGER, FONTS[0], pad=(0, 4, 0, 0), h='Left')
        box(main, 'Bx_FlOtherTargets', 'Row_FlEscLeft', 'Other targets')
        box(main, 'Bx_FlAssigned', 'Row_FlEscRight', 'Escorting you - 0 ships', 'Txt_FlAssignedTitle')
        head(main, 'Row_FlAsgHead', 'Bx_FlAssigned_In', 'FlAsgH')
        box(main, 'Bx_FlFree', 'Row_FlEscRight', 'Add to escort - free ships')
        _hb(main, 'Row_FlFStrip', 'Bx_FlFree_In', var=True, h='Fill')
        class_strip(main, 'FlF', 'Row_FlFStrip', CLASSES)
        head(main, 'Row_FlFreeHead', 'Bx_FlFree_In', 'FlFreeH')
        for dn, parent, row in (('Dyn_FlTargets', 'Bx_FlOtherTargets_In', 'WBP_FleetTargetRow'), ('Dyn_FlAssigned', 'Bx_FlAssigned_In', 'WBP_FleetEscortRow'),
                                ('Dyn_FlFree', 'Bx_FlFree_In', 'WBP_FleetEscortRow')):
            if U.EditorAssetLibrary.does_asset_exist('%s/%s' % (uew.OUT, row)):
                dyn_list(main, dn, parent, row, spacing=2.0)
            else:
                print('MISSING row WBP:', row)
        t = _t(main, 'Txt_FlEscEmpty', 'Bx_FlAssigned_In', FONTS[0], '9A9A9A', label='No ships are escorting you. Add ships from the list below.', pad=(0, 16, 0, 16), h='Center')
        t.set_editor_property('justification', U.TextJustify.CENTER)
        _collapse(t)  # Lua shows it when the escorting list is empty
        footer(main, 'Es', 'Pnl_PageEscort', ('Btn_EsUnselectTarget', 'Txt_EsUnselectTarget', 'Unselect target'), msg='Txt_EsMsg')
        sized_button(main, 'Btn_EsStart', 'Row_EsFooter', 'Txt_EsStart', 'Start group', 128, 32, '333333', FONTS[0], v='Center', pad=(6, 0, 0, 0))
        sized_button(main, 'Btn_EsStop', 'Row_EsFooter', 'Txt_EsStop', 'Stop group', 118, 32, '333333', FONTS[0], v='Center', pad=(6, 0, 0, 0))
    if pe and not _find(main, 'Edt_FlTgtSearch'):  # Other targets: search box above the list, pager below (list = fixed rows per page, Lua)
        _hb(main, 'Row_FlTgtSearch', 'Bx_FlOtherTargets_In', var=True, h='Fill', pad=(0, 0, 0, 4))
        _t(main, 'Txt_FlTgtSearchLbl', 'Row_FlTgtSearch', FONTS[0], TEXT, label='Search', pad=(0, 0, 8, 0), v='Center')
        _sz(main, 'Sz_FlTgtSearch', 'Row_FlTgtSearch', None, 24, fill=1.0, h='Fill', v='Center')
        _edit(main, 'Edt_FlTgtSearch', 'Sz_FlTgtSearch')
        uew.move_last('Bx_FlOtherTargets_In', main, 'Dyn_FlTargets')
        _hb(main, 'Row_FlTgtPager', 'Bx_FlOtherTargets_In', var=True, h='Fill', pad=(0, 4, 0, 0))
        sized_button(main, 'Btn_FlTgtPrev', 'Row_FlTgtPager', 'Txt_FlTgtPrev', '< Prev', 70, 28, v='Center')
        _t(main, 'Txt_FlTgtPage', 'Row_FlTgtPager', FONTS[1], 'AAAAAA', label='', pad=(8, 0, 8, 0), v='Center')
        sized_button(main, 'Btn_FlTgtNext', 'Row_FlTgtPager', 'Txt_FlTgtNext', 'Next >', 70, 28, v='Center')
    if _find(main, 'Pnl_PageGroups') and not _find(main, 'Row_GpBody'):
        group_page(main)
    if _find(main, 'Row_GpBody'):   # page built before a field/status line existed: add what is missing (rows go before the status/buttons, the emergency line first in the left column)
        for L, k, label, kind in GP_FIELDS:
            if not _find(main, 'Row_Gp%s_%s' % (L, k)):
                field(main, 'Gp%s_%s' % (L, k), 'Bx_GpSettings_In', label, kind, sel_px=170)
                for n in ('Btn_GpRoute', 'Txt_GpStatus', 'Btn_GpEmpty'):
                    uew.move_last('Bx_GpSettings_In', main, n)
        if _find(main, 'Bx_GpSectors') and not _find(main, 'Btn_AtkSecScan_1'):   # Sectors list built before the Scan column: append the cells at the end of the header + each row
            _sz(main, 'Sz_AtkSecHdScan', 'Row_AtkSecHead', 52, None)
            _t(main, 'Txt_AtkSecHdScan', 'Sz_AtkSecHdScan', FONTS[1], 'AAAAAA', var=False, label='Scan')
            for i in range(1, SEC_N + 1):
                _clip(_sz(main, 'Sz_AtkSecScan_%d' % i, 'Row_AtkSec_%d' % i, 52, None, v='Center'))
                sized_button(main, 'Btn_AtkSecScan_%d' % i, 'Sz_AtkSecScan_%d' % i, 'Txt_AtkSecScan_%d' % i, 'Scan', 52, 24, v='Center')
        if not _find(main, 'Bx_GpSectors'):   # page built before the Sectors list: append it at the end of the left column
            sec_box(main)
        if not _find(main, 'Txt_AtkEmergency'):
            _t(main, 'Txt_AtkEmergency', 'Row_GpLeft', FONTS[1], 'E0A040', label='', pad=(0, 0, 0, 4))
            for n in ('Bx_GpGroups', 'Bx_GpSettings', 'Bx_GpClutter', 'Bx_GpSectors'):
                uew.move_last('Row_GpLeft', main, n)
    if _find(main, 'Row_CbSecs') and not _find(main, 'Btn_CbSec_8'):   # 8th section chip (Mining), Reset stays last in the row
        tab(main, 'Btn_CbSec_8', 'Txt_CbSec_8', CB_SECS[7], parent='Row_CbSecs', clone=None, hex=BUTTON, txt_hex=TEXT)
        slot(_find(main, 'Btn_CbSec_8'), pad=(0, 0, 4, 0), v='Fill')
        slot(_find(main, 'Txt_CbSec_8'), pad=(14, 3, 14, 3), h='Center', v='Center')
        rz, row = _find(main, 'Btn_CbSecReset_Sz'), _find(main, 'Row_CbSecs')
        row.remove_child(rz); row.add_child_to_horizontal_box(rz)
        slot(rz, pad=(16, 0, 0, 0), v='Center')
    dg_rows(main)
    wrap_left(main)
    route_modal(main)
    save(main)


main_build()
