"""S0 crash hardening: static markers + fake-api behaviour of ui_core / setVis dedupe, run under lua.exe."""
import shutil
import os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SC = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts")


def src(n):
    return open(os.path.join(SC, n), encoding="utf-8").read()


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT"), r"F:\MSDemoMods"):
        if root:
            for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
                pth = os.path.join(root, sub)
                if os.path.exists(pth):
                    return pth
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


def between(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


win, ui, core = src("fleet_win.lua"), src("fleet_ui.lua"), src("ui_core.lua")
tick = between(ui, "function M.tick()", "function M.init")
poll = between(ui, "function UI.routePoll()", "function M.pollChecks()") + between(ui, "function M.pollChecks()", "function M.tick()")   # route poll moved to UI.routePoll
pu = between(win, "local function popupUp", "local function popupFlow")
win_no_pu = win.replace(pu, "")
popup_find = ("FindAllOf(cls)", "FindAllOf(POPUP", "FindAllOf(\"WBP_TagSelectPopup_C\")", "FindAllOf('WBP_TagSelectPopup_C')",
              "FindAllOf(\"WBP_RenamePopup_C\")", "FindAllOf('WBP_RenamePopup_C')")
checks = [
    ("popupFlow present", all(m in win for m in ("popupFlow", "WBP_TagSelectPopup_C", "STEP popup", "IsInViewport"))),
    ("api exports popupFlow", "local api = { popupFlow = popupFlow" in win),
    ("popupFlow gen mismatch", "g ~= S.gen" in between(win, "local function popupFlow", "-- ===== api")),
    ("FindAllOf popup only in popupUp", "for _, cls in ipairs(POPUP_CLASSES)" in pu and "FindAllOf(cls)" in pu and "POPUP_CLASSES = {" in win
        and not any(s in win_no_pu for s in popup_find)),
    ("win click stale guard", "(BTN[key] or SBTN[key]) ~= fn" in win and "click stale" in win),
    ("tick markers", all(m in tick for m in ("tick start", "poll start", "poll end", "fleets start", "fleets end", "tick end"))),
    ("poll markers", "poll haul amt" in poll and "poll haul chk" in poll and "poll cond" in poll),
    ("edit_field holdReads", "holdReads" in between(core, "function C.edit_field", "function C.focused")),
    ("focused reading", "reading" in between(core, "function C.focused", "function C.read_edit")),
    ("close resets", "OURS = {}" in between(win, "local function destroy()", "local function persistFail") and "BTN = {}" in between(win, "local function destroy()", "local function persistFail")),
    ("onClose UI.reset", "UI.reset()" in between(ui, "function M.onClose()", "function M.pollChecks")),
    ("bind UI.reset", "UI.reset()" in between(ui, "function M.bind()", "local function") if False else "UI.reset()" in ui[ui.index("function M.bind()"):ui.index("function M.bind()") + 200]),
    ("setVis weak table", re.search(r"local VIS = setmetatable\(\{\}, \{ __mode = 'k' \}\)", win) is not None),
    ("prepassCount", "prepassCount = function()" in win),
    ("popup reopen markers", all(m in win for m in ("M.popupActive", "reopenNow", "STEP popup reopen", "FLEET.restore", "FLEET.startTab", "SetMinDesiredHeight", "LU.match"))),
    ("close clears REOPEN", "REOPEN = false" in between(win, "local function destroy()", "local function persistFail")),
    ("main esc defers to popup", "popupActive" in src("main.lua")),
    ("modalPaint fixed list height", 'setVis(w("Sz_ModalList"), 0)' in between(win, "local function modalPaint", "local function modalWatch") and 'setVis(w("Sz_ModalList"), 1)' not in win),
    ("modalWatch pumps optFn", "m.optFn" in between(win, "local function modalWatch", "local function modalSelect")),
]

DRIVER = r'''
local fails, n = 0, 0
local function eq(a, b, name) n = n + 1; if a ~= b then fails = fails + 1; print("FAIL " .. name .. ": got [" .. tostring(a) .. "] want [" .. tostring(b) .. "]") end end
local rd, holds = true, 0
local function widget() return { st = 0, gt = 0, SetText = function(s) s.st = s.st + 1 end, GetText = function(s) s.gt = s.gt + 1; return { ToString = function() return "5" end } end, HasKeyboardFocus = function() return true end } end
function FText(s) return s end
local C = dofile("@CORE@")
C.init({ ok = function() return true end, reading = function() return rd end, holdReads = function() holds = holds + 1; rd = false end })
local e = widget()
local find = function() return e end
C.edit_field(find, "x", 1)
eq(holds, 1, "edit_field calls holdReads"); eq(e.st, 1, "edit_field SetText once")
eq(C.read_edit(find, "x", true), nil, "read_edit nil while not reading"); eq(e.gt, 0, "no GetText while not reading")
eq(C.focused(find, "x"), false, "focused false while not reading")
rd = true
eq(C.read_edit(find, "x", true), 5, "read_edit reads when reading"); eq(C.focused(find, "x"), true, "focused true when reading")
-- setVis dedupe model, same text as fleet_win.lua
local ok = function() return true end
local try = function(_, f) return pcall(f) end
local VIS = setmetatable({}, { __mode = 'k' })
local function setVis(o, v) if ok(o) and VIS[o] ~= v then if try("vis", function() o:SetVisibility(v) end) then VIS[o] = v end end end
local o = { c = 0, SetVisibility = function(s) s.c = s.c + 1 end }
setVis(o, 0); setVis(o, 0); setVis(o, 0)
eq(o.c, 1, "same value 3x = 1 native call")
setVis(o, 1); eq(o.c, 2, "changed value = 2nd call")
print(fails == 0 and ("LUA PASS " .. n) or ("LUA FAIL " .. fails))
os.exit(fails == 0 and 0 or 1)
'''

fails = 0
for name, c in checks:
    if c:
        print("PASS " + name)
    else:
        fails += 1
        print("FAIL " + name)
lua = find_lua()
if not lua:
    print("FAIL no lua.exe"); sys.exit(1)
with tempfile.NamedTemporaryFile("w", suffix=".lua", delete=False) as f:
    f.write(DRIVER.replace("@CORE@", os.path.join(SC, "ui_core.lua").replace("\\", "/")))
r = subprocess.run([lua, f.name], capture_output=True, text=True)
os.unlink(f.name)
print(r.stdout.strip(), r.stderr.strip())
if r.returncode != 0:
    fails += 1
print("PASS %d" % (len(checks) - fails) if fails == 0 else "FAIL %d" % fails)
sys.exit(1 if fails else 0)
