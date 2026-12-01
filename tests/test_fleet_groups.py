"""Groups page checks: every widget name group_tabs.lua uses exists in the pak builders (add_role_pages.py / add_fleet_window.py).
Run: python -I tests\\test_fleet_groups.py"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GT = os.path.join(ROOT, "mods", "FleetUI", "Scripts", "group_tabs.lua")
PY_FILES = [os.path.join(ROOT, "ue", "MiningUnitUI", "scripts", n) for n in ("add_role_pages.py", "add_fleet_window.py")]
FAILS = []


def read(p):
    with open(p, encoding="utf-8") as f:
        return f.read()


def main():
    lua = read(GT)
    m = re.search(r"GP\.NAMES = \{(.*?)\}", lua, re.S)
    names = re.findall(r'"([A-Za-z_]\w*)"', m.group(1)) if m else []
    if not names:
        FAILS.append("GP.NAMES not found in group_tabs.lua")
    py = "\n".join(read(p) for p in PY_FILES)
    quoted = set(re.findall(r"['\"]([A-Za-z_]\w*)['\"]", py))
    # field rows are built by add_role_pages.py from GP_FIELDS (letter, key, label, kind) + field('GpTgt', ...)
    fields = re.findall(r"\('([ACDH])', '(\w+)', '[^']*', '(\w+)'\)", py)
    field_ids = {"GpTgt"} | {"Gp%s_%s" % (L, k) for L, k, _ in fields}
    field_kind = {"Gp%s_%s" % (L, k): kind for L, k, kind in fields}
    missing = []
    for n in names:
        if n in quoted:
            continue
        mm = re.match(r"^(Row_|Edt_|Sel_|Chk_|Txt_Sel)(Gp\w+)$", n)
        if mm and mm.group(2) in field_ids:
            # Row_ always; Edt_/Chk_/Sel_ only for the kind the pak declares; Txt_Sel (caption) for selects
            kind = field_kind.get(mm.group(2), "select")
            want = {"Row_": True, "Edt_": kind == "number", "Chk_": kind == "check", "Sel_": kind == "select",
                    "Txt_Sel": kind == "select"}[mm.group(1)]
            if want:
                continue
        pooled = re.match(r"^(.*)_(\d+)$", n)   # pooled rows: pak builds 'Row_GpCRow_%d' % n
        if pooled and ("'%s_%%d'" % pooled.group(1)) in py:
            continue
        missing.append(n)
    # estop(w, 'Gp', ...) (uicomp.py) builds Btn_/Txt_GpEmergencyStop; add_role_pages.py footer(w, 'Gp', ...) calls it
    estop_gp = "'Btn_%sEmergencyStop'" in read(os.path.join(ROOT, "ue", "MiningUnitUI", "scripts", "uicomp.py")) and "footer(w, 'Gp'" in py
    missing = [n for n in missing if not (estop_gp and n in ("Btn_GpEmergencyStop", "Txt_GpEmergencyStop"))]
    print("info group names: %d in GP.NAMES, %d missing" % (len(names), len(missing)))
    if missing:
        FAILS.append("GP.NAMES not in add_role_pages.py / add_fleet_window.py: " + ", ".join(missing))


if __name__ == "__main__":
    main()
    if FAILS:
        for f in FAILS:
            print("FAIL", f)
        sys.exit(1)
    print("PASS test_fleet_groups")
