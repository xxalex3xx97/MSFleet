"""role_groups.lua pure-module checks (Attack/Defend/Clean groups). Run: python -I tests\test_fleet_rgroups.py"""
import shutil
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCR = os.path.join(ROOT, "mods", "FleetUI", "Scripts")
RGP = os.path.join(SCR, "role_groups.lua").replace("\\", "/")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


LUA = find_lua()
PRE = """local RG = dofile("%s")
local function dump(gs) return RG.serialize(gs) end
""" % RGP


def run(body):
    if LUA is None:
        raise AssertionError("lua.exe not found")
    with tempfile.NamedTemporaryFile("w", suffix=".lua", delete=False, encoding="utf-8") as f:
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


check("roles", r"""io.write(table.concat(RG.ROLES, ","))""", "Attack,Defend,Clean,Haul")
check("roundtrip haul", r"""local t = "Haul|route|rid=2;sp=150|5,6\n" io.write(dump(RG.parse(t)) == t and "ok" or dump(RG.parse(t)))""", "ok")
check("haul defaults", r"""local g = RG.new("Haul") io.write(g.target, g.set.sp, g.set.rid)""", "route1500")
check("vals haul", r"""local g = RG.new("Haul") g.set.rid = 2 io.write(RG.vals(g).route, RG.vals(g).spacing)""", "2150")
check("label haul", r"""local g = RG.new("Haul") g.set.rid = 2 g.ids = {"5","6"} io.write(RG.label(1,g,{}))""", "Convoy 1: route 2, 2 ships")
check("roundtrip attack", r"""local t = "Attack|whole|coop=0;emer=0;fight=0;flee=30;idle=hold;km=30;pick=closest;warp=0|1,2\n" io.write(dump(RG.parse(t)) == t and "ok" or dump(RG.parse(t)))""", "ok")
check("roundtrip defend", r"""local t = "Defend|sector:12|R=15;fight=0;flee=30;giveup=25;lkm=0;loiter=hold;pick=closest;ret=0|7\n" io.write(dump(RG.parse(t)) == t and "ok" or dump(RG.parse(t)))""", "ok")
check("roundtrip clean", r"""local t = "Clean|any|cores=1;ores=1;shards=1|4,5\n" io.write(dump(RG.parse(t)) == t and "ok" or dump(RG.parse(t)))""", "ok")
check("unknown role skipped", r"""io.write(dump(RG.parse("Foo|x|||1\nClean|any||2\n")))""", "Clean|any|cores=1;ores=1;shards=1|2\n")
check("empty target skipped", r"""io.write(#RG.parse("Clean|||1\n"))""", "0")
check("known keys only", r"""io.write(dump(RG.parse("Attack|whole|zz=9;km=5|3\n")))""", "Attack|whole|coop=0;emer=0;fight=0;flee=30;idle=hold;km=5;pick=closest;warp=0|3\n")
check("dup first wins", r"""io.write(dump(RG.parse("Attack|whole||1,2\nDefend|none||2,3\n")))""",
      "Attack|whole|coop=0;emer=0;fight=0;flee=30;idle=hold;km=30;pick=closest;warp=0|1,2\nDefend|none|R=15;fight=0;flee=30;giveup=25;lkm=0;loiter=hold;pick=closest;ret=0|3\n")
check("numeric sort", r"""local g = RG.new("Clean") g.ids = {"10","9","100","2"} io.write(dump({g}))""", "Clean|any|cores=1;ores=1;shards=1|2,9,10,100\n")
check("add moves", r"""local g = {RG.new("Attack"), RG.new("Defend")} RG.add(g,1,"4") RG.add(g,2,"4") io.write(#g[1].ids, #g[2].ids, RG.groupOf(g,"4"))""", "012")
check("groupOf", r"""local g = {RG.new("Clean")} RG.add(g,1,3) io.write(RG.groupOf(g,3), tostring(RG.groupOf(g,"4")))""", "1nil")
check("remove", r"""local g = {RG.new("Clean")} RG.add(g,1,3) RG.remove(g,3) io.write(#g[1].ids, tostring(RG.groupOf(g,3)))""", "0nil")
check("del", r"""local g = {RG.new("Attack"), RG.new("Defend")} RG.add(g,2,"1") RG.add(g,2,"2") local r = RG.del(g,2) io.write(#g, ":", table.concat(r, ","))""", "1:1,2")
check("ofRole", r"""local g = RG.parse("Attack|whole||1\nDefend|none||2\nAttack|hold||3\n") local o = RG.ofRole(g,"Attack") io.write(#o, o[1].i, o[2].i, o[2].g.target)""", "213hold")
check("label", r"""local a = RG.new("Clean") a.ids = {"1","2"} local b = RG.new("Defend") b.target = "sector:12" b.ids = {"3"} io.write(RG.label(1,b,{{id="12",name="Alpha"}}), "|", RG.label(2,a,{}))""",
      "Group 1: Alpha (12), 1 ship|Group 2: any, 2 ships")
