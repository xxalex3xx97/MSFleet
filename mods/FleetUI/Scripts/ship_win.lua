-- Per-ship settings window (WBP_FleetShipSettings): menu pages (Main -> Fuel/Move/Docks/Auto/Dg field pages + Role sub-menu -> Mine/Haul/Atk/Def/Clean/Esc field pages), one Pnl_* visible (top of st.nav); several selected ships edit together ("Mixed" = values differ).
-- Same logic as shipset_ui.lua against the new widgets (tests/data/ship_win_widgets.txt). Loader says unavailable -> W.open() false.
-- X = { UI, api, SRC, SC?, dim, selShips() -> rows (.id .name .role .sel), ctxOf(id) -> { sid, group, role }, hint, roleOpts(ids), rname, applyRole(ids, role), msg(), groupKey, groups(), withEscSel(i, fn), pbar?, iniBase(sid) -> {ini key = string}? (INI base values for Inherit display), fuelItems = { Hydrogen=, Warp=, Deuterium= } item keys for the fuel row icons }
return function(X)
  local UI, api = X.UI, X.api
  local SC = X.SC or UI.SC
  local model = dofile(X.SRC .. "shipset_model.lua")(SC, X.opts)
  local W = { model = model }
  local st = { open = false, sids = {}, names = {}, roles = {}, msg = nil, painted = {}, nav = { "main" } }
  local doc0
  local function curdoc() return doc0 or SC.read() end
  local function vis(o, shown) api.setVis(o, shown and 0 or 1) end
  local function ctxOf(id) local c = X.ctxOf(id); if c and X.iniBase then c.base = X.iniBase(c.sid) end if c and X.dockOpts then c.docks = X.dockOpts() end return c end
  local function ctxs() local o = {}; for _, s in ipairs(st.sids) do o[#o + 1] = ctxOf(s) end return o end
  local openIds   -- forward decl: W.reg's onReady calls it (defined below)

  function W.find() return api.subShown and api.subShown("ship") and api.subFind("ship") or nil end
  function W.reg()
    if api.subReg then api.subReg("ship", { pkg = "/Game/FleetUI/WBP_FleetShipSettings", name = "WBP_FleetShipSettings_C", scale = "Sc_TextSize",
      must = { "Btn_SwClose", "Btn_SwOutside", "Sb_Sw", "Row_SsRoleGroup" },
      bind = function(f) W.bind(f) end, onShow = function() W.show() end, onHide = function() W.hide() end,
      onReady = function()   -- sub-window built after a cog press: open it now if the main window is still up
        local w = W.want; W.want = nil
        if w and api.mainOpen and api.mainOpen() then openIds(w.sids, w.names, w.roles) end
      end }) end
  end

  -- the ONLY write path: read the file, apply to every selected ship, write once
  local function apply(key, input)
    local doc = SC.read()
    if not model.apply_all(doc, key, st.sids, input) then return false end
    -- group files hold flee=0 while the group's fight is on: an inheriting ship keeps the group's real flee value once fight goes off
    if input == "off" and (key == "combat.atk.fight" or key == "combat.def.fight") then
      local L, fk = key == "combat.atk.fight" and "A" or "D", key == "combat.atk.fight" and "combat.atk.flee" or "combat.def.flee"
      for _, sid in ipairs(st.sids) do
        local c = X.ctxOf(sid)
        local v = c and c.gsets and c.gsets[L] and tonumber(c.gsets[L].flee)
        if v and model.state(doc, model.BYKEY[fk], sid) == "inherit" then model.apply(doc, fk, sid, v) end
      end
    end
    if not SC.write(doc) then st.msg = "Could not write userConfig.json"; X.hint(st.msg) end
    st.painted = {}
    return true
  end

  local paint
  local function setMsg(m) st.msg = m; st.painted = {}; paint() end
  local function one() return #st.sids == 1 and st.sids[1] or nil end
  local function joined() local c = one() and X.ctxOf(one()); return c ~= nil and c.role == "escort" and c.group ~= nil end

  -- menu pages: st.nav = stack of page ids, top visible; Dot_Menu_<key> when a selected ship overrides a field of that entry
  local MAIN = { "Fuel", "Move", "Docks", "Auto", "Role", "Dg" }
  local SUB = { "Mine", "Haul", "Atk", "Def", "Clean", "Esc" }   -- Role sub-menu entries
  local PNL = { main = "Pnl_Main" }
  for _, k in ipairs({ "Fuel", "Move", "Docks", "Auto", "Role", "Dg", "Mine", "Haul", "Atk", "Def", "Clean", "Esc" }) do PNL[k] = "Pnl_" .. k end
  local TITLE = { Fuel = "Fuel", Move = "Movement", Docks = "Docks", Auto = "Autostart", Role = "Role", Dg = "Danger", Mine = "Miner", Haul = "Hauler", Atk = "Attackers", Def = "Defenders", Clean = "Cleaners", Esc = "Escort" }
  local BACK = { "Role", "Fuel", "Move", "Docks", "Auto", "Dg", "Mine", "Haul", "Atk", "Def", "Clean", "Esc" }
  local PAGEENTRY = { fuel = "Fuel", move = "Move", dock = "Docks", gen = "Auto" }
  -- one model key may have a second widget set (same key, other page): move.warp_trip_km also on Attackers + Defenders
  local ROWF = {}
  for _, f in ipairs(model.FIELDS) do ROWF[#ROWF + 1] = f end
  do
    local b = model.BYKEY["move.warp_trip_km"]
    local function alias(b, sfx, label, tip)
      local f = {}
      for k, v in pairs(b) do f[k] = v end
      f.sfx, f.label, f.tip = sfx, label or b.label, tip or b.tip
      ROWF[#ROWF + 1] = f
    end
    for _, sfx in ipairs({ "Atk", "Def", "Esc" }) do alias(b, sfx, "Warp trip km", b.tip .. " Same setting as on the Movement page. To never warp, turn Allow warp off there.") end
    for _, k in ipairs({ "combat.dg_avoid", "combat.dg_level" }) do   -- same setting as the Danger page, repeated on every role page
      for _, sfx in ipairs({ "Mine", "Haul", "Atk", "Def", "Clean", "Esc" }) do alias(model.BYKEY[k], sfx, nil, model.BYKEY[k].tip .. " Same setting as on the Danger page.") end
    end
  end
  local function pid(f) return f.key .. (f.sfx or "") end
  local function FIELDENTRY(f)
    local k = f.key
    if PAGEENTRY[f.page] then return PAGEENTRY[f.page] end
    if k == "role.ores" or k:match("^mine%.") then return "Mine" end
    if k == "role.clean_kinds" then return "Clean" end
    if k:match("^combat%.def%.") then return "Def" end
    if k:match("^combat%.haul%.") then return "Haul" end
    if k:match("^combat%.dg_") then return "Dg" end
    if k:match("^combat%.esc%.") then return "Esc" end
    if k == "combat.esc_flee" or k == "combat.fight" or k == "combat.flee" or k == "combat.retreat_hull" then return "Esc" end
    if k:match("^combat%.") then return "Atk" end   -- combat.atk.*, big_avoid
  end
  local function push(id) st.nav[#st.nav + 1] = id; st.painted = {}; paint() end
  local function pop() if #st.nav > 1 then st.nav[#st.nav] = nil end st.painted = {}; paint() end
  local MENU_TIP = { Fuel = "Refuel thresholds and amounts per fuel kind for this ship.", Move = "Warp use and the warp trip length for this ship.",
    Docks = "Refuel and park docks, dock time limits and repair after refuel.", Auto = "Autostart on game load and on role change.",
    Role = "Per-ship settings of each role: Miner, Hauler, Attackers, Defenders, Cleaners, Escort.", Dg = "Danger: avoid dangerous sectors and the danger level.",
    Mine = "Miner: which ores this ship may mine.", Haul = "Hauler: spacing between hauling ships.",
    Atk = "Attackers: search, target pick, fight and flee rules.", Def = "Defenders: radius, give-up and idle rules.",
    Clean = "Cleaners: which loot kinds this ship collects.", Esc = "Escort: fight and flee rules, and the escort group." }
  local function tipw(find, name, s) local o = find(name); if X.tip and o ~= nil and s then X.tip(o, s) end end
  function W.bind(f)   -- once, at creation
    UI.sub_find(f)
    UI.bind_button(f, "Btn_SwClose", function() api.subClose("ship") end)
    UI.bind_button(f, "Btn_SwOutside", function() api.subClose("ship") end)
    for _, k in ipairs(MAIN) do UI.bind_button(f, "Btn_Menu_" .. k, function() push(k) end) end
    for _, k in ipairs(SUB) do UI.bind_button(f, "Btn_Menu_" .. k, function() push(k) end) end
    for _, c in ipairs(BACK) do UI.bind_button(f, "Btn_Back_" .. c, pop) end
    UI.bind_button(f, "Btn_SsReset", function()
      local d = SC.read()
      for _, s in ipairs(st.sids) do model.reset(d, s) end
      st.msg = SC.write(d) and "Overrides cleared" or "Could not write userConfig.json"
      if st.msg ~= "Overrides cleared" then X.hint(st.msg) end
      st.painted = {}; paint()
    end)
    UI.bind_button(f, "Btn_SsCopyGroup", function()
      local sid = one(); if not sid or not joined() then return end
      local d = SC.read()
      local n = model.copy_group(d, sid, X.ctxOf(sid).group)
      if n == 0 then setMsg("No overrides to copy"); return end
      setMsg(SC.write(d) and ("Copied " .. n .. " settings to the group") or "Could not write userConfig.json")
    end)
    UI.bind_button(f, "Btn_SsResetGroup", function()
      local sid = one(); if not sid then return end
      local d = SC.read()
      model.reset(d, sid)
      setMsg(SC.write(d) and "This ship now follows its group" or "Could not write userConfig.json")
    end)
    -- hover tips: once per widget (bind runs at creation); X.tip = fleet_ui tip(o, s), guarded
    for _, fd in ipairs(ROWF) do
      local n = model.names(fd)
      if fd.type == "set" then
        tipw(f, n.row, fd.tip)
        for _, o in ipairs(fd.opts) do local nm = model.set_names(fd, o.id); tipw(f, nm.row, fd.tip); tipw(f, nm.chk, fd.tip); tipw(f, nm.lbl, fd.tip) end
      else
        for _, k in ipairs({ "row", "lbl", "edt", "sel", "chk", "inh" }) do if n[k] then tipw(f, n[k], fd.tip) end end
        if n.inh then tipw(f, n.inh, "Tick to use the group/default value instead of a per-ship value") end
      end
    end
    for _, k in ipairs(MAIN) do tipw(f, "Btn_Menu_" .. k, MENU_TIP[k]) end
    for _, k in ipairs(SUB) do tipw(f, "Btn_Menu_" .. k, MENU_TIP[k]) end
    for _, c in ipairs(BACK) do tipw(f, "Btn_Back_" .. c, "Back to the previous page") end
    tipw(f, "Btn_SsReset", "Clear every per-ship override on the selected ship(s); they follow their group again.")
    tipw(f, "Btn_SsCopyGroup", "Copy this ship's overrides to its group as the group values (escort ships only).")
    tipw(f, "Btn_SsResetGroup", "Clear this ship's overrides so it follows its group.")
  end

  function openIds(sids, names, roles)
    st = { open = true, sids = sids, names = names, roles = roles, msg = nil, painted = {}, nav = { "main" } }
    local ok = api.subOpen ~= nil and api.subOpen("ship") == true
    if not ok then
      st.open = false
      if api.subPending ~= nil and api.subPending("ship") == true then
        W.want = { sids = sids, names = names, roles = roles }
        if api.subWant then api.subWant("ship") end
        X.hint("Ship settings are loading, they open by themselves")
      else
        X.hint("Ship settings unavailable")
      end
    end
    return ok
  end

  function W.open()
    local sids, names, roles = {}, {}, {}
    for _, s in ipairs(X.selShips()) do
      if s.sel then sids[#sids + 1] = tostring(s.id); names[#names + 1] = tostring(s.name or s.id); roles[#roles + 1] = s.role end
    end
    if #sids == 0 then X.hint("Select a ship"); return false end
    return openIds(sids, names, roles)
  end

  -- one ship's settings from its row cog (fleet_ui / group_tabs / miners_tab)
  function W.openShip(id)
    id = tostring(id)
    local nm, rl = X.shipName(id)
    return openIds({ id }, { tostring(nm or id) }, { rl })
  end

  local function paintRow(find, f)
    local n = model.names(f)
    local ownDg = f.key == "combat.dg_avoid" and (model.state_all(doc0, f, st.sids) or "inherit") ~= "inherit"   -- own setting beats the Danger tab toggle: mark it
    UI.text(find(n.lbl), ownDg and (f.label .. " (own setting)") or f.label)
    if f.type == "num" then
      local own = model.state_all(doc0, f, st.sids) or ""   -- nil when no ship is selected
      local shown = model.mixed(doc0, f, ctxs()) or ""
      UI.text(find(n.rng), string.format("%d-%d", f.min, f.max))
      UI.text(find(n.inhl), "Inherit")
      local sig = own .. ":" .. shown
      if st.painted["e." .. pid(f)] ~= sig and find(n.edt) ~= nil and not UI.focused(find, n.edt) then
        UI.edit_field(find, n.edt, shown)
        if UI.check_field(find, n.inh, own == "inherit") then st.painted["e." .. pid(f)] = sig; st.painted["v." .. pid(f)] = shown end
      end
    else
      UI.sel_field(find, n.sel, { title = f.label,
        options = function()
          if not f.dyn or f.words then return model.options(f) end
          local o = { { id = "inherit", text = "Inherit" } }
          for _, x in ipairs(X.dockOpts and X.dockOpts() or {}) do o[#o + 1] = x end
          return o
        end,
        get = function()
          local s = model.state_all(curdoc(), f, st.sids)
          if s == "mixed" then return nil end
          return model.sel_get(curdoc(), f, st.sids[1])
        end,
        display = function() return model.mixed(curdoc(), f, ctxs()) end,
        set = function(id) apply(f.key, id) end,
        repaint = function() paint() end })
    end
  end

  local function afterRole()
    local rows = {}
    for _, s in ipairs(X.selShips()) do rows[tostring(s.id)] = s.role end
    for i, sid in ipairs(st.sids) do st.roles[i] = rows[sid] end
    st.painted = {}
  end
  local function paintRole(find)   -- Escort page: group selector + Copy/Reset buttons (no role change here)
    local can = X.applyRole ~= nil
    local g = can and joined() and X.groups and X.withEscSel
    vis(find("Row_SsRoleGroup"), g)
    vis(find("Row_SsRoleBtns"), g)
    if not g then return end
    local sid = one()
    local grp = function() return X.ctxOf(sid).group end
    UI.text(find("Txt_SsLblRoleGroup"), "Group")
    UI.sel_field(find, "Sel_SsRoleGroup", { title = "Group",
      options = function() local o = {}; for _, x in ipairs(X.groups()) do o[#o + 1] = { id = tostring(x.i), text = x.text } end return o end,
      get = function() for _, x in ipairs(X.groups()) do if x.target == grp() then return tostring(x.i) end end end,
      display = function() for _, x in ipairs(X.groups()) do if x.target == grp() then return x.text end end return "-" end,
      set = function(id)
        local i = tonumber(id)
        for _, x in ipairs(X.groups()) do
          if x.i == i and x.target ~= grp() then
            X.withEscSel(i, function() return X.applyRole({ sid }, "Escort") end)
            afterRole(); st.msg = X.msg and X.msg() or st.msg
          end
        end
      end,
      repaint = function() paint() end })
  end

  -- fuel row icons: failure leaves the image Collapsed (text-only row); 'pending' retries on the 1 Hz poll repaint
  local FUEL_ICON = { Img_SsIconFuelH2On = "Hydrogen", Img_SsIconFuelWarpOn = "Warp", Img_SsIconFuelD2On = "Deuterium" }
  local function paintFuelIcons(find)
    for name, g in pairs(FUEL_ICON) do
      pcall(function()
        local img, key = find(name), X.fuelItems and X.fuelItems[g]
        if img == nil then return end
        local okk = key ~= nil and api.itemIconOn ~= nil and api.itemIconOn(img, key)
        api.setVis(img, okk and 4 or 1)
      end)
    end
  end

  -- csv set fields (ores / cleaner kinds): own role pages (Miner / Cleaners), always painted; a mixed box paints unchecked, a click turns the option on for all
  local function paintSets(find)
    for _, f in ipairs(model.FIELDS) do
      if f.type == "set" then
        do
          UI.text(find(f.hdr), f.label .. (f.key == "role.ores" and " (all checked = any)" or ""))
          for _, o in ipairs(f.opts) do
            local nm = model.set_names(f, o.id)
            local s = model.set_state(curdoc(), f, st.sids, o.id)
            UI.text(find(nm.lbl), o.text .. (s == "mixed" and " (mixed)" or ""))
            if UI.check_field(find, nm.chk, s == "on") then st.painted["c." .. f.key .. o.id] = (s == "on") end
            if nm.img then
              pcall(function()
                local img = find(nm.img)
                local okk = img ~= nil and o.item and api.itemIconOn ~= nil and api.itemIconOn(img, o.item)
                api.setVis(img, okk and 4 or 1)
              end)
            end
          end
        end
      end
    end
  end

  local function paintMenu(find)
    local on = {}
    for _, f in ipairs(model.FIELDS) do
      local e = FIELDENTRY(f)
      if e and not on[e] then
        for _, sid in ipairs(st.sids) do if model.state(doc0, f, sid) ~= "inherit" then on[e] = true; break end end
      end
    end
    for _, f in ipairs(ROWF) do   -- alias rows (warp trip, danger) light the role page they sit on
      if f.sfx and not on[f.sfx] then
        for _, sid in ipairs(st.sids) do if model.state(doc0, f, sid) ~= "inherit" then on[f.sfx] = true; break end end
      end
    end
    on.Role = on.Mine or on.Haul or on.Atk or on.Def or on.Clean or on.Esc
    local top = st.nav[#st.nav]
    for id, pn in pairs(PNL) do vis(find(pn), id == top) end
    -- page size: menu hubs compact, settings field pages wide. Same numbers as SW_W/SW_SB_H in add_ship_win.py (field pages keep the built size)
    local SW_W, SW_H, SW_MENU_W, SW_MENU_H = 900, 640, 380, 420
    local menu = top == "main" or top == "Role"
    local w = menu and SW_MENU_W or SW_W
    pcall(function()
      local sw, sb = find("Sz_SwW"), find("Sz_SwSb")
      if sw then sw:SetWidthOverride(w); sw:SetMinDesiredWidth(w); sw:SetMaxDesiredWidth(w) end   -- min/max too: builder set them to 900 and they clamp the override
      if sb then sb:SetHeightOverride(menu and SW_MENU_H or SW_H) end
    end)
    for _, k in ipairs(MAIN) do UI.text(find("Txt_Menu_" .. k), TITLE[k]) end
    for _, k in ipairs(SUB) do UI.text(find("Txt_Menu_" .. k), TITLE[k]) end
    for k, t in pairs(TITLE) do UI.text(find("Txt_PageTitle_" .. k), t) end
    for _, k in ipairs(MAIN) do vis(find("Dot_Menu_" .. k), on[k]) end
    for _, k in ipairs(SUB) do vis(find("Dot_Menu_" .. k), on[k]) end
  end
  function W.nav() return st.nav[#st.nav] end

  local function paintBody()
    local find = W.find()
    if not find then return end
    paintMenu(find)
    UI.text(find("Txt_SwTitle"), #st.sids == 1 and ("1 ship: " .. st.names[1]) or (#st.sids .. " ships selected"))
    UI.text(find("Txt_SwMsg"), st.msg or "")
    vis(find("Txt_SwMsg"), (st.msg or "") ~= "")
    UI.text(find("Txt_SsReset"), "Reset all to group")
    for _, f in ipairs(ROWF) do if f.type ~= "set" then paintRow(find, f) end end
    paintFuelIcons(find)
    paintRole(find)
    paintSets(find)
  end

  paint = function()
    if not st.open or not W.find() then return end
    doc0 = SC.read()
    local ok, err = pcall(paintBody)
    doc0 = nil
    if not ok then print("[FleetUI] shipwin paint: " .. tostring(err) .. "\n") end
  end
  W.paint = paint
  function W.show() st.open = true; st.painted = {}; paint() end
  function W.hide() st.open = false end   -- writes are immediate

  -- 1 Hz while open: typed numbers / inherit boxes -> file (a still-"Mixed" box writes nothing), then repaint
  function W.poll()
    local find = W.find()
    if not find or not st.open then return 0 end
    local n = 0
    for _, f in ipairs(ROWF) do
      if f.type == "num" and st.painted["e." .. pid(f)] then
        local nm = model.names(f)
        local d = SC.read()
        local c = UI.read_check(find, nm.inh)
        local own = model.state_all(d, f, st.sids)
        if c ~= nil and c ~= (own == "inherit") then
          local v = tonumber(model.mixed(d, f, ctxs()))   -- nil while Mixed: un-inheriting then writes nothing
          if c then if apply(f.key, "inherit") then n = n + 1 end
          elseif v ~= nil and apply(f.key, v) then n = n + 1 end
        elseif not UI.focused(find, nm.edt) then
          local v = UI.read_edit(find, nm.edt, true)
          if v ~= nil and v ~= tonumber(st.painted["v." .. pid(f)]) then apply(f.key, v); st.painted["e." .. pid(f)] = nil; n = n + 1 end
        end
      end
    end
    for _, f in ipairs(model.FIELDS) do
      if f.type == "set" then
        for _, o in ipairs(f.opts) do
          local nm = model.set_names(f, o.id)
          local c, was = UI.read_check(find, nm.chk), st.painted["c." .. f.key .. o.id]
          if c ~= nil and was ~= nil and c ~= was then
            local d, changed = SC.read(), false
            for _, sid in ipairs(st.sids) do if model.set_apply(d, f.key, sid, o.id, c) then changed = true end end
            if changed then
              if not SC.write(d) then st.msg = "Could not write userConfig.json"; X.hint(st.msg) end
              n = n + 1
            end
            st.painted = {}
          end
        end
      end
    end
    paint()
    return n
  end

  -- Settings button on the Fleet action bar: dim unless a ship is selected and the window is available
  function W.bar(nSel)
    local find = X.pbar or UI.index("Bdr_FlActionBar")
    UI.bind_button(find, "Btn_FlSettings", W.open)
    X.dim(find("Btn_FlSettings"), nSel >= 1 and api.subAvail ~= nil and api.subAvail("ship") == true)
  end
  return W
end
