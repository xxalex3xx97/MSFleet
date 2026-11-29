import shutil
import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\depsirst\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


PRE = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") end end
'''.replace("@SRC@", SCR.replace("\\", "/") + "/")


def run(body):
    lua = find_lua()
    assert lua, "lua.exe not found"
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(PRE + body + "\nprint('N ' .. n .. ' ' .. fails)\n")
        r = subprocess.run([lua, drv], capture_output=True, text=True, encoding="utf-8", timeout=30)
    out = r.stdout.splitlines()
    assert r.returncode == 0, r.stderr
    assert out and out[-1].startswith("N "), out
    bad = [l for l in out if l.startswith("FAIL")]
    assert not bad, chr(10).join(bad)
    print("ok %s asserts" % out[-1].split()[1])


BODY = r"""
local FC = dofile(SRC .. "fleet_chips.lua")
local t, more = FC.pills({ "Alpha" }); eq(t, "Alpha", "pill"); eq(more, 0, "no more")
t, more = FC.pills({ "Alpha", "B", "C" }); eq(more, 2, "more 2")
t = FC.pills({ "12345678901234" }); eq(t, "12345678901234", "14 kept")
t = FC.pills({ "123456789012345" }); eq(t, "1234567890123\226\128\166", "15 cut")
t, more = FC.pills({}); eq(t, nil, "empty nil"); eq(more, 0, "empty 0")

local function fl(n) local o = {}; for i = 1, n do o[i] = { id = "i" .. i, name = "F" .. i, ships = {} } end; return o end
local ch, k = FC.chips({}, {}, nil, 1000, 7, 10); eq(#ch, 0, "empty fleets"); eq(k, 0, "empty k")
ch, k = FC.chips(fl(3), { i1 = 4 }, nil, 1000, 7, 10)
eq(#ch, 5, "all+3+none"); eq(k, 0, "k0"); eq(ch[1].kind, "all", "first all"); eq(ch[1].active, true, "all active")
eq(ch[2].text, "F1 (4)", "text"); eq(ch[3].text, "F2 (0)", "text0"); eq(ch[5].kind, "none", "none last")
ch, k = FC.chips(fl(15), {}, nil, 100000, 7, 10); eq(k, 5, "max 10 -> k5"); eq(ch[#ch].kind, "more", "more chip"); eq(ch[#ch].text, "+5", "+5")
-- narrow: reserved ~ (9+8+3)*7+66 = 206; each "F1 (0)" = 6*7+22 = 64
ch, k = FC.chips(fl(6), {}, nil, 206 + 64 * 2, 7, 10); eq(k, 4, "fit 2"); eq(#ch, 1 + 2 + 1 + 1, "narrow count")
ch, k = FC.chips(fl(6), {}, { kind = "fleet", id = "i6" }, 206 + 64 * 2, 7, 10)
local seen; for _, c in ipairs(ch) do if c.id == "i6" then seen = c end end
eq(seen ~= nil and seen.active, true, "active shown"); eq(k, 4, "k same"); eq(ch[1].active, false, "all inactive")
eq(ch[3].id, "i6", "swapped for last")
ch = FC.chips(fl(3), {}, { kind = "none" }, 1000, 7, 10); eq(ch[#ch].active, true, "none active"); eq(ch[1].active, false, "all off")

eq(FC.toggle(nil, "all"), nil, "all"); eq(FC.toggle({ kind = "none" }, nil), nil, "nil kind")
local r = FC.toggle(nil, "fleet", "a"); eq(r.kind, "fleet", "set"); eq(r.id, "a", "set id")
eq(FC.toggle(r, "fleet", "a"), nil, "same clears")
r = FC.toggle(r, "fleet", "b"); eq(r.id, "b", "switch")
r = FC.toggle(r, "none"); eq(r.kind, "none", "to none"); eq(r.id, nil, "fleet gone")
eq(FC.toggle(r, "none"), nil, "none clears")
r = FC.toggle(r, "fleet", "a"); eq(r.kind, "fleet", "none->fleet")

local F = { { id = "1", name = "Alpha" }, { id = "2", name = "Beta" } }
local ok, v = FC.rename_check(F, "1", "  Gamma  "); eq(ok, true, "trim ok"); eq(v, "Gamma", "trimmed")
ok, v = FC.rename_check(F, "1", "   "); eq(ok, false, "blank"); eq(v, "empty", "empty")
ok, v = FC.rename_check(F, "1", nil); eq(v, "empty", "nil empty")
ok, v = FC.rename_check(F, "1", "Beta"); eq(ok, false, "dup"); eq(v, "duplicate", "duplicate")
ok, v = FC.rename_check(F, "1", "beta"); eq(ok, true, "case-sensitive")
ok, v = FC.rename_check(F, "1", "Alpha"); eq(ok, true, "self ok")
ok, v = FC.rename_check(F, "1", "a\tb\nc"); eq(v, "a b c", "ctrl -> space")
ok, v = FC.rename_check(F, "1", "\t\n"); eq(v, "empty", "ctrl only empty")
eq(FC.next_name({}), "Fleet 1", "next 1")
eq(FC.next_name({ { name = "Fleet 1" }, { name = "Fleet 3" } }), "Fleet 2", "gap")
eq(FC.next_name({ { name = "Fleet 1" }, { name = "Fleet 2" } }), "Fleet 3", "next 3")
"""


def test_chips():
    run(BODY)


def test_no_fleetgroups_in_lua():
    bad = [n for n in os.listdir(SCR) if n.endswith(".lua")
           and "FleetGroups.txt" in open(os.path.join(SCR, n), encoding="utf-8").read()]
    assert not bad, bad


if __name__ == "__main__":
    test_chips()
    test_no_fleetgroups_in_lua()