check("label cnt", r"""local a = RG.new("Clean") a.ids = {"1","2"} io.write(RG.label(1,a,{},nil,1))""", "Group 1: any, 1 ship")
check("vals attack", r"""local v = RG.vals(RG.new("Attack")) io.write(v.search, v.searchKm, v.pick, v.flee, v.idle)""", "current30closest30hold")
check("vals fight flee 0", r"""local g = RG.new("Attack") g.set.fight = 1 io.write(RG.vals(g).flee)""", "0")
check("vals attack sector", r"""local g = RG.new("Attack") g.target = "3" local v = RG.vals(g) io.write(v.search, v.mission, v.warp, v.after)""", "311return")
check("vals attack whole", r"""local v = RG.vals(RG.new("Attack")) io.write(v.mission, v.warp)""", "00")
check("vals attack current", r"""local g = RG.new("Attack") g.target = "current" local v = RG.vals(g) io.write(v.mission, v.warp)""", "00")
check("vals defend", r"""local v = RG.vals(RG.new("Defend")) io.write(v.anchor, "|", v["return"], "|", v.R, "|", v.flee, "|", v.pick)""", "none|0|15|30|closest")
check("vals defend sector", r"""local b = RG.new("Defend") b.target = "sector:12" io.write(RG.vals(b).anchor)""", "sector:12")
check("vals clean", r"""io.write(RG.vals(RG.new("Clean")).area)""", "any")
check("vals clean kinds", r"""local g = RG.new("Clean") local a = RG.vals(g).kinds g.set.shards = 0 io.write(a, RG.vals(g).kinds)""", "75")
check("defaults",r"""io.write(RG.new("Attack").target, RG.new("Defend").target, RG.new("Clean").target, tostring(RG.new("Foo")))""", "currentnoneanynil")

check("attack default current", r"""local a = RG.new("Attack") io.write(a.target, a.set.warp)""", "current0")
check("defend default hold", r"""local d = RG.new("Defend") io.write(d.set.loiter, d.set.lkm)""", "hold0")
check("vals new keys", r"""local a = RG.new("Attack") a.set.warp = 1 local d = RG.new("Defend") d.set.loiter = "circle" d.set.lkm = 5
  io.write(RG.vals(a).warp, "|", RG.vals(d).loiter, "|", RG.vals(d).lkm)""", "1|circle|5")
check("parse keeps new keys", r"""io.write(dump(RG.parse("Attack|current|warp=1;fight=0|4\nDefend|station:12|loiter=drift;lkm=7|5\n")))""",
      "Attack|current|coop=0;emer=0;fight=0;flee=30;idle=hold;km=30;pick=closest;warp=1|4\nDefend|station:12|R=15;fight=0;flee=30;giveup=25;lkm=7;loiter=drift;pick=closest;ret=0|5\n")
check("label station", r"""local d = RG.new("Defend") d.target = "station:12" d.ids = {"3"} io.write(RG.label(1,d,{},{{id=12,name="Hub"}}))""",
      "Group 1: Hub, 1 ship")

if LUA is None:
    FAILS.append("lua.exe not found")
if LUA:
    r = subprocess.run([LUA, "-e", "assert(loadfile([[%s]]))" % RGP], capture_output=True, text=True)
    if r.returncode:
        FAILS.append("syntax role_groups.lua: %s" % r.stderr.strip())
print("FAIL" if FAILS else "PASS")
for f in FAILS:
    print("  " + f)
sys.exit(1 if FAILS else 0)
