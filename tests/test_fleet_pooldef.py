import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_fleet_pager as T

BODY = r"""
local MC = dofile(SRC .. "mine_cfg.lua")
-- same literal as tests/test_logic.cpp pl_default_row("titanium", 5)
eq(MC.pool_encode({ MC.pool_default("titanium", 5) }), "titanium:5:0:1:0:0:180", "default matches C++")
local r = MC.pool_row({}, "silica", 9); eq(r.auto, 1, "missing row auto on"); eq(r.rate, 0, "rate 0")
eq(MC.pool_get({}, "silica", 9), nil, "pool_get still nil when missing")
local rows = MC.pool_parse("silica:9:0:0:0:0:180"); eq(MC.pool_row(rows, "silica", 9).auto, 0, "explicit auto=0 kept")
"""

if __name__ == "__main__":
    try:
        T.run(BODY)
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
