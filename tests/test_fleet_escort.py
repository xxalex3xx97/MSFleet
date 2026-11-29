"""escort_groups.lua pure-module checks. Run: python tests\\test_fleet_escort.py"""
import shutil
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCR = os.path.join(ROOT, "mods", "FleetUI", "Scripts")
EGP = os.path.join(SCR, "escort_groups.lua").replace("\\", "/")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


LUA = find_lua()
PRE = 'local EG = dofile("%s")\nlocal function dump(gs) return EG.serialize(gs) end\n' % EGP


def run(body):
    if LUA is None:
        raise AssertionError("lua.exe not found")
    with tempfile.NamedTemporaryFile("w", suffix=".lua", delete=False) as f:
        f.write(PRE + body)
        p = f.name
    try:
        r = subprocess.run([LUA, p], capture_output=True, text=True)
    finally:
        os.remove(p)
    if r.returncode:
        raise AssertionError(r.stderr.strip())
    return r.stdout.replace("\r", "")


FAILS = []


def check(name, body, want):
    try:
        got = run(body)
        if got != want:
            FAILS.append("%s: got %r want %r" % (name, got, want))
    except AssertionError as e:
        FAILS.append("%s: %s" % (name, e))


check("legacy", 'local g = EG.parse("5\\n3\\n\\n12\\n") io.write(#g, "/", g[1].target, "/", g[1].dist, "/", g[1].form, "/", dump(g))',
      "1/captain/300/diamond/captain|300|diamond|3,5,12|stay\n")
check("roundtrip", 'local t = "captain|500|line|1,2|stay\\n77|300|diamond|9|stay\\n" io.write(dump(EG.parse(t)) == t and "ok" or "bad")', "ok")
check("flee roundtrip", 'local t = "captain|300|diamond|1,2|stay||0\\na|300|diamond|3|stay|5|45\\n" io.write(dump(EG.parse(t)) == t and "ok" or "bad")', "ok")
check("flee default", 'local g = EG.parse("a|1|f|2|stay\\n") io.write(g[1].flee)', "30")
check("lite roundtrip", 'local t = "captain|300|diamond|1,2|stay||30|0\\na|300|diamond|3|stay||30|3\\nb|300|diamond|4|stay\\n" io.write(dump(EG.parse(t)) == t and "ok" or "bad")', "ok")
check("lite default", 'local g = EG.parse("a|1|f|2|stay\\n") io.write(g[1].lite)', "2")
check("lite clamp", 'local g = EG.parse("a|1|f|2|stay||30|99\\n") io.write(g[1].lite)', "10")
check("mixed", 'local g = EG.parse("42|100|line|1\\n8\\n7|300|diamond|2\\n") io.write(#g, ":", dump(g))',
      "2:42|100|line|1,8|stay\n7|300|diamond|2|stay\n")
check("mixed legacy first", 'local g = EG.parse("8\\n") io.write(dump(g))', "captain|300|diamond|8|stay\n")
check("garbage", 'local g = EG.parse("hello world\\n|||\\nx|abc|f|1\\ncaptain|10|f|1\\n??\\n") io.write(#g, ":", dump(g))',
      "1:captain|10|f|1|stay\n")
check("empty", 'io.write(#EG.parse(""), #EG.parse(nil), dump({}) == "" and "e" or "x")', "00e")
check("dup first wins", 'local g = EG.parse("a|1|f|5,6\\nb|1|f|6,7\\n") io.write(dump(g))', "a|1|f|5,6|stay\nb|1|f|7|stay\n")
check("add moves", 'local g = {EG.new("captain"), EG.new("9")} EG.add(g,1,"4") EG.add(g,2,"4") io.write(#g[1].ids, #g[2].ids, EG.groupOf(g,"4"))', "012")
check("groupOf", 'local g = {EG.new()} EG.add(g,1,3) io.write(EG.groupOf(g,"3"), tostring(EG.groupOf(g,"4")))', "1nil")
check("remove", 'local g = {EG.new()} EG.add(g,1,3) EG.remove(g,3) io.write(#g[1].ids, tostring(EG.groupOf(g,3)))', "0nil")
check("del", 'local g = {EG.new(), EG.new("9")} EG.add(g,2,"1") EG.add(g,2,"2") local r = EG.del(g,2) io.write(#g, ":", table.concat(r, ","))', "1:1,2")
check("label", 'local n = function(i) return "Medium Miner " .. i end local a, b = EG.new("4"), EG.new() a.ids = {"1","2"} b.ids = {"3"} io.write(EG.label(2,a,n), "|", EG.label(1,b,n))',
      "Group 2: follows Medium Miner 4, 2 ships|Group 1: follows You (Captain), 1 ship")
check("numeric sort", 'local g = EG.new() g.ids = {"10","9","100","2"} io.write(dump({g}))', "captain|300|diamond|2,9,10,100|stay\n")
check("offer roles", 'io.write(tostring(EG.offer("None",false)),tostring(EG.offer("Defend",false)),tostring(EG.offer("Attack",false)),tostring(EG.offer("Escort",false)))', "truetruetruetrue")
check("offer mine/haul", 'io.write(tostring(EG.offer("Mine",false)),tostring(EG.offer("Haul",false)),tostring(EG.offer("Mine",true,"paused")),tostring(EG.offer("Haul",false,"")))', "falsefalsefalsefalse")
check("offer unknown role", 'io.write(tostring(EG.offer("Foo",false)))', "false")
check("offer nil role", 'io.write(tostring(EG.offer(nil,false)))', "true")
check("offer grouped running", 'io.write(tostring(EG.offer("Escort",true,"holding")),tostring(EG.offer("Escort",true,"moving")),tostring(EG.offer("Escort",true,"following")),tostring(EG.offer("Escort",true,"refuelling")),tostring(EG.offer("Escort",true,"defending")))', "falsefalsefalsefalsefalse")
check("offer grouped idle/parked", 'io.write(tostring(EG.offer("Escort",true,"paused")),tostring(EG.offer("Escort",true,"")),tostring(EG.offer("Escort",true,nil)))', "truetruetrue")
check("offer ungrouped escort role", 'io.write(tostring(EG.offer("Escort",false,"holding")))', "true")

if LUA is None:
    FAILS.append("lua.exe not found")
for pth in ("escort_groups.lua", "fleet_stubs.lua"):
    if LUA:
        r = subprocess.run([LUA, "-e", 'assert(loadfile([[%s]]))' % os.path.join(SCR, pth)], capture_output=True, text=True)
        if r.returncode:
            FAILS.append("syntax %s: %s" % (pth, r.stderr.strip()))
print("FAIL" if FAILS else "PASS")
for f in FAILS:
    print("  " + f)
sys.exit(1 if FAILS else 0)
