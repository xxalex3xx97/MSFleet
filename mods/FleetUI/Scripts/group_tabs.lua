-- Groups page (Pnl_PageGroups): Haulers (6), Attackers (7), Defenders (8), Cleaners (9) share it; this file paints it per tab.
-- Holds no widget handles: every paint re-resolves through UI.index("Pnl_PageGroups"). Data: role_groups.lua (FleetRoleGroups.txt via FS.rgroups_load/save).
-- Built by fleet_ui.lua M.bind: dofile(SRC .. "group_tabs.lua")(X) returns GP; GP.bind() once per open.
-- Widget names: add_role_pages.py group_page() (NAME CONTRACT). Row WBPs: WBP_FleetEscortRow (ship rows), WBP_FleetEscGroupRow (group rows).
return function(X)
  local UI, api, FS, SEC, LU = X.UI, X.api, X.FS, X.SEC, X.LU
  -- live S: fleet_ui.lua reassigns S = fresh() on some paths, so every access goes through X.getS()
  local S = setmetatable({}, { __index = function(_, k) return X.getS()[k] end, __newindex = function(_, k, v) X.getS()[k] = v end })
  local RG = dofile(X.SRC .. "role_groups.lua")
  local enable, dim = X.enable, X.dim
  local GP = {}
  local ROLE_OF = { [6] = "Haul", [7] = "Attack", [8] = "Defend", [9] = "Clean" }
  local LETTER = { Attack = "A", Defend = "D", Clean = "C", Haul = "H" }
  local SEC_N = 5   -- pooled Sectors rows on the Attackers tab (= SEC_N in add_role_pages.py)
  local DG = dofile(X.SRC .. "danger_cfg.lua")
  local SS = dofile(X.SRC .. "sscan_cfg.lua")
  local DG_HEX = { grey = "9aa0a6", yellow = "e6c229", orange = "f08c2e", red = "e5484d" }
  local DG_NAME = { [0] = "None", "Low", "Medium", "High" }
  local CL_N = 5   -- pooled Clutter rows (= GP_CL_N in add_role_pages.py)
  local OFFER = { None = true, Escort = true, Attack = true, Defend = true, Clean = true, Haul = true }   -- roles a free ship may come from (Mine and Mining mod never)
  local TITLE = { Attack = "Hunting area", Defend = "Station to defend", Clean = "Clean area" }
  local LOITER_OPTS = { { id = "hold", text = "Hold position (idle)" }, { id = "circle", text = "Circle the anchor" }, { id = "drift", text = "Drift around the anchor" } }
  local FREE_TITLE = { Attack = "Add to group - free ships with a weapon", Defend = "Add to group - free ships with a weapon",
                       Clean = "Add to group - free ships with a tractor", Haul = "Add to group - free ships" }
  -- settings rows per role letter: names Row_Gp<L>_<k>, Edt_/Sel_/Chk_Gp<L>_<k> (add_role_pages.py GP_FIELDS)
  local FIELDS = {
    A = { { k = "km", kind = "edit", t = "Search km", min = 1, max = 1000 }, { k = "pick", kind = "sel", opts = "pick", t = "Pick target" },
          { k = "fight", kind = "check" }, { k = "flee", kind = "edit", t = "Flee at hull %", min = 0, max = 100 },
          { k = "idle", kind = "sel", opts = "idle", t = "When no enemies" }, { k = "warp", kind = "check" },
          { k = "coop", kind = "sel", opts = "coop", t = "Teammates" },
          { k = "emer", kind = "sel", opts = "emer", t = "Emergency response" },
          { k = "warpkm", kind = "sel", opts = "warp", t = "Warp trip km" } },
    D = { { k = "R", kind = "edit", t = "Radius km", min = 1, max = 1000 }, { k = "giveup", kind = "edit", t = "Give up km", min = 1, max = 1000 },
          { k = "fight", kind = "check" }, { k = "flee", kind = "edit", t = "Flee at hull %", min = 0, max = 100 },
          { k = "pick", kind = "sel", opts = "pick", t = "Pick target" }, { k = "ret", kind = "check" },
          { k = "loiter", kind = "sel", opts = "loiter", t = "When idle at anchor" },
          { k = "lkm", kind = "edit", t = "Loiter radius km (0 = auto)", min = 0, max = 100 },
          { k = "warpkm", kind = "sel", opts = "warp", t = "Warp trip km" } },
    C = { { k = "ores", kind = "check" }, { k = "shards", kind = "check" }, { k = "cores", kind = "check" } },
    H = { { k = "sp", kind = "edit", t = "Spacing m", min = 0, max = 9999 } },
  }
  -- every widget name this file touches by literal (field rows are built from FIELDS: Row_Gp<L>_<k> etc.)
  GP.NAMES = { "Pnl_PageGroups", "Dyn_GpGroups", "Dyn_GpAssigned", "Dyn_GpFree", "Row_GpTgt", "Sel_GpTgt", "Txt_GpTgtTitle",
    "Txt_GpAssignedTitle", "Txt_GpFreeTitle", "Txt_GpMsg", "Txt_GpStatus", "Txt_AtkEmergency", "Txt_GpNoShips", "Bx_GpClutter", "Txt_GpCPage",
    "Btn_GpCPrev", "Btn_GpCNext", "Btn_GpCRefresh", "Txt_GpCEmpty", "Btn_GpNew", "Btn_GpEmpty", "Btn_GpStart", "Btn_GpHold",
    "Btn_GpEmergencyStop", "Txt_GpEmergencyStop", "Row_GpA_km", "Edt_GpA_km", "Row_GpA_flee", "Edt_GpA_flee", "Row_GpA_fight", "Chk_GpA_fight",
    "Row_GpA_pick", "Sel_GpA_pick", "Row_GpA_idle", "Sel_GpA_idle", "Row_GpD_R", "Edt_GpD_R", "Row_GpD_giveup", "Edt_GpD_giveup",
    "Row_GpD_fight", "Chk_GpD_fight", "Row_GpD_flee", "Edt_GpD_flee", "Row_GpD_pick", "Sel_GpD_pick", "Row_GpD_ret", "Chk_GpD_ret",
    "Row_GpH_sp", "Edt_GpH_sp", "Btn_GpRoute", "Txt_SelGpTgt", "Txt_SelGpA_pick", "Txt_SelGpA_idle", "Txt_SelGpD_pick",
    "Row_GpCRow_1", "Row_GpCRow_5", "Txt_GpCName_1", "Txt_GpCName_5", "Txt_GpCCnt_1", "Txt_GpCCnt_5", "Txt_GpCDist_1", "Txt_GpCDist_5",
    "Btn_GpCGo_1", "Btn_GpCGo_5", "Row_GpA_warp", "Chk_GpA_warp", "Row_GpD_loiter", "Sel_GpD_loiter", "Txt_SelGpD_loiter",
    "Row_GpD_lkm", "Edt_GpD_lkm", "Row_GpC_ores", "Chk_GpC_ores", "Row_GpC_shards", "Chk_GpC_shards", "Row_GpC_cores", "Chk_GpC_cores",
    "Row_GpA_coop", "Sel_GpA_coop", "Txt_SelGpA_coop", "Row_GpA_emer", "Sel_GpA_emer", "Txt_SelGpA_emer", "Row_GpA_warpkm", "Sel_GpA_warpkm", "Txt_SelGpA_warpkm", "Row_GpD_warpkm", "Sel_GpD_warpkm", "Txt_SelGpD_warpkm",
    "Bx_GpSectors", "Btn_AtkSecPrev", "Btn_AtkSecNext", "Txt_AtkSecPage", "Sz_AtkSecHdAge", "Txt_AtkSecHdAge", "Sz_AtkSecHdScan", "Txt_AtkSecHdScan",
    "Sz_GpAsgHHull", "Sz_GpAsgHDist", "Sz_GpFreeHHull", "Sz_GpFreeHDist" }
  for _, r in ipairs({ "Miner", "Haul", "Clean", "Escort" }) do   -- avoid-danger rows (danger_ui.lua); Miner/Escort live on their own pages but are listed with the group names
    for _, n in ipairs({ "Row_DgAvoid_", "Chk_DgAvoid_", "Row_DgLevel_", "Sel_DgLevel_", "Txt_SelDgLevel_" }) do GP.NAMES[#GP.NAMES + 1] = n .. r end
  end
  for i = 1, SEC_N do
    for _, n in ipairs({ "Row_AtkSec_", "Txt_AtkSecName_", "Txt_AtkSecCnt_", "Txt_AtkSecLvl_", "Txt_AtkSecAge_", "Sz_AtkSecAge_", "Btn_AtkSecScan_", "Txt_AtkSecScan_", "Sz_AtkSecScan_" }) do GP.NAMES[#GP.NAMES + 1] = n .. i end
  end

  local function copy(ids) local o = {}; for i, id in ipairs(ids) do o[i] = id end; return o end
  local function items(list) local o = {}; for _, s in ipairs(list) do o[#o + 1] = { k = "item", item = s } end; return o end
  local function role() return ROLE_OF[S.page] end
  -- live station list (player stations only, same list as the Docks tab picker), cached 5 s. at = anchor from StationAnchors.txt by id.
  local function stationsNow()
    if not S.gpSt or os.clock() - (S.gpStAt or 0) > 5 then
      local anchors = {}
      for _, s in ipairs(FS.stations()) do anchors[tostring(s.id)] = s end
      local list = {}
      local okd, dl = pcall(FS.dock_stations)
      for _, p in ipairs(okd and dl or {}) do
        list[#list + 1] = { id = p.id, name = p.name, docks = p.docks, at = (anchors[tostring(p.id)] or {}).at }
      end
      S.gpSt = list; S.gpStAt = os.clock()
    end
    return S.gpSt
  end

  -- groups: FleetRoleGroups.txt, loaded once per open (GP.bind resets S.rgGroups)
  local function groups()
    if not S.rgGroups then
      local okl, m = pcall(FS.rgroups_load)
      S.rgGroups = (okl and type(m) == "table") and m or {}
    end
    return S.rgGroups
  end
  local function save()
    pcall(FS.rgroups_save, groups())
    pcall(FS.haul_groups_save, groups())   -- FleetHaulGroups.txt (Haul groups only)
  end
  -- selected group of tab r (S.rgSel[r] = flat index), nil when none
  local function selG(r)
    local g = groups()[(S.rgSel or {})[r] or 0]
    if g and g.role == r then return g end
  end
  -- number of the group inside its own role (Group n / In Attacker group n)
  local function roleNo(gi)
    local gs, n = groups(), 0
    for i = 1, gi do if gs[i].role == gs[gi].role then n = n + 1 end end
    return n
  end

  -- per-ship files of one group (Haul: nothing per ship, the engine reads FleetHaulGroups.txt)
  local function push(g)
    if #g.ids == 0 then return end
    local v = RG.vals(g)
    if g.role == "Attack" then FS.attack_set(copy(g.ids), v)
    elseif g.role == "Defend" then FS.defend_set(copy(g.ids), v)
    elseif g.role == "Clean" then FS.clean_set(copy(g.ids), v) end
    if type(g.set.warpkm) == "number" then pcall(X.MC.set_warpkm, copy(g.ids), g.set.warpkm) end   -- "" = inherit: ships keep their own / General value
  end
  local function commit(g) save(); push(g); X.M.repaint() end
  local function setSet(g, k, v) g.set[k] = v; commit(g) end

  local function assign(r, g, id)   -- Add: role first (applyRole refuses with a reason), then the group
    if X.applyRole({ id }, r, RG.vals(g)) then
      RG.add(groups(), S.rgSel[r], id); push(g)
      if type(g.set.warpkm) == "number" then pcall(X.MC.set_warpkm, { id }, g.set.warpkm) end
      save(); X.M.repaint()
    end
  end
  local function unassign(id)
    RG.remove(groups(), id); save()
    X.applyRole({ id }, "None")
  end
  -- called by applyRole for every role change: leaves its group first
  function GP.leave(ids)
    local gs, changed = groups(), false
    for _, id in ipairs(ids) do
      local gi = RG.groupOf(gs, id)
      if gi then RG.remove(gs, id); changed = true; print("[FLEET] group leave id=" .. tostring(id) .. " group=" .. tostring(gi) .. "\n") end
    end
    if changed then save() end
  end

  -- target: Attack = hunting sector, Clean = clean sector, Defend = anchor (none / sector / ship / dock)
  local function tgtText(r, v)
    if r == "Defend" then
      if v == nil or v == "none" then return "No anchor" end
      local stid = tostring(v):match("^station:(%d+)")
      if stid then
        for _, st in ipairs(stationsNow()) do if tostring(st.id) == stid then return st.name end end
        return "Station " .. stid
      end
      local sid = tostring(v):match("^sector:(.+)$")
      if sid then return SEC.label(sid, X.secs()) end
      for _, o in ipairs(X.anchorOpts()) do if o.id == v then return o.text end end
      return tostring(v)
    end
    return SEC.label(v or "any", X.secs())
  end
  local function openTarget(r)
    local g = selG(r)
    if not g then S.msg = "Select or create a group first"; X.M.repaint(); return end
    local function onPick(id)
      local v = tostring(id)
      if r == "Defend" and v:match("^%d+$") then v = "sector:" .. v end
      g.target = v; commit(g)
    end
    local ref = g.ids[1]
    if r == "Attack" then X.openSectors(SEC.ATTACK_SPECIALS, g.target, onPick, { ref = ref })
    elseif r == "Clean" then X.openSectors(SEC.CLEAN_SPECIALS, g.target, onPick, { ref = ref })
    else   -- Defend: no anchor, own stations (station:<id>), then sectors (generic selector; sector ids pick as sector:<id>)
      local me = (ref and FS.ship_chunk(ref)) or X.meChunk()
      local specials = { { id = "none", text = "No anchor (hold in place)" } }
      for _, st in ipairs(stationsNow()) do
        local txt = st.name .. " (" .. st.docks .. (st.docks == 1 and " dock)" or " docks)")
        specials[#specials + 1] = { id = "station:" .. st.id, text = txt, cols = { txt, "", SEC.km(st.at, me) } }
      end
      local cur = tostring(g.target or ""):match("^sector:(.+)$") or g.target   -- highlight only; sector rows carry the bare id
      X.openSectors(specials, cur, onPick, { ref = ref })
    end
  end

  -- live status line: Attack/Defend = first member's ship text, Haul = HaulState.txt text of the convoy
  local function statusText(r, g, ships)
    if not g then return "" end
    if r == "Haul" then return FS.haul_state()[tostring(g.set.rid)] or "" end
    local by = {}
    for _, s in ipairs(ships or {}) do by[s.id] = s end
    for _, id in ipairs(g.ids) do
      local s = by[tostring(id)]
      if s and s.atk then return X.doingText(s) end
    end
    if r == "Defend" and g.target and tostring(g.target):match("^station:") then return "Search radius = 2 x station size (automatic)" end
    if #g.ids > 0 and (r == "Attack" or r == "Defend") then return "Waiting for the engine (press Start)" end
    return ""
  end

  -- Clutter box (Cleaners): Clutter.txt merged with Sectors.txt, 5 pooled rows, paged
  local function clutterRows()
    if not S.gpClut or os.clock() - (S.gpClutAt or 0) > 5 then S.gpClut = FS.clutter(); S.gpClutAt = os.clock() end
    local c = S.gpClut or { rows = {}, known = false }
    return SEC.merge(X.secs(), c.rows, X.meChunk()), c.known
  end
  local function paintClutter(pg)
    local rows, known = clutterRows()
    local pgs = LU.pages(rows, CL_N)
    S.gpClPage = LU.clamp(S.gpClPage or 1, #pgs)
    local pgn = pgs[S.gpClPage]
    S.gpClSlice = {}
    for i = 1, CL_N do
      local idx = pgn.a + i - 1
      local rw = (idx <= pgn.b) and rows[idx] or nil
      S.gpClSlice[i] = rw
      api.setVis(pg("Row_GpCRow_" .. i), rw and 0 or 1)
      if rw then
        UI.text(pg("Txt_GpCName_" .. i), rw.name .. " (" .. rw.id .. ")")
        UI.text(pg("Txt_GpCCnt_" .. i), tostring(rw.count))
        UI.text(pg("Txt_GpCDist_" .. i), rw.km)
      end
    end
    UI.text(pg("Txt_GpCPage"), string.format("%d / %d", S.gpClPage, #pgs))
    dim(pg("Btn_GpCPrev"), S.gpClPage > 1); dim(pg("Btn_GpCNext"), S.gpClPage < #pgs)
    api.setVis(pg("Txt_GpCEmpty"), #rows == 0 and 0 or 1)
    UI.text(pg("Txt_GpCEmpty"), known and "No floating ore found in any sector." or "No clutter data (MSCore floaters module off or not installed).")
  end

  -- Sectors list (Attackers): SectorDanger.txt rows, 5 pooled rows, paged. count -1 = '?', level -1 = '?'. Age optional column (hidden when the list is too narrow).
  local function ageText(s)
    s = tonumber(s)
    if not s or s < 0 then return "?" end
    if s < 60 then return string.format("%ds", s) end
    if s < 3600 then return string.format("%dm", s // 60) end
    return string.format("%dh", s // 3600)
  end
  local function paintSectors(pg)
    local rows = FS.sector_danger() or {}
    local _, hidden = LU.colChars("sec")
    local pgs = LU.pages(rows, SEC_N)
    S.gpSecPage = LU.clamp(S.gpSecPage or 1, #pgs)
    local pgn = pgs[S.gpSecPage]
    local ss = FS.sector_scan_state()
    local busy = SS.busy(ss)
    if ss.state == "fail" and ss.seq ~= S.scanSeqShown then S.scanSeqShown = ss.seq; S.msg = "Scan failed: " .. ss.msg; S.hint = true end
    for i = 1, SEC_N do
      local idx = pgn.a + i - 1
      local rw = (idx <= pgn.b) and rows[idx] or nil
      api.setVis(pg("Row_AtkSec_" .. i), rw and 0 or 1)
      api.setVis(pg("Sz_AtkSecAge_" .. i), hidden.age and 1 or 0)
      if rw then
        local lv = (rw.level >= 0 and rw.level <= 3) and rw.level or nil
        UI.cell(pg("Txt_AtkSecName_" .. i), rw.name ~= "" and rw.name or rw.id)
        UI.text(pg("Txt_AtkSecCnt_" .. i), rw.count < 0 and "?" or tostring(rw.count))
        UI.text(pg("Txt_AtkSecLvl_" .. i), lv and DG_NAME[lv] or "?")
        UI.tint(pg("Txt_AtkSecLvl_" .. i), DG_HEX[DG.COLOR[lv or -1]])
        local rt = SS.row_text(ss, rw.id)
        if rt then UI.text(pg("Txt_AtkSecLvl_" .. i), rt); UI.tint(pg("Txt_AtkSecLvl_" .. i), DG_HEX.grey) end
        UI.text(pg("Txt_AtkSecScan_" .. i), "Scan")
        dim(pg("Btn_AtkSecScan_" .. i), not busy)
        UI.text(pg("Txt_AtkSecAge_" .. i), ageText(rw.age))
      end
    end
    LU.applyHidden(api.setVis, pg, hidden, LU.HEADS.sec)
    UI.text(pg("Txt_AtkSecPage"), string.format("%d / %d", S.gpSecPage, #pgs))
    dim(pg("Btn_AtkSecPrev"), S.gpSecPage > 1); dim(pg("Btn_AtkSecNext"), S.gpSecPage < #pgs)
  end

  -- settings box: one row set per letter, only the current tab's letter is shown
  local function paintField(pg, r, L, f, g, gi)
    local set = g and g.set or RG.new(r).set
    local nm = L .. "_" .. f.k
    local en = g ~= nil
    if f.kind == "edit" then
      local name, key, v = "Edt_Gp" .. nm, "gp." .. tostring(gi) .. "." .. nm, set[f.k]
      if not UI.focused(pg, name) and S.painted[key] ~= v then UI.edit_field(pg, name, tostring(v)); S.painted[key] = v end
      if r == "Attack" and f.k == "km" then en = en and (g.target == "center" or g.target == "hold") end   -- search km only for center / hold
      if f.k == "flee" and (set.fight == 1) then en = false end   -- fight till the end: flee box dimmed
      if r == "Defend" and f.k == "R" and tostring(g and g.target or ""):match("^station:") then en = false end   -- radius automatic for stations
      if f.k == "lkm" then en = en and (set.loiter == "circle" or set.loiter == "drift") end
      enable(pg(name), en)
    elseif f.kind == "check" then
      UI.check_field(pg, "Chk_Gp" .. nm, set[f.k] == 1)
      enable(pg("Chk_Gp" .. nm), en)
    else
      local opts = f.opts == "pick" and X.PICK_OPTS or f.opts == "loiter" and LOITER_OPTS or f.opts == "warp" and X.WARP_OPTS or f.opts == "coop" and X.COOP_OPTS or f.opts == "emer" and X.EMER_OPTS or X.IDLE_OPTS
      UI.sel_field(pg, "Sel_Gp" .. nm, { title = f.t, options = function() return opts end,
        get = function() if f.k == "warpkm" and type(set.warpkm) ~= "number" then local okw, w = pcall(X.MC.get_warpkm, g and g.ids[1]); return okw and w or 5 end return set[f.k] end,
        display = function(v) for _, o in ipairs(opts) do if o.id == v then return o.text end end return tostring(v or "-") end,
        set = function(v) local cg = selG(r); if cg then setSet(cg, f.k, v) end end,
        repaint = function() X.M.repaint() end })
      enable(pg("Sel_Gp" .. nm), en)
    end
  end

  local function paintShip(rw, f, assigned)
    local s = rw.item
    local gs = groups()
    local gi = (not assigned) and RG.groupOf(gs, s.id) or nil
    local og = gi and ("In " .. X.rname(gs[gi].role) .. " group " .. roleNo(gi)) or nil
    X.setBrush(f("Fe_Root"), s.sel and "33291A" or "2A2A2A")
    UI.text(f("Txt_FeAction"), assigned and "- Remove" or "+ Add")
    X.tip(f("Btn_FeCog"), "Ship settings")
    X.tip(f("Btn_FeAction"), assigned and "Remove from group" or "Add to group")
    local RL = LU.rowLimits()
    for k, cell in pairs({ hull = "PB_FeHull_Cell", dist = "Txt_FeDist_Cell" }) do pcall(api.setVis, f(cell), RL.hidden[k] and 1 or 0) end
    UI.cell(f("Txt_FeName"), UI.cname(s.name, s.id))
    UI.chip(f, "Bdr_FeChip", "Txt_FeRole", X.rname(s.role), X.ROLE_COL[s.role] or "A0A0A0"); UI.tip(f("Txt_FeRole"), X.rname(s.role))
    UI.cell(f("Txt_FeDoing"), og or X.doingText(s))
    UI.cell(f("Txt_FeDist"), X.distText(s))
    UI.text(f("Txt_FeLog"), "Log")
    UI.bar(f("PB_FeHull"), (s.hull or 0) / 100, X.hullColour(s.hull))
    UI.text(f("Txt_FeHullPct"), X.hsPct(s))
    X.holo(f("Img_FeHolo"), s.id)
  end
  local function bindShip(assigned, key)
    return function(e, f, idx)
      UI.bind_button(f, "Btn_FeLog", function()
        local rw = S[key][idx()]
        if rw then X.M.openLog(rw.item.id) end
      end)
      UI.bind_button(f, "Btn_FeCog", function()
        local rw = S[key][idx()]
        if rw then X.openShip(rw.item.id) end
      end)
      UI.bind_button(f, "Btn_FeAction", function()
        local rw = S[key][idx()]
        if not rw then return end
        local id = rw.item.id
        if assigned then unassign(id); X.M.repaint()
        elseif X.ownedRefuse({ id }) then return
        else
          local r = role()
          local g = selG(r)
          if g then assign(r, g, id) else S.msg = "Select or create a group first"; X.M.repaint() end
        end
      end)
    end
  end

  local function paintGroup(rw, f)
    UI.text(f("Txt_EgName"), RG.label(rw.n, rw.item, X.secs(), stationsNow(), rw.cnt))
    X.setBrush(f("Bdr_EgRoot"), rw.i == (S.rgSel or {})[role()] and "5A4410" or "2A2A2A")
    UI.text(f("Txt_EgDel"), "X")
  end
  local function bindGroup(e, f, idx)
    UI.bind_button(f, "Btn_EgPick", function()
      local rw = S.rgRowsG[idx()]
      if rw then S.rgSel[role()] = rw.i; X.M.repaint() end   -- (rgSel is flat indices: delete below fixes every role)
    end)
    UI.bind_button(f, "Btn_EgDel", function()   -- X: delete the group, its ships leave the role (applyRole None)
      local rw = S.rgRowsG[idx()]
      if not rw then return end
      local ids = RG.del(groups(), rw.i)
      save()
      -- flat indices after rw.i shift down by one, for every role (not only this tab)
      for k, sel in pairs(S.rgSel) do
        if sel == rw.i then S.rgSel[k] = nil elseif sel > rw.i then S.rgSel[k] = sel - 1 end
      end
      if #ids > 0 then X.applyRole(copy(ids), "None") else X.M.repaint() end
    end)
  end

  -- paint the page for tab `page` (6..9); ships = shipsNow() list
  function GP.repaint(page, ships)
    local r = ROLE_OF[page]
    if not r then return end
    local pg = UI.index("Pnl_PageGroups")
    local gs = groups()
    S.rgSel = S.rgSel or {}
    local g = selG(r)
    local gi = g and S.rgSel[r] or nil
    local inG = {}
    if g then for _, id in ipairs(g.ids) do inG[id] = true end end
    local assigned, free = {}, {}
    local live = {}
    for _, s in ipairs(ships or {}) do
      live[s.id] = true
      if inG[s.id] then assigned[#assigned + 1] = s
      elseif OFFER[s.role] and FS.role_ok(s, r) then free[#free + 1] = s end
    end
    S.rgRowsA, S.rgRowsC = items(assigned), items(free)
    S.rgRowsG = {}
    for n, e in ipairs(RG.ofRole(gs, r)) do
      local c = 0
      for _, id in ipairs(e.g.ids) do if live[id] then c = c + 1 end end
      S.rgRowsG[n] = { k = "item", item = e.g, i = e.i, n = n, cnt = (next(live) and c or nil) }
    end
    UI.list{ key = "gpG", anchor = "Pnl_PageGroups", box = "Dyn_GpGroups", rows = S.rgRowsG, rowFn = paintGroup, bindFn = bindGroup }
    UI.list{ key = "gpA", anchor = "Pnl_PageGroups", box = "Dyn_GpAssigned", rows = S.rgRowsA, rowFn = function(rw, f) paintShip(rw, f, true) end, bindFn = bindShip(true, "rgRowsA") }
    UI.list{ key = "gpC", anchor = "Pnl_PageGroups", box = "Dyn_GpFree", rows = S.rgRowsC, rowFn = function(rw, f) paintShip(rw, f, false) end, bindFn = bindShip(false, "rgRowsC") }
    local RL = LU.rowLimits()   -- header cells of optional columns collapse with paintShip's row cells
    LU.applyHidden(api.setVis, pg, RL.hidden, LU.HEADS.groupAsg)
    LU.applyHidden(api.setVis, pg, RL.hidden, LU.HEADS.groupFree)
    UI.text(pg("Txt_GpAssignedTitle"), g and string.format("Group %d - %d %s", roleNo(gi), #assigned, #assigned == 1 and "ship" or "ships") or "No group selected")
    UI.text(pg("Txt_GpFreeTitle"), FREE_TITLE[r])
    local set = g and g.set or RG.new(r).set
    api.setVis(pg("Row_GpTgt"), r == "Haul" and 1 or 0)
    if r == "Haul" then
      UI.text(pg("Txt_GpTgtTitle"), "Route " .. tostring(set.rid))
    else
      UI.text(pg("Txt_GpTgtTitle"), TITLE[r])
      UI.sel_field(pg, "Sel_GpTgt", { get = function() local cg = selG(r); return cg and cg.target or RG.new(r).target end,
        display = function(v) return tgtText(r, v) end,
        open = function() openTarget(r) end, repaint = function() X.M.repaint() end })
      enable(pg("Sel_GpTgt"), g ~= nil)
    end
    local L = LETTER[r]
    for letter, list in pairs(FIELDS) do
      for _, f in ipairs(list) do
        local show = letter == L
        api.setVis(pg("Row_Gp" .. letter .. "_" .. f.k), show and 0 or 1)
        if show then paintField(pg, r, letter, f, g, gi) end
      end
    end
    UI.text(pg("Txt_GpStatus"), statusText(r, g, ships))
    local em = r == "Attack" and FS.emergency() or ""   -- SOS queue line, Attackers only, hidden when nothing is open
    UI.text(pg("Txt_AtkEmergency"), em); api.setVis(pg("Txt_AtkEmergency"), em ~= "" and 0 or 1)
    api.setVis(pg("Txt_GpNoShips"), (g and #g.ids == 0) and 0 or 1)
    UI.text(pg("Txt_GpMsg"), S.msg or "")
    enable(pg("Btn_GpStart"), g ~= nil)
    enable(pg("Btn_GpHold"), g ~= nil)
    enable(pg("Btn_GpEmpty"), g ~= nil)
    api.setVis(pg("Btn_GpRoute"), r == "Haul" and 0 or 1)   -- 'Edit route' is Haulers only
    api.setVis(pg("Bx_GpClutter"), r == "Clean" and 0 or 1)
    if r == "Clean" then paintClutter(pg) end
    api.setVis(pg("Bx_GpSectors"), r == "Attack" and 0 or 1)
    if r == "Attack" then paintSectors(pg) end
    for _, dr in ipairs({ "Haul", "Clean" }) do   -- avoid-danger rows (danger_ui.lua): this tab's pair only
      api.setVis(pg("Row_DgAvoid_" .. dr), r == dr and 0 or 1); api.setVis(pg("Row_DgLevel_" .. dr), r == dr and 0 or 1)
    end
    if r == "Haul" or r == "Clean" then UI.DGU.paint(pg, r) end
  end

  -- settings boxes -> the selected group (typed values, clamped by syncBox); returns the number of changes
  local function pollFields(page)
    local r = ROLE_OF[page]
    local L = r and LETTER[r]
    local g = r and selG(r)
    if not g or not L then return 0 end
    local pg = UI.index("Pnl_PageGroups")
    local n = 0
    for _, f in ipairs(FIELDS[L]) do
      local nm = L .. "_" .. f.k
      if f.kind == "edit" then
        local t = X.syncBox(pg, "Edt_Gp" .. nm, f, g.set[f.k])
        if t ~= nil then g.set[f.k] = t; n = n + 1 end
      elseif f.kind == "check" then
        local c = UI.read_check(pg, "Chk_Gp" .. nm)
        if c ~= nil and (c and 1 or 0) ~= (g.set[f.k] or 0) then g.set[f.k] = c and 1 or 0; n = n + 1 end
      end
    end
    if n > 0 then commit(g) end
    return n
  end

  function GP.poll(page)
    local r = ROLE_OF[page]
    local n = (r == "Haul" or r == "Clean") and UI.DGU.poll(UI.index("Pnl_PageGroups"), r) or 0
    return n + pollFields(page)
  end

  function GP.bind()
    S.rgGroups = nil   -- reloaded on the first paint of each open
    S.rgSel = S.rgSel or {}
    local pg = UI.index("Pnl_PageGroups")
    UI.bind_button(pg, "Btn_GpNew", function()
      local r = role()
      if not r then return end
      local gs = groups()
      local ng = RG.new(r)
      if r == "Haul" then   -- a new convoy gets its own route file (rid = next free number, 0 = the legacy FleetHaulRoute.txt)
        local top = 0
        for _, g in ipairs(gs) do if g.role == "Haul" and (tonumber(g.set.rid) or 0) > top then top = tonumber(g.set.rid) end end
        ng.set.rid = top + 1
      end
      gs[#gs + 1] = ng
      S.rgSel[r] = #gs
      save(); X.M.repaint()
    end)
    UI.bind_button(pg, "Btn_GpRoute", function()   -- Haulers: open the route editor for this convoy
      local g = selG("Haul")
      if not g then S.msg = "Select or create a group first"; X.M.repaint(); return end
      UI.routeOpen(g.set.rid)
    end)
    UI.bind_button(pg, "Btn_GpEmpty", function()
      local r = role()
      local g = r and selG(r)
      if not g then return end
      local ids = copy(g.ids)
      g.ids = {}
      save()
      if #ids > 0 then X.applyRole(ids, "None") else X.M.repaint() end
    end)
    UI.bind_button(pg, "Btn_GpStart", function()
      local r = role()
      local g = r and selG(r)
      if not g or #g.ids == 0 then return end
      local sec = r == "Attack" and tostring(g.target):match("^(%d+)$")
      FS.start(copy(g.ids)); S.msg = sec and ("Start sent, mission to sector " .. sec) or ("Start sent to " .. #g.ids .. " ships"); X.M.repaint()
    end)
    UI.bind_button(pg, "Btn_GpHold", function()
      local r = role()
      local g = r and selG(r)
      if not g or #g.ids == 0 then return end
      FS.hold(copy(g.ids)); S.msg = "Stop sent to " .. #g.ids .. " ships"; X.M.repaint()
    end)
    UI.bind_button(pg, "Btn_GpEmergencyStop", function() FS.emergency_stop(X.selIds()) end)
    UI.text(pg("Txt_GpEmergencyStop"), "EMERGENCY STOP")
    UI.bind_button(pg, "Btn_GpCPrev", function() S.gpClPage = (S.gpClPage or 1) - 1; X.M.repaint() end)
    UI.bind_button(pg, "Btn_GpCNext", function() S.gpClPage = (S.gpClPage or 1) + 1; X.M.repaint() end)
    UI.bind_button(pg, "Btn_AtkSecPrev", function() S.gpSecPage = (S.gpSecPage or 1) - 1; X.M.repaint() end)
    UI.bind_button(pg, "Btn_AtkSecNext", function() S.gpSecPage = (S.gpSecPage or 1) + 1; X.M.repaint() end)
    for i = 1, SEC_N do
      UI.bind_button(pg, "Btn_AtkSecScan_" .. i, function()
        local rows = FS.sector_danger() or {}
        local pgn = LU.pages(rows, SEC_N)[LU.clamp(S.gpSecPage or 1, #LU.pages(rows, SEC_N))]
        local rw = rows[pgn.a + i - 1]
        if not rw or pgn.a + i - 1 > pgn.b or SS.busy(FS.sector_scan_state()) then return end
        if not FS.sector_scan(rw.id) then S.msg = "Could not write SectorScanReq.txt"; S.hint = true end
        X.M.repaint()
      end)
    end
    UI.bind_button(pg, "Btn_GpCRefresh",function() S.gpClut = nil; X.M.repaint() end)
    for n = 1, CL_N do
      UI.bind_button(pg, "Btn_GpCGo_" .. n, function()   -- Clean here: the group's sector = this row; ships start now
        local rw = S.gpClSlice and S.gpClSlice[n]
        if not rw then return end
        local g = selG("Clean")
        if not g then S.msg = "Select or create a group first"; X.M.repaint(); return end
        g.target = tostring(rw.id)
        save()
        if #g.ids > 0 then
          push(g); FS.clean_go(copy(g.ids)); S.msg = "Cleaning " .. tostring(rw.name) .. " sent"
        else
          S.msg = "Target set. Add ships and press Start group"
        end
        X.M.repaint()
      end)
    end
  end

  return GP
end
