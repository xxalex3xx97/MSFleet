-- FleetUI window loader (UE4SS Lua). API: open / close / toggle / isOpen / setTab.
-- Window = WBP_FleetWindow instance in the viewport. Helpers copied from the mining window loader (no sharing).
-- Forward slashes only in paths. Every handler goes through guard(): an error logs "[FleetUI] ERR <name>: <err>" and nothing else.
local M = {}
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
local LU = dofile(SRC .. "listutil.lua")
local UI = dofile(SRC .. "ui_core.lua")
local FC = dofile(SRC .. "fleet_config.lua")

local function L(m) print("[FleetUI] " .. m .. "\n") end
local function ok(o) if o == nil or type(o) ~= "userdata" then return false end local s, v = pcall(function() return o:IsValid() end) return s and v == true end
local function rd(o, p) if not ok(o) then return nil end local s, v = pcall(function() return o[p] end) if s then return v end return nil end
local function try(tag, f, ...) local s, r = pcall(f, ...) if not s then L("FAIL " .. tag .. ": " .. tostring(r)) end return s end
local function nm(o) if not ok(o) then return "invalid" end local s, r = pcall(function() return o:GetFName():ToString() end) return s and tostring(r) or "?" end
local function guard(name, fn)
  return function(...)
    local r = table.pack(pcall(fn, ...))
    if not r[1] then L("ERR " .. tostring(name) .. "\n " .. tostring(r[2])) return nil end
    return table.unpack(r, 2, r.n)
  end
end

local LIB = "/Script/UMG.Default__WidgetBlueprintLibrary"

-- MSCore holds every game name (ship hologram, item icons). Absent or old MSCore: MSC = nil, placeholders stay.
local MSC
do
  local SRCF = (SRC:gsub("\\", "/"))
  package.path = SRCF .. "../../MSCore/Scripts/?.lua;" .. package.path
  local s, m = pcall(require, "mscore_wbp")
  if s and type(m) == "table" and type(m.ship_hologram) == "function" then MSC = m
  else L("MSCore missing or too old (needs ship hologram API): ship holograms off") end
end
-- texture only valid until MSCore re-renders/drops it: asked on every paint, never stored.
local function viaTex(fn, arg, opts)
  if not (MSC and type(MSC[fn]) == "function") then return nil, "off" end
  local s, tex, why = pcall(MSC[fn], arg, opts)
  if s and ok(tex) then return tex end
  return nil, s and why or "error"
end
local WBP_PKG, WBP_NAME = "/Game/FleetUI/WBP_FleetWindow", "WBP_FleetWindow_C"
local WBP_CLS = WBP_PKG .. "." .. WBP_NAME
local Z = 49                                               -- below dev menu 50
local Z_SUB = 51                                           -- sub-windows (ship settings): above the main window (sub_win.lua E.Z)
local Z_POP = 60                                           -- main window lifted here while a popup (Pnl_Modal / Pnl_Sector) is open: popups live inside the main WBP, so they must sit above the sub-windows
local TABS = { "Btn_TabFleet", "Btn_TabRole", "Btn_TabEscort", "Btn_TabGeneral", "Btn_TabCombat", "Btn_TabHaul", "Btn_TabAttack", "Btn_TabDefend", "Btn_TabClean" }   -- tab id = index (1 Fleet, 2 Miners, 3 Escort, 4 Docks, 5 Combat, 6 Haulers, 7 Attackers, 8 Defenders, 9 Cleaners). Missing widgets are skipped
M.PAGE_OF = { [6] = 6, [7] = 6, [8] = 6, [9] = 6 }   -- tab id -> PageSwitcher page (1-based) when it differs from the id: Haul/Attack/Defend/Clean share Pnl_PageGroups (page 6)
local TAB_ON = { R = 0.658375, G = 0.323143, B = 0.0, A = 1.0 }
local TAB_OFF = { R = 0.012983, G = 0.012983, B = 0.012983, A = 0.95 }
local TXT_ON = { R = 0.010330, G = 0.010330, B = 0.010330, A = 1.0 }
local TXT_OFF = { R = 1.0, G = 1.0, B = 1.0, A = 1.0 }
local SN = 26                                              -- Sector Selector pool (Opt_Sec_1..26); must equal SEC_N in add_fleet_window.py
local MN = 90                                              -- modal pool size (Opt_Modal_1..90); must equal MODAL_N in add_fleet_window.py
local WALK_NODES, WALK_DEPTH = 6000, 48                       -- WBP has ~4250 nodes (round 5), cap 6000

local S = { root = nil, w = nil, p = nil, frame = nil, gen = 0, map = nil, miss = {}, modal = nil, persist = false, shown = false }
-- window persistence: the WBP instance is built once, close only collapses it, open repaints by row signature (no 4249-node walk, no full paint).
-- Kill switch: PERSIST = false here, or "window_persist=0" in Mods/MSFleet/dlls/MiningBench.ini = old destroy-on-close. Any persist error switches it off for the session.
local PERSIST, PERSIST_OFF = true, false
do
  local okf, txt = pcall(function() local U = dofile(SRC .. "uc_store.lua"); return U.get().ini_text(U.DEFAULT_INI) end)   -- settings text from userConfig.json (read once at load)
  if okf then
    local okr = true
    if okr and type(txt) == "string" and ("\n" .. txt:gsub("\r", "") .. "\n"):find("\n%s*window_persist%s*=%s*0%s*\n") then PERSIST = false; L("window_persist=0: window persistence off") end
  end
end
local function PERSIST_ON() return PERSIST and not PERSIST_OFF end
local PACE   -- nil = dynList paints every row; number = entries created/painted per dynList call (hidden prebuild only)
local HOLD = { by = "?", n = 0 }   -- log-only: last caller of holdReads and how many holds so far (danger poll 'starved' line)
local function holdReads()
  S.noRead = os.clock() + 0.6
  HOLD.n = HOLD.n + 1
  pcall(function()
    local function at(l) local i = debug.getinfo(l, "Sl"); return i and (tostring(i.short_src):match("[^\\/]*$") .. ":" .. tostring(i.currentline)) or "?" end
    HOLD.by = at(5) .. " <- " .. at(6)   -- 1 at, 2 this closure, 3 pcall, 4 holdReads, 5 its caller, 6 the caller's caller
  end)
end
local function reading() return os.clock() >= (S.noRead or 0) end

-- ===== game-thread loop (UE4SS async-thread loops run their Lua INSIDE this Lua state: race with the game thread = crash 2026-11-23) =====
-- copy of the MSCore loopGT helper. fn runs on the game thread; fn returns true = stop. Fallback without LoopInGameThreadWithDelay: self-rescheduling ExecuteWithDelay.
function M.loopGT(ms, fn)
    if LoopInGameThreadWithDelay and CancelDelayedAction then
        local h
        local okL, res = pcall(LoopInGameThreadWithDelay, ms, function()
            local okf, stop = pcall(fn)
            if okf and stop then pcall(CancelDelayedAction, h) end
        end)
        if okL then h = res; return end
    end
    local function tick()
        local okf, stop = pcall(fn)
        if okf and stop then return end
        pcall(ExecuteWithDelay, ms, function() pcall(ExecuteInGameThread, tick) end)
    end
    pcall(ExecuteWithDelay, ms, function() pcall(ExecuteInGameThread, tick) end)
end

-- ===== button clicks: ForceLayoutPrepass hook =====
local BTN = {}
local SW   -- sub-window loader (assigned after localPC)
local SBTN, SOURS, SOWN = {}, {}, {}   -- sub-window click router: same shape as BTN/OURS; cleared only in destroy (with the sub instances)
local OURS = {}   -- widget address -> BTN key, filled only by onClick (bind); onPrepass does a table lookup, no native string call for other widgets
local noAddr = false   -- GetAddress unavailable: fall back to the name lookup for every widget
local DBG = FC.debug()   -- crash-hunt STEP journal: config debug_probes or Mods/MSFleet/dlls/debug_probes.txt (checked once at load)
local function step(name) if DBG then pcall(function() print("[FleetUI] STEP " .. tostring(name) .. "\n"); if io and io.stdout then io.stdout:flush() end end) end end
local HOOK = "/Script/UMG.Widget:ForceLayoutPrepass"
local hookIds, hookOpens = nil, 0
local npre = 0
local PAINTING = false   -- true while Lua paints the fleet rows: onPrepass must not re-enter (AV 0x9 crash 2026-11-22)
local function setPainting(v) local p = PAINTING; PAINTING = v; return p end   -- returns previous value (nested-safe)
local function paintScope(fn, ...)   -- PAINTING true for the whole of fn, always restored
  local prev = setPainting(true)
  local r = table.pack(pcall(fn, ...))
  setPainting(prev)
  if not r[1] then error(r[2], 0) end
  return table.unpack(r, 2, r.n)
