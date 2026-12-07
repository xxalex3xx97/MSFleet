"""rows_json.lua (flat array of objects codec) run under lua.exe: escapes, UTF-8, numbers, bools, malformed input.
Run: python -I tests\\test_fleet_rows.py"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts").replace("\\", "/")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MainSequence"):
        if root:
            pth = os.path.join(root, r"tools\lua\lua.exe")
            if os.path.exists(pth):
                return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


DRIVER = r"""
local J = dofile([==[SRC/rows_json.lua]==])
local fails, oks = 0, 0
local function check(name, cond)
  if cond then oks = oks + 1; print("ok " .. name) else fails = fails + 1; print("FAIL " .. name) end
end

-- exact text: name A|B"C<LF>D escaped, keys sorted
local name = 'A|B"C\nD'
local txt = J.encode({ { name = name, n = 2.5, on = true } })
check("encode exact", txt == '[{"n":2.5,"name":"A|B\\"C\\nD","on":true}]')

-- round trip: awkward name, all escapes, UTF-8 (u-umlaut, check mark, rocket), numbers, bools
local utf8s = "Z\xC3\xBC" .. "rich \xE2\x9C\x93 \xF0\x9F\x9A\x80"
local rows = { { name = "A|B\"C\nD\\E\tF\r\b\f", utf = utf8s, big = 1e-7, neg = -2.5, t = true, f = false } }
local back, err = J.decode(J.encode(rows))
check("round trip decode ok " .. tostring(err), back ~= nil)
check("round trip name", back and back[1].name == rows[1].name)
check("round trip utf8", back and back[1].utf == utf8s)
check("round trip numbers", back and back[1].big == 1e-7 and back[1].neg == -2.5)
check("round trip bools", back and back[1].t == true and back[1].f == false)

-- control chars use \u00XX, decoder reads \u escapes and surrogate pairs
check("ctrl escape", J.encode({ { s = "\1" } }) == '[{"s":"\\u0001"}]')
local u = J.decode('[{"a":"\\u00fc\\u2713","b":"\\ud83d\\ude80"}]')
check("decode u escapes", u and u[1].a == "\xC3\xBC\xE2\x9C\x93" and u[1].b == "\xF0\x9F\x9A\x80")

-- empty array / object, spacing
check("empty array", J.encode({}) == "[]" and #J.decode("[]") == 0)
check("empty object", J.decode(" [ { } ] ") and next(J.decode(" [ { } ] ")[1]) == nil)
local sp = J.decode('[\n {"x" : 3,\n "y": false}\n]')
check("spacing", sp and sp[1].x == 3 and sp[1].y == false)

-- malformed input = nil + message
local bad = { "", "{}", '[{"a":1}', '[{"a":1},]', '[{"a":"x}]', '[{"a":"\1"}]', '[{"a":"\\q"}]',
  '[{"a":"\\u12G4"}]', '[{"a":nan}]', '[{"a":1}] x', "[{a:1}]", '[{"a":1e}]' }
local all_nil = true
for _, b in ipairs(bad) do
  local r, m = J.decode(b)
  if r ~= nil or type(m) ~= "string" then all_nil = false; print("  accepted: " .. b) end
end
check("malformed rejected", all_nil)

-- unsupported value type is an error
check("bad type errors", not pcall(J.encode, { { k = {} } }))

print(string.format("test_fleet_rows: %d passed, %d failed", oks, fails))
os.exit(fails == 0 and 0 or 1)
"""


def main():
    lua = find_lua()
    if not lua:
        print("SKIP lua.exe not found")
        return 0
    script = DRIVER.replace("SRC", SRC)
    p = subprocess.run([lua, "-"], input=script, capture_output=True, text=True, encoding="utf-8")
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    if p.returncode != 0:
        print("FAIL test_fleet_rows: lua exit %d" % p.returncode)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
