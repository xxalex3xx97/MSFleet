-- Miners tab (Role page Mine card, Pnl_RlMine): mining jobs box (left), summary + filter chips + miners table + free ships (right).
-- Holds no widget handles: every paint re-resolves through UI.index("Pnl_PageRole"). Pure rules: miners_model.lua (MM).
-- Built by fleet_ui.lua M.bind: UI.MT = dofile(SRC .. "miners_tab.lua")(X); UI.MT.bind() once per open; UI.MT.repaint(ships) from repaintBody.
-- Widget names: add_role_pages.py mine_card() + add_fleet_window.py WBP_FleetMinerRow (NAME CONTRACT). MT.NAMES lists every literal name (%d = pooled row).
return function(X)
  local UI, api, FS = X.UI, X.api, X.FS
  -- live S: fleet_ui.lua reassigns S = fresh() on some paths, so every access goes through X.getS()
  local S = setmetatable({}, { __index = function(_, k) return X.getS()[k] end, __newindex = function(_, k, v) X.getS()[k] = v end })
  local MM = dofile(X.SRC .. "miners_model.lua")
  local LU = dofile(X.SRC .. "listutil.lua")
  local MC = X.MC
  local MT = {}
  local JOB_N, CHIP_N, ROWS_MAX = 9, 8, 14   -- pooled job rows, chip buttons, miner rows shown (no scroll)
  local CACHE_S = 2                          -- stats / fuel / pool / pins re-read at most every 2 s
  local GREEN, RED, ORANGE, WHITE = "#3FBF5A", "#E05050", "#E0A020", "#FFFFFF"
  local GOLD, DARK = "C38800", "333333"
  local FREE_ROLE = { None = true, Escort = true, Attack = true, Defend = true, Clean = true, Haul = true }
  local CHIP_LABEL = { all = "All", problems = "Problems" }

  MT.NAMES = { "Pnl_PageRole", "Btn_RlStartAll", "Txt_MnJobsEmpty", "Txt_MnJobsMsg", "Btn_MnRebalance", "Txt_MnSummary", "Txt_MnStuck",
    "Dyn_MnMiners", "Txt_MnNoShips", "Txt_MnMinersTitle", "Dyn_MnFree", "Btn_RlHold",
    "Bdr_MnJob_%d", "Txt_MnJobName_%d", "Txt_MnJobRate_%d", "Txt_MnJobSub_%d", "Txt_MnJobDock_%d", "Btn_MnJobPlus_%d", "Btn_MnJobMinus_%d",
    "Btn_MnChip_%d", "Txt_MnChip_%d",
    "Fm_Root", "Img_FmHolo", "Txt_FmName", "Txt_FmDoing", "Txt_FmOre", "Btn_FmOre", "PB_FmCargo", "Txt_FmCargoPct", "Txt_FmFuel",
    "PB_FmHull", "Txt_FmHullPct", "Txt_FmDist", "Btn_FmPin", "Txt_FmPin", "Btn_FmAction", "Txt_FmAction", "Btn_FmLog", "Txt_FmLog", "Btn_FmRestart", "Txt_FmRestart",
    "Fe_Root", "Txt_FePin", "Btn_FePin", "Txt_FeAction", "Btn_FeAction", "Btn_FeLog", "Txt_FeLog", "Txt_FeName", "Bdr_FeChip", "Txt_FeRole", "Txt_FeDoing",
    "Txt_FeDist", "PB_FeHull", "Txt_FeHullPct", "Img_FeHolo" }

  local function say(msg) S.mnMsg = msg; S.mnCache = nil; X.M.repaint() end
  local function count(t) local n = 0; for _ in pairs(t) do n = n + 1 end; return n end
  local function KOL(label) return X.ST.key_of_label(label) end
  local function ell(t, n) t = tostring(t or ""); if #t > n then return t:sub(1, n - 3) .. "..." end; return t end
  local function untag(t) return (tostring(t or ""):gsub("%s*%[[^%]]*%]%s*$", "")) end

  -- pins: FleetPoolPins.txt, loaded once per open (MT.bind resets S.mnPins)
  local function pinsNow()
    if not S.mnPins then local okp, p = pcall(FS.pins_load); S.mnPins = (okp and type(p) == "table") and p or {} end
    return S.mnPins
  end
  local function pinsSave() pcall(FS.pins_save, pinsNow()) end

  -- engine stats, fuel, pool rows and real rates: re-read at most every 2 s
  local function cache()
    local c = S.mnCache
    if not c or os.clock() - c.at > CACHE_S then
      c = { at = os.clock(), stats = FS.pool_ships() or {}, fuel = FS.ship_fuel() or {}, real = X.poolReal() or {}, pool = X.poolNow() or {}, fcfg = (X.mineLines and X.MC.get(X.mineLines(), nil)) or {} }
      S.mnCache = c
    end
    return c
  end

  -- ctx for MM.jobs (same lookups as fleet_ui.lua M.jobsPaint)
  local function ctxOf(c)
    local ids = {}
    for _, t in ipairs(MC.TARGETS) do ids[t.label:lower()] = t.id end
    local K = (S.mine or {}).kinds or {}
    local function info(ore, dock)
      local id = ids[tostring(ore):lower()]
      local r = id and MC.pool_row(c.pool, id, dock)
      if not r then return nil end
      return { rate = r.rate, auto = r.auto == 1, max = MC.pool_max(r, K[dock] or K[tonumber(dock)] or -1) }
    end
    local function real(ore, dock)
      local id = ids[tostring(ore):lower()]
      return id and c.real[id .. ":" .. tostring(dock)] or nil
    end
    -- job rows also for ores with an active pool row (rate > 0 or auto)
    local ores, seen = {}, {}
    for _, r in ipairs(c.pool) do
      if (r.rate or 0) > 0 or r.auto == 1 then
        for _, t in ipairs(MC.TARGETS) do
          if t.item and t.id ~= "refuel" and t.id == r.ore and not seen[t.id] then seen[t.id] = true; ores[#ores + 1] = t.label end
        end
      end
    end
    return { info = info, real = real, stats = c.stats, key_of_label = KOL, ores = ores }
  end

  -- ships = shipsNow() rows + fuel/warp (ShipFuel.txt) + wait/run (FS.get_state raw rows). Copies: shared rows never mutated
  local function enrich(c, ships)
    local okg, st = pcall(FS.get_state)
    local raw = {}
    for _, r in ipairs((okg and type(st) == "table" and st.ships) or {}) do raw[tostring(r.id)] = r end
    local out = {}
    for _, s in ipairs(ships) do
      local e, rw, f = {}, raw[tostring(s.id)] or {}, c.fuel[tostring(s.id)] or {}
      for k, v in pairs(s) do e[k] = v end
      e.status_text = s.status
      e.wait, e.run = rw.wait, rw.run
      e.fuel, e.warp = f.fuel, f.warp
      out[#out + 1] = e
    end
    return out
  end

  -- all ships, jobs, pins swept (a changed pin map is written back)
  local function build(ships)
    local c = cache()
    local all = enrich(c, ships or {})
    local pins = pinsNow()
    local before = count(pins)
    S.mnPins = MM.sweep(pins, all, KOL)
    if count(S.mnPins) ~= before then pinsSave() end
    local jobs = MM.jobs(all, ctxOf(c))
    S.mnAll, S.mnJ, S.mnStats = all, jobs, c.stats
    return all, jobs
  end

  local function oreOpts()
    local o = { { id = "auto", text = "Auto (pool decides)" } }
    for _, t in ipairs(MC.TARGETS) do if t.item and t.id ~= "refuel" then o[#o + 1] = { id = t.id, text = t.label, key = t.item } end end
    return o
  end
  -- ore picker: plain modal list with item icons (fleet_win.lua modalSelect: option {id,text,key})
  local function pickOre(s)
    local sid = tostring(s.id)
    local cur = pinsNow()[sid]
    api.modalSelect{ title = "Pin to ore", options = oreOpts(), id = cur and cur.ore or "auto", empty = "No ore types", onPick = function(id)
      if id == "auto" then pinsNow()[sid] = nil; S.mnMsg = "Pin removed"
      else pinsNow()[sid] = { ore = tostring(id), once = false }; S.mnMsg = "Pinned. Moves at the end of the current trip." end
      pinsSave(); S.mnCache = nil; X.M.repaint()
    end }
  end

  local function paintMiner(rw, f)
    local s = rw.item
    local a = s.assign
    local bk = MM.bucket(s)
    local pinned = (S.mnPins or {})[tostring(s.id)] ~= nil
    X.setBrush(f("Fm_Root"), s.sel and "33291A" or "2A2A2A")
    X.holo(f("Img_FmHolo"), s.id)
    local CH, HID = LU.colChars("miner")   -- per-column char limits from the column px + text size; hidden optional columns are collapsed
    for k, cell in pairs({ cargo = "PB_FmCargo_Cell", fuel = "Txt_FmFuel_Cell", hull = "PB_FmHull_Cell", dist = "Txt_FmDist_Cell" }) do pcall(api.setVis, f(cell), HID[k] and 1 or 0) end
    UI.text(f("Txt_FmName"), ell(UI.cname(untag(s.name), s.id), CH.name))
    local dn = tostring(X.doingText(s) or "")
    if dn:sub(1, 1) ~= "[" then dn = untag(dn) end
    UI.text(f("Txt_FmDoing"), ell(dn, CH.doing))
    UI.tint(f("Txt_FmDoing"), bk == "Stuck" and RED or (bk == "Waiting dock" and ORANGE or WHITE))
    UI.text(f("Txt_FmOre"), (a and (a.ore or "") ~= "") and ell(a.ore, CH.ore) or "-")
    X.setBrush(f("Btn_FmOre"), pinned and GOLD or DARK)
    UI.bar(f("PB_FmCargo"), (s.cargo or 0) / 100, GOLD)
    UI.text(f("Txt_FmCargoPct"), s.cargo and (tostring(s.cargo) .. "%") or "-")
    -- fuel/warp: % of the refuel target (INI fuel_*_amount, 0-100); red below the INI threshold
    local fc = cache().fcfg or {}
    local hamt, hthr = tonumber(fc.fuel_hydrogen_amount) or 300, tonumber(fc.fuel_hydrogen_threshold) or 50
    local wamt, wthr = tonumber(fc.fuel_warp_amount) or 300, tonumber(fc.fuel_warp_threshold) or 50
    local function pc(v, amt) return (v and amt > 0) and tostring(math.min(100, math.floor(v * 100 / amt + 0.5))) or "-" end
    UI.text(f("Txt_FmFuel"), pc(s.fuel, hamt) .. "/" .. pc(s.warp, wamt))
    UI.tint(f("Txt_FmFuel"), ((s.fuel and s.fuel < hthr) or (s.warp and s.warp < wthr)) and RED or WHITE)
    UI.bar(f("PB_FmHull"), (s.hull or 0) / 100, X.hullColour(s.hull))
    UI.text(f("Txt_FmHullPct"), s.hull and (tostring(s.hull) .. "%") or "-")
    local dt = X.distText(s); if dt == "other sector" then dt = "far" end
    UI.text(f("Txt_FmDist"), ell(dt, math.max(CH.dist, 6)))
    UI.text(f("Txt_FmPin"), "Sel")
    X.setBrush(f("Btn_FmPin"), s.sel and GOLD or DARK)
    UI.text(f("Txt_FmAction"), "Remove")
    api.setVis(f("Btn_FmRestart"), MM.needs_restart(s) and 0 or 1)
    UI.text(f("Txt_FmRestart"), "Restart")
    UI.text(f("Txt_FmLog"), "Log")
  end
  local function bindMiner(e, f, idx)
    local function item() local rw = S.mnRows and S.mnRows[idx()]; return rw and rw.item end
    UI.bind_button(f, "Btn_FmLog", function() local s = item(); if s then X.M.openLog(s.id) end end)
    UI.bind_button(f, "Btn_FmPin", function()
      local s = item(); if s then S.cur = s.id; X.selectAll({ s.id }); S.mnMsg = "Selected: " .. tostring(s.name); X.M.repaint() end
    end)
    UI.bind_button(f, "Btn_FmAction", function() local s = item(); if s then X.applyRole({ s.id }, "None") end end)
    UI.bind_button(f, "Btn_FmRestart", function() local s = item(); if s then FS.start({ s.id }); say("Restart sent") end end)
    UI.bind_button(f, "Btn_FmOre", function() local s = item(); if s then pickOre(s) end end)
  end

  local function paintFree(rw, f)
    local s = rw.item
    X.setBrush(f("Fe_Root"), s.sel and "33291A" or "2A2A2A")
    UI.text(f("Txt_FePin"), s.sel and "Selected" or "Select")
    UI.text(f("Txt_FeAction"), "+ Add")
    X.tip(f("Btn_FePin"), "Select this ship")
    X.tip(f("Btn_FeAction"), "Add to miners")
    UI.text(f("Txt_FeName"), UI.cname(s.name, s.id))
    UI.chip(f, "Bdr_FeChip", "Txt_FeRole", X.rname(s.role), X.ROLE_COL[s.role] or "A0A0A0")
    UI.text(f("Txt_FeDoing"), X.doingText(s))
    UI.text(f("Txt_FeDist"), X.distText(s))
    UI.text(f("Txt_FeLog"), "Log")
    UI.bar(f("PB_FeHull"), (s.hull or 0) / 100, X.hullColour(s.hull))
    UI.text(f("Txt_FeHullPct"), X.hsPct(s))
    X.holo(f("Img_FeHolo"), s.id)
  end
  local function bindFree(e, f, idx)
    local function item() local rw = S.mnFree and S.mnFree[idx()]; return rw and rw.item end
    UI.bind_button(f, "Btn_FeLog", function() local s = item(); if s then X.M.openLog(s.id) end end)
    UI.bind_button(f, "Btn_FePin", function()
      local s = item(); if s then S.cur = s.id; X.selectAll({ s.id }); S.mnMsg = "Selected: " .. tostring(s.name); X.M.repaint() end
    end)
    UI.bind_button(f, "Btn_FeAction", function() local s = item(); if s then X.applyRole({ s.id }, "Mine") end end)
  end

  -- job buttons: one-shot pins (the engine moves the ship when its current trip ends; the pin is dropped once it is on the ore)
  local function jobPlus(i)
    local j = S.mnJ and S.mnJ[i]; if not j then return end
    local id, msg = MM.plus(j.key, S.mnAll, pinsNow(), S.mnJ, S.mnStats, KOL)
    if not id then return say(msg) end
    pinsNow()[tostring(id)] = { ore = j.key, once = true }
    pinsSave()
    say("Moves at the next trip end")
  end
  local function jobMinus(i)
    local j = S.mnJ and S.mnJ[i]; if not j then return end
    local id, to, msg = MM.minus(j.key, S.mnAll, pinsNow(), S.mnJ, S.mnStats, KOL)
    if not id then return say(msg) end
    if to == nil then pinsNow()[tostring(id)] = nil; pinsSave(); return say("Pending move cancelled") end
    pinsNow()[tostring(id)] = { ore = to, once = true }
    pinsSave()
    say("Moves at the next trip end")
  end
  local function rebalance()
    local moves, msg = MM.rebalance(S.mnAll, pinsNow(), S.mnJ, S.mnStats, KOL)
    for _, mv in ipairs(moves) do pinsNow()[tostring(mv.id)] = { ore = mv.key, once = true } end
    pinsSave()
    say(msg)
  end
  local function startAll()
    local ids = {}
    for _, s in ipairs(S.mnAll or {}) do if s.role == "Mine" then ids[#ids + 1] = s.id end end
    if #ids == 0 then return say("No miners") end
    FS.start(ids)
    say("Start sent to " .. #ids .. " miners")
  end
  local function stopAll()
    local ids = {}
    for _, s in ipairs(S.mnAll or {}) do if s.role == "Mine" then ids[#ids + 1] = s.id end end
    if #ids == 0 then return say("No miners") end
    FS.hold(ids)
    say("Stop sent to " .. #ids .. " miners")
  end

  -- paint the Miners tab. Called on every Role-page repaint; collapses its footer button unless the Mine card is showing
  function MT.repaint(ships)
    local pr = UI.index("Pnl_PageRole")
    local on = S.rlRole == "Mine" and not S.hlRid
    api.setVis(pr("Btn_RlStartAll"), on and 0 or 1)
    if not on then return end
    local all, jobs = build(ships)
    local miners, free = {}, {}
    for _, s in ipairs(all) do
      if s.role == "Mine" then miners[#miners + 1] = s
      elseif FREE_ROLE[s.role] and FS.role_ok(s, "Mine") then free[#free + 1] = s end
    end

    -- left: mining jobs (9 pooled rows; more jobs than rows are not shown)
    for i = 1, JOB_N do
      local j = jobs[i]
      api.setVis(pr("Bdr_MnJob_" .. i), j and 0 or 1)
      if j then
        UI.text(pr("Txt_MnJobName_" .. i), ell(j.ore .. " - " .. j.count .. " miners", 38))
        local real = j.real and (math.floor(j.real + 0.5) .. "/min") or "-"
        local txt
        if j.target then
          local pct = j.pct and ((j.pct > 0 and "+" or "") .. j.pct .. "%") or ""
          txt = string.format("target %d/min - real %s %s", math.floor(j.target + 0.5), real, pct)
        elseif j.real then txt = "Auto - real " .. real
        else txt = "Auto" end
        UI.text(pr("Txt_MnJobRate_" .. i), ell(txt, 38))
        UI.tint(pr("Txt_MnJobRate_" .. i), j.level == "ok" and GREEN or (j.level == "low" and RED or WHITE))
        UI.text(pr("Txt_MnJobSub_" .. i), ell("avg trip " .. MM.trip_text(j.trip) .. " - " .. (j.ipm and tostring(j.ipm) or "-") .. " items/min per miner", 38))
        local docks = #j.docks > 0 and table.concat(j.docks, ", ") or "-"
        if j.queue > 0 then docks = docks .. "  -  queue " .. j.queue .. ", waiting " .. math.floor(j.qwait / 60) .. " min" end
        UI.text(pr("Txt_MnJobDock_" .. i), ell(docks, 38))
      end
    end
    api.setVis(pr("Txt_MnJobsEmpty"), #jobs == 0 and 0 or 1)
    UI.text(pr("Txt_MnJobsMsg"), S.mnMsg or "")

    -- right: summary, chips, miners table (filtered, sorted by name, at most ROWS_MAX rows)
    local sm = MM.summary(all, jobs)
    local line = string.format("Mining %d - Travelling %d - Unloading %d - Waiting dock %d - Idle %d", sm.mining, sm.travelling, sm.unloading, sm.waiting, sm.idle)
    if sm.target > 0 then line = line .. "  -  total " .. math.floor(sm.total + 0.5) .. "/min of " .. math.floor(sm.target + 0.5) .. " target" end
    if sm.auto_total > 0 then line = line .. "  -  auto ores " .. math.floor(sm.auto_total + 0.5) .. "/min" end
    local chips = MM.chips(miners)
    local has = false
    for _, k in ipairs(chips) do if k == (S.mnFilter or "all") then has = true end end
    if not has then S.mnFilter = "all" end
    S.mnChips = chips
    for i = 1, CHIP_N do
      local k = chips[i]
      api.setVis(pr("Btn_MnChip_" .. i), k and 0 or 1)
      if k then
        UI.text(pr("Txt_MnChip_" .. i), CHIP_LABEL[k] or k)
        X.setBrush(pr("Btn_MnChip_" .. i), k == S.mnFilter and GOLD or DARK)
      end
    end
    local rows = MM.filter(miners, S.mnFilter)
    S.mnRows = {}
    for i = 1, math.min(#rows, ROWS_MAX) do S.mnRows[i] = { k = "item", item = rows[i] } end
    if #rows > ROWS_MAX then line = line .. string.format(" (showing %d of %d - use the filter)", ROWS_MAX, #rows) end
    UI.text(pr("Txt_MnSummary"), line)
    UI.text(pr("Txt_MnStuck"), "Stuck " .. sm.stuck)
    UI.tint(pr("Txt_MnStuck"), RED)
    api.setVis(pr("Txt_MnStuck"), sm.stuck > 0 and 0 or 1)
    UI.text(pr("Txt_MnMinersTitle"), "Miners - " .. #miners .. " ships")
    api.setVis(pr("Txt_MnNoShips"), #miners == 0 and 0 or 1)
    X.enable(pr("Btn_RlStartAll"), #miners > 0)
    UI.list{ key = "mnM", anchor = "Pnl_PageRole", box = "Dyn_MnMiners", rows = S.mnRows, rowFn = paintMiner, bindFn = bindMiner }

    -- free ships: roles that may take a miner (Mine and the Mining mod never)
    S.mnFree = {}
    for i, s in ipairs(free) do S.mnFree[i] = { k = "item", item = s } end
    UI.list{ key = "mnF", anchor = "Pnl_PageRole", box = "Dyn_MnFree", rows = S.mnFree, rowFn = paintFree, bindFn = bindFree }
  end

  function MT.bind()
    S.mnPins, S.mnCache = nil, nil   -- pins re-read on the first paint of each open
    if S.mnFilter == nil then S.mnFilter = "all" end
    local pr = UI.index("Pnl_PageRole")
    for i = 1, CHIP_N do
      UI.bind_button(pr, "Btn_MnChip_" .. i, function() local k = S.mnChips and S.mnChips[i]; if k then S.mnFilter = k; X.M.repaint() end end)
    end
    for i = 1, JOB_N do
      UI.bind_button(pr, "Btn_MnJobPlus_" .. i, function() jobPlus(i) end)
      UI.bind_button(pr, "Btn_MnJobMinus_" .. i, function() jobMinus(i) end)
    end
    UI.bind_button(pr, "Btn_MnRebalance", rebalance)
    UI.bind_button(pr, "Btn_RlStartAll", startAll)
    UI.bind_button(pr, "Btn_RlHold", stopAll)   -- latest binding wins (ui_core bind_button: HANDLER[b] = fn), overrides fleet_ui rcmd
  end

  return MT
end
