"""Generic UMG factories for the fleet UI (Direction A: fonts 11/10/13). NO hardcoded naming: every widget name is a parameter (callers pass the spec names), or derived from the given `name` + a fixed suffix (_Row/_Col/_In/_Sz/_Cell).
Idempotent (existing name -> returned). Lua-found widgets are var=True; SizeBox gets b_override flags. Colours = hex strings, no #. Chips default neutral grey (Lua tints).
Usage: `from uicomp import *` in an UnrealEditor-Cmd -ExecutePythonScript run (editor closed). Not run by the build."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uew
from uew import *

FONTS = (11, 10, 13)  # body, small, header
OUTLINE, BODY, INSET, GOLD, ACCENT, BUTTON, DANGER, BARGREEN = '1C1C1C', '3A3A3A', '2B2B2B', 'C38800', 'F2B01E', '4A4A4A', '9C2222', '42DA41'
TEXT, DIM, NEUTRAL, DARKTXT, SELBG, TRACK = "E6E6E6", "BBBBBB", "A0A0A0", "111111", "D9D9D9", "1A1A1A"


def _find(w, name):
    return ELib.find_source_widget_by_name(w, name)


GOLD_RAW = U.LinearColor(1.0, 0.443, 0.0, 1.0)  # game gold, linear (as gen_paste GOLD_RAW)
LINE = 'BBBBBB'  # thin grey/white button border
HDR_H = 32.0  # header tab height (mining 40, scaled for the 11/10/13 fonts)
M_TAB, M_CAP, M_LINE = (0.40, 0.50, 0.40, 0.25), (0.40, 0.20, 0.20, 0.25), (0.49, 0.175, 0.49, 0.35)  # same margins as gen_paste


def tex_brush(name, m, size=40.0):
    """Box-drawn brush of the mining header texture /Game/MiningUnitUI/Art/T_UI_<name> (margins = fractions, as gen_paste tex())"""
    b = U.SlateBrush()
    b.set_editor_property('draw_as', U.SlateBrushDrawType.BOX)
    v = U.DeprecateSlateVector2D(); v.set_editor_property('x', size); v.set_editor_property('y', size)
    b.set_editor_property('image_size', v)
    b.set_editor_property('margin', U.Margin(*m))
    b.set_editor_property('tint_color', slate_color(U.LinearColor(1, 1, 1, 1)))
    b.set_editor_property('resource_object', U.load_asset('%s/Art/T_UI_%s.T_UI_%s' % (ASSETS, name, name)))
    return b


def _clear(b):
    """Border with no background (transparent)"""
    b.set_editor_property('brush_color', lin('000000', 0.0))
    return b


def hazard_border(w, name, parent, pad, **slot_kw):
    """Border `name` with the mining hazard-stripe tile (T_HazardStripes, 32px, Tiling=Both) as Background (same route as gen_paste stripe_brush)"""
    b = add(w, U.Border, name, parent, False)
    br = image_brush('%s/T_HazardStripes.T_HazardStripes' % ASSETS, lin('FFFFFF'), 32.0)
    br.set_editor_property('tiling', U.SlateBrushTileType.BOTH)
    b.set_editor_property('background', br)
    b.set_editor_property('brush_color', lin('FFFFFF'))
    b.set_editor_property('padding', U.Margin(*pad))
    if slot_kw:
        slot(b, **slot_kw)
    return b


def tex_border(w, name, parent, tex, m, pad=(0, 0, 0, 0), var=False, **slot_kw):
    """Border `name` drawn with header texture `tex` (Header_L / Header_Bar / Header_R), gold tinted"""
    b = add(w, U.Border, name, parent, var)
    b.set_editor_property('background', tex_brush(tex, m))
    b.set_editor_property('brush_color', GOLD_RAW)
    b.set_editor_property('padding', U.Margin(*pad))
    if slot_kw:
        slot(b, **slot_kw)
    return b


def _sz(w, name, parent, wd=None, ht=None, var=False, **slot_kw):
    """SizeBox with override flags set; wd/ht in px; var=True exposes it to Lua (collapse)"""
    s = add(w, U.SizeBox, name, parent, var=var)
    for v, p in ((wd, 'width'), (ht, 'height')):
        if v is not None:
            s.set_editor_property(p + '_override', float(v))
            for q in ('min_desired_', 'max_desired_'):  # fixed size even if the override flag is not honoured
                try:
                    s.set_editor_property(q + p, float(v))
                except Exception:
                    pass
            for flag in ('b_override_' + p, 'b_override_%s_override' % p, 'override_%s_override' % p, 'override_' + p):
                try:
                    s.set_editor_property(flag, True)
                    break
                except Exception:
                    pass
    if slot_kw:
        slot(s, **slot_kw)
    return s


def _setw(s, v):
    """fixed width v px on SizeBox s (same flag dance as _sz)"""
    s.set_editor_property('width_override', float(v))
    for q in ('min_desired_width', 'max_desired_width'):
        try:
            s.set_editor_property(q, float(v))
        except Exception:
            pass
    for flag in ('b_override_width', 'b_override_width_override', 'override_width_override', 'override_width'):
        try:
            s.set_editor_property(flag, True)
            break
        except Exception:
            pass


def _img(w, name, parent, icon, size, hex_=TEXT, color=None):
    """Image `name`; icon = texture asset name under /Game/MiningUnitUI (e.g. 'T_IconTrash'), REQUIRED (an Image without a brush is a white square); color = widget colour hex"""
    if not icon:
        raise ValueError('_img %s: icon required' % name)
    im = add(w, U.Image, name, parent)
    im.set_editor_property('brush', image_brush('%s/%s.%s' % (ASSETS, icon, icon), lin(hex_), float(size)))
    if color:
        im.set_editor_property('color_and_opacity', lin(color))
    return im


def _ship_img(w, name, parent, size):
    """placeholder ship image: T_IconShip dimmed 666666 (Lua sets white colour when a real texture arrives)"""
    return _img(w, name, parent, 'T_IconShip', size, 'FFFFFF', '666666')


def _btn(w, name, parent, hex_=BUTTON, var=True, **slot_kw):
    """flat rounded Button in hex_"""
    b = add(w, U.Button, name, parent, var)
    b.set_editor_property('widget_style', button_style(round_brush(lin(hex_), 3.0), round_brush(lin(GOLD), 3.0), round_brush(lin(ACCENT), 3.0)))
    if slot_kw:
        slot(b, **slot_kw)
    return b


def _bdr(w, name, parent, hex_, pad, var=False, **slot_kw):
    b = add(w, U.Border, name, parent, var)
    b.set_editor_property('brush_color', lin(hex_))
    b.set_editor_property('padding', U.Margin(*pad))
    if slot_kw:
        slot(b, **slot_kw)
    return b


def _t(w, name, parent, size=FONTS[0], hex_=TEXT, var=True, label=None, **slot_kw):
    t = text(w, name, parent, size=size, color=lin(hex_), var=var, slot_kw=slot_kw or None)
    if label is not None:
        t.set_editor_property('text', U.Text(label))
    return t



def _edit(w, name, parent):
    """EditableTextBox, var, body font FONTS[0], black text (same style recipe as add_items_groups Edt_PresetName)"""
    e = add(w, U.EditableTextBox, name, parent, True)
    blk = U.SlateColor(specified_color=U.LinearColor(0, 0, 0, 1))
    st = e.get_editor_property('widget_style')
    ts = st.get_editor_property('text_style')
    f = ts.get_editor_property('font'); f.set_editor_property('size', FONTS[0]); ts.set_editor_property('font', f)
    ts.set_editor_property('color_and_opacity', blk)
    st.set_editor_property('text_style', ts)
    for pn in ('foreground_color', 'focused_foreground_color', 'read_only_foreground_color'):
        st.set_editor_property(pn, blk)
    e.set_editor_property('widget_style', st)
    return e


def _hb(w, name, parent, var=False, **slot_kw):
    h = add(w, U.HorizontalBox, name, parent, var)
    if slot_kw:
        slot(h, **slot_kw)
    return h


def _vb(w, name, parent, var=False, **slot_kw):
    v = add(w, U.VerticalBox, name, parent, var)
    if slot_kw:
        slot(v, **slot_kw)
    return v


def _collapse(widget):
    widget.set_editor_property('visibility', U.SlateVisibility.COLLAPSED)


def _sel_btn(w, name, txt_name, parent, label='', img_name=None, img_px=24, **slot_kw):
    """select field: Button name (bg D9D9D9) > HBox name_Row { [Img img_name (24, placeholder ship icon, Lua sets texture)] ; Txt txt_name (11, black, fill, ellipsis) ; Image name_V (T_IconDown 12 px, tint 555555: the arrow is a SEPARATE icon, never part of the label) }"""
    b = _btn(w, name, parent, SELBG, **slot_kw)
    _hb(w, name + '_Row', name)
    if img_name:
        slot(_ship_img(w, img_name, name + '_Row', img_px), pad=(6, 2, 0, 2), v='Center')
    t = _t(w, txt_name, name + '_Row', FONTS[0], '000000', label=label, pad=(6 if img_name else 8, 3, 6, 3), fill=1.0, h='Fill', v='Center')
    try:
        t.set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)
    except Exception:
        pass
    slot(_img(w, name + '_V', name + '_Row', 'T_IconDown', 12, '555555'), pad=(0, 0, 8, 0), v='Center')
    return b


def section(w, name, parent, title, **slot_kw):
    """Mining-window style panel: Border `name`(1C1C1C pad 1, var) > Border `name`_Fill(3A3A3A pad 8) > VBox `name`_Col { Txt `name`_Title (gold F2B01E 13) ; Border `name`_Line (3 px gold C38800) ; VBox `name`_In (pad top 6) }. Returns the name of `name`_In (children go there). slot_kw = slot args of the outer border."""
    if _find(w, name):
        return name + '_In'
    b = _bdr(w, name, parent, OUTLINE, (1, 1, 1, 1), var=True)
    if slot_kw:
        slot(b, **slot_kw)  # (not via _bdr: its `pad` is the border padding)
    _bdr(w, name + '_Fill', name, BODY, (8, 8, 8, 8), h='Fill', v='Fill')
    _vb(w, name + '_Col', name + '_Fill', h='Fill', v='Fill')
    _t(w, name + '_Title', name + '_Col', FONTS[2], ACCENT, var=False, label=title, pad=(0, 0, 0, 4))
    _bdr(w, name + '_Line', name + '_Col', GOLD, (0, 1.5, 0, 1.5), h='Fill')
    _vb(w, name + '_In', name + '_Col', h='Fill', pad=(0, 6, 0, 0))
    return name + '_In'


def box(w, name, parent, title=None, title_name=None, body=BODY, pad=5, fill=False):
    """Spec box: Border `name`(1C1C1C pad2) > VBox `name`_Col { Border `name`_HdrBdr(gold, Txt title_name 13 111111); Border `name`_Line(2px F2B01E); Border `name`_Body(body, pad, fill 1.0 when fill) > VBox `name`_In }. Children go in parent=`name`_In. title=None -> no header/line. fill=True: Body takes the leftover height of `name`_Col (the box itself still needs fill in its own parent slot)."""
    if _find(w, name):
        return _find(w, name)
    r = _bdr(w, name, parent, OUTLINE, (2, 2, 2, 2), var=True)
    _vb(w, name + '_Col', name, h='Fill', v='Fill')
    if title is not None:
        _bdr(w, name + '_HdrBdr', name + '_Col', GOLD, (8, 2, 8, 2), h='Fill')
        _sz(w, name + '_HdrSz', name + '_HdrBdr', None, 18)  # gold header = 22 px (2 + 18 + 2)
        _t(w, title_name or name + '_Title', name + '_HdrSz', FONTS[2], DARKTXT, label=title, v='Center')
        _bdr(w, name + '_Line', name + '_Col', ACCENT, (0, 1, 0, 1), h='Fill')
    _bdr(w, name + '_Body', name + '_Col', body, (pad,) * 4, h='Fill', v='Fill', **({'fill': 1.0} if fill else {}))
    _vb(w, name + '_In', name + '_Body', var=True, h='Fill', v='Fill')
    return r


def chip(w, name, parent, text_name, text='', hex=None, px=None):
    """Border `name`(hex or neutral; the colour IS the role icon) > HBox `name`_Row > Txt text_name (10 111111); px = fixed width via SizeBox `name`_Sz."""
    if _find(w, name):
        return _find(w, name)
    cont = parent
    if px:
        _sz(w, name + '_Sz', parent, px, None, v='Center')
        cont = name + '_Sz'
    b = _bdr(w, name, cont, hex or NEUTRAL, (6, 1, 6, 1), var=True, v='Center')
    _hb(w, name + '_Row', name)
    _t(w, text_name, name + '_Row', FONTS[1], DARKTXT, label=text, v='Center').set_editor_property('auto_wrap_text', False)
    try:
        _find(w, text_name).set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)  # long role name ellipsises inside the clipped chip cell
    except Exception:
        pass
    return b


def bar(w, name, parent, hex, h=6, pct_name=None, track=TRACK):
    """ProgressBar `name` (var, fill hex, track 1A1A1A) in SizeBox `name`_Sz of height h (fill 1 in parent HBox); pct_name adds Txt (10 BBBBBB, w26) after it."""
    if _find(w, name):
        return _find(w, name)
    _sz(w, name + '_Sz', parent, None, h, fill=1.0, h='Fill', v='Center')
    b = add(w, U.ProgressBar, name, name + '_Sz', True)
    st = b.get_editor_property('widget_style')
    st.set_editor_property('background_image', round_brush(lin(track), 2.0))
    st.set_editor_property('fill_image', round_brush(lin(hex or BARGREEN), 2.0))
    b.set_editor_property('widget_style', st)
    b.set_editor_property('percent', 0.0)
    if pct_name:
        _sz(w, pct_name + '_Sz', parent, 26, None, pad=(4, 0, 0, 0), v='Center')
        _t(w, pct_name, pct_name + '_Sz', FONTS[1], DIM, h='Right', v='Center')
    return b


def icon_button(w, name, parent, icon, img_name=None, txt_name=None, label=None, size=12, hex=BUTTON, w_px=None, h_px=None, **slot_kw):
    """Button `name`(hex) > HBox `name`_Row > Img img_name (icon, size px) + Txt txt_name (label); each omitted when its name is None; w_px/h_px wrap it in SizeBox `name`_Sz; slot_kw = slot() args."""
    if _find(w, name):
        return _find(w, name)
    cont = parent
    if w_px or h_px:
        _sz(w, name + '_Sz', parent, w_px, h_px, **slot_kw)
        cont, slot_kw = name + '_Sz', {}
    b = _btn(w, name, cont, hex, **slot_kw)
    _hb(w, name + '_Row', name, h='Center', v='Center')
    if img_name:
        slot(_img(w, img_name, name + '_Row', icon, size), pad=(8, 3, 0, 3), v='Center')
    if txt_name:
        ellipsize(_t(w, txt_name, name + '_Row', FONTS[0], DARKTXT if hex in (GOLD, ACCENT) else TEXT, label=label or '', pad=(6 if img_name else 8, 3, 8, 3), v='Center'))
    return b


def ellipsize(t):
    """single-line text that ends in '...' instead of overflowing its widget"""
    t.set_editor_property('auto_wrap_text', False)
    try:
        t.set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)
    except Exception:
        pass
    return t


def cap(w, name, px):
    """footer button built with h_px only: its SizeBox `name`_Sz gets MAX width px (never wider than the old fixed px, narrower when the label is short), clipped; label ellipsises"""
    z = _find(w, name + '_Sz')
    z.set_editor_property('max_desired_width', float(px))
    for fl in ('override_max_desired_width', 'b_override_max_desired_width', 'b_override_max_desired_width_override'):
        try:
            z.set_editor_property(fl, True)
            break
        except Exception:
            pass
    _clip(z)


def fit(w, name, weight):
    """action-bar button (SizeBox `name`_Sz when built with h_px, else the button): Fill slot of `weight`, fills its slot, clipped, label ellipsises: a crowded bar shares its width instead of overlapping"""
    z = _find(w, name + '_Sz') or _find(w, name)
    slot(z, fill=weight, h='Fill')
    _clip(z)


def tab(main, name, txt_name, label, parent='TabBar', clone='Btn_TabLog', clone_txt='Txt_TabLog', hex=None, txt_hex=TEXT, pad=(3, 0, 0, 0)):
    """Button `name` + Txt txt_name (both var) in `parent`; clone copies bg/font/colour from the existing tab clone/clone_txt (main TabBar); clone=None -> plain hex/txt_hex (sub-tabs)."""
    if _find(main, name):
        return _find(main, name)
    b = add(main, U.Button, name, parent)
    t = text(main, txt_name, name, size=FONTS[0], var=True, slot_kw=dict(pad=(12, 3, 12, 3), h='Center', v='Center'))
    t.set_editor_property('text', U.Text(label))
    lg = _find(main, clone) if clone else None
    if lg:
        slot(lg, pad=(3, 0, 3, 0), fill=1.0, h='Fill', v='Fill')
        b.set_editor_property('background_color', lg.get_editor_property('background_color'))
        slot(b, pad=pad, fill=1.0, h='Fill', v='Fill')
        lt = _find(main, clone_txt)
        t.set_editor_property('font', lt.get_editor_property('font'))
        t.set_editor_property('color_and_opacity', lt.get_editor_property('color_and_opacity'))
        slot(t, pad=(16, 8, 16, 8), h='Center', v='Center')
    else:
        b.set_editor_property('background_color', lin(hex or BODY))
        t.set_editor_property('color_and_opacity', slate_color(lin(txt_hex)))
    return b


def page(main, name, parent='PageSwitcher'):
    """VerticalBox `name` (var) appended as the next child of `parent` (PageSwitcher / WidgetSwitcher)."""
    if _find(main, name):
        return _find(main, name)
    p = add(main, U.VerticalBox, name, parent, True)
    slot(p, h='Fill', v='Fill')
    return p


def group_header(w, name, parent, hdr_btn, arrow_txt, name_txt, summary_txt=None, collapsed=True, icon_arrow=False, lead_chk=None):
    """HBox `name`(var, collapsed) > Button hdr_btn(4A4A4A fill) > HBox `hdr_btn`_Row { Txt arrow_txt ('v', 12) + Txt name_txt (12) + Txt summary_txt (10, fill, right) }.
    icon_arrow=True: arrow_txt is an Image base name (e.g. 'Img_FgArrow'); order name, summary, then SizeBox Sz_<base[4:]>Open > <base>Open (T_IconDown, 14 px) and Sz_<base[4:]>Shut > <base>Shut (T_IconDown rotated -90 = points right; Collapsed by default), both vis 4 (Lua toggles)."""
    if _find(w, name):
        return _find(w, name)
    r = _hb(w, name, parent, var=True, h='Fill')
    if lead_chk:  # checkbox in the ship-row tick column (row pad 6 + 30 cell), BEFORE the header button
        _sz(w, 'Sz_' + lead_chk, name, 30, None, pad=(6, 0, 0, 0), v='Center')
        add(w, U.CheckBox, lead_chk, 'Sz_' + lead_chk, True)
        slot(_find(w, lead_chk), h='Center', v='Center')
    _btn(w, hdr_btn, name, BUTTON, fill=1.0, h='Fill', v='Fill')
    _hb(w, hdr_btn + '_Row', hdr_btn)
    if not icon_arrow:
        _t(w, arrow_txt, hdr_btn + '_Row', FONTS[0] + 1, TEXT, label='v', pad=(8, 2, 6, 2), v='Center')
    _t(w, name_txt, hdr_btn + '_Row', FONTS[0] + 1, TEXT, pad=(8 if icon_arrow else 0, 2, 6, 2), v='Center')
    if summary_txt:
        _t(w, summary_txt, hdr_btn + '_Row', FONTS[1], DIM, pad=(0, 2, 8, 2), fill=1.0, h='Right', v='Center')
    if icon_arrow:
        for sfx in ('Open', 'Shut'):
            sn = 'Sz_' + arrow_txt[4:] + sfx
            _sz(w, sn, hdr_btn + '_Row', 14, 14, pad=(0, 0, 8, 0), v='Center')
            im = _img(w, arrow_txt + sfx, sn, 'T_IconDown', 14)
            if sfx == 'Shut':
                im.set_editor_property('render_transform', U.WidgetTransform(translation=U.Vector2D(0, 0), scale=U.Vector2D(1, 1), shear=U.Vector2D(0, 0), angle=-90.0))
            _find(w, sn).set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
            im.set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    if collapsed:
        _collapse(r)
    return r


def field(w, key, parent, label, kind, row=None, lbl=None, ctl=None, txt=None, w_px=70, sel_px=260):
    """HBox row 28 px (default Row_<key>, var, pad 3/3) > Txt lbl (default Txt_<key>_Lbl, static, fill 1.0 = label left) + control right by kind: select -> SizeBox Sz_<ctl without prefix> (sel_px, never below 120, 22 high) > Button ctl(D9D9D9)+Txt txt; number/text -> SizeBox 80 > EditableTextBox ctl; check -> CheckBox ctl. Defaults: ctl Sel_/Edt_/Chk_<key>, txt Txt_Sel<key>."""
    row = row or 'Row_' + key
    if _find(w, row):
        return _find(w, row)
    lbl = lbl or 'Txt_%s_Lbl' % key
    r = _hb(w, row, parent, var=True, pad=(0, 3, 0, 3), h='Fill')
    ellipsize(_t(w, lbl, row, FONTS[0], TEXT, var=False, label=label, pad=(0, 0, 8, 0), fill=1.0, h='Fill', v='Center'))  # label fills what the fixed control leaves, ellipsis
    if kind == 'select':
        c = ctl or 'Sel_' + key
        z = 'Sz_' + c.split('_', 1)[1]
        _sz(w, z, row, max(120, sel_px), 22, v='Center')
        _sel_btn(w, c, txt or 'Txt_Sel' + key, z, h='Fill', v='Fill')
    elif kind in ('number', 'text'):
        n = ctl or 'Edt_' + key
        _sz(w, n + '_Sz', row, w_px, 22, v='Center')
        _edit(w, n, n + '_Sz')
    elif kind == 'check':
        slot(add(w, U.CheckBox, ctl or 'Chk_' + key, row, True), v='Center')
    return r


def class_strip(w, prefix, parent, keys, px=78, no_img=('All',)):
    """Per key K into HBox parent: SizeBox px > Btn_<prefix>K(2B2B2B) > Overlay { Bdr_<prefix>SelK(transparent, Lua tints) ; VBox { Img_<prefix>K 34x22 (no_img keys: Txt_<prefix>AllK 13) ; HBox Txt_<prefix>NameK + Txt_<prefix>CntK } }. All var."""
    for k in keys:
        bn = 'Btn_' + prefix + k
        if _find(w, bn):
            continue
        _sz(w, bn + '_Sz', parent, px, None, pad=(0, 0, 4, 0), v='Fill')
        _btn(w, bn, bn + '_Sz', INSET, h='Fill', v='Fill')
        add(w, U.Overlay, bn + '_Ov', bn, False)
        sb = _bdr(w, 'Bdr_%sSel%s' % (prefix, k), bn + '_Ov', '000000', (0, 0, 0, 0), var=True, h='Fill', v='Fill')
        sb.set_editor_property('brush_color', lin('000000', 0.0))
        _vb(w, bn + '_Col', bn + '_Ov', h='Center', v='Center', pad=(2, 4, 2, 4))
        if k in no_img:
            _t(w, 'Txt_%sAll%s' % (prefix, k), bn + '_Col', FONTS[2], TEXT, label=k.upper(), h='Center')
        else:
            _sz(w, 'Sz_%s%s' % (prefix, k), bn + '_Col', 34, 22, h='Center')
            _ship_img(w, 'Img_%s%s' % (prefix, k), 'Sz_%s%s' % (prefix, k), 22)
        _hb(w, bn + '_Lines', bn + '_Col', h='Center')
        _t(w, 'Txt_%sName%s' % (prefix, k), bn + '_Lines', FONTS[1], TEXT, label=k, pad=(0, 0, 3, 0))
        _t(w, 'Txt_%sCnt%s' % (prefix, k), bn + '_Lines', FONTS[1], 'CCCCCC', label='0')
    return _find(w, parent)


def action_bar(w, bar_name, row_name, parent, items=()):
    """Border bar_name(262626) > HBox row_name; items=[(btn, txt, label, icon, img) | None]: Button btn(333333) + optional Img img(icon; icon=None skips it) + Txt txt; None = fill spacer."""
    if _find(w, bar_name):
        return _find(w, bar_name)
    b = _bdr(w, bar_name, parent, '262626', (8, 4, 8, 4), var=True, h='Fill')
    _hb(w, row_name, bar_name, var=True)
    for i, it in enumerate(items):
        if it is None:
            _sz(w, '%s_Sp%d' % (row_name, i), row_name, None, None, fill=1.0)
            continue
        btn, txt, label, icon, img = it
        icon_button(w, btn, row_name, icon, img if icon else None, txt, label, 12, '333333', h_px=32, pad=(0, 0, 6, 0), v='Center')
        fit(w, btn, 0.5 + 0.1 * len(label))
    return b


def selection_bar(w, bdr_name, row_name, parent, count_name, label_name=None, label='', sel_name=None, sel_txt=None, buttons=()):
    """Border bdr_name(33291A pad 6,4; var) > HBox row_name { Txt count_name (12, F2B01E) ; Txt label_name ; select sel_name+sel_txt ; buttons=[(btn, txt, label, gold)] }."""
    if _find(w, bdr_name):
        return _find(w, bdr_name)
    b = _bdr(w, bdr_name, parent, '33291A', (6, 4, 6, 4), var=True, h='Fill')
    _hb(w, row_name, bdr_name, var=True)
    _t(w, count_name, row_name, FONTS[0] + 1, ACCENT, label='0 selected', pad=(0, 0, 8, 0), v='Center')
    if label_name:
        _t(w, label_name, row_name, FONTS[0], TEXT, var=False, label=label, pad=(0, 0, 6, 0), v='Center')
    if sel_name:
        _sel_btn(w, sel_name, sel_txt, row_name, pad=(0, 0, 6, 0), v='Center')
    for btn, txt, lab, gold in buttons:
        _btn(w, btn, row_name, GOLD if gold else BUTTON, pad=(0, 0, 6, 0), v='Center')
        _t(w, txt, btn, FONTS[0], DARKTXT if gold else TEXT, label=lab, pad=(10, 3, 10, 3), h='Center', v='Center')
    return b


def tile(w, name, parent, txt_name, text, hex=None):
    """Border `name` (hex or inset) > Txt txt_name (11): small label tile."""
    if _find(w, name):
        return _find(w, name)
    b = _bdr(w, name, parent, hex or INSET, (6, 2, 6, 2), var=True)
    _t(w, txt_name, name, FONTS[0], TEXT, label=text, h='Center', v='Center')
    return b


def _clip(widget):
    """ClipToBounds: nothing of this widget (a list cell) draws outside its slot"""
    widget.set_editor_property('clipping', U.WidgetClipping.CLIP_TO_BOUNDS)
    return widget


def _cell_box(w, c, parent, prefix=''):
    """the `<prefix><name>_Cell` wrapper (fixed px -> SizeBox > HBox `_CellIn`, else HBox with fill); returns the inner container name"""
    name, fill = prefix + c[0], c[2]
    px = c[4] if len(c) > 4 else None
    cell = name + '_Cell'
    if px:
        _clip(_sz(w, cell, parent, px, None, v='Center'))
        _hb(w, cell + 'In', cell)
        return cell + 'In'
    mn = c[7] if len(c) > 7 else None  # c[7] = minimum px of a FILL column (SizeBox `_Cell` keeps the fill weight, `_CellIn` HBox inside; same names as the fixed-px cells)
    if mn:
        s = _clip(_sz(w, cell, parent, None, None, fill=fill or 1.0, h='Fill', v='Center'))
        s.set_editor_property('min_desired_width', float(mn))
        for flag in ('b_override_min_desired_width', 'override_min_desired_width'):
            try:
                s.set_editor_property(flag, True)
                break
            except Exception:
                pass
        _hb(w, cell + 'In', cell, h='Fill', v='Center')
        return cell + 'In'
    _clip(_hb(w, cell, parent, fill=fill or 1.0, h='Fill', v='Center'))
    return cell


def col_head(w, parent, columns, labels, row='Row_ColHead', prefix='Hd_'):
    """Column header row built from the SAME `columns` list as list_row_wbp: HBox `row` (var, pad 6,2,6,2) in `parent`, one cell per column (same px/fill), Txt `Txt_<prefix><name>` (11 DIM) = labels.get(name, '')."""
    if _find(w, row):
        return _find(w, row)
    r = _hb(w, row, parent, var=True, h='Fill', pad=(6, 2, 6, 2))
    for c in columns:
        right = len(c) > 6 and c[6] == 'right'  # right-aligned column (Details): header text right-aligned too
        t = _t(w, 'Txt_' + prefix + c[0], _cell_box(w, c, row, prefix), FONTS[0], DIM, var=False, label=labels.get(c[0], ''), v='Center', fill=1.0, h='Fill' if right else 'Left')
        if right:
            t.set_editor_property('justification', U.TextJustify.RIGHT)
    return r


def _cog_art(w, parent, pfx):
    """16x16 cog from Border shapes (no gear texture): 4 bars = 8 teeth, dark ring body, gold hole. Names Sz_<pfx>CogArt, Cv_<pfx>Cog, <pfx>Cog_B0..B3/Body/Hole (unique per row)."""
    _sz(w, 'Sz_%sCogArt' % pfx, parent, 16, 16, h='Center', v='Center')
    add(w, U.CanvasPanel, 'Cv_%sCog' % pfx, 'Sz_%sCogArt' % pfx, False)
    names = ['Sz_%sCogArt' % pfx, 'Cv_%sCog' % pfx]
    CG = 'B0B0B0'  # light neutral gray: visible on the dark row (was DARKTXT)
    for n_, wd_, ht_, ang_, hx_, r_ in (('B0', 15, 3, 0, CG, 0), ('B1', 15, 3, 45, CG, 0), ('B2', 15, 3, 90, CG, 0), ('B3', 15, 3, 135, CG, 0),
                                        ('Body', 11, 11, 0, CG, 5.5), ('Hole', 5, 5, 0, '2A2A2A', 2.5)):
        nm = '%sCog_%s' % (pfx, n_)
        names.append(nm)
        cg = _bdr(w, nm, 'Cv_%sCog' % pfx, hx_, (0, 0, 0, 0))
        if r_:
            cg.set_editor_property('background', round_brush(lin(hx_), r_))
            cg.set_editor_property('brush_color', lin('FFFFFF'))
        cg.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(0, 0, wd_, ht_), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))
        if ang_:
            cg.set_editor_property('render_transform', U.WidgetTransform(translation=U.Vector2D(0, 0), scale=U.Vector2D(1, 1), shear=U.Vector2D(0, 0), angle=float(ang_)))
    for n_ in names:
        _find(w, n_).set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)


def _cell(w, c, parent):
    name, kind = c[0], c[1]
    extra = c[3] if len(c) > 3 else None
    cell = _cell_box(w, c, parent)
    if kind == 'text':
        t = _t(w, name, cell, extra or FONTS[0], TEXT, v='Center', fill=1.0, h='Fill')
        try:
            t.set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)
        except Exception:
            pass
    elif kind == 'namepill':  # HBox Row_FrNameCell { Txt_<name> (fill, ellipsis) ; Sz_FlPill1 (h16, max w 110) > Bdr_FlPill1 (rounded teal 35%) > Txt_FlPill1 ; Sz_FlPill2 > Bdr_FlPill2 > Txt_FlPill2 ('+n') }: game-fleet pills, both Collapsed
        _hb(w, 'Row_FrNameCell', cell, h='Fill', v='Center', fill=1.0)
        t = _t(w, name, 'Row_FrNameCell', extra or FONTS[0], TEXT, v='Center', fill=1.0, h='Fill')
        try:
            t.set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)
        except Exception:
            pass
        for k in (1, 2):
            sz = _sz(w, 'Sz_FlPill%d' % k, 'Row_FrNameCell', None, 16, pad=(4, 0, 0, 0), v='Center')
            if k == 1:
                sz.set_editor_property('max_desired_width', 110.0)
                for fl in ('override_max_desired_width', 'b_override_max_desired_width', 'b_override_max_desired_width_override'):
                    try:
                        sz.set_editor_property(fl, True)
                        break
                    except Exception:
                        pass
            ov = add(w, U.Overlay, 'Ov_FlPill%d' % k, 'Sz_FlPill%d' % k, False)
            pb = _bdr(w, 'Bdr_FlPill%d' % k, 'Ov_FlPill%d' % k, '2E7DA8', (6, 0, 6, 0), var=True, h='Fill', v='Fill')
            pb.set_editor_property('background', round_brush(lin('2E7DA8', 0.35), 8.0))
            pb.set_editor_property('brush_color', lin('FFFFFF'))
            pt = _t(w, 'Txt_FlPill%d' % k, 'Bdr_FlPill%d' % k, 10, '9FD8E8', v='Center')
            try:
                pt.set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)
            except Exception:
                pass
            pbn = _btn(w, 'Btn_FlPill%d' % k, 'Ov_FlPill%d' % k, 'FFFFFF', h='Fill', v='Fill')
            pbn.set_editor_property('widget_style', button_style(round_brush(lin('FFFFFF', 0.0), 8.0), round_brush(lin('FFFFFF', 0.18), 8.0), round_brush(lin('FFFFFF', 0.3), 8.0)))
            ov.set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
            _collapse(sz)
        _sz(w, 'Sz_FlAdd', 'Row_FrNameCell', 20, 18, pad=(4, 0, 8, 0), v='Center')  # per-row '+': Lua shows/hides the Sz; 8 px gap to the Role chip column
        ab = _btn(w, 'Btn_FlAdd', 'Sz_FlAdd', 'FFFFFF', h='Fill', v='Fill')
        _st = button_style(round_brush(lin('FFFFFF', 0.0), 3.0), round_brush(lin('FFFFFF', 0.18), 3.0), round_brush(lin('FFFFFF', 0.3), 3.0))
        for _pp in ('normal_padding', 'pressed_padding'):
            try:
                _st.set_editor_property(_pp, U.Margin(0, 0, 0, 0))
            except Exception as e:
                print('FLADD style padding fail', _pp, e)
        ab.set_editor_property('widget_style', _st)
        _fa = _t(w, 'Txt_FlAdd', 'Btn_FlAdd', 13, TEXT, label='+', h='Center', v='Center', pad=(0, 0, 0, 0))
        _fa.set_editor_property('justification', U.TextJustify.CENTER)
        _fa.set_editor_property('render_transform', U.WidgetTransform(translation=U.Vector2D(0, -1), scale=U.Vector2D(1, 1), shear=U.Vector2D(0, 0), angle=0.0))
    elif kind == 'chip':
        chip(w, name, cell, extra[1])
    elif kind == 'rolechip':  # Overlay Ov_FrRole { chip Bdr_FrChip/Txt_FrRole ; Btn_FrRole (transparent, hover tint = clickable) }
        ov = add(w, U.Overlay, 'Ov_FrRole', cell, False)
        chip(w, name, 'Ov_FrRole', extra[1])
        rb = _btn(w, 'Btn_FrRole', 'Ov_FrRole', 'FFFFFF', h='Fill', v='Fill')
        rb.set_editor_property('widget_style', button_style(round_brush(lin('FFFFFF', 0.0), 3.0), round_brush(lin('FFFFFF', 0.18), 3.0), round_brush(lin('FFFFFF', 0.3), 3.0)))
        ov.set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    elif kind == 'bar':
        bar(w, name, cell, BARGREEN, 6, extra)
    elif kind in ('hull', 'cargo'):  # one fixed-width cell. hull: bar kept at 1px (Lua still binds it), text fills the cell. cargo: bar fills, % right of it, all inside the cell
        bar(w, name, cell, BARGREEN, 6, extra)
        ps = _find(w, extra + '_Sz')
        if kind == 'hull':
            _setw(_find(w, name + '_Sz'), 40)  # 40 px bar, Lua paints it; text 'H 49  S 100' right of it
            _find(w, name + '_Sz').slot.set_editor_property('size', U.SlateChildSize(value=0.0, size_rule=U.SlateSizeRule.AUTOMATIC))
            _setw(ps, c[4] - 46); slot(ps, pad=(6, 0, 0, 0), h='Left')
            slot(_find(w, extra), h='Left')
            try:
                _find(w, extra).set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)
            except Exception:
                pass
        else:
            _setw(ps, 40); slot(ps, pad=(6, 0, 0, 0))
    elif kind == 'img':
        sz = extra or (20, 20)
        _sz(w, name + '_Sz', cell, sz[0], sz[1], v='Center')
        _ship_img(w, name, name + '_Sz', sz[1])
    elif kind == 'btn':  # c[5] = optional (w, h) button size px
        bs = c[5] if len(c) > 5 else None
        if bs:
            if len(c) > 6 and c[6] == 'right':  # c[6]=='right': button pinned to the right end of its cell
                _sz(w, name + '_Sz', cell, bs[0], bs[1], v='Center', fill=1.0, h='Right')
            else:
                _sz(w, name + '_Sz', cell, bs[0], bs[1], v='Center')
            _btn(w, name, name + '_Sz', BUTTON, h='Fill', v='Fill')
            _t(w, extra, name, FONTS[1], TEXT, pad=(2, 0, 2, 0), h='Center', v='Center').set_editor_property('auto_wrap_text', False)
            try:
                _find(w, extra).set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)  # ELLIPSIS label in the fixed button
            except Exception:
                pass
        else:
            _btn(w, name, cell, BUTTON, v='Center')
            _t(w, extra, name, FONTS[1], TEXT, pad=(6, 2, 6, 2), h='Center', v='Center')
    elif kind == 'cog':  # ship-settings cog: transparent button (hover/press tint only) + cog drawn from shapes; c[5] = (w, h), c[6]=='right' pins it right
        bs = c[5] if len(c) > 5 else (24, 20)
        _sz(w, name + '_Sz', cell, bs[0], bs[1], v='Center', fill=1.0, h='Right')
        gb = _btn(w, name, name + '_Sz', BUTTON, h='Fill', v='Fill')
        _gs = button_style(round_brush(lin(BUTTON), 3.0), round_brush(lin(GOLD), 3.0), round_brush(lin(ACCENT), 3.0))  # same look as Details/Log (_btn default)
        for _pp in ('normal_padding', 'pressed_padding'):
            _gs.set_editor_property(_pp, U.Margin(0, 0, 0, 0))
        gb.set_editor_property('widget_style', _gs)
        _cog_art(w, name, name[4:] if name.startswith('Btn_') else name)
    elif kind == 'check':
        slot(add(w, U.CheckBox, name, cell, True), v='Center')
    elif kind == 'seltoggle':  # SizeBox _Box 22x22 > Border _Rim(gold, pad 2 = outline) > Border Bdr_FrSelOff(dark) > Border Bdr_FrSelOn(FULL gold, collapsed; Lua shows it with vis 4) > Canvas Cv_FrTick { 2 dark lines = tick }
        _sz(w, name + '_Box', cell, 22, 22, h='Center', v='Center')
        sov = add(w, U.Overlay, 'Ov_FrSel', name + '_Box', False)
        _bdr(w, name + '_Rim', 'Ov_FrSel', 'E8B800', (2, 2, 2, 2), h='Fill', v='Fill')
        _bdr(w, 'Bdr_FrSelOff', name + '_Rim', TRACK, (0, 0, 0, 0), h='Fill', v='Fill')
        _collapse(_bdr(w, 'Bdr_FrSelOn', 'Bdr_FrSelOff', 'E8B800', (0, 0, 0, 0), var=True, h='Fill', v='Fill'))
        cv = add(w, U.CanvasPanel, 'Cv_FrTick', 'Bdr_FrSelOn', False)
        for tn, (cx, cy, ln, ang) in (('Bdr_FrTickA', (-3.5, 2.5, 6, 45)), ('Bdr_FrTickB', (2.5, 0, 12, -50))):
            tb = _bdr(w, tn, 'Cv_FrTick', '1A1A1A', (0, 0, 0, 0))
            tb.slot.set_editor_property('layout_data', U.AnchorData(offsets=U.Margin(cx, cy, ln, 2.5), anchors=U.Anchors(minimum=U.Vector2D(0.5, 0.5), maximum=U.Vector2D(0.5, 0.5)), alignment=U.Vector2D(0.5, 0.5)))
            tb.set_editor_property('render_transform', U.WidgetTransform(translation=U.Vector2D(0, 0), scale=U.Vector2D(1, 1), shear=U.Vector2D(0, 0), angle=float(ang)))
            tb.set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)  # clicks reach the row hit button
        cv.set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
        sb_ = _btn(w, 'Btn_FrSel', 'Ov_FrSel', 'FFFFFF', h='Fill', v='Fill')  # LAST child = on top: the real clickable
        sb_.set_editor_property('widget_style', button_style(round_brush(lin('FFFFFF', 0.0), 3.0), round_brush(lin('FFFFFF', 0.18), 3.0), round_brush(lin('FFFFFF', 0.3), 3.0)))
        sov.set_editor_property('visibility', U.SlateVisibility.SELF_HIT_TEST_INVISIBLE)
    elif kind == 'icontext':
        _collapse(_t(w, extra[0], cell, FONTS[0], TEXT, label='', pad=(0, 0, 0, 0), v='Center'))  # state glyph: unused (was a stray 'o'), kept collapsed
        try:
            _t(w, extra[1], cell, FONTS[0], TEXT, v='Center', fill=1.0, h='Fill').set_editor_property('text_overflow_policy', U.TextOverflowPolicy.ELLIPSIS)  # long Doing text clips instead of covering Hull
        except Exception:
            pass


def list_row_wbp(wbp_name, root, data_row, columns, root_kind='vbox', group=None, frame=None, hex=INSET, hit=None, root_pad=(0, 0, 0, 0)):
    """Build row WBP wbp_name (returns the WBP). root (var) = 'vbox' VerticalBox or 'border'(hex). group=dict(name,hdr,arrow,name_txt,summary) adds a collapsed group_header first (vbox only; arrow = TextBlock name). frame=name of a Border (hex) wrapping the data row (Border>HBox, no Button); hit=name of a transparent full-fill Button under the row content (frame Border > Overlay `Ov_<frame>` { Button hit ; HBox data }), hovered/pressed tint white .10/.20. columns=[(name,kind,fill[,extra[,px]])], kind text|chip|rolechip|bar|hull|cargo|img|btn|check|seltoggle|icontext, extra = text size / chip (unused,text) / bar pct name / img (w,h) / btn txt name / icontext (state TextBlock name, txt), px = fixed width; cell wrapper `<name>_Cell`."""
    w = new_wbp(wbp_name)
    if root_kind == 'border':
        _bdr(w, root, '', hex, root_pad, var=True)  # root_pad: outer margin of the row (Escort row right 8)
        par = root
    else:
        _vb(w, root, '', var=True)
        par = root
        if group:
            group_header(w, group['name'], root, group['hdr'], group['arrow'], group['name_txt'], group.get('summary'), icon_arrow=group.get('icon_arrow', False), lead_chk=group.get('lead_chk'))
        if frame:
            _bdr(w, frame, root, hex, (0, 0, 0, 0), var=True, h='Fill')
            par = frame
            if hit:
                add(w, U.Overlay, 'Ov_' + frame, frame, False)
                hb = _btn(w, hit, 'Ov_' + frame, 'FFFFFF', h='Fill', v='Fill')
                hb.set_editor_property('widget_style', button_style(round_brush(lin('FFFFFF', 0.0), 3.0), round_brush(lin('FFFFFF', 0.10), 3.0), round_brush(lin('FFFFFF', 0.20), 3.0)))
                par = 'Ov_' + frame
    _rp = root_pad if root_kind == 'border' else (0, 0, 0, 0)  # the row slot pad IS the root Border padding: add root_pad into it
    _hb(w, data_row, par, var=True, h='Fill', v='Center', pad=(6 + _rp[0], 2 + _rp[1], 6 + _rp[2], 2 + _rp[3]))
    for c in columns:
        _cell(w, c, data_row)
    save(w)
    return w


def form_row_wbp(wbp_name='WBP_FormRow'):
    """Build form row WBP: Txt_Lbl + Btn_Sel/Txt_Sel + Edt_Val + Chk_Val (all var; Lua shows the one control it needs)."""
    w = new_wbp(wbp_name)
    _hb(w, 'Row_Root', '', var=True)
    _t(w, 'Txt_Lbl', 'Row_Root', FONTS[0], DIM, pad=(0, 0, 8, 0), fill=1.0, h='Left', v='Center')
    _sel_btn(w, 'Btn_Sel', 'Txt_Sel', 'Row_Root', fill=1.5, h='Fill', v='Center')
    e = _edit(w, 'Edt_Val', 'Row_Root')
    slot(e, fill=1.5, h='Fill', v='Center')
    add(w, U.CheckBox, 'Chk_Val', 'Row_Root', True)
    save(w)
    return w


def estop(w, pre, parent, pad=(0, 0, 0, 0)):
    """Emergency stop, same in 3 places (pre Rl / Es / Fl): Sz_<pre>Estop 150x32 (v Center) > hazard Bdr_<pre>EstopFrame (pad 3; Fl tab: Row_FlEstopFrame) > rim Bdr_<pre>EstopRim (E8B800 pad 2; Fl: Row_FlEstopRim) > Btn_<pre>EmergencyStop (fills the rim, 140x22, red) > row (Fill) > Txt_<pre>EmergencyStop (centred, 10 bold white)"""
    frame = 'Row_FlEstopFrame' if pre == 'Fl' else 'Bdr_%sEstopFrame' % pre
    _clip(_sz(w, 'Sz_%sEstop' % pre, parent, 150, 32, pad=pad, v='Center'))  # fixed 150 clipped: label ellipsises
    hazard_border(w, frame, 'Sz_%sEstop' % pre, (3, 3, 3, 3), h='Fill', v='Fill')
    rim = 'Row_FlEstopRim' if pre == 'Fl' else 'Bdr_%sEstopRim' % pre
    _bdr(w, rim, frame, 'E8B800', (2, 2, 2, 2), h='Fill', v='Fill')
    bn, tn = 'Btn_%sEmergencyStop' % pre, 'Txt_%sEmergencyStop' % pre
    icon_button(w, bn, rim, None, None, tn, 'EMERGENCY STOP', hex='C81414', h='Fill', v='Fill')
    _find(w, bn).set_editor_property('widget_style', button_style(round_brush(lin('C81414'), 6.0), round_brush(lin('E01818'), 6.0), round_brush(lin('7A0E0E'), 6.0)))
    slot(_find(w, bn + '_Row'), h='Fill', v='Fill')
    t = _find(w, tn)
    t.set_editor_property('color_and_opacity', slate_color(lin('FFFFFF')))
    f = t.get_editor_property('font'); f.set_editor_property('size', FONTS[1])
    try:
        f.set_editor_property('typeface_font_name', 'Bold')
    except Exception as e:
        print('ESTOP bold FAILED', e)
    t.set_editor_property('font', f)
    t.set_editor_property('justification', U.TextJustify.CENTER)
    ellipsize(t)
    slot(t, pad=(0, 0, 0, 0), fill=1.0, h='Fill', v='Center')


def sized_button(w, name, parent, txt_name, label, wpx, hpx, hex=BUTTON, size=FONTS[1], txt_hex=None, shrink=False, **slot_kw):
    """fixed wpx x hpx Button name (SizeBox `name`_Sz gets slot_kw) with one centred label txt_name (font size px)."""
    if _find(w, name):
        return _find(w, name)
    b = icon_button(w, name, parent, None, None, txt_name, label, 12, hex, w_px=None if shrink else wpx, h_px=hpx, **slot_kw)  # shrink: wpx is only a MAX (footers)
    if shrink:
        cap(w, name, wpx)
    else:
        _clip(_find(w, name + '_Sz'))  # long label cannot cover the neighbour
    t = _find(w, txt_name)
    f = t.get_editor_property('font'); f.set_editor_property('size', size); t.set_editor_property('font', f)
    if txt_hex:
        t.set_editor_property('color_and_opacity', slate_color(lin(txt_hex)))
    slot(t, pad=(4, 0, 4, 0), h='Center', v='Center')
    slot(_find(w, name + '_Row'), h='Fill', v='Fill')
    return b


def sel_z(w, key, parent, px, label, img=None):
    """select button: SizeBox Sz_<key> (px wide, 28 high) > Sel_<key> + Txt_Sel<key>; img = image widget name at the left of the button"""
    _sz(w, 'Sz_' + key, parent, px, 28, pad=(0, 0, 2, 0), v='Center')
    _sel_btn(w, 'Sel_' + key, 'Txt_Sel' + key, 'Sz_' + key, label=label, img_name=img, h='Fill', v='Fill')


def icon_only(w, szn, btn, img, parent, icon, pad=(0, 0, 2, 0)):
    """28x28 SizeBox szn > Button btn > Image img (icon, 12 px, centred)"""
    _sz(w, szn, parent, 28, 28, pad=pad, v='Center')
    _btn(w, btn, szn, BUTTON, h='Fill', v='Fill')
    slot(_img(w, img, btn, icon, 12), h='Center', v='Center')