end
local function nat(name, fn, ...)   -- journal a risky native call (flushed before it runs) so a crash names itself
  if DBG then pcall(function() print("[FleetUI] NAT " .. tostring(name) .. "\n"); if io and io.stdout then io.stdout:flush() end end) end
  return pcall(fn, ...)
end
local PREN = 0   -- all prepass calls this session (journal every 200)
local HC, HMS = 0, 0   -- probe (probeTick, one line per 10 s): HC = all prepass calls, HMS = seconds spent in the body while shown
local function onPrepass(self)
  HC = HC + 1
  -- gates before ANY native call below: painting, no buttons, window not open. Hook stays registered, never unregistered.
  if PAINTING or next(BTN) == nil or not S.shown then return end
  local t0 = os.clock()
  npre = npre + 1
  PREN = PREN + 1
  if PREN % 200 == 0 then step("prepass n=" .. PREN) end   -- flushed; a crash after this line is inside the prepass path
  pcall(function()
    local wdg = self:get()
    if not ok(wdg) then return end
    local key
    if noAddr then
      local okn, k = pcall(function() return wdg:GetFullName() end)
      key = okn and k
    else
      local oka, addr = pcall(function() return wdg:GetAddress() end)
      key = oka and (OURS[addr] or SOURS[addr])
      if not key then return end                  -- not one of our buttons: no native string call
      local okn, k = pcall(function() return wdg:GetFullName() end)   -- our button only: guards against a reused address
      if not (okn and k == key) then return end
    end
    local fn = key and (BTN[key] or SBTN[key])
    if fn then step("prepass ours " .. tostring(key)) end
    if fn then
      pcall(ExecuteInGameThread, function()
        if (BTN[key] or SBTN[key]) ~= fn then step("click stale " .. tostring(key)); L("click stale " .. tostring(key)); return end
        if SOWN[key] and not SW.isShown(SOWN[key]) then return end
        L("click run " .. tostring(key))
        local gok = pcall(fn)
        L("click done " .. tostring(key) .. " ok=" .. tostring(gok))   -- a missing 'click done' after 'click run' = native crash inside fn
      end)
    end
  end)
  HMS = HMS + (os.clock() - t0)
end
-- WHY no UnregisterHook: registering/removing a hook on the same game function from several Lua states crashed the game (seen 2026-11-19).
local armed, pending = false, {}
local function bindBtn(btn) pcall(function() btn.OnClicked:Add(btn, FName("ForceLayoutPrepass")) end) end
-- hook + OnClicked bindings only after the first successful paint of any tab (crash 2026-11-22: re-entry while building). Hook registered exactly once.
local function armHooks()
  if armed then return end   -- caller (fleet_ui M.repaint) calls this only after a successful paint: fleet_ui's S.anyPainted (fleet_win's S is a different table)
  armed = true
  if not hookIds then
    if not FC.on("ui.hook", "../../MSFleet/hook_off.txt") then   -- A/B kill switch: config ui.hook false or hook_off.txt = no hook at all (clicks dead)
      L("prepass hook OFF (ui.hook / hook_off.txt): button clicks need the fallback")
    else
      local s, pre, post = pcall(RegisterHook, HOOK, onPrepass)
      if s then hookIds = { pre, post }; hookOpens = hookOpens + 1; L("prepass hook registered ids=" .. pre .. "," .. post .. " n=" .. hookOpens) end
    end
  end
  local q = pending; pending = {}
  for _, b in ipairs(q) do if ok(b) then bindBtn(b) end end
