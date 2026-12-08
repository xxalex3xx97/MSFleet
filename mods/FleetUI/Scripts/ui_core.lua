-- Generic UI helpers for the fleet window pages. No game or fleet words here.
-- find(name) = widget finder (page index, list entry or nil). Every helper is a no-op for a missing widget.
local C = {}
local api
local PAL = {}                                                   -- name -> "#RRGGBB"
local IDX = {}                                                   -- page name -> find(name)
local BOUND = setmetatable({}, { __mode = "k" })                 -- widget -> click bound once
local HANDLER = setmetatable({}, { __mode = "k" })               -- widget -> latest click fn
local WALK_NODES = 24000                                        -- 4x the whole-window size, hard cap
local FAILS = {}                                                     -- selector name -> modal failure count, or "off" after 2
local KB = setmetatable({}, { __mode = "k" })    -- sub-window widgets: click bound once, NOT cleared by C.reset
local KH = setmetatable({}, { __mode = "k" })
local SUBF = setmetatable({}, { __mode = "k" })  -- find functions that belong to sub-windows
function C.sub_find(find) SUBF[find] = true; return find end

function C.init(a) api = a end
-- nat(name, fn, ...): journal a risky native call (flushed first), then pcall it -> ok, result
function C.nat(name, fn, ...) return api.nat(name, fn, ...) end

-- palette({ name = "#RRGGBB" }) merged into the registry
function C.palette(t)
  for k, v in pairs(t or {}) do PAL[k] = v end
  return PAL
end

-- "#RRGGBB", "RRGGBB" or a registered name -> linear colour {R,G,B,A} (lin = (c/255)^2.2); nil if unknown
function C.col(name)
  local hex = PAL[name] or name
  if type(hex) ~= "string" then return nil end
  hex = hex:gsub("^#", "")
  local r, g, b = tonumber(hex:sub(1, 2), 16), tonumber(hex:sub(3, 4), 16), tonumber(hex:sub(5, 6), 16)
  if not (r and g and b) then return nil end
  local function lin(c) return (c / 255) ^ 2.2 end
  return { R = lin(r), G = lin(g), B = lin(b), A = 1.0 }
end

function C.text(o, s)
  if api.setText then return api.setText(o, s) end
  if not api.ok(o) then return end
  pcall(function() o:SetText(FText(tostring(s or ""))) end)
end

-- tooltip = the full string (set once per widget per text)
local S = { tipped = setmetatable({}, { __mode = "k" }) }   -- widget -> last tip text set
function C.tip(o, s)
  if not api.ok(o) or s == nil or s == "" then return end
  if S.tipped[o] == s then return end
  pcall(function() o:SetToolTipText(FText(s)) end)
  pcall(o.SetVisibility, o, 0)
  S.tipped[o] = s
end

-- text cell, never truncated: the full string is also the tooltip
function C.cell(o, full)
  C.text(o, full)
  C.tip(o, full)
end

-- TextBlock colour (SpecifiedColor)
function C.tint(o, colour)
  if api.dbg and api.dbg() then api.nat("UI.tint " .. tostring(colour), function() end) end
  local c = C.col(colour)
  if c and api.ok(o) then pcall(function() o:SetColorAndOpacity({ SpecifiedColor = c }) end) end
end

-- Image colour (white = texture undimmed)
function C.imgtint(o, colour)
  local c = C.col(colour)
  if c and api.ok(o) then pcall(function() o:SetColorAndOpacity(c) end) end
end

-- chip(find, bdr, txt, text, colour): text only; Border takes the colour, text is dark (111111) on it
function C.chip(find, bdr, txt, text, colour)
  local b = find(bdr)
  local c = C.col(colour)
  if c and api.ok(b) then pcall(function() b:SetBrushColor(c) end) end
  C.tint(find(txt), "#111111")
  C.text(find(txt), text)
end

-- bar(widget, pct 0..1, colour?): SetPercent + optional fill colour
function C.bar(o, pct, colour)
  if not api.ok(o) then return end
  if api.dbg and api.dbg() then api.nat("UI.bar " .. tostring(pct), function() end) end
  pcall(function() o:SetPercent(math.max(0, math.min(1, pct or 0))) end)
  local c = C.col(colour)
  if c then pcall(function() o:SetFillColorAndOpacity(c) end) end
end

-- fold(stateTable, key): toggles and returns the new flag
function C.fold(t, key)
  t[key] = not t[key]
  return t[key]
end

-- bind_button(find, name, fn): click bound once per widget; the latest fn wins (rebuilt rows never run stale closures)
function C.bind_button(find, name, fn)
  local b = find(name)
  if not api.ok(b) then return nil end
  local keep = SUBF[find]
  local B, H = keep and KB or BOUND, keep and KH or HANDLER
  H[b] = fn
  if not B[b] then
    B[b] = true
    api.onClick(b, api.guard("click " .. tostring(name), function() local f = H[b]; if f then f() end end))
  end
  return b
end

