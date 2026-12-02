local P = {}
function P.match(all, q)
  q = tostring(q or ""):lower()
  if q == "" then return all end
  local out = {}
  for _, o in ipairs(all) do
    if o.pin == true or (tostring(o.text or o.id) .. " " .. tostring(o.sub or "")):lower():find(q, 1, true) then out[#out + 1] = o end
  end
  return out
end
-- escort target rows ({k="item", item={name=..}}): keep names containing q (plain, case-insensitive); empty q = all
function P.filterItems(rows, q)
  q = tostring(q or ""):lower()
  if q == "" then return rows end
  local out = {}
  for _, r in ipairs(rows) do if tostring(r.item.name):lower():find(q, 1, true) then out[#out + 1] = r end end
  return out
end
function P.rowsPerPage(h, pitch, lo, hi)
  if type(h) ~= "number" or h < 100 then return 14 end
  return math.max(lo, math.min(hi, math.floor(h / pitch)))
end
-- a page never ENDS on a group header (k=="hdr") unless it is the last row; page may start mid-group
function P.pages(rows, n)
  local total, out, i = #rows, {}, 1
  if total == 0 then return { { a = 1, b = 0 } } end
  while i <= total do
    local b = math.min(i + n - 1, total)
    if b < total and b > i and rows[b].k == "hdr" then b = b - 1 end
    out[#out + 1] = { a = i, b = b }
    i = b + 1
  end
  return out
end
function P.clamp(p, np) p = tonumber(p) or 1; if p > np then p = np end; if p < 1 then p = 1 end; return p end
-- ship counts (headers not counted): lo, hi, total, onpage
function P.shipRange(rows, pg)
  local before, onpage, total = 0, 0, 0
  for i, r in ipairs(rows) do
    if r.k ~= "hdr" then
      total = total + 1
      if i < pg.a then before = before + 1 elseif i <= pg.b then onpage = onpage + 1 end
    end
  end
  return before + 1, before + onpage, total, onpage
end
function P.info(lo, hi, total, onpage)
  if total == 0 then return "" end
  if onpage == 0 then return string.format("Ships - of %d", total) end
  return string.format("Ships %d-%d of %d", lo, hi, total)
end
function P.ell(t, n) t = tostring(t or ""); if #t > n then return t:sub(1, math.max(n - 3, 1)) .. "..." end; return t end
-- COLUMN TABLES (one shared structure; tests/test_fleet_columns.py compares the px with the pak lists in add_fleet_window.py / add_role_pages.py).
-- Every list cell is a clipped slot in the pak (ClipToBounds), so nothing draws outside its column; the char limits below keep the TEXT inside the column too:
--   limit = floor((col_px - icon) / (AVG_CHAR_PX x S)) with col_px in REAL px = virtual col px x S (the content is laid out in winW/S virtual px), i.e. floor(virtual_px / AVG).
-- frac/pad: share of the window inner width the list lives in + fixed paddings (box + row + root margins). px = fixed column, fill = weight (+ min px), opt = hidden (collapsed by Lua) when the row does not fit, lower opt first.
-- BASELINE = 1920x1080 (user 2026-11-30): the configured resolution only SHRINKS below it; bigger / ultrawide / missing = exactly 1920x1080.
P.WIN_PAD, P.AVG_CHAR_PX, P.MIN_CHARS = 12, 8, 3   -- Bdr_CentreBody padding 6+6; AVG_CHAR_PX = conservative average glyph width of font 13/14
P.LISTS = {
  esc = { frac = 0.6, pad = 34, cols = {   -- WBP_FleetEscortRow in Row_GpRight (0.6 of the group pages) and the Miners/Escort free lists
    { k = "holo", px = 40 }, { k = "name", fill = 1.1, min = 40 }, { k = "role", px = 76 }, { k = "doing", fill = 1.7, min = 60, icon = 24 },
    { k = "hull", px = 140, opt = 2 }, { k = "dist", px = 60, opt = 1 }, { k = "log", px = 46 }, { k = "act", px = 90 }, { k = "cog", px = 30 } } },
  miner = { frac = 0.68, pad = 24, cols = {   -- WBP_FleetMinerRow in Row_MnBody right column (0.68)
    { k = "holo", px = 44 }, { k = "name", fill = 1.0, min = 60 }, { k = "ore", px = 72 }, { k = "doing", fill = 1.2, min = 60, icon = 24 }, { k = "cargo", px = 80, opt = 3 },
    { k = "fuel", px = 80, opt = 2 }, { k = "hull", px = 84, opt = 4 }, { k = "dist", px = 56, opt = 1 }, { k = "log", px = 48 }, { k = "restart", px = 80 }, { k = "docks", px = 56 }, { k = "act", px = 80 }, { k = "cog", px = 30 } } },
  dock = { frac = 0.46, pad = 20, cols = {   -- Row_RlMDock_i in the Docks tab list (General page left column)
    { k = "chips", px = 84 }, { k = "ore", px = 70, opt = 2 }, { k = "name", fill = 1.0, min = 40 }, { k = "kind", px = 136, opt = 1 }, { k = "del", px = 42 }, { k = "edit", px = 56 } } },
  sec = { frac = 0.4, pad = 58, cols = {   -- Sectors list (Bx_GpSectors) in Row_GpLeft of the Attackers tab (0.4 of the group pages, same left column as the Attack settings)
    { k = "name", fill = 1.0, min = 60 }, { k = "count", px = 60 }, { k = "level", px = 90 }, { k = "age", px = 60, opt = 1 }, { k = "scan", px = 52 } } },
  secsel = { fixed = 600, pad = 24, cols = {   -- generic Sector selector modal (Sz_SecW 600, WBP rows Opt_Sec_i); st min 60 (not 80) so the 150 % mins still fit the 600 modal; UMG ellipsis guards the ore icons in front of it
    { k = "name", fill = 1.0, min = 60 }, { k = "id", px = 60 }, { k = "dist", px = 80 }, { k = "risk", px = 95 }, { k = "st", fill = 1.0, min = 60 } } },
}
function P.colPx(list, w, S)   -- -> px by column key (virtual px), hidden set, inner width
  S = S or P.pct() / 100
  local L = P.LISTS[list]
  local inner = L.fixed and (math.floor(L.fixed / S) - L.pad) or math.floor((P.layout(w, nil, S).virtW - P.WIN_PAD) * L.frac) - L.pad   -- fixed modal: real px / S so bigger text = fewer chars (1.0 = 576)
  local hidden, px = {}, {}
  while true do
    local fixed, sw = 0, 0
    for _, c in ipairs(L.cols) do
      if not hidden[c.k] then if c.px then fixed = fixed + c.px else sw = sw + c.fill end end
    end
    local free, sum = math.max(inner - fixed, 0), fixed
    for _, c in ipairs(L.cols) do
      if hidden[c.k] then px[c.k] = 0 elseif c.px then px[c.k] = c.px else px[c.k] = math.max(c.min, math.floor(free * c.fill / sw)); sum = sum + px[c.k] end
    end
    local worst
    for _, c in ipairs(L.cols) do if c.opt and not hidden[c.k] and (not worst or c.opt < worst.opt) then worst = c end end
    if sum > inner and worst then hidden[worst.k] = true else return px, hidden, inner end
  end
end
function P.colChars(list, w, S)   -- -> chars by column key (0 = hidden); never below MIN_CHARS for a shown column
  local px, hidden, inner = P.colPx(list, w, S)
  local ch = {}
  for _, c in ipairs(P.LISTS[list].cols) do
    ch[c.k] = hidden[c.k] and 0 or math.max(P.MIN_CHARS, math.floor((px[c.k] - (c.icon or 0)) / P.AVG_CHAR_PX))
  end
  return ch, hidden, px, inner
end
-- header cells of the optional columns (OPT_HEAD in ue/MiningUnitUI/scripts/add_role_pages.py, var=True): list key -> header SizeBox name
P.HEADS = {
  miner = { cargo = "Sz_MnHCargo", fuel = "Sz_MnHFuel", hull = "Sz_MnHHull", dist = "Sz_MnHDist" },
  minerFree = { hull = "Sz_MnFreeHHull", dist = "Sz_MnFreeHDist" },
  groupAsg = { hull = "Sz_GpAsgHHull", dist = "Sz_GpAsgHDist" },
  groupFree = { hull = "Sz_GpFreeHHull", dist = "Sz_GpFreeHDist" },
  sec = { age = "Sz_AtkSecHdAge" },
  escAsg = { hull = "Sz_FlAsgHHull", dist = "Sz_FlAsgHDist" },
  escFree = { hull = "Sz_FlFreeHHull", dist = "Sz_FlFreeHDist" },
}
-- collapse each header cell of map like its row cell: hidden[k] -> api.setVis 1 (Collapsed), else 0 (Visible)
function P.applyHidden(setVis, find, hidden, map)
  for k, name in pairs(map) do pcall(setVis, find(name), hidden[k] and 1 or 0) end
end
-- window: min(DESIGN, 0.9 x min(1920x1080, configured)) per axis
P.BASE_W, P.BASE_H, P.DESIGN_W, P.DESIGN_H, P.MAX_FRAC = 1920, 1080, 1400, 750, 0.9
function P.effW(w)
  w = tonumber(w)
  if not w or w <= 0 then return P.BASE_W end
  return math.min(P.BASE_W, w)
end
function P.effH(h)
  h = tonumber(h)
  if not h or h <= 0 then return P.BASE_H end
  return math.min(P.BASE_H, h)
end
function P.winWidth(w) return math.floor(math.min(P.DESIGN_W, P.MAX_FRAC * P.effW(w))) end
function P.winHeight(h) return math.floor(math.min(P.DESIGN_H, P.MAX_FRAC * P.effH(h))) end
-- ONE layout for text scale S (placeholders): real window (Box_WinW) grows with S so the virtual box (Sz_WinVirt = real / S) never drops below MINV_W x MINV_H, capped at 95 % of the screen
P.MINV_W, P.MINV_H = 1000, 560
function P.layout(w, h, S)
  S = S or P.pct() / 100
  local realW = math.floor(math.max(P.winWidth(w), math.min(P.MINV_W * S, 0.95 * P.effW(w))))
  local realH = math.floor(math.max(P.winHeight(h), math.min(P.MINV_H * S, 0.95 * P.effH(h))))
  return { realW = realW, realH = realH, virtW = math.floor(realW / S), virtH = math.floor(realH / S) }
end
function P.virtSize(w, h, S) local L = P.layout(w, h, S); return L.virtW, L.virtH end
-- Text size (user 2026-11-30): pct 80..150 step 5, default 100; the pak ScaleBox Sc_TextSize scales the whole window content by S = pct/100 inside Box_WinW,
-- so the content is laid out in winWidth/S "virtual" px (fixed columns stay 430 virtual px) and the char limits come from that virtual width. S = 1 = exactly the old limits.
P.PCT_MIN, P.PCT_MAX, P.PCT_STEP, P.PCT_DEF, P.PREF_KEY = 80, 150, 5, 100, "text_size_pct"
function P.clampPct(v)   -- garbage / missing -> 100; else rounded to the step and clamped
  v = tonumber(v)
  if not v or v ~= v or v == math.huge or v == -math.huge then return P.PCT_DEF end
  v = math.floor(v / P.PCT_STEP + 0.5) * P.PCT_STEP
  return math.max(P.PCT_MIN, math.min(P.PCT_MAX, v))
end
function P.stepPct(v, dir) return P.clampPct(P.clampPct(v) + (dir < 0 and -P.PCT_STEP or P.PCT_STEP)) end
function P.parsePref(txt) return P.clampPct(tostring(txt or ""):match("\n?%s*" .. P.PREF_KEY .. "%s*=%s*([^\r\n]*)")) end   -- prefs file text -> pct
function P.fmtPref(pct) return P.PREF_KEY .. "=" .. P.clampPct(pct) .. "\n" end
local pct = P.PCT_DEF
function P.pct() return pct end
function P.setPct(v) pct = P.clampPct(v); P.invalidate() end
function P.rowChars(w, h, S)   -- escort/group row limits (h accepted for API compatibility); S = text scale (nil = current pref)
  local ch = P.colChars("esc", w, S)
  return { name = ch.name, doing = ch.doing, role = math.max(P.MIN_CHARS, math.floor((76 - 10) / P.AVG_CHAR_PX)), dist = ch.dist, hidden = select(2, P.colChars("esc", w, S)) }
end
P.FALLBACK = P.rowChars(nil, nil)   -- = 1920x1080 limits
function P.parseRes(txt)   -- ResolutionSizeX/Y lines of GameUserSettings.ini text
  local x, y = tostring(txt or ""):match("\nResolutionSizeX=(%d+)"), tostring(txt or ""):match("\nResolutionSizeY=(%d+)")
  return tonumber(x), tonumber(y)
end
local cache, at
local curW, curH
function P.invalidate() cache = nil end
function P.curWinWidth() P.rowLimits(); return P.winWidth(curW) end   -- px for Box_WinW from the cached configured resolution
function P.curWinSize() P.rowLimits(); local L = P.layout(curW, curH); return L.realW, L.realH, L.virtW, L.virtH end   -- real (Box_WinW) + virtual (Sz_WinVirt) px
function P.rowLimits()   -- re-read at most every 5 s (picks up a changed setting on the next window open)
  local clock = os.clock()
  if cache and at and clock - at < 5 then return cache end
  local w, h
  pcall(function()
    local base = os.getenv("LOCALAPPDATA")
    local fh = base and io.open(base .. "\\MainSequence\\Saved\\Config\\Windows\\GameUserSettings.ini", "r")
    if fh then w, h = P.parseRes("\n" .. (fh:read("*a") or "")); fh:close() end
  end)
  curW, curH = w, h
  cache, at = P.rowChars(w, h), clock
  return cache
end
return P