end
local function onClick(btn, fn)
  if not ok(btn) then return end
  local key = btn:GetFullName()
  local sid = SW and SW.ownerOf(btn)
  if sid then SBTN[key] = guard("click", fn); SOWN[key] = sid else BTN[key] = guard("click", fn) end
  local oka, addr = pcall(function() return btn:GetAddress() end)
  if oka and addr then (sid and SOURS or OURS)[addr] = key else noAddr = true end
  if armed then bindBtn(btn) else pending[#pending + 1] = btn; if #pending == 1 then L("hook deferred until first paint") end end
end

-- ===== assets =====
local ARH
local function getAsset(pkg, name)
  if not ok(ARH) then ARH = StaticFindObject("/Script/AssetRegistry.Default__AssetRegistryHelpers") end
  if not ok(ARH) then L("ARH invalid"); return nil end
  local sf, r = pcall(function() return ARH:GetAsset({ PackageName = FName(pkg), AssetName = FName(name) }) end)
  L("GetAsset " .. pkg .. "." .. name .. " ok=" .. tostring(sf) .. " valid=" .. tostring(sf and ok(r)))
  if sf and ok(r) then return r end
end
local function loadClass()
  if ok(S.cls) then return true end
  local c = StaticFindObject(WBP_CLS)
  if not ok(c) then c = getAsset(WBP_PKG, WBP_NAME) or StaticFindObject(WBP_CLS) end
  if not ok(c) then L("WBP class NOT FOUND " .. WBP_CLS); return false end
  S.cls = c
  return true
end

-- ===== widget lookup: ONE bounded walk of the whole tree per window open (never a walk per lookup: that froze the game) =====
local function buildMapIn(win)
  local t0 = os.clock()
  local map, nodes = {}, 0
  win.map = map
  local s, root = pcall(function() return win.w.WidgetTree.RootWidget end)
  if not (s and ok(root)) then L("walk: no root"); return 0, false end
  local function rec(o, d)
    if nodes >= WALK_NODES or d > WALK_DEPTH or not ok(o) then return end
    nodes = nodes + 1
    local s1, n = pcall(function() return o:GetFName():ToString() end)
    if s1 and n and map[n] == nil then map[n] = o end
    local s2, c = pcall(function() return o:GetChildrenCount() end)
    if s2 and type(c) == "number" and c > 0 then
      for i = 0, c - 1 do
        local s3, ch = pcall(function() return o:GetChildAt(i) end)
        if s3 then rec(ch, d + 1) end
      end
    else
      local s4, ct = pcall(function() return o:GetContent() end)
      if s4 then rec(ct, d + 1) end
    end
  end
  rec(root, 0)
  L(string.format("walk: %d nodes, %.0f ms%s", nodes, (os.clock() - t0) * 1000, nodes >= WALK_NODES and " (CAP HIT)" or ""))
  return nodes, nodes >= WALK_NODES
end
local function buildMap() return buildMapIn(S) end
local CHK = setmetatable({}, { __mode = "k" })   -- widget objects already checked to still carry their cached name
local function wIn(win, name)
  local o = win.map and win.map[name]
  if o ~= nil then
    if ok(o) and not CHK[o] then   -- stale-pointer guard (AV 0x1b 2026-11-22): once per Lua object, the cached widget must still be named `name`
      local sn, n = pcall(function() return o:GetFName():ToString() end)
      if sn and n == name then CHK[o] = true else win.map[name] = nil; win.miss[name] = nil; L("w stale " .. name); return wIn(win, name) end
    end
    if ok(o) then return o end
    win.map[name] = nil   -- dead entry: re-resolve below
    win.miss[name] = nil
  end
  if win.miss[name] or not ok(win.w) then return nil end
  local s, r = pcall(function() return win.w:GetWidgetFromName(FName(name)) end)
  if s and ok(r) then if win.map then win.map[name] = r end return r end
  win.miss[name] = true
  return nil
end
local function w(name) return wIn(S, name) end

local VIS = setmetatable({}, { __mode = 'k' })   -- widget -> last visibility written (skip repeated native calls)
local function setVis(o, v) if ok(o) and VIS[o] ~= v then if DBG then nat("setVis " .. nm(o) .. " v=" .. tostring(v), function() end) end if try("vis", function() o:SetVisibility(v) end) then VIS[o] = v end end end
local TXT = setmetatable({}, { __mode = "k" })
local function setText(o, s)
  if not ok(o) then return end
  s = tostring(s or "")
  if TXT[o] == s then return end
  if DBG then nat("setText " .. nm(o), function() end) end
  if pcall(function() o:SetText(FText(s)) end) then TXT[o] = s end
end

-- find by name below a node (entry widgets are not in the open-time map)
-- TRACE_DEEP: per-node journal, ON only when Mods/FleetUI/trace_deep.txt exists (checked once at load)
local TRACE_DEEP = false
do local okt, tf = pcall(io.open, SRC .. "../trace_deep.txt", "r"); if okt and tf then TRACE_DEEP = true; pcall(tf.close, tf) end end
-- entry still alive with a readable root (a stale pooled row would crash the native read)
local function entryLive(e)
  if not ok(e) then return false end
  local s, root = pcall(function() return e.WidgetTree.RootWidget end)
  return s and ok(root)
 end
local function deepFind(node, name, depth)
  depth = depth or 0
  if DBG and depth == 0 then nat("deepFind START " .. tostring(name) .. " root=" .. nm(node), function() end) end
  if depth > 16 or not ok(node) then return nil end
  if nm(node) == name then return node end
  local okc, cnt = pcall(function() return node:GetChildrenCount() end)
  if TRACE_DEEP then nat("dfnode " .. depth .. " " .. nm(node) .. " cnt=" .. tostring(okc and cnt), function() end) end
  if okc and type(cnt) == "number" then
    for i = 0, cnt - 1 do
      local okk, c = pcall(function() return node:GetChildAt(i) end)
      if okk then local r = deepFind(c, name, depth + 1); if r then return r end end
    end
  end
  local okq, c = pcall(function() return node:GetContent() end)
  if okq and ok(c) then return deepFind(c, name, depth + 1) end
  return nil
end

-- flat list for collapsible groups: {k="hdr",key,name,count,folded} / {k="item",item}. keyFn nil = "~other"; "~" keys last.
local function groupList(items, keyFn, nameFn, fold)
  local by, keys = {}, {}
  for _, it in ipairs(items) do
    local k = keyFn(it) or "~other"
    if not by[k] then by[k] = {}; keys[#keys + 1] = k end
    by[k][#by[k] + 1] = it
  end
  local nm2 = {}
  for _, k in ipairs(keys) do nm2[k] = tostring(nameFn(k)):lower() end
  table.sort(keys, function(a, b)
    local ta, tb = a:sub(1, 1) == "~", b:sub(1, 1) == "~"
    if ta ~= tb then return tb end
    if nm2[a] ~= nm2[b] then return nm2[a] < nm2[b] end
    return a < b
  end)
  local out = {}
  for _, k in ipairs(keys) do
    local folded = (fold and fold[k]) and true or false
    out[#out + 1] = { k = "hdr", key = k, name = nameFn(k), count = #by[k], folded = folded }
    if not folded then for _, it in ipairs(by[k]) do out[#out + 1] = { k = "item", item = it } end end
  end
  return out
end

-- dynamic entry list. spec: key, anchor (page widget above the box), box (name), n, bind(e, find, idx) once per entry, paint(e, find, i) per row.
local dynWarn = {}
local function dynList(sp)
  local anchor = w(sp.anchor)
  if not anchor then if not dynWarn[sp.key] then dynWarn[sp.key] = true; L("dynList " .. sp.key .. ": anchor " .. sp.anchor .. " not found") end return nil end
  S.dyn = S.dyn or {}
  local st = S.dyn[sp.key]
  if not (st and ok(st.box)) then
    local _, box = nat("deepFind " .. sp.box, deepFind, anchor, sp.box)
    if not ok(box) then L("dynList " .. sp.key .. ": box " .. sp.box .. " not found"); return nil end
    st = { box = box, ents = {} }; S.dyn[sp.key] = st
    nat("box:Reset " .. sp.key, function() box:Reset(true) end)
  end
  local function idxOf(e) for i, r in ipairs(st.ents) do if r.w == e then return i end end end
  -- pace: hidden prebuild (PACE) and the first full build (entries still missing) add at most pace entries per call; fleet_ui repaints again while partial
  local pace = PACE or ((#st.ents < sp.n) and 3 or nil)
  local cap = sp.n
  if pace then cap = math.min(sp.n, #st.ents + pace) end
  st.partial = cap < sp.n
  while #st.ents < cap do
    local s2, e = nat("BP_CreateEntry " .. sp.key, function() return st.box:BP_CreateEntry() end)
    if not (s2 and ok(e)) then L("dynList " .. sp.key .. " CreateEntry failed: " .. tostring(e)); break end
    local cache = {}
    local function find(name)
      if cache[name] == nil then
        local s3, root = pcall(function() return e.WidgetTree.RootWidget end)
        local s4, r4 = nat("deepFind " .. name, deepFind, root, name)
        cache[name] = (s3 and s4 and r4) or false
      end
      return cache[name] or nil
    end
    st.ents[#st.ents + 1] = { w = e, find = find }
    if sp.bind then nat("bind " .. sp.key, guard("bind " .. sp.key, sp.bind), e, find, function() return idxOf(e) end) end
  end
  step("dyn " .. sp.key .. " created=" .. #st.ents .. " cap=" .. cap .. " n=" .. sp.n)
  -- pool: never remove entries (native crash 2026-11-20); surplus ones are collapsed. sp.paint is guarded by the caller (ui_core.list)
  local sok, serr = pcall(paintScope, function()
    nat("SetVisibility batch " .. sp.key, setVis, st.ents[1] and st.ents[1].w, 0)
    for i, r in ipairs(st.ents) do
      if i <= cap and not entryLive(r.w) then step("skip stale entry " .. i)
      elseif i <= cap then setVis(r.w, 0); if sp.paint then sp.paint(r.w, r.find, i) end
      elseif i > sp.n then setVis(r.w, 1) end
    end
  end)
  if not sok then error(serr, 0) end
  return st
end

-- ===== modal select on the pooled Opt_Modal_1..90 (Btn + Txt_ModalC1_i + Img_ModalIcon_i). a = {title, options={{id,text,sub,key,pin}}, id (selected), empty, onPick(id, opt)} =====
-- the fixed 32x32 box around each icon is never touched: only the Image visibility changes.
-- single z helper for every popup (modalSelect, sectorSelect and their closes): on = lift main above the sub-windows, off = back to Z.
-- Only lifts when a sub-window is open (nothing to get above otherwise). Re-adds the main frame: AddToViewport is the only z control.
local function popupLayer(on)
  if (S.zPop or false) == on or not ok(S.frame) then return end
  if on and not (SW and SW.count and SW.count() > 0) then return end
  S.zPop = on
  try("popup layer", function() S.frame:RemoveFromParent(); S.frame:AddToViewport(on and Z_POP or Z) end)
end
local function modalClose()
  S.mgen = (S.mgen or 0) + 1
  S.modal = nil
  setVis(w("Pnl_Modal"), 1)
  popupLayer(false)
end
-- pure filter: case-insensitive substring over text + sub; empty query = all; o.pin == true always stays. Runs over the FULL list (cap comes after).
local modalMatch = LU.match
local WHITE = { R = 1.0, G = 1.0, B = 1.0, A = 1.0 }
-- ok=true when a texture was applied; why = MSCore reason otherwise ('pending' = ask again soon)
local BR = setmetatable({}, { __mode = 'k' })
local function itemIconOn(img, key)
  if not ok(img) then return false, "noimg" end
  if BR[img] == key then return true end
  local tex, why = viaTex("item_icon", key, { ttl = 1e9 })
  if not ok(tex) then return false, why end
  if pcall(function() img:SetBrushFromTexture(tex, false) end) then BR[img] = key; return true end
  return false, "brush"
end
local function modalPaint()
  local m = S.modal
  if not m then return end
  local matched = modalMatch(m.all, m.q)
  if #matched > MN and not m.logged then m.logged = true; L("modal: " .. #matched .. " options, showing " .. MN) end
  local shown = {}
  for i = 1, math.min(#matched, MN) do shown[i] = matched[i] end
  m.shown = shown
  local pending = false
  local loadMsg = m.pendingFn and m.pendingFn() or nil
  local function paintRow(i)
    local o = shown[i]
    local function N(tag, f) if i <= 3 then nat("modal row" .. i .. " " .. tag, f) else f() end end   -- per-native NAT line for the first rows: an AV leaves the last step named
    local b, t, im = w("Opt_Modal_" .. i), w("Txt_ModalC1_" .. i), w("Img_ModalIcon_" .. i)
    if o then
      local cur = m.id ~= nil and o.id == m.id
      N("cur vis", function() setVis(w("Bdr_ModalCur_" .. i), cur and 4 or 1) end)   -- never 0: a Visible border would swallow the click
      N("bar vis", function() setVis(w("Bdr_ModalBar_" .. i), cur and 4 or 1) end)
      N("text", function() setText(t, tostring(o.text or o.id or "") .. (o.sub and ("\n" .. tostring(o.sub)) or "")) end)   -- never nil into FText
      if ok(t) then N("color", function() try("opt txt", function() t:SetColorAndOpacity({ SpecifiedColor = o.off and { R = 0.45, G = 0.45, B = 0.45, A = 1.0 } or TXT_OFF }) end) end) end
      if o.key then
        if m.rowKey[i] ~= o.key then
          local okk, why = itemIconOn(im, o.key)
          if okk then
            pcall(function() im:SetColorAndOpacity(WHITE) end)
            m.rowKey[i] = o.key
            setVis(im, 4)
          else
            m.rowKey[i] = nil
            setVis(im, 1)
            if why == "pending" then pending = true end
          end
        end
      else
        m.rowKey[i] = nil
        setVis(im, 1)
      end
      setVis(b, 0)
    else
      m.rowKey[i] = nil
      setVis(im, 1)
      setVis(w("Bdr_ModalCur_" .. i), 1)
      setVis(w("Bdr_ModalBar_" .. i), 1)
      setVis(b, 1)
    end
  end
  for i = 1, MN do   -- journal row 1, every 10th and the last (flushed before the natives run)
    local good
    local s, e
    if i == 1 or i % 10 == 0 or i == MN then s, e = nat("modal paint row " .. i, paintRow, i) else s, e = pcall(paintRow, i) end
    if not s then m.failed = true; L("FAIL modal paintRow " .. i .. ": " .. tostring(e)) end
  end
  if pending then
    m.iconT0 = m.iconT0 or os.clock()   -- set once: repaints never refresh it
    m.iconWait = os.clock() - m.iconT0 < 3
  else
    m.iconWait = false
  end
  local none = #shown == 0
  local msg = loadMsg or (none and (#m.all == 0 and (m.empty or "Nothing to choose yet.") or "No match")) or nil
  nat("modal paint tail", function()
    setText(w("Txt_ModalEmpty"), msg or " ")   -- never empty text: Hidden still reserves the line, so the box height is constant
    setVis(w("Txt_ModalEmpty"), msg and 0 or 2)   -- 2 = Hidden
    setVis(w("Sz_ModalList"), 0)   -- always shown (fixed height)
  end)
  m.loading = loadMsg ~= nil
end
-- 4 Hz: search box text -> repaint on change; bounded icon retry (3 s). Stops when the modal closes or a newer one opens.
local function modalWatch()
  local g = S.mgen
  M.loopGT(250, function()
    if g ~= S.mgen or not S.modal then return true end
    local m = S.modal
    if g ~= S.mgen or not m then return end
    step("modalWatch start")
    guard("modalWatch", function()
      if m.optFn and m.loading then m.all = m.optFn(); modalPaint() end
      if os.clock() >= m.readAt then
        step("modalWatch read")
        local okq, q = pcall(function() return w("Edt_ModalSearch"):GetText():ToString() end)
        if okq and type(q) == "string" and q ~= m.q then m.q = q; modalPaint(); return end
      end
      if m.iconWait then
        if os.clock() - (m.iconT0 or 0) >= 3 then m.iconWait = false else modalPaint() end
      end
    end)()
    return false
  end)
end
local function modalSelect(a)
  -- returns true when the modal opened cleanly, false on abort / any native failure (fleet_ui counts failures per selector)
  nat("modal open " .. tostring(a.name or a.title), function() end)
  holdReads()
  -- map is filled only by the tree walk: never clear entries; on invalid re-walk once (w() CHK guards stale pointers)
  for _, n in ipairs({ "Pnl_Modal", "Panel" }) do
    if not ok(w(n)) then
      L("PROBE modal resolve " .. n .. " retry=1"); buildMap(); S.miss = {}
      if not ok(w(n)) then L("modal abort " .. n .. " invalid"); return false end
    end
  end
  S.mgen = (S.mgen or 0) + 1
  if S.smodal then S.smodal = nil; setVis(w("Pnl_Sector"), 1) end   -- one modal at a time
  S.modal = { all = a.options or {}, q = "", onPick = a.onPick, id = a.id, empty = a.empty, optFn = a.optionsFn, pendingFn = a.pending, rowKey = {}, readAt = os.clock() + 0.7 }
  local good, shown = true, false
  local function run(name, fn) local s, e = nat("modal " .. name, fn); if not s then good = false; L("FAIL modal " .. name .. ": " .. tostring(e)) end end
  run("title", function() setText(w("Txt_ModalTitle"), a.title or "") end)
  run("search SetText", function() w("Edt_ModalSearch"):SetText(FText("")) end)   -- no keyboard focus
  local cap = 400
  pcall(function()   -- UE4SS v4: GetLocalSize can be nil; keep cap = 400 then, no FAIL line
    local g = w("Panel"):GetCachedGeometry()
    local sz = g and g.GetLocalSize and g:GetLocalSize()
    local h = sz and sz.Y
    if type(h) == "number" and h > 100 then cap = math.max(120, math.min(400, math.floor(h * 0.6) - 90)) end
  end)
  local sl = w("Sz_ModalList")
  if ok(sl) then
    run("Sz minh", function() sl:SetMinDesiredHeight(cap) end)
    run("Sz maxh", function() sl:SetMaxDesiredHeight(cap) end)   -- Min = Max = fixed height; ScrollBox scrolls inside
  end
  run("paint rows", modalPaint)
  if S.modal and S.modal.failed then good = false end
  run("Pnl_Modal vis", function() setVis(w("Pnl_Modal"), 0); shown = true; popupLayer(true) end)
  run("watch start", modalWatch)
  return shown
end
local function modalOff()   -- kill switch: config ui.modal false or Mods/FleetUI/modal_off.txt -> selectors cycle instead of opening the modal
  return not FC.on("ui.modal", "../modal_off.txt")
end
local function modalPick(i)
  local m = S.modal
  local o = m and m.shown and m.shown[i]
  if not o then return end
  modalClose()   -- before onPick: a modal opened from onPick gets its own generation
  if m.onPick then m.onPick(o.id, o) end
end

-- ===== Sector Selector on the pooled Opt_Sec_1..26. a = {options={{id,text,cols={name,id,km,risk,stations},ores={item keys},special}}, id (selected), empty, onPick(id, opt)}. Every role (fleet_ui openSectors, group_tabs Defend) uses it; specials carry cols={text,...} =====
local function sectorClose()
  S.mgen = (S.mgen or 0) + 1
  S.smodal = nil
  setVis(w("Pnl_Sector"), 1)
  popupLayer(false)
end
-- risk colours (-1 unknown, 0 None, 1 Low, 2 Medium, 3 High) on the light D9D9D9 modal; hex -> linear RGB like ui_core C.col
M.SEC_RISK_COL = {}
for k, h in pairs({ [-1] = "555555", [0] = "2E6B2E", [1] = "8A6A00", [2] = "B8470F", [3] = "9B1C1C" }) do
  local r, g, b = tonumber(h:sub(1, 2), 16) / 255, tonumber(h:sub(3, 4), 16) / 255, tonumber(h:sub(5, 6), 16) / 255
  M.SEC_RISK_COL[k] = { R = r ^ 2.2, G = g ^ 2.2, B = b ^ 2.2, A = 1.0 }
end
-- rock count text on the light modal: normal dark grey, ship's ore (first icon) dark amber
M.SEC_NUM_COL = {}
for k, h in pairs({ n = "333333", hl = "8A5A00" }) do
  local r, g, b = tonumber(h:sub(1, 2), 16) / 255, tonumber(h:sub(3, 4), 16) / 255, tonumber(h:sub(5, 6), 16) / 255
  M.SEC_NUM_COL[k] = { R = r ^ 2.2, G = g ^ 2.2, B = b ^ 2.2, A = 1.0 }
end
local function sectorPaint()
  local m = S.smodal
  if not m then return end
  local matched = modalMatch(m.all, m.q)   -- option text already holds name and id
  if #matched > SN and not m.logged then m.logged = true; L("sector modal: " .. #matched .. " options, showing " .. SN) end
  local shown = {}
  for i = 1, math.min(#matched, SN) do shown[i] = matched[i] end
  m.shown = shown
  local pending = false
  for i = 1, SN do
    local o = shown[i]
    local b = w("Opt_Sec_" .. i)
    if o then
      local cols, ores = o.cols or { o.text }, o.ores or {}
      setVis(w("Bdr_SecCur_" .. i), (m.id ~= nil and o.id == m.id) and 4 or 1)   -- never 0: a Visible border would swallow the click
      UI.cell(w("Txt_SecName_" .. i), cols[1] or o.text)
      setText(w("Txt_SecId_" .. i), cols[2] or "")
      setText(w("Txt_SecDist_" .. i), cols[3] or "")
      local rt, rk0 = w("Txt_SecRisk_" .. i), o.risk or -1
      setText(rt, cols[4] or "")
      if m.riskTint[i] ~= rk0 and ok(rt) then
        m.riskTint[i] = rk0
        try("sec risk tint", function() rt:SetColorAndOpacity({ SpecifiedColor = M.SEC_RISK_COL[rk0] or M.SEC_RISK_COL[-1] }) end)
      end
      UI.cell(w("Txt_SecSt_" .. i), cols[5] or "")
      local nums = o.orenum or {}
      local hasNum = ok(w("Txt_SecOre_" .. i .. "_1"))   -- old pak without the count texts: icons only
      if hasNum then setVis(w("Txt_SecSt_" .. i), (cols[5] or "") ~= "" and 4 or 1) end
      for k = 1, 9 do
        local im, rk, key = w("Img_SecOre_" .. i .. "_" .. k), i .. ":" .. k, ores[k]
        local nt = w("Txt_SecOre_" .. i .. "_" .. k)
        if key then
          if m.rowKey[rk] ~= key then
            local okk, why = itemIconOn(im, key)
            if okk then
              pcall(function() im:SetColorAndOpacity(WHITE) end)
              m.rowKey[rk] = key
              setVis(im, 4)
            else
              m.rowKey[rk] = nil
              setVis(im, 1)
              if why == "pending" then pending = true end
            end
          end
        else
          m.rowKey[rk] = nil
          setVis(im, 1)
        end
        if ok(nt) then
          setText(nt, key and nums[k] or "")
          setVis(nt, key and nums[k] and 4 or 1)
          local hl = (k == 1 and o.orehl) and "hl" or "n"
          if m.numTint[rk] ~= hl then
            m.numTint[rk] = hl
            try("sec num tint", function() nt:SetColorAndOpacity({ SpecifiedColor = M.SEC_NUM_COL[hl] }) end)
          end
        end
      end
      local nn = w("Txt_SecNone_" .. i)
      if ok(nn) then setText(nn, o.none and "no rocks" or ""); setVis(nn, o.none and 4 or 1) end
      setVis(w("Row_SecOres2_" .. i), #ores > 5 and 0 or 1)
      setVis(w("Row_SecOres_" .. i), (#ores > 0 or o.none or (not hasNum and (cols[5] or "") ~= "")) and 0 or 1)
      setVis(b, 0)
    else
      for k = 1, 9 do m.rowKey[i .. ":" .. k] = nil; setVis(w("Img_SecOre_" .. i .. "_" .. k), 1); setVis(w("Txt_SecOre_" .. i .. "_" .. k), 1) end
      setVis(w("Bdr_SecCur_" .. i), 1)
      setVis(b, 1)
    end
  end
  if pending then
    m.iconT0 = m.iconT0 or os.clock()   -- set once: repaints never refresh it
    m.iconWait = os.clock() - m.iconT0 < 3
  else
    m.iconWait = false
  end
  local none = #shown == 0
  local msg = none and (#m.all == 0 and (m.empty or "Nothing to choose yet.") or "No match") or nil
  if not none and #matched > SN then msg = "Showing " .. SN .. " of " .. #matched .. ". Type to search." end
  setText(w("Txt_SecEmpty"), msg or " ")
  setVis(w("Txt_SecEmpty"), msg and 0 or 2)
  setVis(w("Sz_SecList"), 0)
end
local function sectorWatch()
  local g = S.mgen
  M.loopGT(250, function()
    if g ~= S.mgen or not S.smodal then return true end
    local m = S.smodal
    if g ~= S.mgen or not m then return end
    step("sectorWatch start")
    guard("sectorWatch", function()
      if os.clock() >= m.readAt then
        step("sectorWatch read")
        local okq, q = pcall(function() return w("Edt_SecSearch"):GetText():ToString() end)
        if okq and type(q) == "string" and q ~= m.q then m.q = q; sectorPaint(); return end
      end
      if m.iconWait then
        if os.clock() - (m.iconT0 or 0) >= 3 then m.iconWait = false else sectorPaint() end
      end
    end)()
    return false
  end)
end
local function sectorSelect(a)
  holdReads()
  S.mgen = (S.mgen or 0) + 1   -- stops the other modal's watch
  if S.modal then S.modal = nil; setVis(w("Pnl_Modal"), 1) end
  S.smodal = { all = a.options or {}, q = "", onPick = a.onPick, id = a.id, empty = a.empty, rowKey = {}, riskTint = {}, numTint = {}, readAt = os.clock() + 0.7 }
  pcall(function() w("Edt_SecSearch"):SetText(FText("")) end)   -- no keyboard focus
  local cap = 400
  pcall(function()
    local h = w("Panel"):GetCachedGeometry():GetLocalSize().Y
    if type(h) == "number" and h > 100 then cap = math.max(120, math.min(400, math.floor(h * 0.6) - 90)) end
  end)
  local sl = w("Sz_SecList")
  if ok(sl) then
    try("sector minh", function() sl:SetMinDesiredHeight(cap) end)
    try("sector maxh", function() sl:SetMaxDesiredHeight(cap) end)   -- Min = Max = fixed height; ScrollBox scrolls inside
  end
  sectorPaint()
  setVis(w("Pnl_Sector"), 0)
  popupLayer(true)
  sectorWatch()
end
local function sectorPick(i)
  local m = S.smodal
  local o = m and m.shown and m.shown[i]
  if not o then return end
  sectorClose()   -- before onPick
  if m.onPick then m.onPick(o.id, o) end
end

-- ===== tabs =====
local FLEET
local REOPEN = false   -- boolean only; never a handle
function M.setTab(i)
  holdReads()
  local sw = w("PageSwitcher")
  if sw then try("SetActiveWidgetIndex", function() sw:SetActiveWidgetIndex((M.PAGE_OF[i] or i) - 1) end) end
  for k, n in ipairs(TABS) do
    local on = (k == i)
    local b = w(n)
    if b then try("tab bg " .. n, function() b:SetBackgroundColor(on and TAB_ON or TAB_OFF) end) end
    local t = w("Txt_" .. n:sub(5))
    if t then try("tab txt " .. n, function() t:SetColorAndOpacity({ SpecifiedColor = on and TXT_ON or TXT_OFF }) end) end
  end
  if FLEET then guard("onTab", FLEET.onTab)(i) end
end

-- MSCore parents every hologram widget to a persistent hidden panel (its tree keeps them and their textures alive).
-- PW.host = Pnl_HoloHost of a SECOND, collapsed WBP_FleetWindow kept in the viewport for the session: the textures outlive window close/open and can be
-- prewarmed while the window is closed. No PW host (create failed / world change) = fallback to the open window's own Pnl_HoloHost (old behaviour).
local PW = { host = nil, inst = nil, warm = {}, fail = {}, pend = {}, readyAt = nil, askAt = 0, pollAt = -math.huge, mkAt = -math.huge, ids = {}, cur = 0, paused = false, errs = 0 }
local PB = { state = "wait", errs = 0, ticks = 0 }   -- hidden prebuild of the real window: wait | paint | done | off
local prebuildTick   -- defined after M.open
local PW_DELAY, PW_GAP, PW_POLL, PW_FAILS, PW_PENDS, PW_LOOP = 10, 0.7, 3, 3, 10, 700   -- s after world+ships seen / s between asks / s ship poll / failed tries per ship / pending tries per ship / ms loop
local function holoHost()
  if ok(PW.host) then return PW.host end
  local h = w("Pnl_HoloHost"); return ok(h) and h or nil
end
local function holoRelease()
  if ok(PW.host) then return end   -- persistent host: textures are reused across opens (refresh is off, SetShip never runs twice)
  local h = holoHost()
  if not (h and MSC and type(MSC.hologram_release) == "function") then return end
  step("holo release")
  pcall(MSC.hologram_release, h)
end
-- true = MSCore already holds this ship's texture on the persistent host (asking again is a plain reuse: no throttle needed)
local function holoWarm(id) return ok(PW.host) and PW.warm[tonumber(id)] == true end
local function shipHolo(id, opts)   -- never MSCore default ttl 30: a forgotten caller = no re-render; host required, no host = no MSCore call
  local h = holoHost()
  if not h then return nil, "no host" end
  local o = { ttl = 1e9 }
  for k, v in pairs(opts or {}) do o[k] = v end
  o.host = h
  local nid = tonumber(id)
  local tex, why = viaTex("ship_hologram", nid, o)
  if nid then PW.warm[nid] = (ok(tex) and ok(PW.host) and h == PW.host) or nil end
  return tex, why
end
local PC_CACHE   -- FindAllOf walks every UObject: seconds in a big world (300k rocks), and SW.avail asks on every repaint with a ship selected
local function localPC()
  if PC_CACHE and ok(PC_CACHE) then
    local sl, loc = pcall(function() return PC_CACHE:IsLocalPlayerController() end)
    if sl and loc then return PC_CACHE end
  end
  PC_CACHE = nil
  for _, c in ipairs(FindAllOf("DMSPlayerController") or {}) do
    if ok(c) then
      local sl, loc = pcall(function() return c:IsLocalPlayerController() end)
      if sl and loc then PC_CACHE = c; return c end
    end
  end
end
SW = dofile(SRC .. "sub_win.lua")({
  ok = ok, try = try, L = L, setVis = setVis, Z = Z_SUB, now = os.clock, pc = localPC, walk = buildMapIn, wIn = wIn,
  lib = function() return StaticFindObject(LIB) end,
  addr = function(o) local s, a = pcall(function() return o:GetAddress() end); return s and a or nil end,
  cls = function(spec)
    local c = StaticFindObject(spec.pkg .. "." .. spec.name)
    if not ok(c) then c = getAsset(spec.pkg, spec.name) or StaticFindObject(spec.pkg .. "." .. spec.name) end
    return c
  end,
  killed = function(id)
    if not FC.on("ui.subwin", "../subwin_off.txt", "../subwin_" .. id .. "_off.txt") then return true end
    return FC.ids_off()[tostring(id)] == true
  end })
local function pwCreate()
  if not loadClass() then return end
  local p = localPC()
  local lib = StaticFindObject(LIB)
  if not (ok(p) and ok(lib)) then return end
  local inst
  try("prewarm host create", function() inst = lib:Create(p, S.cls, p) end)
  if not ok(inst) then return end
  try("prewarm host add", function() inst:AddToViewport(Z - 1) end)
  try("prewarm host hide", function() inst:SetVisibility(1) end)   -- Collapsed: no input, no paint
  -- same lookup as the real window (buildMap): bounded walk of the instance's widget tree from WidgetTree.RootWidget
  local h, nodes, cand = nil, 0, {}
  local okr, root = pcall(function() return inst.WidgetTree.RootWidget end)
  local function rec(o, d)
    if h or nodes >= WALK_NODES or d > WALK_DEPTH or not ok(o) then return end
    nodes = nodes + 1
    local s1, n = pcall(function() return o:GetFName():ToString() end)
    if s1 and n then
      if n == "Pnl_HoloHost" then h = o return end
      if #cand < 10 and n:find("Holo", 1, true) then cand[#cand + 1] = n end
    end
    local s2, c = pcall(function() return o:GetChildrenCount() end)
    if s2 and type(c) == "number" and c > 0 then
      for i = 0, c - 1 do
        local s3, ch = pcall(function() return o:GetChildAt(i) end)
        if s3 then rec(ch, d + 1) end
      end
    else
      local s4, ct = pcall(function() return o:GetContent() end)
      if s4 then rec(ct, d + 1) end
    end
  end
  if okr and ok(root) then rec(root, 0) end
  if not ok(h) then pcall(function() h = inst:GetWidgetFromName(FName("Pnl_HoloHost")) end) end
  if not ok(h) then pcall(function() h = inst.Pnl_HoloHost end) end
  if not ok(h) then
    try("prewarm host drop", function() inst:RemoveFromParent() end)
    PW.off = true   -- never retry: no second instances
    L(string.format("prewarm host: Pnl_HoloHost missing (root=%s nodes=%d Holo names: %s); prewarm off", tostring(okr and ok(root)), nodes, table.concat(cand, ",")))
    return
  end
  PW.inst, PW.host = inst, h
  PW.warm, PW.fail, PW.pend = {}, {}, {}
  step("prewarm host created")
end
-- background hologram prewarm, window CLOSED only. One ask per PW_GAP, round robin over the ships; uncached ships only.
local function pwTick()
  if M.closing or REOPEN then return end
  local now = os.clock()
  if MSC and now - PW.pollAt >= PW_POLL then
    PW.pollAt = now
    local pc; pcall(function() pc = FindFirstOf("DMSPlayerController") end)
    PW.ids = (ok(pc) and FLEET and FLEET.shipIds and FLEET.shipIds()) or {}
    if #PW.ids == 0 then PW.readyAt = nil else PW.readyAt = PW.readyAt or now end   -- world ready = a live controller and at least one ship
    PW.paused = false
    local gs = StaticFindObject("/Script/Engine.Default__GameplayStatics")
    if ok(gs) and ok(pc) then local s, v = pcall(function() return gs:IsGamePaused(pc) end); PW.paused = s and v == true end
  end
  if not MSC or PW.off or M.isOpen() then return end
  if not PW.readyAt or now - PW.readyAt < PW_DELAY or PW.paused or now - PW.askAt < PW_GAP then return end
  if not ok(PW.host) then
    if now - PW.mkAt >= 5 then PW.mkAt = now; PW.askAt = now; pwCreate() end
    return
  end
  local n = #PW.ids
  for k = 1, n do
    local id = PW.ids[(PW.cur + k - 1) % n + 1]
    if not PW.warm[id] and (PW.fail[id] or 0) < PW_FAILS and (PW.pend[id] or 0) < PW_PENDS then
      PW.cur = (PW.cur + k) % n
      PW.askAt = now
      step("prewarm ask id=" .. tostring(id))
      local tex, why = shipHolo(id)
      if not ok(tex) then
        if why == "pending" then PW.pend[id] = (PW.pend[id] or 0) + 1 else PW.fail[id] = (PW.fail[id] or 0) + 1 end
      end
      return
    end
  end
end
-- prepass probe: rides the always-on prewarm loop (runs closed too). One line per 10 s, rates over the last window.
local PRB = { t0 = os.clock(), hc = 0, hms = 0 }
local function probeTick()
  local now = os.clock(); local dt = now - PRB.t0
  if dt < 10 then return end
  L(string.format("prepass calls/s=%.0f ms/s=%.2f shown=%s", (HC - PRB.hc) / dt, (HMS - PRB.hms) * 1000 / dt, S.shown and "1" or "0"))
  PRB.t0, PRB.hc, PRB.hms = now, HC, HMS
end
local function startPrewarm()
  M.loopGT(PW_LOOP, function()
    probeTick()
    if PW.off then return true end
    local s, e = pcall(pwTick)
    if not s then PW.errs = PW.errs + 1; L("prewarm error: " .. tostring(e)); if PW.errs >= 3 then PW.off = true; L("prewarm disabled") end end
    if prebuildTick then
      local s2, e2 = pcall(prebuildTick)
      if not s2 then
        PB.errs = PB.errs + 1; L("prebuild error: " .. tostring(e2))
        pcall(function() if PB.drop and not M.isOpen() then PB.drop() end end)
        if PB.errs >= 2 then PB.state = "off"; PERSIST_OFF = true; L("window persist OFF (prebuild errors)") end
      end
    end
    -- sub-windows are created here (prewarm loop), not from prebuildTick: prebuild returns early while the main window is open; also while the main window is open: create paints nothing
    if ((PW.readyAt and os.clock() - PW.readyAt >= PW_DELAY) or (M.opens or 0) > 0) and not M.closing and not REOPEN then pcall(SW.tick) end
    return false
  end)
end

-- input focus: UI-only so drags do not reach the game camera (also re-applied after the add-to-fleet popup closes)
local function applyInput()
  local p, wbp, lib = S.p, S.root, StaticFindObject(LIB)
  if not (ok(p) and ok(wbp) and ok(lib)) then return end
  local okIn = try("input UIOnlyEx4", function() lib:SetInputMode_UIOnlyEx(p, wbp, 0, false) end)
    or try("input UIOnlyEx2", function() lib:SetInputMode_UIOnlyEx(p, wbp) end)
    or try("input GameAndUIEx5", function() lib:SetInputMode_GameAndUIEx(p, wbp, 0, false, false) end)
    or try("input GameAndUIEx4", function() lib:SetInputMode_GameAndUIEx(p, wbp, 0, false) end)
  L("input mode ok=" .. tostring(okIn))
  try("mouse on", function() p.bShowMouseCursor = true end)
  try("focusable", function() wbp.bIsFocusable = true end)
  try("user focus", function() wbp:SetUserFocus(p) end)
  try("look ignore", function() p:SetIgnoreLookInput(true) end)
  try("move ignore", function() p:SetIgnoreMoveInput(true) end)
end

-- collapse our window while the game's add-to-fleet popup is up, restore when gone
local POPUP_CLASSES = { "WBP_TagSelectPopup_C", "WBP_RenamePopup_C" }
local function popupUp()  -- re-resolved every call, no handle kept across ticks
  local n, parts = 0, {}
  for _, cls in ipairs(POPUP_CLASSES) do
    pcall(function() for _, o in ipairs(FindAllOf(cls) or {}) do
      if ok(o) then
        local sp, vp = pcall(function() return o:IsInViewport() end)
        local sv, v = pcall(function() return o:GetVisibility() end)
        local si, iv = pcall(function() return o:IsVisible() end)
        local sn, nm = pcall(function() return o:GetFullName() end)
        local vn = sv and tonumber(v)
        parts[#parts + 1] = (sn and tostring(nm):sub(-40) or "?") .. " vis=" .. (sv and tostring(v) or "err") .. ",vp=" .. (sp and tostring(vp) or "err") .. ",isvis=" .. (si and tostring(iv) or "err") .. ";"
        if sp and vp == true and (not sv or vn == nil or vn == 0 or vn == 4) and (not si or iv ~= false) then n = n + 1 end
      end
    end end)
  end
  return n > 0, table.concat(parts)
end
function M.popupActive() return S.popupG ~= nil and S.popupG == S.gen end
local function reopenNow(tag)
  REOPEN = false
  L("STEP popup reopen " .. tag)
  if M.isOpen() then return end
  if S.root or S.p or S.frame then M.close() end   -- FLEET.onClose saves SESSION, clears state
  local sched = pcall(ExecuteWithDelay, 250, function() pcall(ExecuteInGameThread, function()
    guard("reopen", M.open)(); L("STEP popup reopened isOpen=" .. tostring(M.isOpen())) end) end)
  if not sched then guard("reopen", M.open)() end
end
local function popupFlow(openFn, doneFn)   -- openFn() -> ok, why ; doneFn optional (game thread, after restore)
  if not ok(S.root) then return false, "no window" end
  if M.popupActive() then return false, "popup already open" end
  local g = S.gen
  -- was the game's own Y fleet window already open before the popup? (then finish leaves it alone)
  local wasOpen = MSC ~= nil and type(MSC.fleets_window_open) == "function" and MSC.fleets_window_open() == true
  L("STEP popup wasOpen=" .. tostring(wasOpen))
  if FLEET and FLEET.saveSession then guard("saveSession", FLEET.saveSession)() end
  S.popupG = g
  REOPEN = true
  setVis(S.root, 1)   -- Collapsed; VIS cache stays coherent
  pcall(SW.hideAll)
  L("STEP popup hide")
  local okf, why = openFn()
  L("STEP popup opened okf=" .. tostring(okf) .. " why=" .. tostring(why) .. " pre=" .. tostring(select(2, popupUp())))
  local done, seen, t0 = false, false, os.clock()
  local grace = 0
  local gone = 0
  local lastDet, same = nil, 0   -- stuck diagnostic: consecutive polls with unchanged det while up
  local okm, mf   -- mscore_fleets (set below), cleared in finish
  local function finish(tag)   -- game thread
    L("STEP popup finish tag=" .. tag .. " isOpen=" .. tostring(M.isOpen()) .. " REOPEN=" .. tostring(REOPEN))
    done = true
    if okm and type(mf) == "table" then mf.on_fleet_cmd = nil end
    if wasOpen ~= true and MSC ~= nil and type(MSC.close_fleets_window) == "function" then
      local okc, why = MSC.close_fleets_window()
      L("STEP popup close game fleet window ok=" .. tostring(okc) .. " why=" .. tostring(why))
    end
    if S.popupG == g then S.popupG = nil end
    if g ~= S.gen then L("STEP popup end: window closed by user " .. tag); return end   -- M.close ran, it cleared REOPEN
    if M.isOpen() then
      REOPEN = false
      setVis(S.root, 0); pcall(SW.showAll); applyInput()
      L("STEP popup restore " .. tag)
      if doneFn then pcall(doneFn) end
    elseif REOPEN then reopenNow(tag) end   -- game closed our window while its popup was up
  end
  if not okf then finish("open failed"); return okf, why end
  -- the game sends FleetTagInput the moment a fleet is picked: restore at once (the poll below is the backup for a close without a pick)
  okm, mf = pcall(require, "mscore_fleets")
  if okm and type(mf) == "table" and type(mf.capture) == "function" then
    pcall(mf.capture, true)
    mf.on_fleet_cmd = function(tid)
      if tid == 0 then   -- create-fleet command: the game popup flow goes on, never a pick
        grace = os.clock() + 3.0
        L("STEP popup create-fleet cmd: keep window hidden")
        return
      end
      grace = os.clock() + 1.0
      pcall(ExecuteWithDelay, 400, function() pcall(ExecuteInGameThread, function()
        if done then return end
        if select(1, popupUp()) then L("STEP popup cmd but popup still up: wait"); return end
        finish("picked")
      end) end)
    end
  end
  M.loopGT(500, function()
    if done then return true end
    if done then return end
    local up, det = popupUp(); if up and not seen then L("STEP popup first seen det=" .. tostring(det)) end; if up then seen = true end
    if up then gone = 0 end
    local el = os.clock() - t0
    if DBG then L("STEP popup poll up=" .. tostring(up) .. " seen=" .. tostring(seen) .. " det=" .. tostring(det)) end
    if seen and up then
      if det == lastDet then same = same + 1 else lastDet, same = det, 1 end
      if same == 3 then L("STEP popup stuck det=" .. tostring(det)) end
    else lastDet, same = nil, 0 end
    if g ~= S.gen then done = true; S.popupG = nil
    elseif seen and not up then
      gone = gone + 1
      if gone >= 2 and os.clock() > grace then finish("closed") end
    elseif not seen and el > 1.5 then finish("never seen")   -- popup closed before the first poll saw it (fast pick): restore at once
    elseif el > 300 then finish("timeout") end
    return false
  end)
  return okf, why
end

-- ===== api for fleet_ui =====
local api = { popupFlow = popupFlow, w = w, setVis = setVis, setText = setText, try = try, ok = ok, rd = rd, L = L, guard = guard, deepFind = deepFind,
  holdInfo = function() return HOLD.by, HOLD.n end,
  dynList = dynList, dynState = function(key) return S.dyn and S.dyn[key] or nil end, groupList = groupList, modalSelect = modalSelect, modalOff = modalOff, sectorSelect = sectorSelect, prepassCount = function() local n = npre; npre = 0; return n end, reading = reading, holdReads = holdReads,
  setTab = M.setTab, onClick = onClick, setPainting = setPainting, paintScope = paintScope, nat = nat, dbg = function() return DBG end, armHooks = armHooks, src = SRC, data = SRC,
  holoHost = holoHost, holoRelease = holoRelease,
  shipHolo = shipHolo, holoWarm = holoWarm,
  itemIcon = function(key, opts) return viaTex("item_icon", key, opts or { ttl = 1e9 }) end,
  itemList = function()   -- array of {key=, name=} | nil, why
    if not (MSC and type(MSC.item_list) == "function") then return nil, "off" end
    local s, l, why = pcall(MSC.item_list)
    if s and type(l) == "table" then return l end
    return nil, s and why or "error"
  end,
  itemIconOn = itemIconOn,
  subReg = SW.register, subOpen = SW.open, subClose = SW.close, subAvail = SW.avail, subPending = SW.pending, subWant = SW.want, mainOpen = function() return M.isOpen() end, loopGT = M.loopGT, subFind = SW.find, subShown = SW.isShown, subIds = SW.ids, subScale = SW.scale }
UI.init(api)   -- this file's own ui_core copy (sector list rows use UI.cell): without it api is nil and the selector click errors
local okF, F = pcall(dofile, SRC .. "fleet_ui.lua")
if okF and type(F) == "table" then
  FLEET = F
  guard("init", FLEET.init)(api)
else
  L("ERR load fleet_ui: " .. tostring(F))
end

-- ===== window =====
function M.isOpen()
  if not ok(S.frame) then return false end
  if S.persist and not S.shown then return false end   -- hidden (collapsed) instance is alive but not open
  local s, v = pcall(function() return S.frame:IsInViewport() end)
  return s and v == true
end

-- full teardown (old behaviour): RemoveFromParent + state reset. Also the fallback of every persist error and the world-change drop.
local function dropSubs()   -- instances removed on a later tick, outside any click stack
  pcall(function()
    local subs = SW.drop()
    SBTN, SOURS, SOWN = {}, {}, {}
    if #subs == 0 then return end
    local function rm() for _, o in ipairs(subs) do if ok(o) then try("sub RemoveFromParent", function() o:RemoveFromParent() end) end end end
    if not pcall(ExecuteWithDelay, 50, function() pcall(ExecuteInGameThread, rm) end) then rm() end
  end)
end
local function destroy()
  REOPEN = false
  S.gen = S.gen + 1   -- stops the refresh loop
  S.popupG = nil
  dropSubs()
  BTN = {}
  OURS = {}
  noAddr = false; npre = 0
  S.mgen = (S.mgen or 0) + 1
  S.modal, S.smodal, S.dyn, S.map, S.miss = nil, nil, nil, nil, {}
  dynWarn = {}
  PACE = nil
  S.persist, S.shown = false, false
  if PB.state ~= "off" then PB.state = "wait" end
  if FLEET then guard("onClose", FLEET.onClose)() end
  if not (S.root or S.p or S.frame) then return end
  if M.closing and os.clock() - (M.closing_at or 0) < 3 then return end
  M.closes = (M.closes or 0) + 1
  M.closing, M.closing_at = true, os.clock()
  local root, p, ep, n = S.root, S.p, M.opens or 0, M.closes
  S.root, S.p, S.w, S.frame = nil, nil, nil, nil
  -- RemoveFromParent + input restore run on a later tick, outside the caller (click / key) stack
  local function teardown()
    if ok(root) then try("RemoveFromParent", function() root:RemoveFromParent() end) end
    if ok(p) and ep == (M.opens or 0) then   -- only if no window was opened since this close
      try("look unignore", function() p:SetIgnoreLookInput(false) end)
      try("move unignore", function() p:SetIgnoreMoveInput(false) end)
      try("mouse off", function() p.bShowMouseCursor = false end)
      try("input GameOnly", function() StaticFindObject(LIB):SetInputMode_GameOnly(p, false) end)
    end
    M.closing = false
    L("closed n=" .. tostring(n))
  end
  if not pcall(ExecuteWithDelay, 50, function() pcall(ExecuteInGameThread, teardown) end) then teardown() end
end
PB.drop = destroy

local function persistFail(where, err)
  if not PERSIST_OFF then L("window persist OFF (" .. where .. "): " .. tostring(err) .. " -> destroy-on-close from now on") end
  PERSIST_OFF = true
end

-- persisted instance still usable: widget + controller valid and the controller is still the local one (a world change leaves a stale object)
local function persistAlive()
  if not (ok(S.root) and ok(S.p)) then return false end
  local lp = localPC()
  if ok(lp) then
    local a, b
    pcall(function() a, b = lp:GetAddress(), S.p:GetAddress() end)
    if a and b and a ~= b then return false end
  end
  return true
end

-- persist close: collapse only. No walk, no state reset; refresh loop / modal loops stop through the generation counters.
local function hide()
  REOPEN = false
  pcall(SW.closeAll)
  S.gen = S.gen + 1
  S.popupG = nil
  S.mgen = (S.mgen or 0) + 1
  S.modal, S.smodal = nil, nil
  setVis(w("Pnl_Modal"), 1); setVis(w("Pnl_Sector"), 1)
  if FLEET and FLEET.onHide then guard("onHide", FLEET.onHide)() end
  S.shown = false
  setVis(S.root, 1)   -- Collapsed: no input, no paint, no tick
  M.closes = (M.closes or 0) + 1
  M.closing, M.closing_at = true, os.clock()
  local p, ep, n = S.p, M.opens or 0, M.closes
  local function teardown()   -- input restore, same as destroy()
    if ok(p) and ep == (M.opens or 0) then
      try("look unignore", function() p:SetIgnoreLookInput(false) end)
      try("move unignore", function() p:SetIgnoreMoveInput(false) end)
      try("mouse off", function() p.bShowMouseCursor = false end)
      try("input GameOnly", function() StaticFindObject(LIB):SetInputMode_GameOnly(p, false) end)
    end
    M.closing = false
    L("hidden n=" .. tostring(n))
  end
  if not pcall(ExecuteWithDelay, 50, function() pcall(ExecuteInGameThread, teardown) end) then teardown() end
end

function M.close()
  if S.persist and ok(S.root) and PERSIST_ON() then
    local s, e = pcall(hide)
    if s then return end
    persistFail("hide", e)
  end
  destroy()
end
function M.escape()   -- ESC: topmost sub-window first, else the main window
  if SW.count() > 0 then SW.closeTop() else M.close() end
end

local function startLoop()
  local g = S.gen
  M.loopGT(250, function()
    if g ~= S.gen then return true end
    if g == S.gen and ok(S.root) and FLEET then step("loop tick start"); guard("tick", FLEET.tick)(); step("loop tick end") end
    return false
  end)
end

-- build the instance + bind everything. hidden = prebuild: Collapsed at once, no input mode, no tab paint, no loop.
local function build(hidden)
  BTN = {}; OURS = {}; noAddr = false; npre = 0
  if not loadClass() then return false end
  local p = localPC()
  if not ok(p) then try("FindFirstOf DMSPlayerController", function() p = FindFirstOf("DMSPlayerController") end) end
  if not ok(p) then L("open: no DMSPlayerController") return false end
  local lib = StaticFindObject(LIB)
  if not ok(lib) then L("open: lib invalid"); return false end
  local wbp
  try("CreateWidget", function() wbp = lib:Create(p, S.cls, p) end)
  if not ok(wbp) then L("open: CreateWidget fail"); S.cls = nil; return false end
  S.root, S.w, S.p, S.frame = wbp, wbp, p, wbp
  S.map, S.miss, S.modal, S.smodal, S.dyn, S.zPop = nil, {}, nil, nil, nil, nil
  try("AddToViewport", function() wbp:AddToViewport(Z) end)
  if hidden then setVis(wbp, 1) end
  buildMap()
  for _, n in ipairs({ "PageSwitcher", "Btn_FlClose", "Btn_TabFleet", "Btn_TabRole", "Btn_TabEscort", "Pnl_PageFleet", "Pnl_PageRole", "Pnl_PageEscort" }) do
    if not w(n) then L("FAIL widget missing " .. n) end
  end

  -- clicks: close, tabs, modal
  setVis(w("Pnl_Modal"), 1)
  setVis(w("Pnl_Sector"), 1)
  onClick(w("Btn_FlClose"), M.close)
  for i, n in ipairs(TABS) do onClick(w(n), function() M.setTab(i) end) end
  onClick(w("Btn_ModalOutside"), modalClose)
  onClick(w("Btn_ModalClose"), modalClose)
  for i = 1, MN do onClick(w("Opt_Modal_" .. i), function() modalPick(i) end) end
  onClick(w("Btn_SecOutside"), sectorClose)
  onClick(w("Btn_SecClose"), sectorClose)
  for i = 1, SN do onClick(w("Opt_Sec_" .. i), function() sectorPick(i) end) end
  if FLEET then guard("bind", FLEET.bind)() end
  if FLEET and FLEET.restore then guard("restore", FLEET.restore)() end
  return true
end

-- show the persisted instance: visibility + input + incremental repaint (rows with an unchanged signature are not touched)
local function showPersisted(t0)
  PACE = nil   -- a prebuild that was still painting finishes here, in full
  S.gen = S.gen + 1
  local sv, vp = pcall(function() return S.frame:IsInViewport() end)
  if not (sv and vp == true) or S.zPop then   -- the game removed it from the viewport, or a popup left it lifted: back to Z
    S.zPop = nil
    try("AddToViewport", function() S.frame:RemoveFromParent(); S.frame:AddToViewport(Z) end)
  end
  setVis(S.root, 0)
  S.shown = true
  applyInput()
  if FLEET and FLEET.onShow then guard("onShow", FLEET.onShow)() end
  M.setTab((FLEET and FLEET.startTab and FLEET.startTab()) or 1)
  startLoop()
  M.opens = (M.opens or 0) + 1
  PB.state = "done"
  L("open n=" .. M.opens .. " isOpen=" .. tostring(M.isOpen()) .. " (persist)")
  step(string.format("window show ms=%d", math.floor((os.clock() - t0) * 1000 + 0.5)))
end

function M.open()
  if M.isOpen() then return end
  if FLEET and FLEET.calmReset then pcall(FLEET.calmReset) end   -- crash guard: every open waits for a calm ship list again (fleet_ui repaintFleet)
  local t0 = os.clock()
  if S.persist then
    if PERSIST_ON() and persistAlive() then
      local s, e = pcall(showPersisted, t0)
      if s then return end
      persistFail("show", e)
    end
    destroy()   -- stale (world change) or failed: rebuild below
  end
  if not build(false) then return end
  S.persist, S.shown = PERSIST_ON(), true
  if S.persist then PB.state = "done" end
  applyInput()

  M.setTab((FLEET and FLEET.startTab and FLEET.startTab()) or 1)
  startLoop()
  M.opens = (M.opens or 0) + 1
  L("open n=" .. M.opens .. " isOpen=" .. tostring(M.isOpen()))
  step(string.format("window show ms=%d", math.floor((os.clock() - t0) * 1000 + 0.5)))
end

function M.toggle()
  if M.isOpen() then M.close() else M.open() end
end

-- every ship has its hologram prewarmed (or gave up): the hidden paint then hits MSCore's cache only
local function pwSettled()
  if not ok(PW.host) then return false end
  for _, id in ipairs(PW.ids) do
    if not PW.warm[id] and (PW.fail[id] or 0) < PW_FAILS and (PW.pend[id] or 0) < PW_PENDS then return false end
  end
  return true
end
-- hidden prebuild of the real window, one small step per prewarm-loop tick (700 ms): build, then 2 rows per tick. The user never sees it.
prebuildTick = function()
  if not PERSIST_ON() or PB.state == "off" then return end
  if M.isOpen() or M.closing or REOPEN then return end
  if S.persist and not persistAlive() then
    L("window persist: instance gone (world change), dropped")
    destroy()
    return
  end
  if PB.state == "wait" then
    if S.root or not PW.readyAt or os.clock() - PW.readyAt < PW_DELAY or PW.paused or not pwSettled() then return end
    local t0 = os.clock()
    local okb, built = pcall(build, true)
    if not (okb and built) then
      PB.errs = PB.errs + 1
      destroy()
      if PB.errs >= 2 then PB.state = "off"; persistFail("prebuild", okb and "build failed" or built) end
      return
    end
    S.persist, S.shown = true, false
    PB.state, PB.tabbed, PB.ticks = "paint", false, 0
    step(string.format("window persist build ms=%d", math.floor((os.clock() - t0) * 1000 + 0.5)))
    return
  end
  if PB.state == "paint" then
    PB.ticks = PB.ticks + 1
    PACE = 2
    local s, e = pcall(function()
      if not PB.tabbed then PB.tabbed = true; M.setTab((FLEET and FLEET.startTab and FLEET.startTab()) or 1)
      elseif FLEET and FLEET.repaint then FLEET.repaint() end
    end)
    PACE = nil
    if not s then error(e, 0) end
    local d = S.dyn and S.dyn.fleet
    if not (d and d.partial) then PB.state = "done"; step("window persist painted ticks=" .. PB.ticks) end
  end
end

pcall(startPrewarm)

return M
