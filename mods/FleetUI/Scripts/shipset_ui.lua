-- Cog autostart boxes (Pnl_Settings fallback / dev window) <-> FleetShips.json GLOBAL layer. The per-ship settings live in ship_win.lua.
-- X = { UI, api, SRC, SC?, hint(msg) }.
return function(X)
  local UI, api = X.UI, X.api
  local SC = X.SC or UI.SC
  local model = dofile(X.SRC .. "shipset_model.lua")(SC)
  local D = { model = model }

  -- Cog panel (Pnl_Settings) autostart boxes <-> FleetShips.json GLOBAL layer; key absent = checked. cg.mk[box] = last value painted/written (nil = repaint from file).
  local CHK = { { "Chk_SsAutoLoad", "gen.autostart_load" }, { "Chk_SsAutoRole", "gen.autostart_role" }, { "Chk_SsTags", "gen.tags_in_names" } }
  local cg = { open = false, mk = {} }
  local function cfind() local f = api.subShown and api.subShown("dev") and api.subFind("dev"); return f or UI.index("Pnl_Settings") end
  local function cogPaint()
    local find, d = cfind(), SC.read()
    for _, c in ipairs(CHK) do
      local v = SC.get(d, "global", nil, c[2]) ~= false
      if cg.mk[c[1]] ~= v and UI.check_field(find, c[1], v) then cg.mk[c[1]] = v end
    end
  end
  local function cogFlush()   -- changed box -> explicit true/false; failed write clears the marker so the next paint resets the box
    local find, n = cfind(), 0
    for _, c in ipairs(CHK) do
      local v = UI.read_check(find, c[1])
      if v ~= nil and cg.mk[c[1]] ~= nil and v ~= cg.mk[c[1]] then
        local d = SC.read()
        SC.set(d, "global", nil, c[2], v)
        if SC.write(d) then cg.mk[c[1]] = v; n = n + 1 else cg.mk[c[1]] = nil; X.hint("Could not write userConfig.json") end
      end
    end
    if n > 0 and UI.ST and UI.ST.enabled_reset then UI.ST.enabled_reset() end   -- tags toggle takes effect at once (ship_tags T.enabled cache)
    return n
  end
  function D.cog() if cg.open then cogFlush() end; cg.open = true; cg.mk = {}; cogPaint() end
  function D.cogPoll() if not cg.open then return 0 end; local n = cogFlush(); cogPaint(); return n end
  function D.cogClose() if cg.open then cogFlush() end; cg.open = false end

  return D
end
