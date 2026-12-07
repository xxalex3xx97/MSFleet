-- rows_json.lua: codec for a flat JSON array of objects [{"k":v,...},...] (string / number / boolean values).
-- Same text format as mods/MSFleet/mb_rows.hpp. Plain module (no UE calls), tests/test_fleet_rows.py drives it with lua.exe.
-- encode(rows): rows = array of tables {key=value}. Keys written sorted (deterministic). Unsupported value type = error.
-- decode(text): array of tables, or nil + message on any syntax problem. Accepts \uXXXX and surrogate pairs.
local M = {}

local ESC_OUT = { ['"'] = '\\"', ["\\"] = "\\\\", ["\b"] = "\\b", ["\f"] = "\\f", ["\n"] = "\\n", ["\r"] = "\\r", ["\t"] = "\\t" }

local function quote(s)
  return '"' .. s:gsub('[\0-\31"\\]', function(c)
    return ESC_OUT[c] or string.format("\\u%04x", c:byte())
  end) .. '"'
end
M.quote = quote

function M.encode(rows)
  local out = {}
  for r, row in ipairs(rows) do
    local keys = {}
    for k in pairs(row) do keys[#keys + 1] = k end
    table.sort(keys)
    local parts = {}
    for _, k in ipairs(keys) do
      local v, t = row[k], type(row[k])
      local vs
      if t == "string" then vs = quote(v)
      elseif t == "boolean" then vs = v and "true" or "false"
      elseif t == "number" then vs = string.format("%.17g", v)
      else error("rows_json: bad value type " .. t .. " for key " .. tostring(k)) end
      parts[#parts + 1] = quote(tostring(k)) .. ":" .. vs
    end
    out[r] = "{" .. table.concat(parts, ",") .. "}"
  end
  return "[" .. table.concat(out, ",") .. "]"
end

local ESC_IN = { ['"'] = '"', ["\\"] = "\\", ["/"] = "/", b = "\b", f = "\f", n = "\n", r = "\r", t = "\t" }

-- decode: strict. Returns rows or nil, message.
function M.decode(text)
  if type(text) ~= "string" then return nil, "not a string" end
  local i, n = 1, #text
  local function fail(msg) error({ rows_json = msg }, 0) end
  local function ws() i = text:find("[^ \t\r\n]", i) or n + 1 end
  local function hex4(at)
    local h = text:sub(at, at + 3)
    if #h ~= 4 or not h:match("^%x%x%x%x$") then return nil end
    return tonumber(h, 16)
  end
  local function str()
    if text:sub(i, i) ~= '"' then fail("expected string at " .. i) end
    i = i + 1
    local o = {}
    while true do
      local c = text:sub(i, i)
      if c == "" then fail("unterminated string") end
      i = i + 1
      if c == '"' then return table.concat(o) end
      if c:byte() < 0x20 then fail("control char in string") end
      if c ~= "\\" then
        o[#o + 1] = c
      else
        local e = text:sub(i, i)
        i = i + 1
        if ESC_IN[e] then
          o[#o + 1] = ESC_IN[e]
        elseif e == "u" then
          local cp = hex4(i)
          if not cp then fail("bad \\u escape at " .. i) end
          i = i + 4
          if cp >= 0xD800 and cp <= 0xDBFF and text:sub(i, i + 1) == "\\u" then
            local lo = hex4(i + 2)
            if lo and lo >= 0xDC00 and lo <= 0xDFFF then
              cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00)
              i = i + 6
            end
          end
          o[#o + 1] = utf8.char(cp)
        else
          fail("bad escape at " .. i)
        end
      end
    end
  end
  local function value()
    local c = text:sub(i, i)
    if c == '"' then return str() end
    if text:sub(i, i + 3) == "true" then i = i + 4; return true end
    if text:sub(i, i + 4) == "false" then i = i + 5; return false end
    local s, e = text:find("^[-+0-9.eE]+", i)
    if not s then fail("bad value at " .. i) end
    local num = tonumber(text:sub(s, e))
    if not num or num ~= num or num == math.huge or num == -math.huge then fail("bad number at " .. i) end
    i = e + 1
    return num
  end
  local ok, res = pcall(function()
    local rows = {}
    ws()
    if text:sub(i, i) ~= "[" then fail("expected [") end
    i = i + 1
    ws()
    if text:sub(i, i) == "]" then
      i = i + 1
    else
      while true do
        ws()
        if text:sub(i, i) ~= "{" then fail("expected { at " .. i) end
        i = i + 1
        local row = {}
        ws()
        if text:sub(i, i) == "}" then
          i = i + 1
        else
          while true do
            ws()
            local k = str()
            ws()
            if text:sub(i, i) ~= ":" then fail("expected : at " .. i) end
            i = i + 1
            ws()
            row[k] = value()
            ws()
            local d = text:sub(i, i)
            i = i + 1
            if d == "}" then break end
            if d ~= "," then fail("expected , or } at " .. i - 1) end
          end
        end
        rows[#rows + 1] = row
        ws()
        local d = text:sub(i, i)
        i = i + 1
        if d == "]" then break end
        if d ~= "," then fail("expected , or ] at " .. i - 1) end
      end
    end
    ws()
    if i <= n then fail("trailing text at " .. i) end
    return rows
  end)
  if ok then return res end
  if type(res) == "table" and res.rows_json then return nil, res.rows_json end
  error(res, 0)
end

-- LIVE names = kLiveOnly in mods/MSFleet/mb_publish.hpp (memory only, never on disk). Keep the two lists in sync (tests/test_fleet_nativepub.py checks it).
local LIVE_LIST = {
  "AttackState.txt", "ChunkStats.txt", "Clutter.txt", "Clutter.json", "DockBusy.txt",
  "DockFilter.txt", "DockFilter.json", "DockTags.txt", "DockTags.json", "EmergencyState.txt",
  "EscortState.txt", "FleetReasons.txt", "FleetShipDetail.txt", "FleetShips.txt", "FleetStatus.txt",
  "HaulState.txt", "MiningStatus.txt", "MiningStatusX.txt", "NetDocks.txt", "NetShips.txt",
  "PilotedShip.txt", "PoolReal.txt", "PoolShips.txt", "RoleAvail.txt", "SectorDanger.txt",
  "SectorScan.txt", "Sectors.txt", "Sectors.json", "ShipChunk.txt", "ShipDist.txt",
  "ShipFuel.txt", "StationAnchors.txt", "StationAnchors.json", "SelfTestProbe.txt",
}
M.LIVE = {}
for _, n in ipairs(LIVE_LIST) do M.LIVE[n] = true end
M.LIVE_NAMES = LIVE_LIST   -- ordered copy for the self-test live-names check
-- LIVE_CYCLE_NAMES = LIVE names written unconditionally on every pool round (no change guard), so their version must rise.
-- Every other LIVE name is written only when its content changes or on an event (self-test A4 treats those as info).
-- FleetStatus.txt is NOT here: mod_mine.hpp writes it only when mine_blocked changes (event-driven).
local LIVE_CYCLE_LIST = { "PoolReal.txt" }
M.LIVE_CYCLE_NAMES = LIVE_CYCLE_LIST

-- a LIVE name's text from memory (MSFleetNative_get) when it returns a string; nil = use the file
local function native_text(path)
  local name = path:match("([^/\\]+)$") or path
  if M.LIVE[name] and type(MSFleetNative_get) == "function" then
    local ok, t = pcall(MSFleetNative_get, name)
    if ok and type(t) == "string" then return t end
  end
  return nil
end
-- every read of a file: native text first for LIVE names, else the file (as before)
function M.read_file(path)
  local t = native_text(path)
  if t then return t end
  local f = io.open(path, "rb")
  if not f then return nil end
  local s = f:read("a")
  f:close()
  return s
end
-- pipe rows of a text state (one array of fields per non-empty line, CR stripped); missing = {}
function M.read_lines(path)
  local rows = {}
  local function add(line)
    line = line:gsub("\r$", "")
    if line ~= "" then
      local r = {}
      for f in (line .. "|"):gmatch("([^|]*)|") do r[#r + 1] = f end
      rows[#rows + 1] = r
    end
  end
  local text = native_text(path)
  if text then
    for line in (text .. "\n"):gmatch("([^\n]*)\n") do add(line) end
    return rows
  end
  local fh = io.open(path, "r")
  if not fh then return rows end
  for line in fh:lines() do add(line) end
  fh:close()
  return rows
end
-- state files (slice 5a): <dir><name>.json is the truth. Legacy <dir><name>.txt is imported once by import(text) -> rows, then .json written. The .txt is kept (delete pending user yes).
-- tmp + rename (Windows rename does not replace an existing file: remove first)
function M.write_file(path, text)
  local fh = assert(io.open(path .. ".tmp", "wb")); fh:write(text); fh:close()
  pcall(os.remove, path)
  assert(os.rename(path .. ".tmp", path))
end
-- legacy import problems: printed once per path (same as the engine side, mb_state.hpp state_warn_once)
local warned = {}
local function warn_once(path, msg)
  if warned[path] then return end
  warned[path] = true
  print("[Fleet] rows_json: " .. msg .. " (" .. path .. ")\n")
end
local function disk_read(path)
  local f = io.open(path, "rb")
  if not f then return nil end
  local s = f:read("a")
  f:close()
  return s
end
-- legacy import: rows = import(txt), json written, read back from disk: must decode to the same rows, only then the txt is removed.
-- failed write / mismatch: txt kept. LIVE names (kLiveOnly): no json on disk, txt kept (regenerated by the engine).
function M.load_state(dir, name, import)
  local j = M.read_file(dir .. name .. ".json")
  if j then return M.decode(j) or {} end
  local t = M.read_file(dir .. name .. ".txt")
  if not t then return {} end
  local rows = import(t)
  local jp, tp = dir .. name .. ".json", dir .. name .. ".txt"
  if M.LIVE[name .. ".json"] or M.LIVE[name .. ".txt"] then return rows end
  local ok, err = pcall(function() M.write_file(jp, M.encode(rows)) end)
  if not ok then warn_once(jp, "legacy import: json write failed, txt kept: " .. tostring(err)); return rows end
  local back = M.decode(disk_read(jp) or "")
  if not back or M.encode(back) ~= M.encode(rows) then warn_once(jp, "legacy import: json does not match, txt kept"); return rows end
  local rok, rerr = os.remove(tp)
  if not rok then warn_once(tp, "legacy txt not removed: " .. tostring(rerr)) end
  return rows
end

return M
