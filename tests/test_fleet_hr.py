"""HR + ESC checks (static): convoy route file name by rid, Btn_GpRoute handler, Haul follow option on Escort.
Run: python -I tests\\test_fleet_hr.py"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCR = os.path.join(ROOT, "mods", "FleetUI", "Scripts")
FAILS = []


def read(name):
    with open(os.path.join(SCR, name), encoding="utf-8") as f:
        return f.read()


def need(text, pat, what):
    if not re.search(pat, text, re.S):
        FAILS.append(what)


def main():
    stubs = read("fleet_stubs.lua")
    ui = read("fleet_ui.lua")
    gt = read("group_tabs.lua")

    # route file per convoy: rid 0 / nil = FleetHaulRoute.txt, else FleetHaulRoute_<rid>.txt
    need(stubs, r'string\.format\("FleetHaulRoute_%d\.txt", rid\)', "route file name FleetHaulRoute_<rid>.txt missing")
    need(stubs, r'function fleet\.haul_route_load\(rid\)', "haul_route_load(rid) signature missing")
    need(stubs, r'function fleet\.haul_route_save\(steps, rep, rid\)', "haul_route_save(steps, rep, rid) signature missing")
    # Haul card passes the convoy id on every load/save
    need(ui, r'pcall\(FS\.haul_route_load, S\.hlRid\)', "haulLoad must pass S.hlRid")
    need(ui, r'pcall\(FS\.haul_route_save, S\.route, S\.routeRep, S\.hlRid\)', "haulFlush must pass S.hlRid")
    need(ui, r'function UI\.hlLeave\(\).*?FS\.haul_groups_save', "UI.hlLeave must save the route and FleetHaulGroups.txt")
    need(ui, r'if S\.routeOpen then UI\.routeClose\(\) end', "onTab must close the route modal (UI.routeClose)")

    # Btn_GpRoute handler (group_tabs.lua GP.bind): opens the route modal, no tab switch
    need(gt, r'UI\.bind_button\(pg, "Btn_GpRoute", function\(\)', "Btn_GpRoute handler missing")
    need(gt, r'UI\.routeOpen\(g\.set\.rid\)', "Btn_GpRoute must call UI.routeOpen(g.set.rid)")
    gp_route = gt[gt.index('"Btn_GpRoute", function()'):gt.index('"Btn_GpEmpty"')]
    if "api.setTab" in gp_route:
        FAILS.append("Btn_GpRoute must NOT call api.setTab")
    need(gt, r'api\.setVis\(pg\("Btn_GpRoute"\), r == "Haul" and 0 or 1\)', "Btn_GpRoute visible only for Haul")

    # ESC: one Follow option per Haul group, target = leader, re-resolved on repaint
    need(ui, r'o\[#o \+ 1\] = \{ id = "hgroup:" \.\. h\.rid', "Sel_FlFollow: hgroup:<rid> option per Haul group missing")
    need(ui, r'UI\.hgLoad\(\)[^\n]*\n\s*if g and g\.hg then', "repaintEscort must re-resolve the convoy leader")
    need(ui, r'sg\.hg, sg\.target = hr, h\.lead', "Follow save must write the leader id as target")
    need(ui, r'lead = g\.ids\[1\]', "hgLoad: leader = first id of the Haul group")

    if FAILS:
        for f in FAILS:
            print("FAIL", f)
        sys.exit(1)
    print("PASS test_fleet_hr")


if __name__ == "__main__":
    main()
