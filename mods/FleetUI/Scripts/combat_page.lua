-- Combat settings tab (Pnl_PageCombat): 8 section chips + 16 pooled rows that show the rows of the current section (combat_settings.lua).
-- Values live in MiningBench.ini (top-level keys). No UE calls here: every widget access goes through the injected deps d (so tests/test_combat_page.py
-- runs this file in real Lua with fake widgets, and the page is a no-op while the widgets do not exist yet).
-- d: find(name) -> widget|nil, read() -> INI top-level kv, save(vals) -> bool, clock(), text(o,s), tip(o,s), vis(o,v) (0 shown, 1 collapsed),
--    edit(find,name,s), read_edit(find,name) -> s|nil, focused(find,name), check(find,name,on), read_check(find,name) -> bool|nil, bg(o,hex), tint(o,hex).
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
local CD = dofile(SRC .. "combat_settings.lua")
local MC = dofile(SRC .. "mine_cfg.lua")
local M = { TAB = 5, N = 16, GAP = 50 }   -- TAB = tab number (fleet_ui TAB_*, PageSwitcher index 4), N = pooled rows (CB_N in add_role_pages.py)
M.NOTE = "Changes apply within about a second; Dev chip probes need a game restart."
M.KILL = "Kill switch ON: the mod stops until set back to 0"
M.LABEL = { escort = "Escort", range = "Fight range", aim = "Aim and fire", drive = "Drive", safety = "Safety", attacker = "Attacker", mining = "Mining", dev = "Dev" }
M.CHIP = { range = "Range", aim = "Aim" }   -- short chip text so the 8 chips + Reset fit the 760 px modal row (section title keeps the long label)
local ON, OFF = "#C38800", "#2A2A2A"   -- chip highlight (same gold as the tab bar)

