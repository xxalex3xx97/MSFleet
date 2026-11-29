import shutil
import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\depsirst\LuaRaw\lua.exe"):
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
local P = dofile(SRC .. "listutil.lua")
local SE = dofile(SRC .. "session.lua")
eq(P.rowsPerPage(700, 36, 6, 18), 18, "rpp hi")
eq(P.rowsPerPage(500, 36, 6, 18), 13, "rpp mid")
eq(P.rowsPerPage(100, 36, 6, 18), 6, "rpp min")
eq(P.rowsPerPage(50, 36, 6, 18), 14, "rpp small")
eq(P.rowsPerPage(nil, 36, 6, 18), 14, "rpp nil")

local function mk(s) local r = {}; for c in s:gmatch("%S") do r[#r + 1] = { k = c == "H" and "hdr" or "item" } end; return r end
local function pg(s, n)
  local o = {}
  for _, p in ipairs(P.pages(mk(s), n)) do o[#o + 1] = p.a .. "-" .. p.b end
  return table.concat(o, ",")
end
eq(pg("H I I I H I I I", 4), "1-4,5-8", "pages A")
eq(pg("H I I H I I", 4), "1-3,4-6", "pages B")
eq(pg("H I H", 3), "1-3", "pages C")
eq(pg("", 4), "1-0", "pages empty")
eq(pg("H H", 1), "1-1,2-2", "pages HH")

eq(P.clamp(5, 3), 3, "clamp hi"); eq(P.clamp(0, 3), 1, "clamp lo"); eq(P.clamp(nil, 2), 1, "clamp nil")

local B = mk("H I I H I I")
local ps = P.pages(B, 4)
local lo, hi, tot, on = P.shipRange(B, ps[1])
eq(lo, 1, "lo1"); eq(hi, 2, "hi1"); eq(tot, 4, "tot"); eq(P.info(lo, hi, tot, on), "Ships 1-2 of 4", "info1")
lo, hi, tot, on = P.shipRange(B, ps[2])
eq(P.info(lo, hi, tot, on), "Ships 3-4 of 4", "info2")
eq(P.info(1, 0, 0, 0), "", "info 0")
lo, hi, tot, on = P.shipRange(mk("H I I"), { a = 1, b = 1 })
eq(P.info(lo, hi, tot, on), "Ships - of 2", "info hdr only")

local all = { { id = "any", text = "Any item", pin = true }, { id = "a", text = "Hull Plating" }, { id = "b", text = "Titanium Ore" }, { id = "c", text = "Superalloy", sub = "alloy hull" } }
eq(#P.match(all, ""), 4, "m empty"); eq(#P.match(all, "hull"), 3, "m hull"); eq(#P.match(all, "HULL"), 3, "m HULL")
eq(#P.match(all, "zzz"), 1, "m zzz"); eq(#P.match(all, nil), 4, "m nil")

local function tg(...) local r = {}; for _, n in ipairs({ ... }) do r[#r + 1] = { k = "item", item = { name = n } } end; return r end
local T = tg("Medium Miner 1 [NICKEL]", "Mini miner 4 [WATERICE]", "first ship")
eq(#P.filterItems(T, ""), 3, "tf empty"); eq(#P.filterItems(T, nil), 3, "tf nil"); eq(#P.filterItems(T, "miner"), 2, "tf miner")
eq(#P.filterItems(T, "NICKEL"), 1, "tf ore"); eq(#P.filterItems(T, "zzz"), 0, "tf none"); eq(#P.filterItems(T, "[w"), 1, "tf plain")
eq(#P.pages(P.filterItems(T, "zzz"), 6), 1, "tf pages empty")

local S = { page = 2, rlRole = "Haul", sel = { a = true, b = false }, fold = { Escort = true }, fleetFilter = { kind = "fleet", id = 7 }, fpage = 3, haulOff = 12, escSel = 2, cur = "a", filterGen = 1 }
local X = {}
eq(SE.snapshot(S, X), true, "snap")
eq(X.sel.a, true, "X.sel.a"); eq(X.sel.b, nil, "X.sel.b")
S.sel.a = nil; S.fleetFilter.id = 9; S.fold.Escort = nil
eq(X.sel.a, true, "deep sel"); eq(X.filter.id, 7, "deep filter"); eq(X.fold.Escort, true, "deep fold")
local S2 = { sel = {}, fold = {}, rlRole = "Mine", fpage = 1, haulOff = 0, filterGen = 0, sig = "x" }
eq(SE.restore(S2, X), true, "restore")
eq(S2.rlRole, "Haul", "rlRole"); eq(S2.fpage, 3, "fpage"); eq(S2.haulOff, 12, "haulOff"); eq(S2.escSel, 2, "escSel"); eq(S2.cur, "a", "cur")
eq(S2.sel.a, true, "S2.sel.a"); eq(S2.fleetFilter.id, 7, "S2 filter"); eq(S2.fold.Escort, true, "S2 fold")
eq(S2.filterGen, 1, "gen"); eq(S2.sig, nil, "sig")
S2.sel.a = nil; S2.fleetFilter.id = 1
eq(X.sel.a, true, "X safe sel"); eq(X.filter.id, 7, "X safe filter")
local X2 = {}
eq(SE.snapshot({ sel = {}, fold = {} }, X2), false, "snap nopage"); eq(X2.has, nil, "no has")
local S3 = { sel = {}, fold = {}, rlRole = "Mine", sig = "x" }
eq(SE.restore(S3, {}), false, "restore empty"); eq(S3.sig, "x", "S3 sig"); eq(S3.rlRole, "Mine", "S3 role")
"""

if __name__ == "__main__":
    try:
        run(BODY)
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
