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
return P
