"""Cog autostart boxes (shipset_ui.lua, the only thing left in it) with fake widgets. The per-ship modal checks moved to test_fleet_shipwin.py (ship_win.lua).
Run: python -I tests\\test_fleet_shipset_ui.py"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


BODY = r'''
local SRC, TMP = "@SRC@", "@TMP@"
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") else print("ok " .. name) end end
local function slurp(p) local f = io.open(p, "rb"); if not f then return "" end local d = f:read("*a"); f:close(); return d end
FText = function(s) return { ToString = function() return s end } end

local SC = dofile(SRC .. "shipcfg.lua")
local US = dofile(SRC .. "uc_store.lua")   -- per-ship settings live in userConfig.json section "ships"
local USER = TMP .. "/userConfig.json"
local function fresh(p) US.init(p or USER, { wait_import = false }) end
fresh()
local C = dofile(SRC .. "ui_core.lua")
local TREE = {}
local function mk(name)
  local w = { name = name, vis = nil, text = nil, checked = false, etext = "", focus = false }
  function w:IsValid() return true end
  function w:SetIsChecked(v) self.checked = v end
  function w:IsChecked() return self.checked end
  function w:SetText(t) self.etext = t.ToString() end
  function w:GetText() return FText(self.etext) end
  function w:HasKeyboardFocus() return self.focus end
  return w
end
local api = {
  ok = function(o) return type(o) == "table" end, reading = function() return true end, holdReads = function() end,
  setText = function(o, s) if type(o) == "table" then o.text = tostring(s) end end,
  setVis = function(o, v) if type(o) == "table" then o.vis = v end end,
  onClick = function(b, fn) b.click = fn end, guard = function(_, fn) return fn end, modalOff = function() return true end,
}
C.init(api)
local UI = setmetatable({ index = function() return function(nm) return TREE[nm] end end, SC = SC }, { __index = C })

local M0 = dofile(SRC .. "shipset_model.lua")(SC)
local names = M0.all_names()
for _, nm in ipairs(names) do TREE[nm] = mk(nm) end
TREE.Btn_FlSettings = mk("Btn_FlSettings")

local hints = {}
local X = { UI = UI, api = api, SRC = SRC, hint = function(m) hints[#hints + 1] = m end }
local D = dofile(SRC .. "shipset_ui.lua")(X)
local function T(nm) return TREE[nm] end
local function fileDoc() return (SC.read()) end
local function put(d) assert(SC.write(d)) end

-- cog autostart boxes (Pnl_Settings): global gen.autostart_load / gen.autostart_role, absent = checked
os.remove(USER); fresh()
local AL, AR = T("Chk_SsAutoLoad"), T("Chk_SsAutoRole")
AL.checked, AR.checked = false, false
D.cog(); eq(AL.checked, true, "cog: no file -> load checked"); eq(AR.checked, true, "cog: no file -> role checked")
D.cogPoll(); eq(slurp(USER), "", "cog: untouched boxes write nothing")
AL.checked = false; eq(D.cogPoll(), 1, "cog: one write")
eq(SC.get(fileDoc(), "global", nil, "gen.autostart_load"), false, "cog: uncheck load writes false"); eq(SC.get(fileDoc(), "global", nil, "gen.autostart_role"), nil, "cog: role key stays absent")
eq(AL.checked, false, "cog: load stays unchecked")
AL.checked = true; D.cogPoll(); eq(SC.get(fileDoc(), "global", nil, "gen.autostart_load"), true, "cog: re-check writes true")
AR.checked = false; D.cogClose(); eq(SC.get(fileDoc(), "global", nil, "gen.autostart_role"), false, "cog: close flushes pending toggle")
eq(D.cogPoll(), 0, "cog: closed = no poll")
local dg = SC.empty(); SC.set(dg, "global", nil, "gen.autostart_role", false); SC.set(dg, "global", nil, "gen.autostart_load", true); put(dg)
AL.checked, AR.checked = false, true; D.cog()
eq(AR.checked, false, "cog: file role=false unchecks role box"); eq(AL.checked, true, "cog: file load=true checks load box")
-- tags box: gen.tags_in_names, absent = checked
D.cogClose()
os.remove(USER); fresh()
local TG = T("Chk_SsTags"); TG.checked = false
D.cog(); eq(TG.checked, true, "cog: no file -> tags checked")
D.cogPoll(); eq(slurp(USER), "", "cog: untouched tags box writes nothing")
TG.checked = false; D.cogPoll()
eq(SC.get(fileDoc(), "global", nil, "gen.tags_in_names"), false, "cog: uncheck tags writes false")
TG.checked = true; D.cogPoll(); eq(SC.get(fileDoc(), "global", nil, "gen.tags_in_names"), true, "cog: re-check tags writes true")
D.cogClose()
put(dg); AL.checked = true; D.cog()
-- write failure clears the marker: box resets to the file value
fresh(TMP .. "/nodir/userConfig.json"); hints = {}
AL.checked = false; D.cogPoll()
eq(hints[1], "Could not write userConfig.json", "cog: write failure message"); eq(AL.checked, true, "cog: failed write -> box back to file value")
fresh(); D.cogClose()
-- marker only set when the widget was found
local lateC = TREE.Chk_SsAutoLoad; TREE.Chk_SsAutoLoad = nil
D.cog(); TREE.Chk_SsAutoLoad = lateC; lateC.checked = false; D.cogPoll()
eq(lateC.checked, true, "cog: late box painted by the next poll, not written"); D.cogClose()
print(fails == 0 and ("LUA PASS " .. n) or ("LUA FAIL " .. fails))
os.exit(fails == 0 and 0 or 1)
'''


def main():
    lua = find_lua()
    if not lua:
        print("FAIL lua.exe not found")
        return 1
    with tempfile.TemporaryDirectory() as td:
        drv = os.path.join(td, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(BODY.replace("@SRC@", SRC.replace("\\", "/") + "/").replace("@TMP@", td.replace("\\", "/")))
        p = subprocess.run([lua, drv], capture_output=True, text=True)
    out = (p.stdout + p.stderr).splitlines()
    for line in out:
        print(line)
    fails = len([l for l in out if l.startswith("FAIL")])
    if p.returncode != 0:
        fails += 1
    if fails:
        print("FAIL test_fleet_shipset_ui (%d failed)" % fails)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
