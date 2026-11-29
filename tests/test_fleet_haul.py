"""Tests for mods/FleetUI/Scripts/haul_route.lua (conditions model), run under lua.exe."""
import shutil
import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
HR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts", "haul_route.lua").replace("\\", "/")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


DRIVER = r'''
local M = dofile("@HR@")
local fails, n = 0, 0
local function ok(c, name) n = n + 1; if not c then fails = fails + 1; print("FAIL " .. name) end end
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") end end
local function C(op, val, conn) return { subj = "hull_pct", item = "", op = op, val = val, conn = conn or "and" } end
local function rd(v) return function() return v end end

-- legacy load
local legacy = "P|1\nS|d1|load|Iron|5|1|dock|Iron|lt|50|skip\nS|d2|unload|any|0|1|ship||gt|30|wait\nS|d3|load|Iron|0|1|ship|Iron|eq|3|wait\nS|d4|park|any|0|0|dock||lt|0|wait\n"
local st, rep = M.load_text(legacy)
eq(#st, 4, "legacy count"); ok(rep, "legacy repeat")
eq(#st[1].conds, 1, "legacy synth 1"); eq(st[1].conds[1].subj, "dock_stock", "legacy dock->dock_stock")
eq(st[1].conds[1].val, 50, "legacy val"); eq(st[1].mode, "skip", "legacy mode")
eq(st[2].conds[1].subj, "cargo_pct", "legacy ship empty item"); eq(st[3].conds[1].subj, "ship_item", "legacy ship item")
eq(#st[4].conds, 0, "legacy on=0 no cond")
local t1 = M.save_text(st, rep)
local st2, rep2 = M.load_text(t1)
eq(M.save_text(st2, rep2), t1, "fixed point")

-- no C/E file
local st3 = M.load_text("P|0\nS|d|park|any|0|0|dock||lt|0|wait\n")
eq(#st3, 1, "no C/E loads")

-- eval
local c = { C("gt", 10), C("lt", 5), C("eq", 99, "or") }
ok(not M.eval(c, rd(7)), "a AND b OR c false")
ok(M.eval(c, rd(99)), "a AND b OR c via c")
ok(M.eval({ C("gt", 10), C("lt", 50) }, rd(20)), "and true")
ok(M.eval({}, rd(0)), "empty true")
ok(M.eval({ C("ne", 5) }, rd(4)), "ne"); ok(not M.eval({ C("ne", 5) }, rd(5)), "ne false")
ok(M.eval({ C("le", 5) }, rd(5)), "le"); ok(not M.eval({ C("le", 5) }, rd(6)), "le false")
ok(M.eval({ C("ge", 5) }, rd(5)), "ge"); ok(not M.eval({ C("ge", 5) }, rd(4)), "ge false")

-- cond_toggle / remove / add
local s = M.new()
M.cond_add(s); M.cond_add(s)
ok(not M.cond_toggle(s, 1), "toggle row1 ignored"); eq(s.conds[1].conn, "and", "row1 still and")
ok(M.cond_toggle(s, 2), "toggle row2"); eq(s.conds[2].conn, "or", "row2 or")
M.cond_toggle(s, 2); eq(s.conds[2].conn, "and", "row2 back")
s.conds[2].conn = "or"
M.cond_remove(s, 1); eq(#s.conds, 1, "removed"); eq(s.conds[1].conn, "and", "renormalized first conn")
local f = M.new()
for i = 1, 20 do ok(M.cond_add(f), "cond_add " .. i) end
ok(not M.cond_add(f), "cond_add fails at 20")
local lst = {}
for i = 1, 200 do ok(M.add(lst), "add " .. i) end
local a, why = M.add(lst); ok(not a, "add fails at 200"); eq(why, "full", "add full")

-- truncate
local lines = { "P|0" }
for i = 1, 250 do lines[#lines + 1] = "S|d|park|any|0|0|dock||lt|0|wait" end
eq(#M.load_text(table.concat(lines, "\n")), 200, "250 -> 200")

-- cond_set_subject / clamp
local q = M.cond_new(); q.item = "Iron"; q.val = 500
M.cond_set_subject(q, "hull_pct"); eq(q.item, "", "item reset"); eq(q.val, 100, "pct clamp")
ok(M.subjNeedsItem("ship_item"), "needs item"); ok(not M.subjNeedsItem("fuel_pct"), "no item"); eq(M.unit("waited_s"), "s", "unit")

-- sentence
local x = M.new(); x.dock = "A"; x.item = "Ti"
x.conds = { { subj = "dock_stock", item = "", op = "gt", val = 100, conn = "and" }, { subj = "cargo_pct", item = "", op = "lt", val = 50, conn = "and" } }
local function itf(i) return i == "Ti" and "Titanium Ore" or i end
local function dkf(d) return "Dock " .. d end
eq(M.sentence(x, itf, dkf), "Load Titanium Ore at Dock A only if item stock at dock > 100 AND ship cargo % < 50, else wait", "sentence")
x.mode = "skip"; x.minwait = 20
eq(M.sentence(x, itf, dkf), "Load Titanium Ore at Dock A only if item stock at dock > 100 AND ship cargo % < 50, else skip, min wait 20s", "sentence skip+minwait")
x.mode = "stop"; x.minwait = 0
ok(M.sentence(x, itf, dkf):find("else stop the route$") ~= nil, "sentence stop")
x.conds = {}; x.mode = "wait"
eq(M.sentence(x, itf, dkf), "Load Titanium Ore at Dock A", "sentence no conds")
local w = M.new(); w.act = "wait"; w.amt = 15
eq(M.sentence(w), "Wait 15s", "sentence wait")

-- mirror
local m = M.new(); m.dock = "d"; m.conds = { { subj = "dock_stock", item = "Iron", op = "ne", val = 5, conn = "and" } }; m.mode = "stop"
eq(M.line(m), "S|d|load|any|0|1|dock|Iron|lt|5|skip", "mirror stop/ne")
m.conds[1].op = "le"; ok(M.line(m):find("|lt|5|skip$") ~= nil, "mirror le")
m.conds[1].op = "ge"; ok(M.line(m):find("|lt|5|skip$") ~= nil, "mirror ge")
m.conds[1].op = "gt"; m.conds[1].subj = "hull_pct"; ok(M.line(m):find("|ship||gt|") == nil and M.line(m):find("|ship|") ~= nil, "mirror ship scope")
local full = M.lines(m)
eq(full[2], "C|hull_pct|Iron|gt|5|and", "C line"); eq(full[3], "E|stop|0", "E line")
local sm, _ = M.load_text(M.save_text({ m }, false))
eq(sm[1].mode, "stop", "stop round trip")

print("COUNT " .. n .. " FAILS " .. fails)
os.exit(fails == 0 and 0 or 1)
'''.replace("@HR@", HR)


def main():
    lua = find_lua()
    if not lua:
        print("lua.exe not found")
        return 1
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w") as fh:
            fh.write(DRIVER)
        r = subprocess.run([lua, drv], capture_output=True, text=True, timeout=30)
    print(r.stdout.strip())
    if r.stderr.strip():
        print(r.stderr.strip()[:500])
    return 0 if r.returncode == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
