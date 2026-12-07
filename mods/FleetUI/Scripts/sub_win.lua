-- Sub-window loader: extra WBP classes with their own widget map. Pure logic, every game call goes through E (fleet_win injects, tests fake).
-- Created ONLY by SW.tick, called from the prewarm loop (game thread), never from a click stack. Close = Collapse. RemoveFromParent only via SW.drop() (caller, later tick).
-- SW.want(id): a cog press asked for this window before it existed; on create its spec.onReady runs once.
-- 2 failures = window OFF = caller keeps the old in-window UI. E: ok try L setVis addr now lib pc cls(spec) walk(win)->nodes,hit wIn(win,name) killed(id) Z
return function(E)
  local SW, REG, ORDER, STACK, RESUME, SCALE = {}, {}, {}, {}, nil, nil
  local OWNER = setmetatable({}, { __mode = "k" })   -- widget -> window id
  local RETRY, MAXFAIL = 5, 2
  local WANT = {}   -- id -> true: a cog asked for this window before it was built
  local function fail(win, why)
    win.fails = win.fails + 1
    win.at = E.now()
    E.L(string.format("subwin %s failed (%d/%d): %s", win.id, win.fails, MAXFAIL, tostring(why)))
    if win.fails >= MAXFAIL then win.off = true; WANT[win.id] = nil; E.L("subwin " .. win.id .. " OFF (" .. tostring(why) .. "): old in-window UI stays") end
  end
  local function applyScale(win)
    local sc = SCALE and win.spec.scale and E.wIn(win, win.spec.scale)
    if sc and win.sc ~= SCALE and E.ok(sc) and pcall(function() sc:SetUserSpecifiedScale(SCALE) end) then win.sc = SCALE end
  end
  function SW.register(id, spec)   -- spec = { pkg, name, must = {widget names}, scale = "Sc_TextSize", bind = fn(find, win), onShow = fn(win), onHide = fn(win) }
    if REG[id] then return end
    local win = { id = id, spec = spec, fails = 0, at = -1e9, shown = false, built = false, off = false, miss = {} }
    win.finder = function(n) return E.wIn(win, n) end
    REG[id] = win; ORDER[#ORDER + 1] = id
    if E.killed(id) then win.off = true; E.L("subwin " .. id .. " OFF (kill switch file)") end
  end
  local function create(win)
    local spec = win.spec
    local cls = E.cls(spec)
    if not E.ok(cls) then return fail(win, "class not found " .. spec.pkg) end
    local p, lib = E.pc(), E.lib()
    if not (E.ok(p) and E.ok(lib)) then return end   -- world not ready: not a failure
    local t0, inst = os.clock(), nil
    E.try("subwin create " .. win.id, function() inst = lib:Create(p, cls, p) end)
    if not E.ok(inst) then return fail(win, "CreateWidget failed") end
    E.try("subwin add", function() inst:AddToViewport(E.Z) end)
    E.try("subwin hide", function() inst:SetVisibility(1) end)
    win.w, win.p, win.map, win.miss = inst, p, nil, {}
    local nodes, hit = E.walk(win)
    local why
    if not nodes or nodes < 1 then why = "walk 0 nodes" elseif hit then why = "CAP HIT" end
    if not why then for _, n in ipairs(spec.must or {}) do if not E.wIn(win, n) then why = "widget missing " .. n; break end end end
    if not why then
      for _, o in pairs(win.map) do OWNER[o] = win.id end
      local okb, e = pcall(spec.bind or function() end, win.finder, win)
      if not okb then why = "bind error " .. tostring(e) end
    end
    if why then
      win.w, win.p, win.map, win.built = nil, nil, nil, false
      E.try("subwin drop", function() inst:RemoveFromParent() end)
      return fail(win, why)
    end
    win.built = true
    E.L(string.format("subwin %s created nodes=%d ms=%d", win.id, nodes, math.floor((os.clock() - t0) * 1000 + 0.5)))
    applyScale(win)
    if WANT[win.id] then WANT[win.id] = nil; if win.spec.onReady then pcall(win.spec.onReady, win) end end
  end
  function SW.want(id)
    local win = REG[id]
    if win and not win.built and not win.off then WANT[id] = true; win.at = -1e9 end
  end
  function SW.wanted() return next(WANT) ~= nil end
  function SW.tick()   -- one create attempt per call, never throws
    local now = E.now()
    for _, id in ipairs(ORDER) do
      local win = REG[id]
      if not win.off and not win.built and now - win.at >= RETRY then
        if E.killed(id) then win.off = true; E.L("subwin " .. id .. " OFF (kill switch file)")
        else
          win.at = now
          local s, e = pcall(create, win)
          if not s then
            if win.w then local inst = win.w; win.w, win.p, win.map, win.built = nil, nil, nil, false; E.try("subwin drop", function() inst:RemoveFromParent() end) end
            fail(win, e)
          end
          return
        end
      end
    end
  end
  function SW.avail(id)
    local win = REG[id]
    if not (win and win.built and not win.off and E.ok(win.w)) then return false end
    local lp = E.pc()
    if E.ok(lp) then local a, b = E.addr(lp), E.addr(win.p); if a and b and a ~= b then return false end end   -- world change: stale
    return true
  end
  function SW.open(id)
    local win = REG[id]
    if not SW.avail(id) then return false, "unavailable" end
    if win.shown then return true end
    local s, e = pcall(function()
      E.try("subwin viewport", function() if not win.w:IsInViewport() then win.w:AddToViewport(E.Z) end end)
      applyScale(win)
      E.setVis(win.w, 0)
      win.shown = true
      STACK[#STACK + 1] = id
      if win.spec.onShow then win.spec.onShow(win) end
    end)
    if not s then
      win.shown = false
      for i = #STACK, 1, -1 do if STACK[i] == id then table.remove(STACK, i) end end
      E.setVis(win.w, 1); fail(win, "show error " .. tostring(e)); return false, "show error"
    end
    E.L("subwin " .. id .. " shown")
    return true
  end
  function SW.close(id)   -- flush callback first (window still counts as shown), then Collapse. Never RemoveFromParent.
    local win = REG[id]
    if not (win and win.shown) or win.closing then return end
    win.closing = true
    if win.spec.onHide then pcall(win.spec.onHide, win) end
    win.shown = false
    for i = #STACK, 1, -1 do if STACK[i] == id then table.remove(STACK, i) end end
    if E.ok(win.w) then E.setVis(win.w, 1) end
    win.closing = false
    E.L("subwin " .. id .. " hidden")
  end
  function SW.closeTop()
    local id = STACK[#STACK]
    if not id then return false end
    SW.close(id)
    if STACK[#STACK] == id then table.remove(STACK) end   -- inconsistent state: never loop
    return true
  end
  function SW.closeAll() RESUME = nil; for _ = 1, 16 do if not SW.closeTop() then break end end end   -- main hides/closes: nothing resumes
  function SW.hideAll()   -- game popup up: remember the open ones, bottom to top
    local keep = {}
    for _, id in ipairs(STACK) do keep[#keep + 1] = id end
    SW.closeAll()
    RESUME = #keep > 0 and keep or nil
  end
  function SW.showAll() local r = RESUME; RESUME = nil; for _, id in ipairs(r or {}) do SW.open(id) end end
  function SW.drop()   -- main destroyed / world change: forget every instance, return them for RemoveFromParent on a later tick. Fails/off are kept.
    SW.closeAll()
    local out = {}
    STACK, RESUME, WANT = {}, nil, {}
    for _, id in ipairs(ORDER) do
      local win = REG[id]
      if win.w then out[#out + 1] = win.w end
      win.w, win.p, win.map, win.miss, win.built, win.shown, win.sc, win.at = nil, nil, nil, {}, false, false, nil, E.now()
    end
    return out
  end
  function SW.scale(p) if p == SCALE then return end; SCALE = p; for _, id in ipairs(ORDER) do if REG[id].built then pcall(applyScale, REG[id]) end end end
  function SW.pending(id) local win = REG[id]; return win ~= nil and not win.built and not win.off end   -- registered, not created yet (not killed, not failed-off)
  function SW.find(id) local win = REG[id]; return win and win.built and win.finder or nil end
  function SW.isShown(id) local win = REG[id]; return win ~= nil and win.shown == true end
  function SW.ownerOf(o) return OWNER[o] end
  function SW.count() return #STACK end
  function SW.ids() local t = {}; for i, id in ipairs(ORDER) do t[i] = id end; return t end   -- registered ids (self-test windows step)
  return SW
end
