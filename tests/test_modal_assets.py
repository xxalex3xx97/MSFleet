"""Modal widget names must exist in the WBP (cooked if present, else source) and fleet_win must re-walk, never clear, the map."""
import os, re, sys
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ck = os.path.join(R, r"ue\MiningUnitUI\Saved\Cooked\Windows\MiningUnitUI\Content\FleetUI\WBP_FleetWindow.uasset")
src = os.path.join(R, r"ue\MiningUnitUI\Content\FleetUI\WBP_FleetWindow.uasset")
b = open(ck if os.path.exists(ck) else src, "rb").read()
fails = 0
def chk(c, m):
    global fails
    print(("ok   " if c else "FAIL ") + m)
    fails += 0 if c else 1
# FName numbered instances (Opt_Modal_5) are stored as base "Opt_Modal_" + number: accept either form
for n in ("Pnl_Modal", "Edt_ModalSearch", "Sz_ModalList", "Txt_ModalTitle", "Pnl_Sector", "Opt_Modal", "Txt_ModalC1", "Img_ModalIcon", "Bdr_ModalCur", "Bdr_ModalBar"):
    chk(n.encode() in b, "asset has " + n)
# sector selector cells (numbered 1..26 rows): FName base without the _N suffix (stored as "Sz_SecName" + number), like Opt_Modal above
for n in ("Sz_SecName", "Sz_SecId", "Sz_SecDist", "Sz_SecRisk", "Txt_SecRisk", "Txt_SecSt", "Txt_SecHdRisk", "Sz_SecHdId"):
    chk(n.encode() in b, "asset has " + n)
lua = open(os.path.join(R, r"mods\FleetUI\Scripts\fleet_win.lua"), encoding="utf-8").read()
ms = lua[lua.index("local function modalSelect"):lua.index("local function modalOff")]
chk("S.map[n] = nil" not in ms and "S.map[p" not in ms, "modalSelect does not clear walker-filled map entries")
chk("buildMap()" in ms and "retry=1" in ms, "modalSelect re-walks once before aborting")
sys.exit(1 if fails else 0)
