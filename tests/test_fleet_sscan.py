"""Manual sector scan checks: sscan_cfg.lua formats, state parse, row text, request write, stubs wiring.
Run: python -I tests\\test_fleet_sscan.py"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCR = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


BODY = r'''
local SRC = "@SRC@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") else print("ok " .. name) end end
local C = dofile(SRC .. "sscan_cfg.lua")
local tmp = "@TMP@"

eq(C.req_text(1700000000000, "2225"), "1700000000000|2225\n", "req_text")
eq(C.REQ_FILE:match("[^/\\]+$"), "SectorScanReq.txt", "REQ_FILE name"); eq(C.STATE_FILE:match("[^/\\]+$"), "SectorScan.txt", "STATE_FILE name")

for _, s in ipairs({ "idle", "scanning", "done", "fail" }) do
  local st = C.parse_state(s .. "|2225|42|some msg\n")
  eq(st.state, s, "state " .. s); eq(st.sector, "2225", s .. " sector"); eq(st.seq, 42, s .. " seq"); eq(st.msg, "some msg", s .. " msg")
end
eq(C.parse_state("fail|7|9|a|b\r\n").msg, "a|b", "msg keeps pipes")
eq(C.parse_state("scanning|5|3|").msg, "", "empty msg")
for name, t in pairs({ nil_ = false, empty = "", garbage = "hello world", badstate = "running|1|2|x", short = "done" }) do
  local st = C.parse_state(t or nil)
  eq(st.state, "idle", name .. " -> idle"); eq(st.sector, "", name .. " sector"); eq(st.seq, 0, name .. " seq"); eq(st.msg, "", name .. " msg")
end

local sc = C.parse_state("scanning|2225|1|")
eq(C.busy(sc), true, "scanning busy"); eq(C.busy(C.parse_state("done|2225|1|")), false, "done not busy")
eq(C.row_text(sc, "2225"), "scanning...", "row_text matching row"); eq(C.row_text(sc, 2225), "scanning...", "row_text numeric id")
eq(C.row_text(sc, "9"), nil, "row_text other row nil")
eq(C.row_text(C.parse_state("done|2225|1|"), "2225"), nil, "row_text not busy nil")

C.REQ_FILE = tmp .. "/SectorScanReq.txt"
local s1, ok1 = C.write_req("2225", 0)
eq(ok1, true, "write ok")
local fh = io.open(C.REQ_FILE, "rb"); local txt = fh:read("*a"); fh:close()
eq(txt, s1 .. "|2225\n", "file content seq|id")
local s2 = C.write_req("77", s1 + 5000000)
eq(s2, s1 + 5000001, "seq monotonic past clock"); local s3 = C.write_req("77", s2)
eq(s3 > s2, true, "seq strictly increasing")
C.REQ_FILE = tmp .. "/no_such_dir/SectorScanReq.txt"
local _, okf = C.write_req("1", 0)
eq(okf, false, "open failure -> false")

-- absent state file -> idle (what fleet.sector_scan_state does); stubs wiring checked as text
C.STATE_FILE = tmp .. "/nope.txt"
local f = io.open(C.STATE_FILE, "rb"); eq(f, nil, "state file absent")
local sf = io.open(SRC .. "fleet_stubs.lua", "rb"); local src = sf:read("*a"); sf:close()
eq(src:find("function fleet.sector_scan(id)", 1, true) ~= nil, true, "stubs define fleet.sector_scan")
eq(src:find("function fleet.sector_scan_state()", 1, true) ~= nil, true, "stubs define fleet.sector_scan_state")
local rows = { { id = "1", count = 2, level = 1 } }
local a = C.sig(C.parse_state("idle|||"), rows)
eq(C.sig(C.parse_state("idle|||"), rows), a, "sig stable")
eq(C.sig(C.parse_state("scanning|1|5|"), rows) ~= a, true, "sig changes on scanning")
eq(C.sig(C.parse_state("done|1|5|"), rows) ~= C.sig(C.parse_state("scanning|1|5|"), rows), true, "sig changes on done")
eq(C.sig(C.parse_state("done|1|6|"), rows) ~= C.sig(C.parse_state("done|1|5|"), rows), true, "sig changes on seq")
eq(C.sig(C.parse_state("idle|||"), { { id = "1", count = 3, level = 2 } }) ~= a, true, "sig changes on danger rows")
local uf = io.open(SRC .. "fleet_ui.lua", "rb"); local usrc = uf:read("*a"); uf:close()
eq(usrc:find("UI.SS.sig(FS.sector_scan_state()", 1, true) ~= nil, true, "tick sig uses scan sig")
print("info sscan checks " .. n .. ", failed " .. fails)
'''


def main():
    lua = find_lua()
    if not lua:
        print("FAIL lua.exe not found")
        return 1
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        body = BODY.replace("@SRC@", SCR.replace("\\", "/") + "/").replace("@TMP@", td.replace("\\", "/"))
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(body)
        p = subprocess.run([lua, drv], capture_output=True, text=True)
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    bad = [l for l in out if l.startswith("FAIL")]
    if p.returncode != 0 or bad:
        print("FAIL test_fleet_sscan (lua rc %d, %d failed)" % (p.returncode, len(bad)))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
