import shutil
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")
RENAMER = os.path.join(SCR, "renamer.lua")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\depsirst\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


# stubs: fake MSCore (factory_native with/without renames), synchronous game thread, captured loop interval
PRE = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") end end
local sent = {}
local FN = {}
package.loaded["mscore"] = { factory_native = FN }
function ExecuteInGameThread(f) f() end
local loop_ms = nil
function LoopInGameThreadWithDelay(ms, f) loop_ms = ms; return 1 end
function CancelDelayedAction() end
local function fakeOk(kind) return function(id, name) sent[#sent + 1] = kind .. ":" .. tostring(id) .. "=" .. name; return true end end
'''.replace("@SRC@", SCR.replace("\\", "/") + "/")


BODY = r'''
local R = dofile(SRC .. "renamer.lua")
eq(loop_ms, 1000, "tick loop is 1 s")
-- nil export -> MSCore too old
FN.rename_dock = nil; FN.rename_ship = nil
local ok, why = R.dock(1, "x"); eq(ok, nil, "dock nil export"); eq(why, "MSCore too old", "dock nil reason")
ok, why = R.ship(2, "y"); eq(ok, nil, "ship nil export"); eq(why, "MSCore too old", "ship nil reason")
-- direct success / failure from MSCore
FN.rename_dock = function(id, name) return true end
eq(R.dock(3, "z"), true, "dock direct ok")
FN.rename_ship = function(id, name) return nil, "bad id" end
ok, why = R.ship(4, "w"); eq(ok, nil, "ship refused"); eq(why, "bad id", "ship refused reason")
-- queue: same (kind,id) replaces the older queued name; kinds stay separate
FN.rename_dock = fakeOk("dock"); FN.rename_ship = fakeOk("ship")
R.queue("dock", 5, "a"); R.queue("dock", 5, "b"); R.queue("ship", 5, "c")
R.tick(); eq(sent[1], "dock:5=b", "queue replaced")
R.tick(); eq(#sent, 1, "same id paced: held within 1 s")
R.last_t[5] = os.time() - 2
R.tick(); eq(sent[2], "ship:5=c", "ship kind kept")
R.tick(); eq(#sent, 2, "queue empty after two sends")
eq(R.queue("bogus", 1, "x"), nil, "bad kind refused")
-- per-ship pacing: different ids go out in the same tick (max 3), the rest wait for the next tick
sent = {}; R.last_t = {}
for i = 11, 15 do R.queue("ship", i, "n" .. i) end
R.tick(); eq(#sent, 3, "3 sends per tick across ships")
R.tick(); eq(#sent, 5, "rest next tick")
-- ship ack from the call's own success: pending cleared, acked guards re-queue; dock keeps pending until read-back
eq(R.pending[11], nil, "ship pending cleared on ok"); eq(R.acked[11], "n11", "ship acked")
R.confirm(11, "n11"); eq(R.acked[11], nil, "acked cleared when read-back matches")
R.queue("dock", 21, "d"); R.last_t = {}; R.tick(); eq(R.pending[21], "d", "dock pending kept after ok")
R.queue("ship", 22, "s"); R.acked_t[22] = nil; R.last_t = {}; R.tick(); R.acked_t[22] = os.time() - 26; R.expire(); eq(R.acked[22], nil, "acked expires after 25 s")
-- optimistic pending + confirm
R.queue("dock", 7, "n")
eq(R.pending[7], "n", "pending set on queue")
eq(R.confirm(7, "other"), false, "confirm other name keeps pending")
eq(R.confirm(7, "n"), true, "confirm same name clears")
eq(R.pending[7], nil, "pending cleared")
-- pending expiry after 25 s
R.queue("dock", 8, "m"); R.pending_t[8] = os.time() - 26
R.expire(); eq(R.pending[8], nil, "pending expired after 25 s")
R.queue("dock", 9, "k"); R.pending_t[9] = os.time() - 10
R.expire(); eq(R.pending[9], "k", "pending kept before 25 s")
print("N " .. n .. " " .. fails)
'''

STATIC = {
    "no /Game/ paths": (r"/Game/", False),
    "no hex offsets": (r"0x[0-9A-Fa-f]+", False),
}


def run(body):
    lua = find_lua()
    assert lua, "lua.exe not found"
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(PRE + body)
        p = subprocess.run([lua, drv], capture_output=True, text=True, timeout=30)
        out = p.stdout + p.stderr
        assert p.returncode == 0, "lua error: " + out
        fails = [l for l in out.splitlines() if l.startswith("FAIL")]
        assert not fails, "; ".join(fails)
        m = re.search(r"^N (\d+) (\d+)$", out, re.M)
        assert m and int(m.group(1)) > 0 and m.group(2) == "0", "no checks ran: " + out


def test_static():
    assert os.path.exists(RENAMER), "missing " + RENAMER
    with open(RENAMER, encoding="utf-8") as f:
        txt = f.read()
    for label, (pat, _) in STATIC.items():
        assert not re.search(pat, txt), "forbidden token (%s) in renamer.lua" % label
    assert "rename_dock" in txt and "rename_ship" in txt, "must call MSCore rename exports"
    assert "MAX_PER_TICK" in txt and "last_t" in txt, "per-ship pacing missing"
    assert "25" in txt, "pending expiry 25 s missing"


if __name__ == "__main__":
    try:
        test_static()
        print("ok static")
        run(BODY)
        print("ok lua renamer")
        print("PASS")
    except AssertionError as e:
        print("FAIL", e)
        sys.exit(1)
