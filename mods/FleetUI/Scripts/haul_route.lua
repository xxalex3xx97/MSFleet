-- Haul route model for the Fleet window (pure Lua, no UE calls: tests/test_fleet_haul.py runs it under lua.exe).
-- step = { dock, act, item, amt, conds = { {subj,item,op,val,conn} ... }, mode = "wait"|"skip"|"stop", minwait = 0 }
-- file: P|0/1 ; S|dock|act|item|amt|on|scope|citem|op|n|mode (legacy mirror of first condition) ;
--   C|subj|item|op|val|conn (per condition, after its S) ; E|mode|minwait (only when mode~=wait or minwait~=0)
-- act 'wait': amt means seconds (the UI applies the default 10).
local M = {}
M.MAX = 200
M.POOL = 12
M.MAXC = 20
M.ACTS = { { id = "load", text = "Load item" }, { id = "unload", text = "Unload item" }, { id = "wait", text = "Wait" }, { id = "refuel", text = "Refuel" }, { id = "park", text = "Park" } }
M.SUBJECTS = {
  { key = "dock_stock", label = "item stock at dock", needsItem = true, unit = "" },
  { key = "ship_item", label = "item in ship", needsItem = true, unit = "" },
  { key = "cargo_pct", label = "ship cargo %", needsItem = false, unit = "%" },
  { key = "hull_pct", label = "hull %", needsItem = false, unit = "%" },
  { key = "fuel_pct", label = "fuel %", needsItem = false, unit = "%" },
  { key = "waited_s", label = "time waited s", needsItem = false, unit = "s" },
}
M.OPS = { { id = "lt", text = "<" }, { id = "gt", text = ">" }, { id = "eq", text = "=" }, { id = "ne", text = "!=" }, { id = "le", text = "<=" }, { id = "ge", text = ">=" } }
M.SCOPES = { { id = "dock", text = "dock stock" }, { id = "ship", text = "ship cargo" } }
M.MODES = { { id = "wait", text = "Wait until true" }, { id = "skip", text = "Skip this step" }, { id = "stop", text = "Stop the route" } }

local function has(list, id) for _, o in ipairs(list) do if o.id == id then return o end end end
local function textOf(list, id) local o = has(list, id); return o and o.text or tostring(id) end
local function subj(key) for _, o in ipairs(M.SUBJECTS) do if o.key == key then return o end end end
local function pct(key) local o = subj(key); return o and o.unit == "%" end

function M.needsItem(act) return act == "load" or act == "unload" end
function M.subjNeedsItem(key) local o = subj(key); return o and o.needsItem or false end
function M.unit(key) local o = subj(key); return o and o.unit or "" end

local function clampVal(key, v)
  v = math.max(0, math.floor(tonumber(v) or 0))
  if pct(key) then v = math.min(100, v) end
  return v
end

function M.cond_new() return { subj = "dock_stock", item = "", op = "lt", val = 0, conn = "and" } end

function M.cond_set_subject(c, key)
  if not subj(key) then return false end
  c.subj = key
  if not M.subjNeedsItem(key) then c.item = "" end
  c.val = clampVal(key, c.val)
  return true
end

function M.normalize(s)
  s.conds = s.conds or {}
  while #s.conds > M.MAXC do s.conds[#s.conds] = nil end
  for i, c in ipairs(s.conds) do
    if c.conn ~= "or" then c.conn = "and" end
    if i == 1 then c.conn = "and" end
    c.val = clampVal(c.subj, c.val)
    if not M.subjNeedsItem(c.subj) then c.item = "" end
  end
  if not has(M.MODES, s.mode) then s.mode = "wait" end
  s.minwait = math.max(0, math.floor(tonumber(s.minwait) or 0))
  return s
end

function M.new()
  return { dock = "", act = "load", item = "any", amt = 0, conds = {}, mode = "wait", minwait = 0 }
end

