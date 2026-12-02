"""Ship names are display only: no C++ decision may read a name or a Fleet tag.
Run: python -I tests\test_fleet_tags_inert.py"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.dirname(HERE), "mods", "MSFleet")


def files():
    out = {}
    for pat in ("*.hpp", "*.cpp"):
        for p in glob.glob(os.path.join(SRC, pat)):
            with open(p, encoding="utf-8", errors="replace") as f:
                out[os.path.basename(p)] = f.read().splitlines()
    return out


def code_hits(F, sym):
    """(file, lineno, line) where sym is in the code part (before //) of a line."""
    hits = []
    for fn, lines in F.items():
        for i, l in enumerate(lines, 1):
            if sym in l.split("//")[0]:
                hits.append((fn, i, l.strip()))
    return hits


def check_only_defs(F, sym, allowed_file, defpat):
    for fn, i, l in code_hits(F, sym):
        assert fn == allowed_file and re.search(defpat, l), "%s used outside its definition: %s:%d %s" % (sym, fn, i, l[:100])


def run():
    F = files()
    assert F, "no MSFleet sources found"
    check_only_defs(F, "ship_tags_parse(", "mb_logic.hpp", r"ship_tags_parse\(const std::string")
    check_only_defs(F, "fleet_tag_user_owned(", "mb_logic.hpp", r"bool fleet_tag_user_owned\(")
    check_only_defs(F, "fl_tag_pool_match(", "mb_fleetlogic.hpp", r"bool fl_tag_pool_match\(")
    # g_fleet_tag: only inside mb_fleettags.hpp (declaration + refresh), never read elsewhere
    for fn, i, l in code_hits(F, "g_fleet_tag"):
        assert fn == "mb_fleettags.hpp", "g_fleet_tag read outside mb_fleettags.hpp: %s:%d %s" % (fn, i, l[:100])
    assert "fl_mine_considered(g_ships_extra.count(sid) != 0, false)" in "\n".join(F["mod_mine.hpp"]), "mod_mine.hpp: ship-name exclusion is back"
    for fn, lines in F.items():
        assert not any("FleetRoleTags" in l for l in lines), "C++ reads FleetRoleTags.txt: " + fn
    # pool plan has no name input
    pool = F["mb_pool.hpp"]
    for l in pool:
        if re.match(r"\s*struct (PlShip|PlRow)\b", l):
            assert "name" not in l.split("//")[0].lower(), "name field in " + l[:60]
    sig = [l for l in pool if re.search(r"\bpl_plan\s*\(", l.split("//")[0]) and not re.search(r"=\s*pl_plan|\)\s*;", l.split("//")[0])]
    assert sig, "pl_plan definition not found"
    for l in sig:
        assert not re.search(r"std::string\s*&?\s*\w*name", l.split("//")[0], re.I), "pl_plan takes a name: " + l[:100]
    # ship name maps live only in logic/mining/net, never in the pool or a pl_plan line
    for sym in ("g_ship_names", "g_net_ship_names"):
        for fn, i, l in code_hits(F, sym):
            assert fn in ("mb_logic.hpp", "mb_mining.hpp", "mb_net.hpp"), "%s used in %s:%d" % (sym, fn, i)
            assert "pl_plan" not in l, "%s on a pl_plan line: %s:%d" % (sym, fn, i)
        assert not any(sym in l for l in pool), sym + " in mb_pool.hpp"


def test_tags_inert():
    run()


if __name__ == "__main__":
    try:
        run()
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
