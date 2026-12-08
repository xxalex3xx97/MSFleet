"""user_config.lua + ucjson.lua (slice S3a): same cases as tests/test_userconfig.cpp (resolve order, present-empty override, read-modify-write, corrupt/.bad,
version 2 read-only, _new rename, INI text) plus golden parse->dump byte-identical, not-ready writes, MSCore-less _default key, poll/on_change. Runs under lua.exe on a temp dir.
Run: python -I tests\\test_fleet_userconfig.py"""
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(os.path.dirname(HERE), "mods", "FleetUI", "Scripts").replace("\\", "/") + "/"
GOLDEN = os.path.join(HERE, "data", "userConfig.golden.json").replace("\\", "/")

DRIVER = r'''
local SRC, GOLD, D = "@SRC@", "@GOLD@", "@TMP@"
local pass, fail = 0, 0
local function ck(c, what) if c then pass = pass + 1 else fail = fail + 1; print("FAIL " .. what .. " @" .. debug.traceback("", 2):match("drv.lua:(%d+)")) end end
local function rd(p) local f = io.open(p, "rb"); if not f then return nil end; local s = f:read("a"); f:close(); return s end
local function wr(p, s) local f = assert(io.open(p, "wb")); f:write(s); f:close() end
local function cp(a, b) wr(b, rd(a)) end
local function mkdir(p) os.execute('mkdir "' .. p:gsub("/", "\\") .. '" 2>nul') end
local J = dofile(SRC .. "ucjson.lua")
local ST = "20261208-120000"
local function new(path, world, extra)
  local m = dofile(SRC .. "user_config.lua")   -- own state per dofile = independent writer
  local o = { path = path, world = world, stamp = function() return ST end, json = J, log = function(s) m.logs[#m.logs + 1] = s end }
  for k, v in pairs(extra or {}) do o[k] = v end
  m.logs = {}
  m.init(o)
  return m
end
local function has(m, frag) for _, l in ipairs(m.logs) do if l:find(frag, 1, true) then return true end end return false end
local function fakeworld(k, r) local w = { k = k, r = r, g = 1 }; w.key = function() return w.k, w.r end; w.gen = function() return w.g end; return w end
local NOW = { wait_import = false }

-- ---- json: golden byte-identical, unicode, errors
do
  local g = rd(GOLD)
  ck(g and #g > 0, "golden read")
  local v, err = J.decode(g)
  ck(v ~= nil, "golden parse " .. tostring(err))
  ck(J.encode(v) == g, "golden parse->dump byte-identical")
  ck(g:sub(-1) == "\n", "trailing newline")
  ck(v.global.names == "1|\xC3\x9Cn\xC3\xAF \xE2\x9C\x93 \xF0\x9F\x98\x80\n2|Bob \"B\" \\ x\n", "names utf8")
  local u = J.decode('{"b":1,"a":"\\u00dc\\ud83d\\ude00\\u0041\\n","c":[true,false,null,-1.5e3,0]}')
  ck(u and u.a == "\xC3\x9C\xF0\x9F\x98\x80A\n", "unicode escapes")
  ck(u and J.encode(u) == '{\n  "a": "\xC3\x9C\xF0\x9F\x98\x80A\\n",\n  "b": 1,\n  "c": [\n    true,\n    false,\n    null,\n    -1500,\n    0\n  ]\n}\n', "encode shape")
  ck(J.decode('{"a":1,}') == nil, "trailing comma")
  ck(J.decode('{"a":1} x') == nil, "trailing data")
  ck(J.decode('[1,2') == nil, "unterminated array")
  ck(J.decode('{"a":"\\q"}') == nil, "bad escape")
  ck(J.decode("\xEF\xBB\xBF[]") ~= nil, "BOM")
  ck(J.encode({}) == "{}\n" and J.encode(J.array()) == "[]\n", "empty obj vs arr")
end

-- ---- resolve order + present-empty override
do
  local d = D .. "resolve/"; mkdir(d); cp(GOLD, d .. "userConfig.json")
  local w = fakeworld("alpha", true)
  local m = new(d .. "userConfig.json", w)
  ck(#m.logs == 0, "no logs")
  ck(m.ready() and m.key() == "alpha" and m.gen() == 1, "ready/key/gen")
  ck(m.get("danger", "level", "9") == "2", "world has no danger -> global")
  ck(m.get("danger", "nokey", "dflt") == "dflt", "code default")
  ck(m.text("names") == "", "present-empty world text overrides global")
  local pp = m.section("poolPins")
  ck(pp and J.is_arr(pp) and #pp == 0, "present-empty rows override")
  ck(m.text("roles") == "" and m.section("roles") == nil, "absent section")
  w.k = "_new"; ck(m.get("danger", "miner", "9") == "0", "world override")
  ck(m.get("danger", "level", "9") == "2", "key not overridden -> global")
  w.k = "nosuch"; ck(m.get("danger", "miner", "9") == "1", "unknown world -> global")
  ck(#m.section("poolPins") == 2 and m.text("names"):find("Bob") ~= nil, "unknown world rows/text from global")
  w.k = "alpha"; w.r = false
  ck(not m.ready(), "world not ready")
  ck(m.get("iniShips", "x", "d") == "d" and m.section("iniShips")["12"].idle_seconds == "30", "not ready: reads use global")
  ck(not m.set("danger", "miner", "1"), "not ready: set false")
  ck(rd(d .. "userConfig.json") == rd(GOLD), "not ready: file untouched")
  w.r = true
end

-- ---- wait for "imported", MSCore-less
do
  local d = D .. "imp/"; mkdir(d)
  local m = new(d .. "userConfig.json", nil, { world = nil })   -- no MSCore global in this lua state
  ck(m.key() == "_default" and m.gen() == 0, "no MSCore -> _default")
  ck(not m.ready(), "waits for imported")
  ck(not m.set("ui", "k", "v"), "set before imported = false")
  wr(d .. "userConfig.json", '{\n  "imported": {\n    "at": "x"\n  },\n  "version": 1\n}\n')
  ck(m.poll() and m.ready(), "poll sees imported")
  ck(m.set("ui", "text_size_pct", 130), "set after imported")
  ck(m.get("ui", "text_size_pct", "x") == "130", "number stored as string")
  local m2 = new(d .. "userConfig.json", nil, NOW)
  ck(rd(d .. "userConfig.json"):find('"_default"') ~= nil and m2.get("ui", "text_size_pct") == "130", "default scope = world, stored under _default")
end

-- ---- MSCore loaded with require("mscore") (module, not a global): the store finds its world, also when it loads after the store
do
  local d = D .. "reqworld/"; mkdir(d)
  local m = new(d .. "userConfig.json", nil, { world = nil })
  ck(m.key() == "_default", "module not loaded yet -> _default")
  package.loaded["mscore"] = { world = fakeworld("alpha", true) }
  ck(m.key() == "alpha", "module loaded later: key found without re-init")
  local m2 = new(d .. "userConfig.json", nil, { world = nil })
  ck(m2.key() == "alpha", "module already loaded at init: key found")
  package.loaded["mscore"] = nil
end

-- ---- read-modify-write keeps other sections, also with a stale writer
do
  local d = D .. "rmw/"; mkdir(d); cp(GOLD, d .. "userConfig.json")
  local w = fakeworld("alpha", true)
  local a, b = new(d .. "userConfig.json", w), new(d .. "userConfig.json", w)
  ck(a.set("danger", "miner", "1"), "a set")
  ck(b.set("ui", "text_size_pct", "150", "global"), "b set global (stale view)")
  local c = new(d .. "userConfig.json", w)
  ck(c.get("danger", "miner", "x") == "1", "a's write kept")
  ck(c.get("ui", "text_size_pct", "x") == "150", "b's write kept")
  ck(c.get("danger", "level", "x") == "2", "untouched section survives")
  ck(#c.section("poolPins") == 0 and J.is_arr(c.section("poolPins")), "present-empty rows survive")
  ck(c.text("names") == "", "present-empty text survives")
  ck(rd(d .. "userConfig.json"):find('"imported"') ~= nil, "imported survives")
  ck(rd(d .. "userConfig.json"):find('"poolPins": []', 1, true) ~= nil, "empty array stays []")
  ck(c.set_section("roles", "1|Haul\n"), "set_section")
  ck(c.text("roles") == "1|Haul\n", "text read back")
  ck(c.clear("danger", "miner"), "clear last key")
  ck(J.decode(rd(d .. "userConfig.json")).worlds.alpha.danger == nil, "empty K section dropped")
  ck(c.clear("roles") and c.clear("names") and c.clear("poolPins") and c.clear("iniShips"), "clear sections")
  ck(J.decode(rd(d .. "userConfig.json")).worlds.alpha == nil, "world without sections dropped")
  ck(rd(d .. "userConfig.json.tmp") == nil, "no tmp left")
  ck(c.set("danger", "miner", "0", "global") and J.decode(rd(d .. "userConfig.json")).global.danger.miner == "0", "scope global")
  ck(c.set_section("tags", J.array({ { id = 7, ore = "A" } })) and #J.decode(rd(d .. "userConfig.json")).worlds.alpha.tags == 1, "rows written as array")
  local e = rd(d .. "userConfig.json"); local v = J.decode(e); ck(J.encode(v) == e, "written file canonical")
end

-- ---- corrupt -> .bad copy; counter suffix; blank not corrupt
do
  local d = D .. "bad/"; mkdir(d)
  local P = d .. "userConfig.json"
  wr(P, "{ not json")
  local s1 = new(P, nil, NOW)
  ck(has(s1, "corrupt"), "corrupt logged")
  ck(next(s1.section("ui") or {}) == nil, "empty after corrupt")
  ck(rd(d .. "userConfig." .. ST .. ".bad") == "{ not json", ".bad copy")
  wr(P, "[1,2]"); new(P, nil, NOW)
  ck(rd(d .. "userConfig." .. ST .. ".bad") == "{ not json" and rd(d .. "userConfig." .. ST .. ".bad.1") == "[1,2]", ".bad not overwritten")
  wr(P, '{"version":1,"global":[]}'); local s3 = new(P, nil, NOW)
  ck(has(s3, "corrupt") and rd(d .. "userConfig." .. ST .. ".bad.2") ~= nil, "wrong shape corrupt, .bad.2")
  wr(P, "  \n"); local s4 = new(P, nil, NOW)
  ck(#s4.logs == 0, "blank not corrupt")
  ck(s4.set("ui", "k", "v"), "write over blank")
  ck(new(P, nil, NOW).get("ui", "k") == "v", "valid file after write")
  local s5 = new(d .. "missing.json", nil, NOW)
  ck(#s5.logs == 0, "missing = empty")
end

-- ---- version 2 read-only, logged once
do
  local d = D .. "ver/"; mkdir(d)
  local P = d .. "userConfig.json"
  local v2 = '{\n  "global": {\n    "ui": {\n      "k": "v"\n    }\n  },\n  "version": 2,\n  "worlds": {}\n}\n'
  wr(P, v2)
  local s = new(P, nil, NOW)
  ck(has(s, "read-only") and #s.logs == 1, "ro logged")
  ck(s.get("ui", "k") == "v", "reads work")
  ck(not s.set("ui", "k", "w") and not s.clear("ui") and not s.rename_new("x"), "writes refused")
  ck(#s.logs == 1, "logged once only")
  ck(rd(P) == v2, "file untouched")
  ck(rd(d .. "userConfig." .. ST .. ".bad") == nil, "no .bad")
end

-- ---- _new rename
do
  local d = D .. "ren/"; mkdir(d)
  local w = fakeworld("_new", true)
  local s = new(d .. "userConfig.json", w, NOW)
  ck(not s.rename_new("slot1"), "nothing to move")
  ck(s.set("danger", "miner", "0"), "set in _new")
  ck(s.rename_new("slot1"), "moved")
  w.k = "slot1"
  ck(J.decode(rd(d .. "userConfig.json")).worlds._new == nil and s.get("danger", "miner", "x") == "0", "moved content")
  ck(#s.logs == 0, "no log")
  ck(s.set("danger", "level", "3"), "slot1 level")
  w.k = "_new"; ck(s.set("danger", "miner", "1"), "new miner")
  ck(s.rename_new("slot1"), "replace")
  w.k = "slot1"
  ck(s.get("danger", "miner", "x") == "1" and s.get("danger", "level", "x") == "x", "replaced not merged")
  ck(has(s, "replaced"), "replace logged")
end

-- ---- INI text
do
  local d = D .. "ini/"; mkdir(d)
  local w = fakeworld("w", true)
  local s = new(d .. "userConfig.json", w, NOW)
  ck(s.ini_text("a=1\n") == "a=1\n" and s.ini_text() == "", "empty store = base unchanged")
  ck(s.set("ini", "enabled", "0", "global") and s.set("ini", "resource", "A", "global"), "global ini")
  ck(s.set("ini", "resource", "B") , "world ini")
  ck(s.set_section("iniShips", { ["5"] = { amount = "9" } }, "global"), "iniShips")
  ck(s.ini_text("a=1\n") == "a=1\nenabled=0\nresource=A\nresource=B\n[ship.5]\namount=9\n", "ini text order: base, global, world, ships")
  w.k = "other"
  ck(s.ini_text("") == "enabled=0\nresource=A\n[ship.5]\namount=9\n", "other world = global only")
end

-- ---- poll / on_change
do
  local d = D .. "poll/"; mkdir(d)
  local w = fakeworld("a", true)
  local s = new(d .. "userConfig.json", w, NOW)
  local n, lastk = 0, nil
  s.on_change(function(k, g) n = n + 1; lastk = k end)
  ck(not s.poll() and n == 0, "no change")
  w.k = "b"; w.g = 2
  ck(s.poll() and n == 1 and lastk == "b", "world change fires")
  wr(d .. "userConfig.json", '{"version":1,"global":{"ui":{"k":"z"}},"worlds":{}}')
  ck(s.poll() and n == 2 and s.get("ui", "k") == "z", "file change fires + reloads")
  ck(not s.poll() and n == 2, "stable again")
  ck(s.set("ui", "k", "y", "global") and not s.poll(), "own write is not a change")
end

print(string.format("RESULT %d %d", pass, fail))
'''