function M.cond_add(s)
  if #s.conds >= M.MAXC then return false end
  s.conds[#s.conds + 1] = M.cond_new()
  M.normalize(s)
  return true
end

function M.cond_remove(s, i)
  if not s.conds[i] then return false end
  table.remove(s.conds, i)
  M.normalize(s)
  return true
end

function M.cond_toggle(s, i)
  local c = s.conds[i]
  if not c or i < 2 then return false end
  c.conn = (c.conn == "or") and "and" or "or"
  return true
end

function M.copy(s)
  local t = {}
  for k, v in pairs(s) do t[k] = v end
  t.conds = {}
  for i, c in ipairs(s.conds or {}) do
    local d = {}
    for k, v in pairs(c) do d[k] = v end
    t.conds[i] = d
  end
  return t
end

-- read(c) -> number. True when any AND-group (an 'or' row starts a new group) is entirely true; empty list = true.
local function cmp(op, a, b)
  if op == "lt" then return a < b elseif op == "gt" then return a > b elseif op == "eq" then return a == b
  elseif op == "ne" then return a ~= b elseif op == "le" then return a <= b else return a >= b end
end
function M.eval(conds, read)
  if not conds or #conds == 0 then return true end
  local group = true
  for i, c in ipairs(conds) do
    if i > 1 and c.conn == "or" then
      if group then return true end
      group = true
    end
    if group and not cmp(c.op, tonumber(read(c)) or 0, c.val) then group = false end
  end
  return group
end

-- legacy mirror of the first condition
function M.line(s)
  local c = s.conds and s.conds[1]
  local on, scope, citem, op, n = "0", "dock", "", "lt", 0
  if c then
    on = "1"
    scope = c.subj == "dock_stock" and "dock" or "ship"
    citem, n = c.item, c.val
    op = (c.op == "gt" or c.op == "eq") and c.op or "lt"
  end
  return table.concat({ "S", tostring(s.dock), s.act, tostring(s.item), tostring(s.amt), on, scope, tostring(citem), op, tostring(n), s.mode == "stop" and "skip" or s.mode }, "|")
end

function M.lines(s)
  local out = { M.line(s) }
  for _, c in ipairs(s.conds or {}) do
    out[#out + 1] = table.concat({ "C", c.subj, tostring(c.item), c.op, tostring(c.val), c.conn }, "|")
  end
  if s.mode ~= "wait" or (s.minwait or 0) ~= 0 then out[#out + 1] = "E|" .. s.mode .. "|" .. tostring(s.minwait or 0) end
  return out
end

local function split(line)
  local p = {}
  for f in (tostring(line) .. "|"):gmatch("([^|]*)|") do p[#p + 1] = f end
  return p
end

-- S line -> step (legacy fields synthesize one condition when on=1)
function M.parse(line)
  local p = split(line)
  if p[1] ~= "S" or #p ~= 11 then return nil end
  local amt, n = tonumber(p[5]), tonumber(p[10])
  if not amt or not n or not has(M.ACTS, p[3]) or not has(M.SCOPES, p[7]) or not has(M.OPS, p[9]) or not has(M.MODES, p[11]) then return nil end
  local s = { dock = p[2], act = p[3], item = p[4], amt = math.max(0, math.floor(amt)), conds = {}, mode = p[11], minwait = 0, legacy = true }
  if p[6] == "1" then
    local sj = p[7] == "dock" and "dock_stock" or (p[8] == "" and "cargo_pct" or "ship_item")
    s.conds[1] = { subj = sj, item = p[8], op = p[9], val = n, conn = "and" }
  end
  return M.normalize(s)
end

local function parseC(p)
  if #p ~= 6 or not subj(p[2]) or not has(M.OPS, p[4]) then return nil end
  local v = tonumber(p[5])
  if not v then return nil end
  return { subj = p[2], item = p[3], op = p[4], val = v, conn = p[6] == "or" and "or" or "and" }
end

function M.load_text(text)
  local steps, rep, last, gotC = {}, false, nil, false
  for line in (tostring(text) .. "\n"):gmatch("(.-)\n") do
    line = line:gsub("\r$", "")
    local p = split(line)
    if line == "P|1" then rep = true
    elseif p[1] == "S" then
      last, gotC = nil, false
      if #steps < M.MAX then
        local s = M.parse(line)
        if s then steps[#steps + 1] = s; last = s end
      end
    elseif p[1] == "C" and last then
      local c = parseC(p)
      if c then
        if not gotC then last.conds = {}; gotC = true end
        if #last.conds < M.MAXC then last.conds[#last.conds + 1] = c end
      end
    elseif p[1] == "E" and last and #p == 3 and has(M.MODES, p[2]) and tonumber(p[3]) then
      last.mode, last.minwait = p[2], tonumber(p[3])
    end
  end
  for _, s in ipairs(steps) do s.legacy = nil; M.normalize(s) end
  return steps, rep
end

function M.save_text(steps, rep)
  local out = { "P|" .. (rep and "1" or "0") }
  for _, s in ipairs(steps or {}) do
    M.normalize(s)
    for _, l in ipairs(M.lines(s)) do out[#out + 1] = l end
  end
  return table.concat(out, "\n") .. "\n"
end

-- true, or false + 'full'
function M.add(list)
  if #list >= M.MAX then return false, "full" end
  list[#list + 1] = M.new()
  return true
end

function M.remove(list, i)
  if list[i] then table.remove(list, i); return true end
  return false
end

-- d = -1 (up) or +1 (down); no-op (false) at the ends
function M.move(list, i, d)
  local j = i + d
  if not list[i] or not list[j] then return false end
  list[i], list[j] = list[j], list[i]
  return true
end

local ELSE = { wait = "else wait", skip = "else skip", stop = "else stop the route" }

-- 'only if item stock at dock > 100 AND ship cargo % < 50, else wait' ; '' when no conditions
function M.sum(s, nameFn)
  if not s.conds or #s.conds == 0 then return "" end
  local parts = {}
  for i, c in ipairs(s.conds) do
    local o = subj(c.subj)
    local t = o and o.label or tostring(c.subj)
    if o and o.needsItem and c.item ~= "" then t = t .. " " .. tostring(nameFn and nameFn(c.item) or c.item) end
    t = t .. " " .. textOf(M.OPS, c.op) .. " " .. tostring(c.val)
    if i > 1 then t = (c.conn == "or" and "OR " or "AND ") .. t end
    parts[#parts + 1] = t
  end
  return "only if " .. table.concat(parts, " ") .. ", " .. (ELSE[s.mode] or ELSE.wait)
end

function M.sentence(s, itemFn, dockFn)
  local it = tostring(s.item)
  if itemFn then it = tostring(itemFn(s.item)) end
  local a
  if s.act == "load" then a = "Load " .. it
  elseif s.act == "unload" then a = "Unload " .. it
  elseif s.act == "wait" then a = "Wait " .. tostring(s.amt) .. "s"
  elseif s.act == "refuel" then a = "Refuel"
  else a = "Park" end
  if s.dock ~= "" then a = a .. " at " .. tostring(dockFn and dockFn(s.dock) or s.dock) end
  local tail = M.sum(s, itemFn)
  if tail ~= "" then a = a .. " " .. tail end
  if (s.minwait or 0) > 0 then a = a .. ", min wait " .. s.minwait .. "s" end
  return a
end

return M