local BY, SEC = {}, {}
for _, r in ipairs(CD.ROWS) do BY[r.k] = r; SEC[r.sec] = SEC[r.sec] or {}; local s = SEC[r.sec]; s[#s + 1] = r end
function M.rows(s) return SEC[CD.SECTIONS[s]] or {} end

-- ===== pure value model =====
local function load(st)   -- INI text per key (nil = not in the file = table default)
  if not st.vals then st.vals = {}; local g = st.d.read() or {}; for k in pairs(BY) do st.vals[k] = g[k] end end
end
-- number now stored for the key (INI text, else the table default)
local function cur(st, r) load(st); return tonumber(st.vals[r.k]) or r.def end
local function num(x) return string.format("%.14g", x) end
-- INI text of a number for the row (chk 1/0, int %d, dec dp decimals)
function M.ini(r, n)
  if r.kind == "chk" then return n ~= 0 and "1" or "0" end
  if r.kind == "dec" then return string.format("%." .. (r.dp or 1) .. "f", n) end
  return string.format("%d", math.floor(n + 0.5))
end
function M.def_ini(r) return M.ini(r, r.def) end
-- box text of a stored INI value
function M.shown(r, raw)
  if raw == nil then raw = num(r.def) end
  return MC.display(r, raw)
end
-- typed number n -> final clamped number and its INI text; pairs: hi >= lo + GAP like the engine (mate shown at the same time)
function M.fix(st, r, n)
  if r.kind == "chk" then return n, M.ini(r, n) end
  local _, v = MC.from_input(r, n)
  if r.pair == "hi" then
    local lo = BY[r.mate]
    if lo and v < cur(st, lo) + M.GAP then v = math.min(r.max, cur(st, lo) + M.GAP) end
  end
  return v, M.ini(r, v)
end

function M.new(d)
  return { d = d, sec = 1, vals = nil, pend = {}, painted = {}, shown = M.rows(1), fails = 0, wAt = -1e9, skip = false, msg = nil, hint = false }
end
function M.reset(st)   -- tab entered / window closed: re-read the INI, forget painted text
  st.vals, st.painted, st.msg, st.skip, st.sec, st.shown = nil, {}, nil, false, 1, M.rows(1)
  -- pend stays: unwritten edits still go out
end

-- ===== paint =====
local function once(st, key, v, fn)
  if st.painted[key] ~= v then fn(); st.painted[key] = v end
end
local function status(st)
  if CD.SECTIONS[st.sec] == "dev" and cur(st, BY.kill_switch) == 1 then return M.KILL end
  return st.msg or ""
end
local function paintMsg(st, find)
  local s = status(st)
  once(st, "msg", s, function() st.d.text(find("Txt_CbMsg"), s) end)
end
local function setSlot(st, find, i, r, force)   -- value of slot i; skips a focused box unless force
  local d = st.d
  if r.kind == "chk" then
    local t = M.shown(r, st.vals[r.k])
    once(st, "t" .. i, t, function() d.check(find, "Chk_CbVal_" .. i, t == "1") end)
  elseif force or not d.focused(find, "Edt_CbVal_" .. i) then
    local t = M.shown(r, st.vals[r.k])
    once(st, "t" .. i, t, function() d.edit(find, "Edt_CbVal_" .. i, t) end)
  end
end
-- force = chip change: every box is rewritten (focus ignored) and the painted cache is set to the new values before any poll can read
function M.paint(st, force)
  local d = st.d
  load(st)
  local find = d.find()
  if not find then return end
  once(st, "note", 1, function() d.text(find("Txt_CbNote"), M.NOTE) end)
  once(st, "title", st.sec, function() d.text(find("Txt_CbTitle"), M.LABEL[CD.SECTIONS[st.sec]]) end)
  for s, id in ipairs(CD.SECTIONS) do
    once(st, "chip" .. s, s == st.sec and 1 or 0, function()
      d.text(find("Txt_CbSec_" .. s), M.CHIP[id] or M.LABEL[id]); d.tint(find("Txt_CbSec_" .. s), "#FFFFFF"); d.bg(find("Btn_CbSec_" .. s), s == st.sec and ON or OFF)
    end)
  end
  once(st, "secreset", 1, function() d.text(find("Txt_CbSecReset"), "Reset section") end)
  M.chunks(st)
  for i = 1, M.N do
    local r = st.shown[i]
    once(st, "row" .. i, r and r.k or false, function()   -- slot assigned to another key (or emptied): everything of the slot is rewritten
      for _, p in ipairs({ "t", "lbl", "unit", "rng", "tip", "vis" }) do st.painted[p .. i] = nil end
    end)
    d.vis(find("Row_CbRow_" .. i), r and 0 or 1)
    if r then
      local chk = r.kind == "chk"
      once(st, "lbl" .. i, r.label, function() d.text(find("Txt_CbLbl_" .. i), r.label) end)
      once(st, "unit" .. i, r.unit, function() d.text(find("Txt_CbUnit_" .. i), r.unit) end)
      local rng = chk and "" or (M.shown(r, num(r.min)) .. "-" .. M.shown(r, num(r.max)) .. (r.unit ~= "" and (" " .. r.unit) or ""))
      once(st, "rng" .. i, rng, function() d.text(find("Txt_CbRange_" .. i), rng) end)
      once(st, "vis" .. i, chk and 1 or 2, function()
        d.vis(find("Edt_CbVal_" .. i), chk and 1 or 0); d.vis(find("Edt_CbVal_" .. i .. "_Sz"), chk and 1 or 0); d.vis(find("Chk_CbVal_" .. i), chk and 0 or 1)
      end)
      once(st, "tip" .. i, r.k, function() d.tip(find("Txt_CbLbl_" .. i), r.tip); d.tip(find(chk and ("Chk_CbVal_" .. i) or ("Edt_CbVal_" .. i)), r.tip) end)
      if force then st.painted["t" .. i] = nil end
      setSlot(st, find, i, r, force)
    end
  end
  paintMsg(st, find)
end

-- ===== write queue: at most one write per second, 3 s retry, give up after 5 failures =====
function M.flush(st, force)
  if next(st.pend) == nil then return true end
  local d = st.d
  if not force and d.clock() - st.wAt < (st.fails > 0 and 3 or 1) then return false end
  local out = {}
  for k, v in pairs(st.pend) do out[k] = v end
  st.wAt = d.clock()
  if d.save(out) then
    for k, v in pairs(out) do if st.pend[k] == v then st.pend[k] = nil end end
    st.fails = 0; st.hint = false
    if not (st.msg or ""):find("^Out of range") then st.msg = "Saved" end
    return true
  end
  st.fails = st.fails + 1
  if st.fails >= 5 then st.pend, st.fails, st.vals, st.msg = {}, 0, nil, "Could not write the INI"
  else st.msg = "Could not write the INI (retrying)" end
  return false
end

local function queue(st, r, ini)
  load(st)
  st.vals[r.k] = ini; st.pend[r.k] = ini
end
-- r set to n (typed or reset): clamp, pair rule, queue; the mate (lo raised hi) is queued and repainted too. Returns the final number.
local function commit(st, find, r, n)
  local v, ini = M.fix(st, r, n)
  queue(st, r, ini)
  if r.pair == "lo" then
    local m = BY[r.mate]
    if m and cur(st, m) < v + M.GAP then
      local mv, mini = math.min(m.max, v + M.GAP), nil
      mini = M.ini(m, mv)
      queue(st, m, mini)
      for j, sr in ipairs(st.shown) do if sr.k == m.k then st.painted["t" .. j] = nil; setSlot(st, find, j, sr, true) end end
    end
  end
  return v
end

-- ===== poll (1 Hz): boxes -> queue -> flush. force = chip change (focus ignored, no tick skip) =====
function M.poll(st, force)
  local d = st.d
  if st.skip and not force then st.skip = false; return 0 end
  load(st)
  local find = d.find()
  if not find then return 0 end
  local n = 0
  for i, r in ipairs(st.shown) do
    local prev = st.painted["t" .. i]
    if prev ~= nil then   -- not painted yet = nothing to compare with
      if r.kind == "chk" then
        local c = d.read_check(find, "Chk_CbVal_" .. i)
        if c ~= nil then
          local t = c and "1" or "0"
          if t ~= prev then st.painted["t" .. i] = t; commit(st, find, r, c and 1 or 0); n = n + 1 end
        end
      else
        local name = "Edt_CbVal_" .. i
        local raw = d.read_edit(find, name)
        if raw ~= nil and raw ~= prev then
          local focused = not force and d.focused(find, name)
          local typed = tonumber(raw)
          if raw == "" then
            if not focused then d.edit(find, name, prev) end
          elseif not raw:match("^%d*%.?%d*$") or not typed then
            d.edit(find, name, prev)   -- letters, '-', spaces: back to the last value
          elseif typed ~= tonumber(prev) then
            local v = M.fix(st, r, typed)
            if not (v > typed and focused) then   -- below the minimum waits for focus loss
              local t = M.shown(r, M.ini(r, v))
              if v ~= typed then st.msg = "Out of range, clamped to " .. t; d.edit(find, name, t) end
              st.painted["t" .. i] = t
              if v ~= cur(st, r) then commit(st, find, r, v); n = n + 1 end
            end
          end
        end
      end
    end
  end
  M.flush(st, false)
  paintMsg(st, find)
  return n
end

-- ===== actions =====
-- chip change, in this order: (1) read the typed values of the OLD section and flush now, (2) switch + repaint every row ignoring focus,
-- (3) the painted cache now holds the new values (done by paint), (4) skip one poll tick
function M.setSec(st, s)
  if s == st.sec or not CD.SECTIONS[s] then return end
  M.poll(st, true)
  M.flush(st, true)
  st.sec, st.shown, st.msg = s, M.rows(s), nil
  M.paint(st, true)
  st.skip = true
end
function M.resetRow(st, i)
  local r = st.shown[i]
  local find = r and st.d.find()
  if not find then return end
  commit(st, find, r, r.def)
  st.painted["t" .. i] = nil
  setSlot(st, find, i, r, true)
  st.msg = nil
  paintMsg(st, find)
end
function M.resetSection(st)
  local find = st.d.find()
  if not find then return end
  for i, r in ipairs(st.shown) do
    commit(st, find, r, r.def)
    st.painted["t" .. i] = nil
    setSlot(st, find, i, r, true)
  end
  st.msg = "Section reset to defaults"
  paintMsg(st, find)
end

-- ===== chunk counter (Txt_CbChunks) =====
-- f = { chunks, owners, ships } from ChunkStats.txt ("-" = unknown: MSCore too old). d.chunks() returns f (read at most 1 Hz by the caller).
function M.chunks_text(f)
  return "Chunks loaded: " .. (f and f[1] or "-") .. " (" .. (f and f[3] or "-") .. " ships)"
end
function M.chunks(st)
  local find = st.d.find()
  if not find then return end
  local t = M.chunks_text(st.d.chunks())
  once(st, "chunks", t, function() st.d.text(find("Txt_CbChunks"), t) end)
end

return M
