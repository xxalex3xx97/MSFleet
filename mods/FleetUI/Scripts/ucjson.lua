-- ucjson.lua: nested JSON codec for userConfig.json (objects, arrays, strings, numbers, booleans, null). Plain module, no UE calls.
-- Same text rules as mods/MSFleet/mb_json.hpp: keys sorted, 2-space indent, trailing newline, UTF-8 (only " \ and control chars escaped).
-- decode(text) -> value, or nil + message. Arrays carry the ARR metatable (so an empty array stays [] and an empty object stays {}); null = M.null.
-- encode(value) -> text. A table is an array when it has the ARR metatable or is a non-empty 1..n sequence; otherwise an object.
-- Numbers: integers round-trip exactly; floats are written with %.17g (raw number text is NOT kept, unlike the C++ codec). Tests: tests/test_fleet_userconfig.py.
local M = {}

local ARR = { __name = "json_array" }
M.null = setmetatable({}, { __name = "json_null" })

function M.array(t) return setmetatable(t or {}, ARR) end
function M.is_obj(t) return type(t) == "table" and t ~= M.null and getmetatable(t) ~= ARR end
function M.is_arr(t) return type(t) == "table" and getmetatable(t) == ARR end

local ESC = { ['"'] = '\\"', ["\\"] = "\\\\", ["\b"] = "\\b", ["\f"] = "\\f", ["\n"] = "\\n", ["\r"] = "\\r", ["\t"] = "\\t" }
local function quote(s)
  return '"' .. s:gsub('[\0-\31"\\]', function(c) return ESC[c] or string.format("\\u%04x", c:byte()) end) .. '"'
end

local function is_array_value(t)
  if getmetatable(t) == ARR then return true end
  local n = rawlen(t)
  if n == 0 then return false end
  local c = 0
  for _ in pairs(t) do c = c + 1 end
  return c == n
end

local function dump_(v, ind, out)
  local tv = type(v)
  if v == nil or v == M.null then out[#out + 1] = "null"
  elseif tv == "boolean" then out[#out + 1] = v and "true" or "false"
  elseif tv == "number" then
    if v ~= v or v == math.huge or v == -math.huge then error("ucjson: NaN/inf not encodable") end
    out[#out + 1] = math.type(v) == "integer" and string.format("%d", v) or string.format("%.17g", v)
  elseif tv == "string" then out[#out + 1] = quote(v)
  elseif tv == "table" then
    local pad, fin = string.rep("  ", ind + 1), string.rep("  ", ind)
    if is_array_value(v) then
      if #v == 0 then out[#out + 1] = "[]"; return end
      out[#out + 1] = "[\n"
      for k = 1, #v do
        out[#out + 1] = pad; dump_(v[k], ind + 1, out); out[#out + 1] = (k < #v) and ",\n" or "\n"
      end
      out[#out + 1] = fin .. "]"
    else
      local keys = {}
      for k in pairs(v) do keys[#keys + 1] = tostring(k) end
      if #keys == 0 then out[#out + 1] = "{}"; return end
      table.sort(keys)
      out[#out + 1] = "{\n"
      for k, key in ipairs(keys) do
        local val = v[key]; if val == nil then val = v[tonumber(key)] end
        out[#out + 1] = pad .. quote(key) .. ": "; dump_(val, ind + 1, out); out[#out + 1] = (k < #keys) and ",\n" or "\n"
      end
      out[#out + 1] = fin .. "}"
    end
  else error("ucjson: bad value type " .. tv) end
end

function M.encode(v)
  local out = {}
  dump_(v, 0, out)
  out[#out + 1] = "\n"
  return table.concat(out)
end

-- ---------------------------------------------------------------- decode
function M.decode(text)
  local i = 1
  if text:sub(1, 3) == "\xEF\xBB\xBF" then i = 4 end
  local function fail(m) error({ msg = m .. " at " .. (i - 1) }, 0) end
  local function ws() i = text:find("[^ \t\r\n]", i) or (#text + 1) end
  local function hex4()
    local h = text:match("^%x%x%x%x", i)
    if not h then fail("bad \\u") end
    i = i + 4
    return tonumber(h, 16)
  end
  local ESC_IN = { ['"'] = '"', ["\\"] = "\\", ["/"] = "/", b = "\b", f = "\f", n = "\n", r = "\r", t = "\t" }
  local function str()
    if text:sub(i, i) ~= '"' then fail("expected string") end
    i = i + 1
    local buf = {}
    while true do
      local j = text:find('[\0-\31"\\]', i)
      if not j then i = #text + 1; fail("unterminated string") end
      buf[#buf + 1] = text:sub(i, j - 1); i = j
      local c = text:sub(i, i)
      i = i + 1
      if c == '"' then return table.concat(buf) end
      if c ~= "\\" then fail("control char in string") end
      local e = text:sub(i, i); i = i + 1
      if ESC_IN[e] then buf[#buf + 1] = ESC_IN[e]
      elseif e == "u" then
        local cp = hex4()
        if cp >= 0xD800 and cp < 0xDC00 then
          local lo = 0
          if text:sub(i, i + 1) == "\\u" then i = i + 2; lo = hex4() end
          cp = (lo >= 0xDC00 and lo < 0xE000) and (0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00)) or 0xFFFD
        elseif cp >= 0xDC00 and cp < 0xE000 then cp = 0xFFFD end
        buf[#buf + 1] = utf8.char(cp)
      else fail("bad escape") end
    end
  end
  local function digits() local d = text:match("^%d+", i); if d then i = i + #d end; return d end
  local function number()
    local s = i
    if text:sub(i, i) == "-" then i = i + 1 end
    local c = text:sub(i, i)
    if c == "0" then i = i + 1 elseif c:match("^[1-9]$") then digits() else fail("bad number") end
    if text:sub(i, i) == "." then i = i + 1; if not digits() then fail("bad number") end end
    if text:sub(i, i):match("^[eE]$") then
      i = i + 1
      if text:sub(i, i):match("^[+-]$") then i = i + 1 end
      if not digits() then fail("bad number") end
    end
    local raw = text:sub(s, i - 1)
    if raw:match("^-?%d+$") then return math.tointeger(tonumber(raw)) or tonumber(raw) end
    return tonumber(raw)
  end
  local value
  value = function(depth)
    if depth > 200 then fail("too deep") end
    ws()
    if i > #text then fail("unexpected end") end
    local c = text:sub(i, i)
    if c == "{" then
      i = i + 1; ws()
      local o = {}
      if text:sub(i, i) == "}" then i = i + 1; return o end
      while true do
        ws(); local k = str()
        ws(); if text:sub(i, i) ~= ":" then fail("expected :") end; i = i + 1
        o[k] = value(depth + 1)
        ws()
        local d = text:sub(i, i)
        if d == "," then i = i + 1 elseif d == "}" then i = i + 1; return o else fail("expected , or }") end
      end
    elseif c == "[" then
      i = i + 1; ws()
      local a = M.array()
      if text:sub(i, i) == "]" then i = i + 1; return a end
      while true do
        a[#a + 1] = value(depth + 1)
        ws()
        local d = text:sub(i, i)
        if d == "," then i = i + 1 elseif d == "]" then i = i + 1; return a else fail("expected , or ]") end
      end
    elseif c == '"' then return str()
    elseif text:sub(i, i + 3) == "true" then i = i + 4; return true
    elseif text:sub(i, i + 4) == "false" then i = i + 5; return false
    elseif text:sub(i, i + 3) == "null" then i = i + 4; return M.null
    elseif c == "t" or c == "f" or c == "n" then fail("bad literal") end
    return number()
  end
  local ok, res = pcall(function()
    local v = value(0)
    ws()
    if i ~= #text + 1 then fail("trailing data") end
    return v
  end)
  if ok then return res end
  if type(res) == "table" and res.msg then return nil, res.msg end
  return nil, tostring(res)
end

return M
