"""Override badge (UI.custom / UI.cname in fleet_ui.lua): extracts the block, runs it with a fake SC doc.
Run: python -I tests\test_fleet_badge.py"""
import os
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from test_fleet_shipwin import SRC, find_lua, read  # noqa: E402

lua = find_lua()
if not lua:
    print("SKIP no lua")
    sys.exit(0)
m = re.search(r"-- custom badge:.*?\ndo\n.*?\nend\n", read(os.path.join(SRC, "fleet_ui.lua")), re.S)
if not m:
    print("FAIL block not found")
    sys.exit(1)
test = """local UI = {}
local DOC
UI.SC = { read = function() return DOC end }
%s
local fails = 0
local function eq(n, a, b) if a == b then print("ok " .. n) else print("FAIL " .. n .. " got " .. tostring(a)); fails = fails + 1 end end
local function fresh(doc) DOC = doc; os.execute = nil; return doc end
local clock = 0
os.clock = function() clock = clock + 1; return clock end   -- every call outruns the 0.5 s cache
fresh({ ship = {} })
eq("none", UI.cname("Foo", 7), "Foo")
fresh({ ship = { ["7"] = { ["fuel.min"] = 1 } } })
eq("fuel key", UI.cname("Foo", 7), "Foo  (custom)")
eq("other ship", UI.cname("Bar", 8), "Bar")
fresh({ ship = { ["7"] = { ["mine.ore"] = "Iron" } } })
eq("mine key", UI.cname("Foo", 7), "Foo  (custom)")
fresh({ ship = { ["7"] = {} } })
eq("empty layer", UI.cname("Foo", 7), "Foo")
os.exit(fails == 0 and 0 or 1)
""" % m.group(0)
with tempfile.NamedTemporaryFile("w", suffix=".lua", delete=False) as t:
    t.write(test)
r = subprocess.run([lua, t.name], capture_output=True, text=True)
os.unlink(t.name)
print(r.stdout + r.stderr)
sys.exit(r.returncode)