def find_lua():
    for root in (os.environ.get("MS_MODS_ROOT", ""), r"F:\MSDemoMods", r"F:\MainSequence"):
        for sub in (r"tools\lua\lua.exe", r"build\RE-UE4SS\deps\first\LuaRaw\lua.exe"):
            p = os.path.join(root, sub) if root else ""
            if p and os.path.exists(p):
                return p
    return shutil.which("lua") or shutil.which("lua.exe") or shutil.which("lua5.4") or shutil.which("lua54")


def run():
    lua = find_lua()
    if not lua:
        print("SKIP lua.exe not found")
        return 0
    base = tempfile.mkdtemp(prefix="fleet_ucfg_")
    fails = []
    try:
        tmp = base.replace("\\", "/") + "/"
        drv = os.path.join(base, "drv.lua")
        with open(drv, "w", encoding="utf-8") as fh:
            fh.write(DRIVER.replace("@SRC@", SRC).replace("@GOLD@", GOLDEN).replace("@TMP@", tmp))
        r = subprocess.run([lua, drv], capture_output=True, text=True, encoding="utf-8", timeout=60)
        if r.returncode:
            fails.append("lua: " + r.stderr.strip())
        res = [l for l in r.stdout.splitlines() if l.startswith("RESULT ")]
        for l in r.stdout.splitlines():
            if l.startswith("FAIL "):
                fails.append(l)
        if not res:
            fails.append("no RESULT line: " + r.stdout.strip()[-300:])
        else:
            print(res[-1])
    finally:
        shutil.rmtree(base, ignore_errors=True)
    if fails:
        for f in fails:
            print("FAIL", f)
        return 1
    print("test_fleet_userconfig OK")
    return 0


if __name__ == "__main__":
    sys.exit(run())
