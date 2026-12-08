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
    "Bdr_MnJob_%d", "Txt_MnJobName_%d", "Txt_MnJobRate_%d", "Txt_MnJobSub_%d", "Txt_MnJobDock_%d", "Btn_MnJobPlus_%d", "Btn_MnJobMinus_%d", "Btn_MnJobMode_%d", "Txt_MnJobMode_%d", "Txt_MnRebHint", "Btn_FmDocks", "Txt_FmDocks",
    "Txt_RlMPickLbl", "Btn_RlMPickMode", "Txt_RlMPickMode",
    "Btn_MnChip_%d", "Txt_MnChip_%d",
    "Fm_Root", "Img_FmHolo", "Txt_FmName", "Txt_FmDoing", "Txt_FmOre", "Btn_FmOre", "PB_FmCargo", "Txt_FmCargoPct", "Txt_FmFuel",
    "PB_FmHull", "Txt_FmHullPct", "Txt_FmDist", "Btn_FmCog", "Btn_FmAction", "Txt_FmAction", "Btn_FmLog", "Txt_FmLog", "Btn_FmRestart", "Txt_FmRestart",
    "Fe_Root", "Btn_FeCog", "Txt_FeAction", "Btn_FeAction", "Btn_FeLog", "Txt_FeLog", "Txt_FeName", "Bdr_FeChip", "Txt_FeRole", "Txt_FeDoing",
    "Txt_FeDist", "PB_FeHull", "Txt_FeHullPct", "Img_FeHolo",
    "Sz_MnHCargo", "Sz_MnHFuel", "Sz_MnHHull", "Sz_MnHDist", "Sz_MnFreeHHull", "Sz_MnFreeHDist" }

  local function say(msg)   -- feedback line(s): newest shown in Txt_MnJobsMsg, last 5 kept in S.mnFeed
    local f = S.mnFeed or {}
    f[#f + 1] = msg
    while #f > 5 do table.remove(f, 1) end
    S.mnFeed = f
    S.mnMsg = msg; S.mnCache = nil; X.M.repaint()
  end
  local function count(t) local n = 0; for _ in pairs(t) do n = n + 1 end; return n end
  local function KOL(label) return X.ST.key_of_label(label) end
  local function untag(t) return (tostring(t or ""):gsub("%s*%[[^%]]*%]%s*$", "")) end
  -- dock modes (mine_cfg.lua): 0 = Global per ore; effective mode = the ore's own value, else the global one
  local MODE_NOTE, MODE_MANUAL = "estimates until ships have trips", 4
  local function effMode(key)
    local lines = X.mineLines()
    local v = key and MC.get_dock_mode(lines, key) or 0
    if v == 0 then v = MC.get_dock_mode(lines, nil) end
    return v
  end
  local function modeText(btn, txt, ore)   -- label = the stored value (0 = Global); Least supplied carries the estimate note
    local v = MC.get_dock_mode(X.mineLines(), ore)
    local name = MC.dock_mode_names[v] or ""
    UI.text(txt, name)
    UI.tip(btn, v == 3 and (name .. ": " .. MODE_NOTE) or "Dock pick mode: click to choose")
  end
  -- dock choice modal: per ore = Global (0) + Queue/Rotation/Least supplied/Manual; global = the four modes. Pick writes mine_cfg
  local function pickMode(ore, label)
    local cur = MC.get_dock_mode(X.mineLines(), ore)
    local opts = {}
    if ore then opts[1] = { id = "0", text = MC.dock_mode_names[0] } end
    for v = 1, 4 do opts[#opts + 1] = { id = tostring(v), text = MC.dock_mode_names[v] .. (v == 3 and (": " .. MODE_NOTE) or "") } end
    api.modalSelect{ title = ore and ("Dock choice for " .. label) or "Dock choice", options = opts, id = tostring(cur), onPick = function(id)
      MC.set_dock_mode(ore, tonumber(id)); X.mineDrop(); S.mnCache = nil; X.M.repaint()
    end }
  end

  -- pins: FleetPoolPins.txt, loaded once per open (MT.bind resets S.mnPins)
  local function pinsNow()
    if not S.mnPins then local okp, p = pcall(FS.pins_load); S.mnPins = (okp and type(p) == "table") and p or {} end
    return S.mnPins
  end
  local function pinsSave() pcall(FS.pins_save, pinsNow()) end
  -- pin seq: monotonic per session; seed = max(seqs in the file, os.time()). Engine switches a ship when its pin seq changes.
  local function nextSeq()
    if not S.mnSeq then
      local m = os.time()
      for _, p in pairs(pinsNow()) do if (p.seq or 0) > m then m = p.seq end end
      S.mnSeq = m
    end
    S.mnSeq = S.mnSeq + 1
    return S.mnSeq
  end
  local function setPin(sid, ore, once) pinsNow()[tostring(sid)] = { ore = ore, once = once, seq = nextSeq() } end

  -- engine stats, fuel, pool rows and real rates: re-read at most every 2 s
  local function cache()
    local c = S.mnCache
    if not c or os.clock() - c.at > CACHE_S then
      local dn, okd, sd = {}, pcall(UI.SC.read)
      for _, o in ipairs(X.dockOpts and X.dockOpts() or {}) do dn[tostring(o.id)] = o.text end
      c = { at = os.clock(), stats = FS.pool_ships() or {}, fuel = FS.ship_fuel() or {}, real = X.poolReal() or {}, pool = X.poolNow() or {}, fcfg = (X.mineLines and X.MC.get(X.mineLines(), nil)) or {},
        dnames = dn, sdoc = (okd and type(sd) == "table" and sd) or {} }   -- sdoc: FleetShips.json (mine.docks per ship)
      S.mnCache = c
    end
    return c
  end

  -- ctx for MM.jobs (same lookups as fleet_ui.lua M.jobsPaint)
  -- ore docks (every ore with >= 1 ore dock, Docks tab lists): read on every paint, not from the 2 s cache (F4)
  local function oreDocksNow()
    local dn = {}
    for _, o in ipairs(X.dockOpts and X.dockOpts() or {}) do dn[tostring(o.id)] = o.text end
    return MC.ore_docks(MC.get(X.mineLines(), nil), FS.dock_tags(), dn, X.knownDocks and X.knownDocks() or nil)
  end
  local function ctxOf(c, od)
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
    -- job row for every ore that has >= 1 ore dock (0 miners allowed)
    local ores = {}
    for _, g in ipairs(od) do ores[#ores + 1] = g.label end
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
      local sh = (c.sdoc and c.sdoc.ship and c.sdoc.ship[tostring(s.id)]) or {}   -- FleetShips.json per ship
      e.jolly = sh["mine.jolly"] == true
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
    local jobs = MM.jobs(all, ctxOf(c, oreDocksNow()))
    S.mnAll, S.mnJ, S.mnStats = all, jobs, c.stats
    return all, jobs
  end

  local function oreOpts()
    local o = { { id = "auto", text = "Auto (pool decides)" }, { id = "jolly", text = "Jolly (wildcard)" } }
    for _, t in ipairs(MC.TARGETS) do if t.item and t.id ~= "refuel" then o[#o + 1] = { id = t.id, text = t.label, key = t.item } end end
    return o
  end
  local moveText   -- defined below (same local, forward-declared for pickOre)
  -- ore picker: plain modal list with item icons (fleet_win.lua modalSelect: option {id,text,key}). Jolly writes mine.jolly (UI.SC like pickDock)
  local function pickOre(s)
    local sid = tostring(s.id)
    local cur = pinsNow()[sid]
    local from = s.assign and KOL(s.assign.ore) or "?"
    local wasJolly = s.jolly == true
    api.modalSelect{ title = "Pin to ore", options = oreOpts(), id = wasJolly and "jolly" or (cur and cur.ore or "auto"), empty = "No ore types", onPick = function(id)
      local doc = UI.SC.read()
      doc.ship = doc.ship or {}
      doc.ship[sid] = doc.ship[sid] or {}
      local nm = untag(s.name)
      if id == "jolly" then
        doc.ship[sid]["mine.jolly"] = true
        if not UI.SC.write(doc) then return say("Could not write userConfig.json") end
        pinsNow()[sid] = nil
        S.mnMsg = nm .. " (#" .. sid .. "): Jolly, goes where it is needed most after each trip"
      else
        doc.ship[sid]["mine.jolly"] = nil
        if not UI.SC.write(doc) then return say("Could not write userConfig.json") end
        if id == "auto" then pinsNow()[sid] = nil; S.mnMsg = "Pin removed"
        else setPin(sid, tostring(id), false); S.mnMsg = moveText(s.id, from, tostring(id)) end
        if wasJolly then S.mnMsg = S.mnMsg .. " (Jolly off)" end
      end
      pinsSave(); S.mnCache = nil; X.M.repaint()
    end }
  end

  -- Manual dock per ship: ONE dock (mine.docks = that dock id) from the pool rows of the ship's ore; Auto clears it
  local function pickDock(s)
    local sid, c = tostring(s.id), cache()
    local key = s.assign and KOL(s.assign.ore) or nil
    local cur = tostring(((c.sdoc.ship or {})[sid] or {})["mine.docks"] or ""):match("%d+")
    local opts = MC.dock_pick_opts(oreDocksNow(), key)   -- ship's ore docks (all ores grouped by label when no ore yet)
    api.modalSelect{ title = "Manual dock", options = opts, id = cur or "auto", empty = "No ore docks for this ore", onPick = function(id)
      local doc = UI.SC.read()
      doc.ship = doc.ship or {}
      doc.ship[sid] = doc.ship[sid] or {}
      local nm, msg = untag(s.name), nil
      if id == "auto" then doc.ship[sid]["mine.docks"] = nil; msg = nm .. " (#" .. sid .. "): Auto dock"
      else
        doc.ship[sid]["mine.docks"] = tostring(id)
        msg = nm .. " (#" .. sid .. "): manual dock " .. (c.dnames[tostring(id)] or ("Dock " .. tostring(id)))
      end
      if not UI.SC.write(doc) then return say("Could not write userConfig.json") end
      if effMode(key) ~= MODE_MANUAL then msg = msg .. " (set the ore to Manual to use it)" end
      say(msg)
    end }
  end

  local function paintMiner(rw, f)
    local s = rw.item
    local a = s.assign
    local bk = MM.bucket(s)
    local pinned = (S.mnPins or {})[tostring(s.id)] ~= nil
    X.setBrush(f("Fm_Root"), s.sel and "33291A" or "2A2A2A")
    X.holo(f("Img_FmHolo"), s.id)
    local CH, HID = LU.colChars("miner")   -- hidden optional columns are collapsed; CH.ore = chars that fit the Ore column
    for k, cell in pairs({ cargo = "PB_FmCargo_Cell", fuel = "Txt_FmFuel_Cell", hull = "PB_FmHull_Cell", dist = "Txt_FmDist_Cell" }) do pcall(api.setVis, f(cell), HID[k] and 1 or 0) end
    UI.cell(f("Txt_FmName"), UI.cname(untag(s.name), s.id))
    local dn = tostring(X.doingText(s) or "")
    if dn:sub(1, 1) ~= "[" then dn = untag(dn) end
    UI.cell(f("Txt_FmDoing"), dn)
    UI.tint(f("Txt_FmDoing"), bk == "Stuck" and RED or (bk == "Waiting dock" and ORANGE or WHITE))
    local live = (a and (a.ore or "") ~= "") and a.ore or nil
    if s.jolly then   -- Jolly: 'Jolly (<live ore>)' when it fits the column, else 'Jolly'; the tip always names the live ore
      UI.cell(f("Txt_FmOre"), (live and #("Jolly (" .. live .. ")") <= (CH.ore or 0)) and ("Jolly (" .. live .. ")") or "Jolly")
      UI.tip(f("Btn_FmOre"), "Jolly: after each trip it goes where it is needed most across all ores" .. (live and (". Now: " .. live) or ""))
    else
      UI.cell(f("Txt_FmOre"), live or "-")
      UI.tip(f("Btn_FmOre"), "")
    end
    X.setBrush(f("Btn_FmOre"), (pinned or s.jolly) and GOLD or DARK)
    UI.bar(f("PB_FmCargo"), (s.cargo or 0) / 100, GOLD)
    UI.text(f("Txt_FmCargoPct"), s.cargo and (tostring(s.cargo) .. "%") or "-")
    -- fuel/warp: % of the refuel target (INI fuel_*_amount, 0-100); red below the INI threshold
    local fc = cache().fcfg or {}
    local hamt = (tonumber(fc.fuel_hydrogen_amount) or 300) + (tonumber(fc.fuel_deuterium_amount) or 0)
    local hthr = (tonumber(fc.fuel_hydrogen_threshold) or 50) + (tonumber(fc.fuel_deuterium_threshold) or 0)
    local wamt, wthr = tonumber(fc.fuel_warp_amount) or 300, tonumber(fc.fuel_warp_threshold) or 50
    local function pc(v, amt) return (v and amt > 0) and tostring(math.min(100, math.floor(v * 100 / amt + 0.5))) or "-" end
    UI.text(f("Txt_FmFuel"), pc(s.fuel, hamt) .. "/" .. pc(s.warp, wamt))
    UI.tint(f("Txt_FmFuel"), ((s.fuel and s.fuel < hthr) or (s.warp and s.warp < wthr)) and RED or WHITE)
    UI.bar(f("PB_FmHull"), (s.hull or 0) / 100, X.hullColour(s.hull))
    UI.text(f("Txt_FmHullPct"), s.hull and (tostring(s.hull) .. "%") or "-")
    local dt = X.distText(s); if dt == "other sector" then dt = "far" end
    UI.cell(f("Txt_FmDist"), dt)
    X.tip(f("Btn_FmCog"), "Ship settings")
    UI.text(f("Txt_FmAction"), "Remove")
    api.setVis(f("Btn_FmRestart"), MM.needs_restart(s) and 0 or 1)
    UI.text(f("Txt_FmRestart"), "Restart")
    UI.text(f("Txt_FmLog"), "Log")
    local cc = cache()   -- Docks button: the manual dock (first id of mine.docks) or "Docks"
    local did = tostring(((cc.sdoc.ship or {})[tostring(s.id)] or {})["mine.docks"] or ""):match("%d+")
    UI.text(f("Txt_FmDocks"), did and (cc.dnames[did] or ("Dock " .. did)) or "Docks")
  end
  local function bindMiner(e, f, idx)
    local function item() local rw = S.mnRows and S.mnRows[idx()]; return rw and rw.item end
    UI.bind_button(f, "Btn_FmLog", function() local s = item(); if s then X.M.openLog(s.id) end end)
    UI.bind_button(f, "Btn_FmCog", function() local s = item(); if s then X.openShip(s.id) end end)
    UI.bind_button(f, "Btn_FmAction", function() local s = item(); if s then X.applyRole({ s.id }, "None") end end)
    UI.bind_button(f, "Btn_FmRestart", function() local s = item(); if s then FS.start({ s.id }); say("Restart sent") end end)
    UI.bind_button(f, "Btn_FmOre", function() local s = item(); if s then pickOre(s) end end)
    UI.bind_button(f, "Btn_FmDocks", function() local s = item(); if s then pickDock(s) end end)
  end

  local function paintFree(rw, f)
    local s = rw.item
    X.setBrush(f("Fe_Root"), s.sel and "33291A" or "2A2A2A")
    UI.text(f("Txt_FeAction"), "+ Add")
    X.tip(f("Btn_FeCog"), "Ship settings")
    X.tip(f("Btn_FeAction"), "Add to miners")
    local RL = LU.rowLimits()   -- same esc hidden set as the free header (Sz_MnFreeH*)
    for k, cell in pairs({ hull = "PB_FeHull_Cell", dist = "Txt_FeDist_Cell" }) do pcall(api.setVis, f(cell), RL.hidden[k] and 1 or 0) end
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
    UI.bind_button(f, "Btn_FeCog", function() local s = item(); if s then X.openShip(s.id) end end)
    UI.bind_button(f, "Btn_FeAction", function() local s = item(); if s then X.applyRole({ s.id }, "Mine") end end)
  end

  -- job buttons: one-shot pins (the engine moves the ship when its current trip ends; the pin is dropped once it is on the ore)
  -- ore label for a key (job row label, else TARGETS label, else the key)
  local function labelOf(key)
    for _, j in ipairs(S.mnJ or {}) do if j.key == key then return j.ore end end
    for _, t in ipairs(MC.TARGETS) do if KOL(t.label) == key then return t.label end end
    return tostring(key)
  end
  local function shipOf(id) for _, s in ipairs(S.mnAll or {}) do if tostring(s.id) == tostring(id) then return s end end return {} end
  -- one move: ship name + id, from -> to, and what the ship does next (bucket + cargo)
  function moveText(id, from, to)
    local s = shipOf(id)
    local head = string.format("%s (#%s) moved %s -> %s. ", s.name or "?", tostring(id), labelOf(from), labelOf(to))
    local b = MM.bucket(s)
    if b == "Unloading" then return head .. "Finishes unloading, then mines " .. labelOf(to) .. "." end
    if (b == "Mining" or b == "Travelling") and (s.cargo or 0) > 0 then return head .. "Unloads first, then mines " .. labelOf(to) .. "." end
    return head .. "Starts " .. labelOf(to) .. " now."
  end
  -- + : forced (MM.plus picks a donor); the note line says when the donor ore dropped to 0 miners
  local function jobPlus(i)
    local j = S.mnJ and S.mnJ[i]; if not j then return end
    local id, why, from, note, jolly = MM.plus(j.key, S.mnAll, pinsNow(), S.mnJ, S.mnStats, KOL)
    if not id then return say(why) end
    setPin(id, j.key, true)
    pinsSave()
    say(moveText(id, from, j.key) .. (jolly and " (Jolly, last resort)" or "") .. (note and ("\n" .. note) or ""))
  end
  -- - : cancels a pending + first (no feedback move), else moves one miner to the neediest other ore
  local function jobMinus(i)
    local j = S.mnJ and S.mnJ[i]; if not j then return end
    local id, to, msg = MM.minus(j.key, S.mnAll, pinsNow(), S.mnJ, S.mnStats, KOL)
    if not id then return say(msg) end
    if to == nil then pinsNow()[tostring(id)] = nil; pinsSave(); return say("Pending move cancelled") end
    setPin(id, to, true)
    pinsSave()
    say(moveText(id, j.key, to))
  end
  -- Rebalance: one pin per moved ship (instant); feedback lists up to 3 ships then '+N more'
  -- Rebalance: always a full redistribute; msg = distribution + moved ships (MM.redistribute builds it)
  local function rebalance()
    local ores = {}
    for _, g in ipairs(oreDocksNow()) do ores[#ores + 1] = KOL(g.label) or g.key end
    local moves, msg = MM.rebalance(S.mnAll, pinsNow(), S.mnJ, S.mnStats, KOL, ores)
    for _, mv in ipairs(moves) do setPin(mv.id, mv.key, true) end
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
        UI.cell(pr("Txt_MnJobName_" .. i), j.ore .. " - " .. j.count .. " miners")
        local real = j.real and (math.floor(j.real + 0.5) .. "/min") or "-"
        local txt
        if j.target then
          local pct = j.pct and ((j.pct > 0 and "+" or "") .. j.pct .. "%") or ""
          txt = string.format("target %d/min - real %s %s", math.floor(j.target + 0.5), real, pct)
        elseif j.real then txt = "Auto - real " .. real
        else txt = "Auto" end
        UI.cell(pr("Txt_MnJobRate_" .. i), txt)
        UI.tint(pr("Txt_MnJobRate_" .. i), j.level == "ok" and GREEN or (j.level == "low" and RED or WHITE))
        UI.cell(pr("Txt_MnJobSub_" .. i), "avg trip " .. MM.trip_text(j.trip) .. " - " .. (j.ipm and tostring(j.ipm) or "-") .. " items/min per miner")
        local docks = #j.docks > 0 and table.concat(j.docks, ", ") or "-"
        if j.queue > 0 then docks = docks .. "  -  queue " .. j.queue .. ", waiting " .. math.floor(j.qwait / 60) .. " min" end
        UI.cell(pr("Txt_MnJobDock_" .. i), docks)
        modeText(pr("Btn_MnJobMode_" .. i), pr("Txt_MnJobMode_" .. i), j.key)
      end
    end
    api.setVis(pr("Txt_MnJobsEmpty"), #jobs == 0 and 0 or 1)
    UI.text(pr("Txt_MnJobsMsg"), (S.mnMsg or "") .. (#jobs > JOB_N and ("  +" .. (#jobs - JOB_N) .. " more ores not shown") or ""))
    modeText(pr("Btn_RlMPickMode"), pr("Txt_RlMPickMode"), nil)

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
    local _, MHID = LU.colChars("miner")   -- header cells of optional columns collapse with their row cells
    LU.applyHidden(api.setVis, pr, MHID, LU.HEADS.miner)
    LU.applyHidden(api.setVis, pr, LU.rowLimits().hidden, LU.HEADS.minerFree)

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
      UI.bind_button(pr, "Btn_MnJobMode_" .. i, function()
        local j = S.mnJ and S.mnJ[i]
        if j then pickMode(j.key, j.ore) end
      end)
    end
    UI.bind_button(pr, "Btn_RlMPickMode", function() pickMode(nil, nil) end)
    UI.bind_button(pr, "Btn_MnRebalance", rebalance)
    UI.bind_button(pr, "Btn_RlStartAll", startAll)
    UI.bind_button(pr, "Btn_RlHold", stopAll)   -- latest binding wins (ui_core bind_button: HANDLER[b] = fn), overrides fleet_ui rcmd
  end

  return MT
end