-- Select field: Sel_<x> Button with text Txt_Sel<x>. spec = {title, options(), get(), set(v), display(v), repaint()}; spec.open() replaces the standard modal
function C.sel_field(find, name, spec)
  local v = spec.get()
  local shown = tostring(spec.display and spec.display(v) or (v ~= nil and tostring(v)) or "-")
  if #shown > 13 then shown = shown:sub(1, 11) .. ".." end
  C.text(find("Txt_Sel" .. name:sub(5)), shown)
  C.bind_button(find, name, function()
    if spec.open then spec.open(); return end   -- own modal (Sector Selector)
    local opts = spec.options and spec.options() or {}
    -- DEFAULT = the real modal list. The cycle below is a FAIL-SAFE only: modal_off.txt exists, or this selector's modal failed twice (AV 2026-11-22)
    if #opts >= 2 and (FAILS[name] == "off" or (api.modalOff and api.modalOff())) then
      C.cycle(find, name, spec, opts)
      return
    end
    local okc, res = pcall(api.modalSelect, { name = name, title = spec.title or "", options = opts, empty = spec.empty, optionsFn = spec.options, pending = spec.pending, id = spec.get(),
      onPick = function(id) spec.set(id); if spec.repaint then spec.repaint() end end })
    if not okc or res == false then
      FAILS[name] = (type(FAILS[name]) == "number" and FAILS[name] or 0) + 1
      if FAILS[name] >= 2 then FAILS[name] = "off"; print("[FleetUI] selector " .. tostring(name) .. " disabled for this session after 2 failures: clicking now cycles the options\n") end
    else
      FAILS[name] = nil   -- only consecutive failures disable a selector
    end
  end)
end

-- cycle(find, name, spec, opts): next option after the current value (wraps), set(v), update the shown text
function C.cycle(find, name, spec, opts)
  local cur, idx = spec.get(), 0
  for i, o in ipairs(opts) do if o.id == cur then idx = i end end
  local nxt = opts[idx % #opts + 1]
  spec.set(nxt.id)
  local shown = tostring(spec.display and spec.display(nxt.id) or nxt.text or nxt.id)
  if #shown > 13 then shown = shown:sub(1, 11) .. ".." end   -- same cut as sel_field
  C.text(find("Txt_Sel" .. name:sub(5)), shown)
  if spec.repaint then spec.repaint() end
end

-- Edit field: Edt_<x> EditableTextBox. Write only; read with read_edit
function C.edit_field(find, name, v)
  local e = find(name)
  if api.ok(e) then pcall(function() e:SetText(FText(v ~= nil and tostring(v) or "")) end) end
  if api.holdReads then api.holdReads() end
end

-- focused: true while the edit box has keyboard focus (user typing); repaint must leave it alone
function C.focused(find, name)
  if api.reading and not api.reading() then return false end
  local e = find(name)
  if not api.ok(e) then return false end
  local s, v = pcall(function() return e:HasKeyboardFocus() end)
  return s and v == true
end

-- read_edit: number or text as typed; the box is read only through api.reading() (never right after a tab change)
function C.read_edit(find, name, isNumber)
  local e = find(name)
  if not (api.ok(e) and api.reading()) then return nil end
  local s, t = pcall(function() return e:GetText():ToString() end)
  if not (s and t) then return nil end
  if isNumber then return tonumber(t) end
  return t
end

-- Check field: Chk_<x> CheckBox
-- returns true only when the widget was found and SetIsChecked ran (callers may retry on false)
function C.check_field(find, name, on)
  local c = find(name)
  if not api.ok(c) then return false end
  local s = pcall(function() c:SetIsChecked(on and true or false) end)
  return s
end

function C.read_check(find, name)
  local c = find(name)
  if not (api.ok(c) and api.reading()) then return nil end
  local s, v = pcall(function() return c:IsChecked() end)
  if s then return v == true end
  return nil
end

-- list{key, anchor, box, rows, rowFn(row, find, i, entry), bindFn(entry, find, idxFn)} over api.dynList
function C.list(sp)
  return api.dynList{ key = sp.key, anchor = sp.anchor, box = sp.box, n = #sp.rows,
    paint = api.guard("row " .. tostring(sp.key), function(entry, find, i) sp.rowFn(sp.rows[i], find, i, entry) end),
    bind = sp.bindFn }
end

-- index(page[, want]): one bounded BREADTH-first walk of the page subtree (shallow widgets are never starved by a deep branch), cached until C.reset().
-- want = optional list of names the page must contain: the walk stops as soon as all are found. Returns find(name) (page-local only)
function C.index(page, want)
  if IDX[page] then return IDX[page] end
  local map, nodes, left = {}, 0, want and #want or -1
  local need = {}
  for _, n in ipairs(want or {}) do need[n] = true end
  local q, qh = { { api.w(page), 0 } }, 1
  while q[qh] and nodes < WALK_NODES and left ~= 0 do
    local o, d = q[qh][1], q[qh][2]
    q[qh] = false; qh = qh + 1
    if d <= 48 and api.ok(o) then
      nodes = nodes + 1
      local s, n = pcall(function() return o:GetFName():ToString() end)
      if s and n and map[n] == nil then
        map[n] = o
        if need[n] then need[n] = nil; left = left - 1 end
      end
      local s2, c = pcall(function() return o:GetChildrenCount() end)
      if s2 and type(c) == "number" and c > 0 then
        for i = 0, c - 1 do
          local s3, ch = pcall(function() return o:GetChildAt(i) end)
          if s3 then q[#q + 1] = { ch, d + 1 } end
        end
      else
        local s4, ct = pcall(function() return o:GetContent() end)
        if s4 then q[#q + 1] = { ct, d + 1 } end
      end
    end
  end
  if nodes >= WALK_NODES and left ~= 0 then   -- cap hit with wanted names still missing (or no want list): one line per page
    local miss = {}
    for n in pairs(need) do miss[#miss + 1] = n end
    table.sort(miss)
    print(string.format("[FleetUI] walk: %s %d nodes (CAP HIT) missing %s\n", tostring(page), nodes, #miss > 0 and table.concat(miss, ",") or "-"))
  end
  local function find(name) return map[name] end
  IDX[page] = find
  return find
end

-- drop cached indexes and bind marks (call on window close)
function C.reset()
  IDX = {}
  BOUND = setmetatable({}, { __mode = "k" })
  HANDLER = setmetatable({}, { __mode = "k" })
end

return C
