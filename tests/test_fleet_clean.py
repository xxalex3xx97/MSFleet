import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_fleet_pager as T

BODY = r"""
local SEC = dofile(SRC .. "sectors.lua")
local J = dofile(SRC .. "jobs_model.lua")
local secs = SEC.parse({ { "1", "Alpha", "", "", "1,0,0,0" }, { "2", "Beta", "", "", "1,10,0,0" } })
local clut = SEC.clutter_parse({ { "2", "9", "1,10,0,0" }, { "1", "9", "1,0,0,0" }, { "3", "4", "" }, { "!off" }, { "4", "0", "1,5,0,0" }, { "x", "y", "" } })
eq(#clut, 4, "clutter_parse keeps ids 2,1,3,4; skips !off and non-numeric count")
local m = SEC.merge(secs, clut, { 1, 0, 0, 0 })
eq(#m, 3, "count 0 dropped"); eq(m[1].id, "1", "tie on 9: Alpha before Beta"); eq(m[2].id, "2", "second")
eq(m[3].id, "3", "third"); eq(m[3].name, "Sector 3", "unknown sector name"); eq(m[1].km, "0 km", "km here"); eq(m[2].km, "20 km", "km Beta"); eq(m[3].km, "-", "km unknown")
eq(SEC.label("any", secs), "Any sector", "label any"); eq(SEC.CLEAN_SPECIALS[1].id, "any", "clean special")
eq(J.clean_text("collecting", "SWEEP: cleaning Beta"), "Cleaning Beta", "cleaning sector")
eq(J.clean_text("idle", "HALT: Clean done"), "Clean done", "done")
eq(J.clean_text("collecting", "SWEEP: collecting ore"), "Cleaning", "plain sweep")
eq(J.clean_text("idle", "HALT: x"), nil, "other")
"""

if __name__ == "__main__":
    try:
        T.run(BODY)
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
