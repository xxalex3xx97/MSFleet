-- 'Avoid dangerous sectors' checkbox (Chk_DgAvoid_<Role>) + shared 'Avoid at' selector (Sel_DgLevel_<Role>) on the Miners, Hauler, Cleaner and Escort tabs.
-- <Role> = Miner|Haul|Clean|Escort. The level is ONE value (userConfig.json danger.level): every tab shows it on repaint. Each checkbox = its own flag (danger_cfg.lua).
-- Built by fleet_ui.lua M.bind: UI.DGU = dofile(SRC .. "danger_ui.lua")(X). Names: add_role_pages.py dg_rows().
return function(X)
  local UI = X.UI
  local S = setmetatable({}, { __index = function(_, k) return X.getS()[k] end, __newindex = function(_, k, v) X.getS()[k] = v end })
  local DG = dofile(X.SRC .. "danger_cfg.lua")
  local D = {}
  local NIL = {}
  local FLAG = { Miner = "miner", Haul = "haul", Clean = "clean", Escort = "escort" }
  local SHORT = { [1] = "Low", [2] = "Medium", [3] = "High" }   -- shown on the button (the modal list shows DG.levels text)

  local function save(cfg)
    if DG.write(cfg) then return true end
    S.msg = "Could not write userConfig.json"; S.hint = true
    print("[FleetUI] danger write failed\n")
    return false
  end

  -- find = page index (UI.index). Missing file = defaults (checkbox ON, level Medium).
  function D.paint(find, role)
    local on = DG.read()[FLAG[role]] == 1
    local key = "dg." .. role
    if S.painted[key] ~= on then UI.check_field(find, "Chk_DgAvoid_" .. role, on); S.painted[key] = on end
    UI.sel_field(find, "Sel_DgLevel_" .. role, { title = "Avoid at",
      options = function() return DG.levels end,
      get = function() return DG.read().level end,
      display = function(v) return SHORT[v] or tostring(v) end,
      set = function(v) local c = DG.read(); c.level = v; save(c) end,
      repaint = function() X.M.repaint() end })
    -- ships with their own per-ship setting (Txt_DgOwn_<Role> + Btn_DgOwnClear_<Role>; missing in an old WBP = skipped). Hidden when none.
    local n = #DG.own_ids(role, X.roles and X.roles() or {})
    local t, b = find("Txt_DgOwn_" .. role), find("Btn_DgOwnClear_" .. role)
    if X.setVis then
      if t ~= nil then X.setVis(t, n > 0 and 0 or 1) end
      if b ~= nil then X.setVis(b, n > 0 and 0 or 1) end
    end
    if n > 0 and t ~= nil then UI.text(t, DG.own_text(n)); UI.text(find("Txt_DgOwnClear_" .. role), "Clear") end
    UI.bind_button(find, "Btn_DgOwnClear_" .. role, function()
      if not DG.clear_own(role, X.roles and X.roles() or {}) then
        S.msg = "Could not write userConfig.json"; S.hint = true
      end
      X.M.repaint()
    end)
  end

  -- checkbox -> flag; returns the number of changes
  -- log-only diagnostics: poll tuple when it changes (+ every 10 s), 'starved' once when reads stay closed > 5 s
  local clock = X.clock or os.clock
  local LAST, SINCE, STARVED = {}, {}, {}
  local function plog(find, role, c, cfgv)
    local rd = (X.reading and X.reading()) and true or false
    local t = clock()
    if rd then SINCE[role] = nil; STARVED[role] = nil
    else
      SINCE[role] = SINCE[role] or t
      if t - SINCE[role] > 5 and not STARVED[role] then STARVED[role] = true; local by, n = nil, nil; if X.holdInfo then by, n = X.holdInfo() end; print("[FleetUI] danger poll starved " .. role .. (by and (" lastHold=" .. tostring(by) .. " holds=" .. tostring(n)) or "") .. "\n") end
    end
    local tup = table.concat({ tostring(S.page), tostring(S.rlRole), tostring(rd), tostring(c), tostring(cfgv) }, "|")
    local L = LAST[role]
    if not L or L.tup ~= tup or t - L.t >= 10 then
      LAST[role] = { tup = tup, t = t }
      print("[FleetUI] poll " .. role .. " page=" .. tostring(S.page) .. " rlRole=" .. tostring(S.rlRole) .. " reading=" .. tostring(rd) .. " found=" .. tostring(find ~= nil) .. " chk=" .. tostring(c) .. " cfg=" .. tostring(cfgv) .. "\n")
    end
  end

  function D.poll(find, role)
    local c = UI.read_check(find, "Chk_DgAvoid_" .. role)
    plog(find, role, c, DG.read()[FLAG[role]])
    if c == nil then
      if X.reading and X.reading() and not NIL[role] then NIL[role] = true; print("[FleetUI] danger check unreadable " .. role .. "\n") end   -- once per role, only while reads are open
      return 0
    end
    local cfg = DG.read()
    if c == (cfg[FLAG[role]] == 1) then return 0 end
    cfg[FLAG[role]] = c and 1 or 0
    local ok = save(cfg)
    print("[FleetUI] danger flip " .. role .. " " .. (c and 0 or 1) .. "->" .. (c and 1 or 0) .. " write=" .. tostring(ok) .. "\n")
    S.painted["dg." .. role] = ok and c or nil   -- write failed: next paint resets the box to the file value
    return 1
  end

  return D
end
