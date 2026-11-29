-- Plain tables only (ids/keys/numbers): never store widget handles, they die with the window.
local SE = {}
local function copy(t) local o = {}; for k, v in pairs(t or {}) do o[k] = v end; return o end
-- S live state, X = SESSION. false (X untouched) before the first tab is shown
function SE.snapshot(S, X)
  if not S.page then return false end
  X.has = true
  X.page, X.rlRole, X.cur, X.fpage, X.haulOff, X.escSel = S.page, S.rlRole, S.cur, S.fpage, S.haulOff, S.escSel
  X.sel = {}
  for id, v in pairs(S.sel) do if v then X.sel[id] = true end end
  X.fold = copy(S.fold)
  local ff = S.fleetFilter
  X.filter = ff and { kind = ff.kind, id = ff.id } or nil
  return true
end
-- S = fresh state of the new window
function SE.restore(S, X)
  if not X.has then return false end
  S.sel, S.fold, S.cur = copy(X.sel), copy(X.fold), X.cur
  S.fleetFilter = X.filter and { kind = X.filter.kind, id = X.filter.id } or nil
  S.rlRole, S.fpage, S.haulOff, S.escSel = X.rlRole or S.rlRole, X.fpage or 1, X.haulOff or 0, X.escSel
  S.filterGen = (S.filterGen or 0) + 1
  S.sig = nil
  return true
end
return SE
