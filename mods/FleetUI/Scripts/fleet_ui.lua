-- Fleet window pages (tab 1 Fleet, 2 Role, 3 Escort; standalone window, see fleet_win.lua). Fleet-specific layout and wiring only.
-- Generic helpers: ui_core.lua. Layout/names: fleet-ui-widget-spec.md. Every command calls a named stub in fleet_stubs.lua.
local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
local UI = dofile(SRC .. "ui_core.lua")
local MC = dofile(SRC .. "mine_cfg.lua")
UI.R = dofile(SRC .. "renamer.lua")   -- dock/ship rename queue (MSCore exports), pending names
UI.DK = dofile(SRC .. "dock_model.lua")   -- field, not a local: the main chunk is at the 200-local limit
UI.ST = dofile(SRC .. "ship_tags.lua")   -- ore tag at the end of Mine ship names (field, not a local)
UI.JM = dofile(SRC .. "jobs_model.lua")   -- Mining jobs rows + role select-all rule (pure)
UI.SS = dofile(SRC .. "sscan_cfg.lua")   -- field (200-local limit): sector scan signature for the tick repaint
UI.SC = dofile(SRC .. "shipcfg.lua")   -- per-ship settings file codec (field, not a local: 200-local limit)
-- custom badge: ship has ANY key on its own layer (mine.* too, which SC.count/PAGES miss). One SC.read per 0.5 s, not per row.
do
  local doc, at
  function UI.custom(id)
    local now = os.clock()
    if not doc or now - at > 0.5 or now < at then doc, at = UI.SC.read(), now end
    local L = doc.ship and doc.ship[tostring(id)]
    return L ~= nil and next(L) ~= nil
  end
  function UI.cname(name, id) return UI.custom(id) and (tostring(name) .. "  (custom)") or name end
end
UI.CBP = dofile(SRC .. "combat_page.lua")   -- Combat settings tab (field, not a local: main chunk is at the 200-local limit); CBP.TAB must equal TAB_CMB
local HR = dofile(SRC .. "haul_route.lua")
local SEC = dofile(SRC .. "sectors.lua")
local EG = dofile(SRC .. "escort_groups.lua")
local FL = dofile(SRC .. "fleets.lua")
local FC = dofile(SRC .. "fleet_chips.lua")
local M = {}
local K = {}   -- constants and option lists (was top-level locals; keeps the main chunk under Lua's 200-local limit)
local api, FS
local S
K.DBG = dofile(SRC .. "fleet_config.lua").debug()   -- crash-hunt STEP journal: config debug_probes or Mods/MSFleet/dlls/debug_probes.txt (checked once at load)
local function probe(msg) pcall(function() print("[FleetUI] PROBE " .. tostring(msg) .. "\n") end) end
local function step(name) if K.DBG then pcall(function() print("[FleetUI] STEP " .. tostring(name) .. "\n") end) end end
K.TAB_FLEET, K.TAB_ROLE, K.TAB_ESC, K.TAB_GEN, K.TAB_CMB = 1, 2, 3, 4, 5
K.CLEAR = { R = 0, G = 0, B = 0, A = 0 }
K.GOLD = "#C38800"
-- role colours from spec section 0 (override fleet_stubs ROLES colours)
K.ROLE_COL = { Mine = "2EC92E", Haul = "2EC92E", Defend = "F2B01E", Attack = "E24B4B", Escort = "A56CE0", Clean = "2FA4A4", ["Mining mod"] = "4FC3C3", None = "9A9A9A" }
M.CARD_ROLES = { "Defend", "Haul", "Attack", "Escort" }
M.MINE_BLOCKED_TEXT = "Mining mod is handling mining"   -- shown instead of the Mine role while the standalone mining mod is online
-- ShipControl owner token of ships the standalone mining mod drives (Fleet reads the owner through ShipControl only, never the other mod's files)
M.OWNER_MINING = "mining"
K.MINING_ROLE = "Mining mod"   -- read-only display role + virtual filter chip; never written to FleetRoles.txt
M.OWNED_TEXT = "Owned by the standalone Mining mod"
M.ROLE_LOCKED_TEXT = "Role cannot be changed: this ship is being handled by the standalone Mining mod."
M.ROLE_BADGE_MOD = "Mod"   -- list-row badge caption only (full "Mining mod" stays in group header, chip, filter)
M.MINING_FLEET = "@mining"
M.ROLE_ALL = { "Mine", "Haul", "Defend", "Attack", "Escort" }   -- sub-tab order
K.RNAME = { Mine = "Miner", Haul = "Hauler", Defend = "Defender", Attack = "Attacker", Clean = "Cleaner" }   -- display names only; ids / files / commands keep Mine/Haul/Defend/Attack
local function rname(r) return K.RNAME[r] or r end
local function rbadge(r) if r == K.MINING_ROLE then return M.ROLE_BADGE_MOD end return rname(r) end
K.TITLES = { Mine = "Role: Miner", Haul = "Role: Hauler", Defend = "Role: Defender", Attack = "Role: Attacker", Escort = "Role: Escort (set up on the Escort tab)" }
M.FIELD_PREFIX = { Defend = "D", Haul = "H", Attack = "A", Escort = "E" }
K.PILOT_TEXT = "Selected ship is the one you are piloting. Select another ship."
K.CAPTAIN = "captain"                                        -- Follow option id for "You (Captain)" (ship ids are strings, never this)
K.DEF_DIST = 500                                             -- Distance default (metres), option ids = metres
K.DIST = { { 200, "Close, 200 m" }, { 500, "Medium, 500 m" }, { 1000, "Far, 1000 m" } }
M.ESC_DIST_DEF = 300

-- every find() name used in this file (spec sections 2-4). scripts/*.py must generate each one.
M.NAMES = {
  "Pnl_FlLoading", "Txt_FlLoading", "Box_WinW", "Sz_WinVirt",
  "Pnl_Route", "Btn_RtOutside", "Btn_RtClose", "Txt_RtTitle", "Btn_RtDone", "Btn_EsStart", "Btn_EsStop", "Btn_RlMDockHdr_1",
  "PageSwitcher", "Btn_FlClose", "Btn_TabFleet", "Btn_TabRole", "Btn_TabEscort", "Txt_TabFleet", "Txt_TabRole", "Txt_TabEscort",
  "Pnl_PageFleet", "Pnl_PageRole", "Pnl_PageEscort", "Btn_TabCombat", "Txt_TabCombat", "Pnl_PageCombat",
  "Pnl_Modal", "Txt_ModalTitle", "Btn_ModalClose", "Btn_ModalOutside", "Opt_Modal_1", "Txt_ModalC1_1", "Edt_ModalSearch", "Img_ModalIcon_1",
  "Btn_FlEmergencyStop", "Btn_FlStart", "Btn_FlUndock", "Btn_FlRefuel",
  "Txt_FlMainTitle",
  "Btn_FlClsAll", "Btn_FlClsMiner", "Btn_FlClsHauler", "Btn_FlClsFighter", "Btn_FlClsFrigate", "Btn_FlClsCapital",
  "Txt_FlClsCntAll", "Txt_FlClsCntMiner", "Txt_FlClsCntHauler", "Txt_FlClsCntFighter", "Txt_FlClsCntFrigate", "Txt_FlClsCntCapital",
  "Bdr_FlClsSelAll", "Bdr_FlClsSelMiner", "Bdr_FlClsSelHauler", "Bdr_FlClsSelFighter", "Bdr_FlClsSelFrigate", "Bdr_FlClsSelCapital",
  "Bdr_FlSelBar", "Txt_FlSelCount", "Btn_FlSelAll", "Btn_FlUnselAll", "Btn_FlFleetsWin", "Txt_FlFleetsWin",
  "Sz_FlChips", "Row_FlChips", "Btn_FlChipAll", "Txt_FlChipAll", "Btn_FlChipNone", "Txt_FlChipNone", "Btn_FlChipMore", "Txt_FlChipMore",
  "Sz_FlBar", "Row_FlGroup", "Sz_FlPill1", "Txt_FlPill1", "Sz_FlPill2", "Txt_FlPill2",
  "Btn_FlChip_1", "Txt_FlChip_1", "Btn_FlChip_2", "Txt_FlChip_2", "Btn_FlChip_3", "Txt_FlChip_3", "Btn_FlChip_4", "Txt_FlChip_4", "Btn_FlChip_5", "Txt_FlChip_5",
  "Btn_FlChip_6", "Txt_FlChip_6", "Btn_FlChip_7", "Txt_FlChip_7", "Btn_FlChip_8", "Txt_FlChip_8", "Btn_FlChip_9", "Txt_FlChip_9", "Btn_FlChip_10", "Txt_FlChip_10",
  "Row_FlListScroll", "Btn_FlPgPrev", "Btn_FlPgNext", "Txt_FlPgInfo", "Btn_FlPgPrev_Sz", "Btn_FlPgNext_Sz", "Sz_FlPgInfo",
  "Dyn_FlList", "Pnl_FlEmpty", "Btn_FlRecall", "Btn_FlHold2", "Btn_FlDockBtn", "Btn_FlSend",
  "Fg_Root", "Btn_FgHdr", "Sz_FgArrowOpen", "Sz_FgArrowShut", "Txt_FgName", "Txt_FgSummary", "Fr_RowFrame", "Bdr_FrSelOn", "Img_FrHolo",
  "Txt_FrName", "Bdr_FrChip", "Txt_FrRole", "Txt_FrDoing", "PB_FrHull", "Txt_FrHullPct",
  "PB_FrCargo", "Txt_FrCargoPct", "Txt_FrNoCargo",
  "Txt_FlFollowName", "Sel_FlFollow", "Txt_SelFlFollow", "Sel_FlDist", "Txt_SelFlDist", "Btn_FlStopAll",
  "Dyn_FlEscGroups", "Btn_FlEscNew", "Sz_FlEscGroups", "Sb_FlEscGroups", "Bx_FlFollowing", "Sel_FlForm", "Txt_SelFlForm", "Txt_FlStopAll",
  "Bdr_EgRoot", "Row_EgRow", "Btn_EgPick", "Txt_EgName", "Btn_EgDel", "Txt_EgDel",
  "Dyn_FlTargets", "Txt_FlAssignedTitle", "Dyn_FlAssigned", "Dyn_FlFree", "Sz_FlAsgHHull", "Sz_FlAsgHDist", "Sz_FlFreeHHull", "Sz_FlFreeHDist",
  "Bdr_FlActionBar",
  "Img_FeHolo", "Txt_FeName", "Bdr_FeChip", "Txt_FeRole", "Txt_FeDoing", "PB_FeHull", "Txt_FeHullPct",
  "Txt_FeDist", "Btn_FeLog", "Txt_FeLog", "Btn_FeCog", "Btn_FeAction", "Img_FtHolo", "Txt_FtName", "Btn_FtPick",
  "Pnl_RlDefend", "Pnl_RlHaul", "Pnl_RlAttack", "Pnl_RlEscort", "Btn_RlRecall", "Btn_RlHold", "Btn_RlDefault",
  "Pnl_RlMine", "Btn_RlMAddDock", "Btn_RlMDockStation", "Txt_RlMDockStation", "Btn_RlMDockPrev", "Btn_RlMDockNext", "Img_RlMFuelHydrogen", "Img_RlMFuelWarp", "Img_RlMFuelDeuterium", "Chk_RlDFight", "Chk_RlAFight",
  "Btn_RlTabMine", "Btn_RlTabHaul", "Btn_RlTabDefend", "Btn_RlTabAttack", "Btn_RlTabEscort",
  "Ovl_MineBlock", "Txt_MineBlock", "Txt_RlTabMine", "Txt_RlTabHaul", "Txt_RlTabDefend", "Txt_RlTabAttack", "Txt_RlTabEscort",
  "Btn_RlEmergencyStop", "Txt_RlEmergencyStop", "Btn_EsEmergencyStop", "Txt_EsEmergencyStop", "Btn_EsUnselectTarget", "Txt_EsUnselectTarget",
  "Edt_RlASearchKm", "Txt_FlEscEmpty", "Edt_FlTgtSearch", "Btn_FlTgtPrev", "Btn_FlTgtNext", "Txt_FlTgtPage",
  "Sel_RlDAnchor", "Edt_RlDRadius", "Edt_RlDGiveUp", "Edt_RlDFlee", "Sel_RlDPick", "Chk_RlDReturn",
  "Chk_RlHRepeat",
  "Sel_RlASearch", "Sel_RlAPick", "Edt_RlAFlee", "Sel_RlAIdle",
  "Sel_RlEFollow", "Sel_RlESlot",
  "Btn_TabHaul", "Txt_TabHaul", "Btn_TabAttack", "Txt_TabAttack", "Btn_TabDefend", "Txt_TabDefend", "Btn_TabClean", "Txt_TabClean", "Pnl_PageGroups", "Sz_RlSubTabs",
  "Btn_RlHAddStep", "Btn_RlHClear", "Txt_RlHClear", "Txt_RlHStepCount", "Row_RlHStep_1", "Bdr_RlHStepBg_1", "Txt_RlHStepNo_1", "Sel_RlHStepDock_1", "Sel_RlHStepAct_1", "Sel_RlHStepItem_1",
  "Img_RlHStepItemImg_1", "Edt_RlHStepAmt_1", "Btn_RlHStepIf_1", "Txt_RlHStepIf_1", "Txt_RlHStepSum_1", "Btn_RlHStepUp_1", "Btn_RlHStepDn_1", "Btn_RlHStepDel_1",
  "Pnl_RlHCond", "Btn_RlHPgUp", "Btn_RlHPgDn", "Txt_RlHPage",
  "Pnl_Cond", "Btn_CdOutside", "Txt_CdTitle", "Btn_CdClose", "Txt_CdHelp", "Txt_CdSummary", "Txt_CdEmpty", "Sb_CdScroll", "Col_CdRows", "Btn_CdAdd", "Txt_CdCount",
  "Sel_CdMode", "Txt_SelCdMode", "Edt_CdMin", "Btn_CdCancel", "Btn_CdSave",
  "Row_CdRow_1", "Btn_CdConn_1", "Txt_CdConn_1", "Sel_CdSubj_1", "Txt_SelCdSubj_1", "Sel_CdItem_1", "Txt_SelCdItem_1", "Img_CdItemImg_1",
  "Sel_CdOp_1", "Txt_SelCdOp_1", "Edt_CdVal_1", "Txt_CdUnit_1", "Btn_CdDel_1",
  "Pnl_Sector", "Btn_SecOutside", "Btn_SecClose", "Edt_SecSearch", "Txt_SecEmpty", "Sz_SecList", "Opt_Sec_1", "Bdr_SecCur_1", "Txt_SecName_1", "Txt_SecId_1",
  "Txt_SecDist_1", "Row_SecOres_1", "Img_SecOre_1_1",
  "Sel_RlMBelt",
  "Txt_EsMsg", "Fe_Root", "Btn_Cog", "Pnl_Settings", "Btn_StClose", "Btn_StOutside", "Btn_StTsMinus", "Btn_StTsPlus", "Txt_StTsVal", "Btn_StCombat", "Sc_TextSize",
  "Txt_FeAction", "Txt_FtPick", "Edt_RlEDist", "Chk_RlEWarp",
  "Btn_FlPill1", "Btn_FlPill2", "Pnl_PillMenu", "Btn_PmOutside", "Txt_PmTitle", "Btn_PmClose", "Txt_PmHint", "Txt_PmEmpty", "Col_PmRows",
  "Row_PmRow_1", "Txt_PmName_1", "Btn_PmDel_1", "Img_PmDelImg_1", "Row_PmRow_12", "Txt_PmName_12", "Btn_PmDel_12", "Img_PmDelImg_12",
  "Btn_FrSel", "Btn_FrRole", "Sz_FlAdd", "Btn_FlAdd", "Txt_FlAdd", "Btn_FrDetails", "Txt_FrDetails", "Btn_FrCog",
  "Til_DetC_1", "Img_DetCI_1", "Txt_DetCA_1", "Row_DetG_1", "Bdr_DetCS_1", "Txt_ModalEmpty", "Sz_ModalList",
  "Pnl_Detail", "Txt_DetTitle", "Btn_DetClose", "Img_DetHolo", "Txt_DetName", "Bdr_DetChip", "Txt_DetRole",
  "Txt_DetSpeed", "Txt_DetDoing", "PB_DetPower", "Txt_DetPowerPct", "Txt_DetLowPower", "PB_DetHull", "Txt_DetHullPct",
  "PB_DetShield", "Txt_DetShieldPct", "PB_DetCargo", "Txt_DetCargoPct", "Txt_DetNoCargo", "Txt_DetFuel",
  "Txt_DetLog_1", "Txt_DetLog_2", "Txt_DetLog_3", "Txt_DetLog_4", "Txt_DetLog_5",
  "Txt_DetLog_6", "Txt_DetLog_7", "Txt_DetLog_8", "Txt_DetLog_9", "Txt_DetLog_10",
  "Btn_DetLogToggle", "Col_DetLogBody", "Txt_DetLogChev",
  "Btn_TabGeneral", "Txt_TabGeneral", "Pnl_PageGeneral", "Btn_GnEmergencyStop", "Txt_GnEmergencyStop",
  "Btn_FlUnload", "Txt_FlUnload", "Btn_FlPark", "Txt_FlPark", "Btn_FlWarpSector", "Txt_FlWarpSector",
  "Btn_FlWarpGo", "Txt_FlWarpGo", "Btn_FlWarpAbort", "Txt_FlWarpAbort",
  "Chk_FgSelect", "Txt_FgSelLbl",
  "Pnl_RlMDockEdit", "Btn_DeOutside", "Txt_DeTitle", "Btn_DeClose", "Txt_DeCur", "Txt_DeNew", "Chk_DeOre_1", "Chk_DeOre_9", "Txt_DeOreLbl_1", "Txt_DeOreLbl_9",
  "Chk_DeMisc", "Chk_DePark", "Chk_DeRefuel", "Chk_DeHydrogen", "Chk_DeDeuterium", "Chk_DeWarp", "Chk_DeAutoFilter", "Row_DeAuto", "Btn_DeAdv", "Txt_DeAdv", "Row_DeAdvBody", "Btn_DeKind", "Txt_DeKind",
  "Btn_DeApply", "Btn_DeCancel", "Btn_DeRepick", "Btn_DeDelete", "Txt_DeDelete",
  "Pnl_Reason", "Btn_RsOutside", "Bx_Rs", "Txt_RsTitle", "Btn_RsClose", "Txt_RsLine_1", "Txt_RsLine_8",
  "Btn_FrLog", "Txt_FrLog", "Pnl_Log", "Btn_LgOutside", "Bx_Lg", "Txt_LgTitle", "Btn_LgClose", "Sb_LgBody", "Txt_LgLine_1", "Txt_LgLine_30",
  "Btn_DetOutside",
}

-- static role option lists (stored value = option id)
K.PICK_OPTS = { { id = "closest", text = "Closest first" }, { id = "farthest", text = "Farthest first" }, { id = "attacker", text = "The one attacking us" },
  { id = "lowhull", text = "Lowest hull first" }, { id = "highhull", text = "Highest hull first" } }
K.IDLE_OPTS = { { id = "hold", text = "Hold position" }, { id = "dock", text = "Return to dock" }, { id = "follow", text = "Follow me" },
  { id = "center", text = "Return to group center" } }
K.FORM_OPTS = { { id = "diamond", text = "Diamond" }, { id = "circle", text = "Circle" }, { id = "arrow", text = "Arrow (wedge)" },
  { id = "line", text = "Line abreast" }, { id = "column", text = "Column (single file)" }, { id = "box", text = "Box" }, { id = "free", text = "Free (loose cloud)" } }
K.STANCE_OPTS = { { id = "stay", text = "Stay in formation" }, { id = "break", text = "Break formation" } }
K.EMER_OPTS = { { id = 0, text = "Off" }, { id = 1, text = "On" } }   -- Attack group: On = answers SOS calls
K.COOP_OPTS = { { id = 0, text = "Independent" }, { id = 1, text = "Help" } }   -- Attack group: Help = join teammates' fights
M.WARP_OPTS = { { id = 0, text = "Never" } }
for _, v in ipairs({ 1, 2, 3, 5, 10, 15, 20, 30, 50, 100 }) do M.WARP_OPTS[#M.WARP_OPTS + 1] = { id = v, text = v .. " km" } end
M.FLEE_OPTS = { { id = 0, text = "Never" } }
for v = 10, 90, 10 do M.FLEE_OPTS[#M.FLEE_OPTS + 1] = { id = v, text = v .. " %" } end
M.LITE_OPTS = { { id = 0, text = "Off" } }
for _, v in ipairs({ 1, 2, 3, 5 }) do M.LITE_OPTS[#M.LITE_OPTS + 1] = { id = v, text = v .. " km" } end

-- role-page fields (one table drives the four cards). k = sel|edit|check, key = stub arg name, num = number box, def = default
K.FIELDS = {
  Defend = {
    { n = "Sel_RlDAnchor", k = "sel", src = "anchor", empty = "No anchor yet. Anchors are your stations and ships: build a station, then pick it here.", key = "anchor", title = "Anchor" },
    { n = "Edt_RlDRadius", k = "edit", key = "R", num = true, def = 15, min = 0 },
    { n = "Edt_RlDGiveUp", k = "edit", key = "giveup", num = true, def = 25, min = 0 },
    { n = "Chk_RlDFight", k = "check", key = "fight" },
    { n = "Edt_RlDFlee", k = "edit", key = "flee", num = true, def = 30, min = 0, max = 100 },
    { n = "Sel_RlDPick", k = "sel", opts = K.PICK_OPTS, key = "pick", title = "Pick target", def = "closest" },
    { n = "Chk_RlDReturn", k = "check", key = "return" },
  },
  Haul = {
    -- the route editor (steps, Repeat) lives in paintHaul / haul_route.lua
  },
  Attack = {
    { n = "Sel_RlASearch", k = "sel", src = "sector", key = "search", title = "Search area", def = "whole" },
    { n = "Edt_RlASearchKm", k = "edit", key = "searchKm", num = true, def = 30, min = 1, max = 1000 },
    { n = "Sel_RlAPick", k = "sel", opts = K.PICK_OPTS, key = "pick", title = "Pick target", def = "closest" },
    { n = "Chk_RlAFight", k = "check", key = "fight" },
    { n = "Edt_RlAFlee", k = "edit", key = "flee", num = true, def = 30, min = 0, max = 100 },
    { n = "Sel_RlAIdle", k = "sel", opts = K.IDLE_OPTS, key = "idle", title = "When no enemies", def = "hold" },
  },
  Escort = {
    { n = "Sel_RlEFollow", k = "sel", src = "ships", empty = "No ships to follow yet.", key = "follow", title = "Follow" },
    { n = "Sel_RlESlot", k = "sel", opts = K.FORM_OPTS, key = "formation", title = "Formation", def = "diamond" },
    { n = "Edt_RlEDist", k = "edit", key = "dist", num = true, def = M.ESC_DIST_DEF, min = 0 },
    { n = "Chk_RlEWarp", k = "check", key = "warp" },
  },
}

-- RULE: never store a widget handle in S, a closure, or any table that outlives one tick unless M.close clears it (stale handle = native AV).
local function fresh()
  return { sel = {}, fold = {}, rv = {}, rowsF = {}, rowsA = {}, rowsC = {}, rowsT = {}, rowsG = {}, escGroups = nil, escSel = nil, holoPending = false, painted = {}, iconMiss = {},
    mine = { ov = {}, pend = {}, store = {}, wAt = 0, at = 0 }, cargoSig = nil, cargoPending = false, secs = nil, secsAt = 0, roles = nil, route = nil, routeRep = false, routeLoaded = false, routeDirty = false, routeAt = 0, haulOff = 0, cd = nil, pm = nil, logOpen = false, cargoScroll = nil, filterGen = 0, hint = nil,
    fleets = {}, fleetAt = 0, fleetSig = "", fleetCaps = { read = false, write = false }, fleetMap = {}, fleetFilter = nil, fleetRenaming = false, fleetName = nil,
    holoApplied = setmetatable({}, { __mode = "k" }), iconApplied = setmetatable({}, { __mode = "k" }),
    entF = setmetatable({}, { __mode = "k" }), entE = setmetatable({}, { __mode = "k" }), follow = nil, dist = nil, cur = nil,
    escMembers = nil, escMsg = nil, setOpen = false, setVal = false, itemTries = 0, itemsGiveUp = false, fpage = 1, fN = 14,
    page = nil, dockStation = "all", rlRole = "Mine", diag = setmetatable({}, { __mode = "k" }), ndiag = 0, roleSel = nil, etarget = nil, sig = nil, tAt = 0 }
end
S = fresh()
local LU = dofile(SRC .. "listutil.lua")
local SE = dofile(SRC .. "session.lua")
K.SESSION = {}   -- module level: survives M.close / onClose / fresh() / F5 reopen; cleared only by script reload (game restart). ids/keys/numbers only, NEVER a widget handle
local function saveSession() SE.snapshot(S, K.SESSION) end
M.saveSession = saveSession
function M.restore() if SE.restore(S, K.SESSION) then step("session restore page=" .. tostring(K.SESSION.page)) end end
function M.startTab() return K.SESSION.page or 1 end

function K.hullColour(p) return (p and p < 30) and "FFCC33" or "6AA8FF" end
local function setBrush(o, hex) local c = UI.col(hex); if c and api.ok(o) then pcall(function() o:SetBrushColor(c) end) end end
local function bgOf(o, hex) local c = UI.col(hex); if c and api.ok(o) then pcall(function() o:SetBackgroundColor(c) end) end end
-- MSCore texture is valid only until it re-renders: ask on every paint, apply, never store. 'pending' = retried from tick.
function K.setTex(img, tex)
  local s = pcall(function() img:SetBrushFromTexture(tex, true) end)
  if s then UI.imgtint(img, "#FFFFFF") end
  return s
end
-- hologram refresh is OFF (MSCore decision): never pass refresh_ok; ttl 1e9 = never due.
local function holoOpts() return { ttl = 1e9 } end
-- apply only on change: S.holoApplied maps image -> ship id (never a texture)
-- one ask per ship id per top-level paint; handles live only inside that paint (reset by beginPaint, never kept across ticks, never in S)
K.paintTex, K.paintWhy = {}, {}
K.paintDepth = 0   -- >0 only inside a top-level paint entry; outside, holo() asks directly and caches nothing
local function beginPaint() K.paintDepth = K.paintDepth + 1; if K.paintDepth == 1 then K.paintTex, paintWhy = {}, {} end end
local function endPaint() K.paintDepth = math.max(0, K.paintDepth - 1); if K.paintDepth == 0 then K.paintTex, paintWhy = {}, {} end end
-- run an entry body inside a paint; an error in the body still ends the paint
local function withPaint(fn, ...)
  beginPaint()
  local r = table.pack(pcall(fn, ...))
  endPaint()
  if not r[1] then error(r[2], 0) end
  return table.unpack(r, 2, r.n)
end
local function holo(img, id)
  if not api.ok(img) or id == nil then return end
  if S.holoApplied[img] == id then return end
  local tex, why
  if K.paintDepth > 0 and K.paintTex[id] ~= nil then
    step("holo reuse paint id=" .. tostring(id))
    tex, why = K.paintTex[id] or nil, K.paintWhy[id]
  else
    step("holo ask id=" .. tostring(id))   -- no FleetUI throttle: MSCore paces creation itself (2 per 0.25 s); pending = retried by tick
    tex, why = api.shipHolo(id, holoOpts())
    step("holo result id=" .. tostring(id) .. " valid=" .. tostring(api.ok(tex)) .. " why=" .. tostring(why))
    if K.paintDepth > 0 then K.paintTex[id] = tex or false; K.paintWhy[id] = why end
  end
  if api.ok(tex) then
    step("holo apply id=" .. tostring(id))
    if K.setTex(img, tex) then S.holoApplied[img] = id end
  elseif why == "pending" then S.holoPending = true end
end
local function pct(v) return v and (tostring(v) .. "%") or "-" end
-- Distance cell: metres from ShipDist.txt -> '532 m' / '1.4 km' / '33 km'; -2 other system, nil/-1 unknown
local function distText(s)
  local d = s.dist
  if d == -2 then return "other sector" end
  if not d or d < 0 then return "-" end
  if d < 1000 then return string.format("%d m", d) end
  if d < 10000 then return string.format("%.1f km", d / 1000) end
  return string.format("%d km", math.floor(d / 1000 + 0.5))
end
local function hsPct(s) return "H " .. (s.hull and (s.hull .. "%") or "--") .. "  S " .. (s.shield and (s.shield .. "%") or "--") end

-- 'Doing now' text: a ship that is mining and has a Fleet assignment shows "Mining [ORE]"; everything else keeps its status text
local function doingText(s)
  local a = s.assign
  local st = tostring(s.status or "")
  if s.atk and (s.role == "Attack" or s.role == "Defend") then
    local d, n = s.atk.detail or "", s.atk.note or ""
    if d ~= "" then return d end
    return n:sub(1, 1):upper() .. n:sub(2)
  end
  if s.role == "Clean" then return UI.JM.clean_text(st, s.detail) or UI.JM.status_text(st, nil, "Mine", nil, { handled = s.handled, purpose = s.purpose, detail = s.detail }) end
  if s.role == "Mine" then return UI.JM.status_text(st, a and UI.ST.key_of_label(a.ore), s.role, a, { handled = s.handled, purpose = s.purpose, detail = s.detail }) end
  if s.role == K.MINING_ROLE and (st == "" or st == "-") then return "Run by the Mining mod" end
  return st
end
local function assignSig(s) local a = s.assign; return a and (tostring(a.ore) .. ":" .. tostring(a.dockId) .. ":" .. tostring(a.dockName)) or "-" end

-- FleetRoles.txt (id|role): roles the engine does not know (Haul/Defend/Attack/Escort). Loaded once per open, NEVER pruned on load
local function rolesEnsure()
  if not S.roles then
    local okr, r = pcall(FS.roles_load)
    S.roles = (okr and type(r) == "table") and r or {}
  end
  return S.roles
end

local escEnsure   -- defined with the Escort page code below

-- Doing text of an escort ship: "Escorting Captain (<ship>) - holding"; a ship target reads "Escorting <name>"
local function escortText(g, e, names)
  local who
  if g.target == K.CAPTAIN then
    local tn = e and names[tostring(e.tsid)]
    who = "Captain" .. (tn and (" (" .. tn .. ")") or "")
  else who = names[tostring(g.target)] or tostring(g.target) end
  local st = e and e.state or ""
  local det = (e and e.detail and e.detail ~= "") and e.detail or nil
  if st == "refuelling" then return "Refuelling before escort" .. (det and (" (" .. det .. ")") or "") end
  if st == "undocking" then return "Undocking to escort " .. who end
  if st == "blocked" then return "Escort blocked: " .. (det or "?") end
  if st == "following" then return "Following " .. who .. (det and (" - " .. det) or "") end
  if st == "defending" then return "Defending dock" end
  local tail = st == "paused" and " - paused (press Start)" or (st ~= "" and (" - " .. st) or "")
  return "Escorting " .. who .. tail
end

-- ship list from the stub provider
local function shipsNow()
  local st = FS.get_state() or {}
  local src = st.ships or {}
  local names = {}
  for _, s in ipairs(src) do names[tostring(s.id)] = s.name end
  local out = {}
  for _, s in ipairs(src) do
    local id = tostring(s.id)
    local role = s.role or "None"
    local pd = S.pendRole and S.pendRole[id]   -- optimistic role after a click, until FleetShips.txt (10 s log interval) shows it or 20 s pass
    if pd then
      pd.from = pd.from or role   -- engine role when first seen after the click
      if role == pd.role or (pd.role ~= "Mine" and pd.from == "Mine" and role ~= "Mine") then probe(string.format("role seen in FleetShips id=%s role=%s dt=%.2f", id, role, os.clock() - pd.t)); S.pendRole[id] = nil
      elseif os.clock() - pd.t > 20 then probe("role pending expired id=" .. id); S.pendRole[id] = nil
      else
        if not pd.shown then pd.shown = true; probe(string.format("role first repaint id=%s role=%s dt=%.2f", id, pd.role, os.clock() - pd.t)) end
        role = pd.role
      end
    end
    local ur = rolesEnsure()[id]
    if ur and (role == "None" or ur == "Clean") then role = ur end   -- engine Mine wins, except a Cleaner (ship_enable keeps it engine-Mine)
    if role ~= "Mine" and EG.groupOf(escEnsure(), id) and tostring(s.owner) ~= M.OWNER_MINING then role = "Escort" end
    local owned = tostring(s.owner) == M.OWNER_MINING
    if owned then role = K.MINING_ROLE end   -- stale-free: recomputed from the owner on every read
    local gi = (role == "Escort") and EG.groupOf(escEnsure(), id) or nil
    out[#out + 1] = { id = id, name = s.name or id, role = role,
      status = gi and escortText(escEnsure()[gi], s.esc, names) or (s.status_text or ""),
      assign = s.assign, handled = s.handled, purpose = s.purpose, detail = s.detail, can_mine = s.can_mine, owner = s.owner, caps = s.caps, cargo = s.cargo, hull = s.hull, shield = s.shield, sel = S.sel[id] == true,
      escState = s.esc and s.esc.state or "", dist = s.dist, rmask = s.rmask, rscan = s.rscan, atk = s.atk }
  end
  return out
end

local function idsOf(ships)
  local ids = {}
  for _, s in ipairs(ships) do if s.sel then ids[#ids + 1] = s.id end end
  return ids
end

function K.firstSel(ships)
  for _, s in ipairs(ships) do if s.sel then return s end end
end

-- names of the ids' ships that the engine says cannot take role (RoleAvail mask, FS.role_ok)
local function roleBlocked(ids, role)
  local set, names = {}, {}
  for _, id in ipairs(ids) do set[tostring(id)] = true end
  for _, s in ipairs(shipsNow()) do
    if set[s.id] and not FS.role_ok(s, role) then names[#names + 1] = s.name end
  end
  return names
end

-- true when any of the ids' ships has no RoleAvail row yet (rscan), so the weapon check is not known
local function anyScanning(ids)
  local set = {}
  for _, id in ipairs(ids) do set[tostring(id)] = true end
  for _, s in ipairs(shipsNow()) do if set[s.id] and s.rscan then return true end end
  return false
end

local function roleOpts(ids)
  local o = {}
  for _, r in ipairs(FS.ROLES) do
    local opt = { id = r.name, text = rname(r.name) }
    if (r.name == "Defend" or r.name == "Attack") and #roleBlocked(ids, r.name) > 0 then opt.off = true; opt.sub = "needs a weapon" end
    if r.name == "Clean" and #roleBlocked(ids, "Clean") > 0 then opt.off = true; opt.sub = "needs a tractor" end
    if opt.off and anyScanning(ids) then opt.sub = "scanning..." end
    o[#o + 1] = opt
  end
  return o
end

-- ===== game fleets (MSCore via FS; read at most every 3 s while the Fleet tab shows, only from repaintFleet / tick) =====
function K.fleetFind(id)
  for _, f in ipairs(S.fleets) do if f.id == id then return f end end
end
local function fleetsRefresh(force, fresh)
  if S.page ~= K.TAB_FLEET then return end
  if not force and os.clock() - S.fleetAt < 3 then return end
  S.fleetAt = os.clock()
  local okl, list = pcall(FS.fleets_list, fresh == true)
  local okc, caps = pcall(FS.fleets_caps)
  list = (okl and type(list) == "table") and list or {}
  S.fleetCaps = (okc and type(caps) == "table") and caps or { read = false, write = false }
  S.fleets = list
  local oka, ac = pcall(FS.fleet_assign_caps)
  local acs = oka and tostring(ac) or "off:error"
  if acs ~= S.assignCaps then S.assignCaps = acs; S.sig = nil end   -- caps change repaints (dim state)
  S.fleetAssignCaps = oka and ac or nil   -- cached for the rows' '+' button (no native call per row)
  S.fleetReads = (S.fleetReads or 0) + 1
  S.fleetMap = FL.by_ship(list)   -- before the virtual chip: no fleet pill / fleet menu for it
  local mids = {}
  for _, sh in ipairs((FS.get_state() or {}).ships or {}) do if tostring(sh.owner) == M.OWNER_MINING then mids[#mids + 1] = tostring(sh.id) end end
  if #mids > 0 then list[#list + 1] = { id = M.MINING_FLEET, name = K.MINING_ROLE, ships = mids, virtual = true } end
  local sg = FL.sig(list)
  if sg ~= S.fleetSig then S.fleetSig = sg; S.filterGen = S.filterGen + 1; S.sig = nil end
  local ff = S.fleetFilter
  if ff and ff.kind == "fleet" and (#list > 0 or (S.fleetReads or 0) >= 3) and not K.fleetFind(ff.id) then S.fleetFilter = nil; S.filterGen = S.filterGen + 1; S.sig = nil end
end
-- after a fleet write the game applies the command within a frame or two: re-read + repaint a few times quickly (no 3 s wait)
function K.fleetsBurst()
  for _, ms in ipairs({ 150, 400, 900 }) do
    pcall(ExecuteWithDelay, ms, function() pcall(ExecuteInGameThread, function() fleetsRefresh(true, true); S.painted.pm = nil; M.repaint() end) end)
  end
end
-- ships of the active fleet filter (nil filter = all ships)
local function inFilter(ships)
  local ff = S.fleetFilter
  if not ff then return ships end
  local out = {}
  if ff.kind == "fleet" then
    local f = K.fleetFind(ff.id)
    if not f then return ships end
    local set = {}
    for _, id in ipairs(f.ships) do set[id] = true end
    for _, s in ipairs(ships) do if set[s.id] then out[#out + 1] = s end end
  else
    for _, s in ipairs(ships) do if not S.fleetMap[s.id] then out[#out + 1] = s end end
  end
  return out
end

-- bulk actions hit all selected ships (inside the group filter)
-- ALL ticked ships, including ones the fleet filter hides (selection persists across filter changes)
local function selIds() return idsOf(shipsNow()) end

-- escort_set second arg: always this shape
function K.escortArgs() return { follow = S.follow, dist = S.dist or K.DEF_DIST } end

-- ===== Fleet overview list: group header entries (Fg_Root shown) + ship entries (Fr_RowFrame shown) =====
local function paintRow(r, f, i, entry)
  local hdr = r.k == "hdr"
  -- signature skip: a pooled entry whose content is unchanged is not touched (fewer native calls). Fleet rows only.
  local sg
  if hdr then
    sg = table.concat({ "H", r.name, r.count, tostring(r.folded), tostring(r.allsel) }, "|")
  else
    local s = r.item
    local applied = S.holoApplied[f("Img_FrHolo")] == s.id
    sg = table.concat({ tostring(s.id), s.sel and 1 or 0, tostring(s.role), tostring(s.status), tostring(s.hull), tostring(s.shield),
      tostring(s.cargo), tostring(s.owner), assignSig(s), applied and 1 or 0, S.filterGen, S.fleetSig, tostring(S.fleetAssignCaps) }, "|")
    if not applied then sg = nil end   -- hologram still wanted: keep retrying
  end
  if entry and sg and S.painted[entry] == sg then return end
  if entry then S.painted[entry] = sg end
  local rid = tostring(r.item and r.item.id or r.name)
  step("row i=" .. tostring(i) .. " id=" .. rid)
  local function st(call) if K.DBG then step("paintRow " .. rid .. " " .. call) end end   -- logged BEFORE the native-touching group: a crash log names the call
  st("start")
  st("setVis")
  api.setVis(f("Fg_Root"), hdr and 0 or 1)
  api.setVis(f("Fr_RowFrame"), hdr and 1 or 0)
  if hdr then
    api.setVis(f("Sz_FgArrowOpen"), r.folded and 1 or 4)
    api.setVis(f("Sz_FgArrowShut"), r.folded and 4 or 1)
    st("text")
    UI.text(f("Txt_FgName"), string.format("%s (%d)", r.name, r.count))
    UI.text(f("Txt_FgSummary"), "")
    UI.check_field(f, "Chk_FgSelect", r.allsel)
    return
  end
  local s = r.item
  st("text")
  UI.text(f("Txt_FrName"), UI.cname(s.name, s.id))
  local names = {}
  for _, fi in ipairs(S.fleetMap[s.id] or {}) do names[#names + 1] = S.fleets[fi].name end
  local text1, more = FC.pills(names)
  UI.text(f("Txt_FlPill1"), text1 or "")
  api.setVis(f("Sz_FlPill1"), text1 and 0 or 1)
  UI.text(f("Txt_FlPill2"), "+" .. more)
  api.setVis(f("Sz_FlPill2"), more > 0 and 0 or 1)
  UI.text(f("Txt_FrDoing"), doingText(s))
  st("chip")
  UI.chip(f, "Bdr_FrChip", "Txt_FrRole", rbadge(s.role), K.ROLE_COL[s.role] or "A0A0A0")
  st("bar")
  UI.bar(f("PB_FrHull"), (s.hull or 0) / 100, K.hullColour(s.hull))
  UI.text(f("Txt_FrHullPct"), hsPct(s))
  local hasCargo = type(s.cargo) == "number"   -- 0 is a real value ("0%")
  api.setVis(f("PB_FrCargo"), hasCargo and 0 or 1)
  api.setVis(f("Txt_FrCargoPct"), hasCargo and 0 or 1)
  api.setVis(f("Txt_FrNoCargo"), hasCargo and 1 or 0)
  UI.bar(f("PB_FrCargo"), (s.cargo or 0) / 100, "42DA41")
  UI.text(f("Txt_FrCargoPct"), pct(s.cargo))
  st("holo")
  holo(f("Img_FrHolo"), s.id)
  st("setVis sel")
  api.setVis(f("Bdr_FrSelOn"), s.sel and 4 or 1)   -- never vis 0: a Visible border would swallow row clicks
  -- make selection obvious: gold name when selected
  st("tint")
  UI.tint(f("Txt_FrName"), s.sel and "#F2C14E" or "#FFFFFF")
  setBrush(f("Fr_RowFrame"), s.sel and "33291A" or "2B2B2B")
  api.setVis(f("Btn_FrDetails"), 0)
  UI.text(f("Txt_FrDetails"), "Details")
  UI.text(f("Txt_FrLog"), "Log")
  UI.tip(f("Btn_FrCog"), "Ship settings")
  local addv = S.fleetAssignCaps == "ok" and 0 or 1   -- '+' only when the game's assign window can be opened
  api.setVis(f("Sz_FlAdd"), addv)
  api.setVis(f("Btn_FlAdd"), addv)
  UI.text(f("Txt_FlAdd"), "+")
  -- first paint of an entry: log what the game made of it (ship rows reported missing in the old window)
  if entry and not S.diag[entry] and S.ndiag < 5 then
    S.diag[entry] = true
    S.ndiag = S.ndiag + 1
    local fr, nm = f("Fr_RowFrame"), f("Txt_FrName")
    local vis = api.rd(fr, "Visibility")
    local ds = select(2, pcall(function() local d = entry:GetDesiredSize(); return tostring(d.X) .. "x" .. tostring(d.Y) end))
    local tx = select(2, pcall(function() return nm:GetText():ToString() end))
    api.L("diag row " .. tostring(i) .. " entry=" .. tostring(api.ok(entry)) .. " frameVis=" .. tostring(vis) .. " desired=" .. tostring(ds) .. " name=" .. tostring(tx))
  end
  step("row done " .. rid)
end

-- the only place that changes selection: S.sel and FS.select_ship stay in step
local function setSel(id, on)
  if S.hint then S.hint = nil; S.msg = nil end
  S.sel[id] = on or nil
  FS.select_ship(id, on)
end

function K.toggleSel(id)
  setSel(id, not S.sel[id])
  if S.sel[id] then S.cur = id end
end

-- select the given ids; ids already selected are skipped (no re-select)
local function selectAll(ids)
  for _, id in ipairs(ids) do if not S.sel[id] then setSel(id, true) end end
end

function K.sendEscort() FS.escort_set(selIds(), K.escortArgs()) end

-- ship Details panel: the only place that sends ship_detail (open/close; the engine keeps the id, never re-sent)
local function setDetail(id)
  S.detail = id
  FS.ship_detail(id or 0)
  M.repaintDetail()
end

local pickRoleModal, hint   -- hint defined later (shows S.msg)
-- true (and message shown) when any of ids is driven by the standalone mining mod: Fleet writes are refused client-side
local function ownedRefuse(ids)
  local set = {}
  for _, id in ipairs(ids) do set[tostring(id)] = true end
  for _, s in ipairs(shipsNow()) do
    if set[s.id] and tostring(s.owner) == M.OWNER_MINING then hint(M.OWNED_TEXT); return true end
  end
  return false
end
-- role picker guard: same owner test as ownedRefuse, role-specific message
local function roleLocked(ids)
  local set = {}
  for _, id in ipairs(ids) do set[tostring(id)] = true end
  for _, s in ipairs(shipsNow()) do
    if set[s.id] and tostring(s.owner) == M.OWNER_MINING then hint(M.ROLE_LOCKED_TEXT); return true end
  end
  return false
end
-- ===== fleet pill menu (Pnl_PillMenu, z10): S.pm = { ship = id }; rows = the fleets that ship is in =====
K.PM_N = 12
local captureArmed = false   -- module level: once per session (MSCore FleetTagInput probe)
local function armCapture()
  if captureArmed then return end
  captureArmed = true
  local ok, r = pcall(FS.fleet_capture, true)
  step("capture armed ok=" .. tostring(ok and r == true))
end
local function pmShipFleets(id)
  local out = {}
  for _, fi in ipairs(S.fleetMap[id] or {}) do
    local f = S.fleets[fi]
    if f then out[#out + 1] = f end
  end
  return out
end
local function modalUp()   -- another modal on screen (modalSelect / sector selector / condition modal)
  if S.cd then return true end
  for _, n in ipairs({ "Pnl_Modal", "Pnl_Sector" }) do
    local v = api.rd(api.w(n), "Visibility")
    if v == 0 or v == 4 then return true end   -- Visible / SelfHitTestInvisible
  end
  return false
end
local function pmClose()
  if not S.pm then return end
  S.pm = nil
  S.painted.pm = nil
  api.holdReads()
  api.setVis(api.w("Pnl_PillMenu"), 1)
  fleetsRefresh(true)
  M.repaint()
end
local function pmOpen(shipId)
  if S.pm or modalUp() then return end
  armCapture()
  S.pm = { ship = shipId }
  S.painted.pm = nil
  api.holdReads()
  api.setVis(api.w("Pnl_PillMenu"), 0)
  M.repaint()
end
local function paintPill()
  local pm = S.pm
  if not pm then return end
  local fl = pmShipFleets(pm.ship)
  local parts = { tostring(pm.ship) }
  for _, f in ipairs(fl) do parts[#parts + 1] = tostring(f.id) .. "=" .. tostring(f.name) end
  local sg = table.concat(parts, "|")
  if S.painted.pm == sg then return end
  S.painted.pm = sg
  step("paintPill start")
  local pp = UI.index("Pnl_PillMenu")
  local nm = pm.ship
  for _, s in ipairs(shipsNow()) do if s.id == pm.ship then nm = s.name end end
  UI.text(pp("Txt_PmTitle"), "Fleets of " .. tostring(nm))
  UI.text(pp("Txt_PmHint"), "Click the fleet in the game window to remove it")
  UI.text(pp("Txt_PmEmpty"), "This ship is in no fleet.")
  api.setVis(pp("Txt_PmEmpty"), #fl == 0 and 0 or 1)
  for i = 1, K.PM_N do
    local f = fl[i]
    api.setVis(pp("Row_PmRow_" .. i), f and 0 or 1)
    if f then UI.text(pp("Txt_PmName_" .. i), tostring(f.name)) end
  end
  step("paintPill end")
end
local function pmDelete(i)
  local pm = S.pm
  local f = pm and pmShipFleets(pm.ship)[i]
  if not f then return end
  local ship = pm.ship
  local okr, r = pcall(FS.fleet_remove_ship, ship, f.id)
  if okr and r == true then
    step("pillmenu sent ship=" .. tostring(ship) .. " fleet=" .. tostring(f.id))
    local fid = f.id
    K.fleetsBurst()
    -- verify after the game has applied the command (1.5 s): is the fleet still on the ship?
    pcall(ExecuteWithDelay, 1500, function() pcall(ExecuteInGameThread, function()
      fleetsRefresh(true, true)
      local gone = true
      for _, x in ipairs(pmShipFleets(ship) or {}) do if x.id == fid then gone = false end end
      step("pillmenu unassign verify ship=" .. tostring(ship) .. " fleet=" .. tostring(fid) .. " gone=" .. tostring(gone))
      S.painted.pm = nil; M.repaint()
    end) end)
    return
  end
  step("pillmenu interim popup")   -- no native unassign: the game's own assign popup does it
  pmClose()
  local fn = api.popupFlow or function(open) return open() end
  local okp, why = fn(function() return FS.fleet_open_assign(ship) end, K.fleetsBurst)
  if okp == false and why then hint(tostring(why)) end
end

local function bindFleetEntry(e, f, idx)
  UI.bind_button(f, "Btn_FgHdr", function()
    local r = S.rowsF[idx()]
    if r and r.k == "hdr" then UI.fold(S.fold, r.key); FS.toggle_group(r.key); M.repaint() end
  end)
  S.entF[f] = idx
  S.entE[f] = e
  UI.bind_button(f, "Btn_FrDetails", function()
    local r = S.rowsF[idx()]
    if r and r.item then setDetail(r.item.id) end
  end)
  UI.bind_button(f, "Btn_FrLog", function()
    local r = S.rowsF[idx()]
    if r and r.item then S.log = r.item.id; M.repaintLog() end
  end)
  UI.bind_button(f, "Btn_FrCog", function()
    local r = S.rowsF[idx()]
    if r and r.item then K.openShip(r.item.id) end
  end)
  -- rows are not clickable: only the checkbox, the role chip and the + button
  UI.bind_button(f, "Btn_FrSel", function()
    local r = S.rowsF[idx()]
    if r and r.item then K.toggleSel(r.item.id); M.repaintSel(r.item.id) end
  end)
  UI.bind_button(f, "Btn_FrRole", function()
    local r = S.rowsF[idx()]
    if not (r and r.item) then return end
    local id = r.item.id
    local ids = S.sel[id] and selIds() or { id }
    if roleLocked(ids) then return end   -- any ship owned by the Mining mod: refuse the whole pick
    if S.sel[id] then pickRoleModal(ids, "Role for " .. #ids .. " ships")
    else pickRoleModal({ id }, "Role: " .. tostring(r.item.name)) end
  end)
  for _, pn in ipairs({ "Btn_FlPill1", "Btn_FlPill2" }) do
    UI.bind_button(f, pn, function()
      local r = S.rowsF[idx()]
      if r and r.item then pmOpen(r.item.id) end
    end)
  end
  UI.bind_button(f, "Btn_FlAdd", function()
    local r = S.rowsF[idx()]
    if not (r and r.item) then return end
    armCapture()
    local fn = api.popupFlow or function(open) return open() end
    local okp, why = fn(function() return FS.fleet_open_assign(r.item.id) end, K.fleetsBurst)
    if okp == false and why then hint(tostring(why)) end
  end)
end

-- ===== Escort page lists (Pnl_PageEscort) =====
local function tip(o, s) UI.tip(o, s) end
-- escort groups (FleetEscort.txt through FS, escort_groups.lua), loaded once per open; S.escSel = selected group index
escEnsure = function()
  if not S.escGroups then
    local okl, m = pcall(FS.escort_load_groups)
    S.escGroups = (okl and type(m) == "table") and m or {}
    if #S.escGroups > 0 and not S.escSel then S.escSel = 1 end
  end
  if S.escSel and not S.escGroups[S.escSel] then S.escSel = #S.escGroups > 0 and #S.escGroups or nil end
  return S.escGroups
end
function K.escSave() pcall(FS.escort_save_groups, escEnsure()) end
function K.escSelG() return escEnsure()[S.escSel or 0] end
function K.escCopy(g) local o = {}; for i, id in ipairs(g.ids) do o[i] = id end; return o end
-- escort_set second arg of group g
function K.escPush(g) FS.escort_set(K.escCopy(g), { follow = g.target ~= K.CAPTAIN and g.target or nil, dist = g.dist, formation = g.form }) end
local function rolesSave() pcall(FS.roles_save, rolesEnsure()) end
local function escAssign(id)
  local groups = escEnsure()
  local g = K.escSelG()
  if not g then return end
  local w = g.ids[1] and MC.get_warpkm(g.ids[1])   -- new member takes the group's warp km
  EG.add(groups, S.escSel, id)
  if w then pcall(MC.set_warpkm, { id }, w) end
  K.escSave()
  FS.atk_clear({ id }); UI.GP.leave({ id })
  FS.escort_add(id, g.target)
  rolesEnsure()[id] = "Escort"
  rolesSave()
end
local function escRemove(id)
  local groups = escEnsure()
  EG.remove(groups, id)
  K.escSave()
  FS.escort_remove(id)
  if not EG.groupOf(groups, id) and rolesEnsure()[id] == "Escort" then rolesEnsure()[id] = nil end
  rolesSave()
end
function K.paintEsc(r, f, assigned)
  local s = r.item
  local og = not assigned and S.escGroups and EG.groupOf(S.escGroups, s.id)
  setBrush(f("Fe_Root"), s.sel and "33291A" or "2A2A2A")
  UI.text(f("Txt_FeAction"), assigned and "- Remove" or "+ Add")
  tip(f("Btn_FeCog"), "Ship settings")
  tip(f("Btn_FeAction"), assigned and "Remove from escort" or "Add to escort")
  local RL = LU.rowLimits()
  for k, cell in pairs({ hull = "PB_FeHull_Cell", dist = "Txt_FeDist_Cell" }) do pcall(api.setVis, f(cell), RL.hidden[k] and 1 or 0) end
  UI.cell(f("Txt_FeName"), UI.cname(s.name, s.id))
  UI.chip(f, "Bdr_FeChip", "Txt_FeRole", rname(s.role), K.ROLE_COL[s.role] or "A0A0A0"); tip(f("Txt_FeRole"), rname(s.role))
  UI.cell(f("Txt_FeDoing"), og and ("In Group " .. og) or doingText(s))
  UI.text(f("Txt_FeDist"), distText(s))
  UI.text(f("Txt_FeLog"), "Log")
  UI.bar(f("PB_FeHull"), (s.hull or 0) / 100, K.hullColour(s.hull))
  UI.text(f("Txt_FeHullPct"), hsPct(s))
  holo(f("Img_FeHolo"), s.id)
end

function K.bindEsc(assigned, key)
  return function(e, f, idx)
    UI.bind_button(f, "Btn_FeLog", function()
      local r = S[key][idx()]
      if r then M.openLog(r.item.id) end
    end)
    UI.bind_button(f, "Btn_FeCog", function()
      local r = S[key][idx()]
      if r then K.openShip(r.item.id) end
    end)
    UI.bind_button(f, "Btn_FeAction", function()
      local r = S[key][idx()]
      if not r then return end
      local id = r.item.id
      if assigned then
        escRemove(id); S.escMsg = tostring(r.item.name) .. " removed from escort"
      elseif ownedRefuse({ id }) then
        return
      elseif K.escSelG() then
        escAssign(id); S.escMsg = tostring(r.item.name) .. " added to escort"
      else
        S.escMsg = "Select or create a group first"
      end
      M.repaint()
    end)
  end
end

function K.paintTarget(r, f)
  UI.text(f("Txt_FtName"), r.item.name)
  UI.text(f("Txt_FtPick"), "Follow")
  tip(f("Btn_FtPick"), "Follow this ship")
  holo(f("Img_FtHolo"), r.item.id)
end

function K.bindTarget(e, f, idx)
  UI.bind_button(f, "Btn_FtPick", function()
    local r = S.rowsT[idx()]
    if not r then return end
    local g = K.escSelG()
    if not g then S.escMsg = "Select or create a group first"; M.repaint(); return end
    g.target = r.item.id
    K.escSave(); K.escPush(g)
    M.repaint()
  end)
end

function K.paintEscGroup(r, f)
  local g, i = r.item, r.i
  UI.text(f("Txt_EgName"), EG.label(i, g, function(id) return S.escName and S.escName[id] end))
  setBrush(f("Bdr_EgRoot"), i == S.escSel and "5A4410" or "2A2A2A")
  UI.text(f("Txt_EgDel"), "X")
end

function K.bindEscGroup(e, f, idx)
  UI.bind_button(f, "Btn_EgPick", function()
    local r = S.rowsG[idx()]
    if r then S.escSel = r.i; M.repaint() end
  end)
  UI.bind_button(f, "Btn_EgDel", function()
    local r = S.rowsG[idx()]
    if not r then return end
    local groups = escEnsure()
    local ids = EG.del(groups, r.i)
    K.escSave()
    for _, id in ipairs(ids) do
      FS.escort_remove(id)
      if not EG.groupOf(groups, id) and rolesEnsure()[id] == "Escort" then rolesEnsure()[id] = nil end
    end
    rolesSave()
    if S.escSel and S.escSel >= r.i then S.escSel = S.escSel > r.i and S.escSel - 1 or nil end
    if not S.escSel and #groups > 0 then S.escSel = math.min(r.i, #groups) end
    M.repaint()
  end)
end

local function groupsOf(ships)
  return api.groupList(ships, function(s) return s.role end, function(k) return rname(k) end, S.fold)
end

local function items(list)
  local out = {}
  for _, s in ipairs(list) do out[#out + 1] = { k = "item", item = s } end
  return out
end

-- hide one class strip (names per uicomp.class_strip: Btn_<p>K, Bdr_<p>SelK, Txt_<p>CntK) and its row
local function hideStrip(p, prefix, row)
  for _, k in ipairs({ "All", "Miner", "Hauler", "Fighter", "Frigate", "Capital" }) do
    api.setVis(p("Btn_" .. prefix .. k), 1)
    api.setVis(p("Bdr_" .. prefix .. "Sel" .. k), 1)
    api.setVis(p("Txt_" .. prefix .. "Cnt" .. k), 1)
  end
  api.setVis(p(row), 1)
end

-- selection counters + bar (shared by the full repaint and the single-row repaint)
K.OPA = setmetatable({}, { __mode = 'k' })   -- widget -> last render opacity written
local function dim(o, on)
  if api.ok(o) then
    local val = on and 1 or 0.4
    if K.OPA[o] ~= val then pcall(function() o:SetRenderOpacity(val) end); K.OPA[o] = val end
  end
end
local function fleetBar(ships)
  local pf = UI.index("Pnl_PageFleet")
  local nSel = 0
  for _, s in ipairs(ships) do if s.sel then nSel = nSel + 1 end end
  UI.text(pf("Txt_FlMainTitle"), string.format("Fleet Control - %d selected", nSel))
  if S.pilotMsgAt and os.clock() - S.pilotMsgAt >= 10 then   -- piloted-ship refusal: 10 s, or until the selection changes (setSel)
    S.pilotMsgAt = nil
    if S.msg == K.PILOT_TEXT then S.msg = nil; S.hint = nil end
  end
  local tx = string.format("%d selected", nSel) .. (S.msg and (" | " .. S.msg) or "")
  local ff = S.fleetFilter
  local fname = ff and (ff.kind == "none" and "No fleet" or (K.fleetFind(ff.id) or {}).name)
  if fname then tx = tx .. " | Fleet: " .. fname end
  UI.text(pf("Txt_FlSelCount"), tx)
  local pbar = UI.index("Bdr_FlActionBar")
  for _, n in ipairs({ "Btn_FlStart", "Btn_FlUndock", "Btn_FlRefuel", "Btn_FlRecall", "Btn_FlHold2", "Btn_FlDockBtn", "Btn_FlSend" }) do dim(pbar(n), nSel > 0) end
  api.setVis(pf("Bdr_FlSelBar"), 0)   -- always visible bottom bar
  UI.SHW.bar(nSel)   -- Settings button: dim unless a ship is selected and the ship window is available
  return nSel
end

-- fleet filter chips
local function setFilter(kind, id)
  S.fleetFilter = FC.toggle(S.fleetFilter, kind, id)
  S.fpage = 1
  S.filterGen = S.filterGen + 1; S.hint = nil; S.sig = nil; S.fleetRenaming = false   -- pure filter: selection persists
end
K.CHIP_MAX = 10
local function chipPaint(btn, txt, text, active)
  api.setVis(btn, 0)
  UI.text(txt, text)
  bgOf(btn, active and "#F2C14E" or "#333333")
  UI.tint(txt, active and "#1A1A1A" or "#4FC3C3")
end
function K.paintChips(pf, ships)
  local counts = {}
  for _, f in ipairs(S.fleets) do
    local set, n = {}, 0
    for _, id in ipairs(f.ships) do set[id] = true end
    for _, s in ipairs(ships) do if set[s.id] then n = n + 1 end end
    counts[f.id] = n
  end
  local avail = 900
  if S.fleetPainted then   -- no geometry call before the first paint completed
    local _, w = api.nat("GetCachedGeometry Sz_FlChips", function() return pf("Sz_FlChips"):GetCachedGeometry():GetLocalSize().X end)
    if type(w) == "number" and w > 100 then avail = w end
  end
  local sg = table.concat({ S.fleetSig, S.filterGen, tostring(avail), S.fleetFilter and (S.fleetFilter.kind .. tostring(S.fleetFilter.id)) or "-" }, "|")
  for _, f in ipairs(S.fleets) do sg = sg .. "|" .. tostring(counts[f.id]) end
  if S.painted.chips == sg then return end
  S.painted.chips = sg
  api.setVis(pf("Sz_FlChips"), #S.fleets == 0 and 1 or 0)
  local list = FC.chips(S.fleets, counts, S.fleetFilter, avail, 7, K.CHIP_MAX)
  S.chipIds = {}
  local slot, hasMore = 0, false
  for _, c in ipairs(list) do
    if c.kind == "all" then chipPaint(pf("Btn_FlChipAll"), pf("Txt_FlChipAll"), c.text, c.active)
    elseif c.kind == "none" then chipPaint(pf("Btn_FlChipNone"), pf("Txt_FlChipNone"), c.text, c.active)
    elseif c.kind == "more" then hasMore = true; chipPaint(pf("Btn_FlChipMore"), pf("Txt_FlChipMore"), c.text, false)
    else slot = slot + 1; S.chipIds[slot] = c.id; chipPaint(pf("Btn_FlChip_" .. slot), pf("Txt_FlChip_" .. slot), c.text, c.active) end
  end
  if not hasMore then api.setVis(pf("Btn_FlChipMore"), 1) end
  for i = slot + 1, K.CHIP_MAX do api.setVis(pf("Btn_FlChip_" .. i), 1) end
end

K.ROW_PX, K.N_MIN, K.N_MAX = 36, 6, 18
local function paintPager(pf, full, pgs)
  local lo, hi, total, onpage = LU.shipRange(full, pgs[S.fpage])
  local sg = table.concat({ S.fpage, #pgs, lo, hi, total, onpage }, "|")
  if S.painted.fpg == sg then return end
  S.painted.fpg = sg
  local multi = total > 0 and #pgs > 1
  for _, n in ipairs({ "Btn_FlPgPrev_Sz", "Btn_FlPgNext_Sz", "Sz_FlPgInfo" }) do api.setVis(pf(n), multi and 0 or 1) end
  UI.text(pf("Txt_FlPgInfo"), LU.info(lo, hi, total, onpage))
  dim(pf("Btn_FlPgPrev"), S.fpage > 1); dim(pf("Btn_FlPgNext"), S.fpage < #pgs)
end
local function repaintFleet(ships)
  local pf = UI.index("Pnl_PageFleet")
  fleetsRefresh()
  local all = ships
  ships = inFilter(ships)
  local full = groupsOf(ships)
  -- crash guard (early F5 built 14 rows while the world was loading): no row creation until the ship count is stable 3 ticks and the window has been open 2 s; the loader stays up
  local nShips = #all
  if nShips ~= S.gShipN then S.gShipN = nShips; S.gStable = 0 else S.gStable = (S.gStable or 0) + 1 end
  S.gOpenAt = S.gOpenAt or os.clock()
  local calm = S.gStable >= 3 and os.clock() - S.gOpenAt >= 2   -- an empty list also waits: ships may arrive right after open (loader stays until then)
  local dHeld = api.dynState("fleet")
  if not calm and not (dHeld and #dHeld.ents > 0) then
    step("rows deferred stable=" .. S.gStable .. " n=" .. nShips)
    S.gateHold = true
    S.sig = nil   -- tick repaints again (1 s; 0.25 s while holoPending)
    api.setVis(api.w("Pnl_FlLoading"), 0)   -- loader stays up (0 = Visible)
    return
  end
  local byRole = UI.JM.role_ids(ships)
  for _, r in ipairs(full) do if r.k == "hdr" then r.ids = byRole[r.key]; r.allsel = UI.JM.all_sel(r.ids, S.sel) end end   -- header checkbox = whole role selected
  local h
  if S.fleetPainted then api.nat("GetCachedGeometry Row_FlListScroll", function() h = pf("Row_FlListScroll"):GetCachedGeometry():GetLocalSize().Y end) end   -- S.fN default before the first paint
  if type(h) == "number" and h > 100 then S.fN = LU.rowsPerPage(h, K.ROW_PX, K.N_MIN, K.N_MAX) end
  local pgs = LU.pages(full, S.fN)
  S.fpage = LU.clamp(S.fpage, #pgs)
  local pg = pgs[S.fpage]
  local slice = {}
  for i = pg.a, pg.b do slice[#slice + 1] = full[i] end
  S.rowsF = slice   -- bindings (S.rowsF[idx()]) and repaintSelBody index the page slice
  local t0 = os.clock()
  local okl, el = pcall(UI.list, { key = "fleet", anchor = "Pnl_PageFleet", box = "Dyn_FlList", rows = S.rowsF, rowFn = paintRow, bindFn = bindFleetEntry })
  if not okl then step("fleet paint failed: " .. tostring(el)); error(el, 0) end
  if type(el) == "table" and el.partial then S.sig = nil end   -- paced first build: the next tick continues it (tick repaints when S.sig changed)
  if not S.fleetPainted then S.fleetPainted = true; step(string.format("first paint done ms=%d rows=%d", math.floor((os.clock() - t0) * 1000 + 0.5), #slice)) end
  paintPager(pf, full, pgs)
  local nSel = fleetBar(all)
  -- warp footer: WARP + Abort only once a sector is picked
  local pb = UI.index("Bdr_FlActionBar")
  api.setVis(pb("Btn_FlWarpGo"), S.warpSec and 0 or 1)
  api.setVis(pb("Btn_FlWarpAbort"), S.warpSec and 0 or 1)
  if S.warpSec then UI.text(pb("Txt_FlWarpGo"), "WARP to " .. SEC.label(S.warpSec, secs())) end
  api.setVis(pf("Pnl_FlEmpty"), #ships == 0 and 0 or 1)
  hideStrip(pf, "FlCls", "Row_FlStrip")   -- class strip is gone (hidden, no pak change)
  K.paintChips(pf, all)
  api.setVis(pf("Row_FlGroup"), 1)
  api.setVis(pf("Sz_FlBar"), 1)
  step('repaint end fleet')
end

UI.TGT_N = 6   -- Other targets rows per page (field, not a local: 200-local limit)
UI.TAB = { HAUL = 6, ATK = 7, DEF = 8, CLN = 9 }   -- group tab ids (fleet_win TABS); Pnl_PageGroups painted by UI.GP (group_tabs.lua)
local function repaintEscort(ships)
  local pe = UI.index("Pnl_PageEscort")
  local assigned, free = {}, {}
  local groups = escEnsure()
  local g = K.escSelG()
  S.escName = {}
  UI.hgLoad()   -- Haul groups (Follow options); a convoy-following group re-resolves its leader here
  if g and g.hg then
    local h = UI.hgOf(g.hg)
    if h and h.lead and h.lead ~= g.target then g.target = h.lead; K.escSave(); K.escPush(g) end
  end
  local inG = {}
  if g then for _, id in ipairs(g.ids) do inG[id] = true end end
  for _, s in ipairs(ships) do
    S.escName[s.id] = s.name
    if inG[s.id] then assigned[#assigned + 1] = s elseif EG.offer(s.role, EG.groupOf(groups, s.id) ~= nil, s.escState) then free[#free + 1] = s end
  end
  S.rowsA, S.rowsC = items(assigned), items(free)
  -- Other targets: search (name, case-insensitive) + fixed-size pages, so the list never outgrows the panel
  local tall = items(ships)
  local trows = LU.filterItems(tall, S.tq)
  local tpgs = LU.pages(trows, UI.TGT_N)
  S.tpage = LU.clamp(S.tpage, #tpgs)
  S.rowsT = {}
  for i = tpgs[S.tpage].a, tpgs[S.tpage].b do S.rowsT[#S.rowsT + 1] = trows[i] end
  UI.text(pe("Txt_FlTgtPage"), #trows == 0 and ((S.tq or "") ~= "" and "No match" or "No ships") or string.format("%d / %d  (%d ships)", S.tpage, #tpgs, #trows))
  dim(pe("Btn_FlTgtPrev"), S.tpage > 1); dim(pe("Btn_FlTgtNext"), S.tpage < #tpgs)
  S.rowsG = {}
  for i, gr in ipairs(groups) do S.rowsG[i] = { k = "item", item = gr, i = i } end
  hideStrip(pe, "FlE", "Row_FlEscStrip")
  hideStrip(pe, "FlF", "Row_FlFStrip")
  UI.list{ key = "escA", anchor = "Pnl_PageEscort", box = "Dyn_FlAssigned", rows = S.rowsA, rowFn = function(r, f) K.paintEsc(r, f, true) end, bindFn = K.bindEsc(true, "rowsA") }
  UI.list{ key = "escC", anchor = "Pnl_PageEscort", box = "Dyn_FlFree", rows = S.rowsC, rowFn = function(r, f) K.paintEsc(r, f, false) end, bindFn = K.bindEsc(false, "rowsC") }
  UI.list{ key = "escT", anchor = "Pnl_PageEscort", box = "Dyn_FlTargets", rows = S.rowsT, rowFn = K.paintTarget, bindFn = K.bindTarget }
  UI.list{ key = "escG", anchor = "Pnl_PageEscort", box = "Dyn_FlEscGroups", rows = S.rowsG, rowFn = K.paintEscGroup, bindFn = K.bindEscGroup }
  local RL = LU.rowLimits()   -- header cells of optional columns collapse with paintEsc's row cells
  LU.applyHidden(api.setVis, pe, RL.hidden, LU.HEADS.escAsg)
  LU.applyHidden(api.setVis, pe, RL.hidden, LU.HEADS.escFree)
  UI.text(pe("Txt_FlAssignedTitle"), g and string.format("Group %d - %d %s", S.escSel, #assigned, #assigned == 1 and "ship" or "ships") or "No group selected")
  UI.text(pe("Txt_EsMsg"), S.escMsg or "")
  UI.text(pe("Txt_FlEscEmpty"), "No escort group yet. Press + New escort group.")
  api.setVis(pe("Txt_FlEscEmpty"), #groups == 0 and 0 or 1)
  UI.text(pe("Txt_FlStopAll"), "Empty group")
  local function setG(k, v) local sg = K.escSelG(); if sg then sg[k] = v; K.escSave(); K.escPush(sg) end end
  UI.sel_field(pe, "Sel_FlForm", { title = "Formation",
    get = function() return g and g.form or EG.DEFAULT_FORM end,
    display = function(v)
      for _, o in ipairs(K.FORM_OPTS) do if o.id == v then return o.text end end
      return tostring(v)
    end,
    options = function() return K.FORM_OPTS end,
    repaint = function() M.repaint() end,
    set = function(v) setG("form", v) end })
  if api.ok(pe("Sel_FlStance")) then
    UI.sel_field(pe, "Sel_FlStance", { title = "When enemies come",
      get = function() return g and g.stance or "stay" end,
      display = function(v) for _, o in ipairs(K.STANCE_OPTS) do if o.id == v then return o.text end end return tostring(v) end,
      options = function() return K.STANCE_OPTS end,
      repaint = function() M.repaint() end,
      set = function(v) setG("stance", v) end })
  end
  if api.ok(pe("Sel_FlFlee")) then
    UI.sel_field(pe, "Sel_FlFlee", { title = "Flee below hull %",
      get = function() return g and g.flee or 30 end,
      display = function(v) for _, o in ipairs(M.FLEE_OPTS) do if o.id == v then return o.text end end return tostring(v) .. " %" end,
      options = function() return M.FLEE_OPTS end,
      repaint = function() M.repaint() end,
      set = function(v) setG("flee", v) end })
  end
  if api.ok(pe("Sel_FlLite")) then
    UI.sel_field(pe, "Sel_FlLite", { title = "Lite flee distance",
      get = function() return g and g.lite or 2 end,
      display = function(v) for _, o in ipairs(M.LITE_OPTS) do if o.id == v then return o.text end end return tostring(v) .. " km" end,
      options = function() return M.LITE_OPTS end,
      repaint = function() M.repaint() end,
      set = function(v) setG("lite", v) end })
  end
  if api.ok(pe("Sel_FlWarp")) then
    UI.sel_field(pe, "Sel_FlWarp", { title = "Warp when farther than",
      get = function() local okw, w = pcall(MC.get_warpkm, g and g.ids[1]); return okw and w or 5 end,
      display = function(v) for _, o in ipairs(M.WARP_OPTS) do if o.id == v then return o.text end end return tostring(v) .. " km" end,
      options = function() return M.WARP_OPTS end,
      repaint = function() M.repaint() end,
      set = function(v) local sg = K.escSelG(); if sg then pcall(MC.set_warpkm, K.escCopy(sg), v) end end })
  end
  UI.DGU.paint(pe, "Escort")   -- avoid dangerous sectors (danger_ui.lua)
  UI.sel_field(pe, "Sel_FlFollow", { title = "Follow",
    get = function() return g and (g.hg and ("hgroup:" .. g.hg) or g.target) or K.CAPTAIN end,
    display = function(v)
      if v == K.CAPTAIN then return "You (Captain)" end
      local hr = tostring(v):match("^hgroup:(.+)$")
      if hr then local h = UI.hgOf(hr); return h and h.text or ("Convoy, route " .. hr) end
      for _, s in ipairs(ships) do if s.id == v then return s.name end end
      return tostring(v)
    end,
    options = function()
      local o = { { id = K.CAPTAIN, text = "You (Captain)" } }
      for _, h in ipairs(S.hgs or {}) do o[#o + 1] = { id = "hgroup:" .. h.rid, text = h.text } end   -- one per Haul group: follows its leader
      for _, s in ipairs(ships) do o[#o + 1] = { id = s.id, text = s.name } end
      return o
    end,
    empty = "No ships to follow yet.",
    repaint = function() M.repaint() end,
    set = function(v)
      local sg = K.escSelG()
      if not sg then return end
      local hr = tostring(v):match("^hgroup:(.+)$")
      if hr then   -- convoy: the leader id is written as the target (re-resolved on every Escort repaint)
        local h = UI.hgOf(hr)
        if not (h and h.lead) then S.escMsg = "That convoy has no ships yet"; M.repaint(); return end
        sg.hg, sg.target = hr, h.lead
      else
        sg.hg, sg.target = nil, v
      end
      K.escSave(); K.escPush(sg)
    end })
  UI.sel_field(pe, "Sel_FlDist", { title = "Distance", get = function() return g and g.dist or M.ESC_DIST_DEF end,
    display = function(v)
      for _, d in ipairs(K.DIST) do if d[1] == v then return d[2] end end
      return tostring(v)
    end,
    options = function()
      local o = {}
      for _, d in ipairs(K.DIST) do o[#o + 1] = { id = d[1], text = d[2] } end
      return o
    end,
    repaint = function() M.repaint() end,
    set = function(v) setG("dist", v) end })
  step('repaint end escort')
end

-- role-field option sources (UI state only; Apply for these roles is a logged stub)
function K.optShips()
  local o = { { id = K.CAPTAIN, text = "You (Captain)" } }
  for _, s in ipairs(shipsNow()) do o[#o + 1] = { id = s.id, text = s.name } end
  return o
end
function K.optDocks()
  local o = {}
  local okd, ds = pcall(FS.docks)
  for _, d in ipairs(okd and ds or {}) do o[#o + 1] = d end
  return o
end
function K.knownDocks()   -- set of docks.json ids (stale rows included); nil while the list is empty
  local k, any = {}, false
  for _, d in ipairs(K.optDocks()) do k[tostring(d.id)] = true; any = true end
  return any and k or nil
end
-- player stations (docks.txt cols 6/7, fleet.dock_stations), cached 5 s: Docks tab station selector
local function stationsNow()
  if not S.dkSt or os.clock() - (S.dkStAt or 0) > 5 then
    local okS, st = pcall(FS.dock_stations)
    S.dkSt = okS and st or {}; S.dkStAt = os.clock()
  end
  return S.dkSt
end
-- Sector Selector (shared modal): sector list cached 5 s, re-read when the modal opens
local function secs()
  if not S.secs or os.clock() - S.secsAt > 5 then S.secs = FS.sectors(); S.secsAt = os.clock() end
  return S.secs
end
-- reference for sector distances: current/selected ship, else the first fleet ship with a known chunk (miner pickers have no ship selected)
local function meChunk()
  local at = FS.ship_chunk(S.cur or selIds()[1])
  if at then return at end
  for _, s in ipairs((FS.get_state() or {}).ships or {}) do
    at = FS.ship_chunk(s.id)
    if at then return at end
  end
end
-- opt (optional): { ores = bool (miner belt only), ref = ship id (distance from that ship; default = selected ship) }
local function openSectors(specials, cur, onPick, opt)
  S.secs = nil
  local me = (opt and opt.ref and FS.ship_chunk(opt.ref)) or meChunk()
  api.sectorSelect{ options = SEC.options(secs(), me, specials, { danger = FS.sector_danger(), stations = FS.stations(), ores = opt and opt.ores, ore = opt and opt.ore }), id = cur, onPick = onPick,
    empty = "No sector data yet. The Mining engine writes it once the game has loaded." }
end
-- haul item picker helpers (itemsNow / optItems / itemName) follow rowIcon
-- row/dock icons: itemIconOn applies the brush (never the 'resize' flag) and tells why it failed; 'pending' = retry from tick
local function rowIcon(img, key)
  if key == nil then api.setVis(img, 1); return end
  local okk, why = api.itemIconOn(img, key)
  if okk then UI.imgtint(img, "#FFFFFF"); api.setVis(img, 4); return end
  api.setVis(img, 1)
  if why == "pending" then S.holoPending = true; S.painted.mineRows = nil; return true end
end
-- haul item list: MSCore item_list, cached; nil/pending = retried on the next paint (a few times, never forever)
local function itemsNow(force)
  if force or not S.items then
    local s, l = pcall(api.itemList)
    if s and type(l) == "table" and #l > 0 then S.items = l; S.itemTries = 0 end
  end
  return S.items or {}
end
local function itemsLoading() if S.items == nil then return "Loading items..." end end
local function optItems(any)
  local o = {}
  if any then o[1] = { id = "any", text = "Any item", pin = true } end
  for _, it in ipairs(itemsNow()) do o[#o + 1] = { id = it.key, text = tostring(it.name or it.key), key = it.key } end
  return o
end
local function itemName(id)
  if id == nil or id == "any" then return "Any item" end
  for _, it in ipairs(itemsNow()) do if it.key == id then return tostring(it.name or id) end end
  return tostring(id)
end
local function fieldOpts(f)
  if f.opts then return f.opts end
  if f.src == "ships" then return K.optShips() end
  if f.src == "docks" then return K.optDocks() end
  if f.src == "anchor" then
    local o = {}
    for _, s in ipairs(K.optShips()) do o[#o + 1] = { id = "ship:" .. tostring(s.id), text = s.text } end
    for _, d in ipairs(K.optDocks()) do o[#o + 1] = { id = "dock:" .. tostring(d.id), text = "Dock: " .. d.text } end
    return o
  end
  return {}
end

local function enable(o, on)
  if api.ok(o) then
    pcall(function() o:SetIsEnabled(on) end)
    local val = on and 1 or 0.4
    if K.OPA[o] ~= val then pcall(function() o:SetRenderOpacity(val) end); K.OPA[o] = val end
  end
end
-- numeric box -> clamped number. Rewrites the box NOW when the typed text is wrong: letters / '-' / spaces -> last value (cur), above max -> max,
-- empty and not focused -> cur. Below the minimum it waits for focus loss ('1' on the way to '10'). Returns the new number or nil (unchanged / nothing to store).
local function syncBox(pr, name, f, cur)
  local raw = UI.read_edit(pr, name, false)
  if raw == nil then return nil end
  local focused = UI.focused(pr, name)
  local function put(v) if v ~= nil then UI.edit_field(pr, name, tostring(v)) end end
  if raw == "" then if not focused then put(cur) end; return nil end
  if not raw:match(f.int and "^%d*$" or "^%d*%.?%d*$") then put(cur); return nil end
  local n = tonumber(raw)
  if not n then return nil end   -- '.' while typing
  local lo, hi, c = f.min or 0, f.max, n
  if hi and c > hi then c = hi end
  if c < lo then
    if focused then return nil end
    c = lo
  end
  if c ~= n then put(c) end
  if c ~= cur then return c end
  return nil
end

-- ===== Mine card: INI through mine_cfg.lua. S.mine.ov[w] = {disp, ini} = edited value not in the INI yet; pend = changed with ships selected
-- (written live, at most once per second), store = changed with nothing selected (written by Apply to the selected ships) =====
K.MF = {}
for _, f in ipairs(MC.FIELDS) do K.MF[f.w] = f end
-- ===== Combat tab (Pnl_PageCombat): logic in combat_page.lua; widgets may not exist yet (pak older than the Lua): every dep is a no-op then =====
function UI.cbp()
  if not S.cbp then
    local function find() return (UI.dev and UI.dev.find()) or UI.index("Pnl_PageCombat") end
    S.cbp = UI.CBP.new({
      find = find, read = function() return MC.get(MC.read(), nil) end, save = function(v) return MC.save_general(v) end, clock = os.clock,
      text = function(o, s) UI.text(o, s) end, tip = tip, vis = function(o, v) api.setVis(o, v) end, bg = function(o, hex) bgOf(o, hex) end, tint = function(o, hex) UI.tint(o, hex) end,
      edit = UI.edit_field, read_edit = function(f, n) return UI.read_edit(f, n, false) end, focused = UI.focused, check = UI.check_field, read_check = UI.read_check,
      chunks = function()   -- ChunkStats.txt, re-read at most every 1 s
        local c = S.chunks
        if not c or os.clock() - c.at > 1 then c = { at = os.clock(), f = FS.chunk_stats() }; S.chunks = c end
        return c.f
      end })
  end
  return S.cbp
end
function UI.paintCombat() UI.CBP.paint(UI.cbp()) end
function UI.bindCombat(find, rp)   -- find = sub-window finder (nil = main window's Combat page); rp = repaint fn
  local pc = find or UI.index("Pnl_PageCombat")
  rp = rp or function() M.repaint() end
  for s = 1, 8 do UI.bind_button(pc, "Btn_CbSec_" .. s, function() UI.CBP.setSec(UI.cbp(), s); rp() end) end
  for i = 1, UI.CBP.N do UI.bind_button(pc, "Btn_CbReset_" .. i, function() UI.CBP.resetRow(UI.cbp(), i) end); UI.text(pc("Txt_CbReset_" .. i), "Reset") end
  UI.bind_button(pc, "Btn_CbSecReset", function() UI.CBP.resetSection(UI.cbp()) end)
  UI.bind_button(pc, "Btn_CbChunkRefresh", function() FS.chunk_refresh() end); UI.text(pc("Txt_CbChunkRefresh"), "Refresh chunks")
end
function K.mineLines()   -- INI lines, re-read at most every 2 s and after our own writes
  local m = S.mine
  if not m.lines or os.clock() - m.at > 2 then m.lines = MC.read(); m.at = os.clock(); m.rows = nil end
  return m.lines
end
function K.mineDrop() S.mine.lines = nil end
local function mineRows()
  local m = S.mine
  local lines = K.mineLines()
  if not m.rows then
    local names, kinds, stn = {}, {}, {}
    for _, d in ipairs(K.optDocks()) do names[d.id] = d.text; kinds[d.id] = d.kind; stn[d.id] = { sid = d.sid, station = d.station } end
    m.rows = MC.rows(MC.get(lines, nil), FS.dock_tags(), names, K.knownDocks())
    m.kinds = kinds   -- detected dock kind (docks.txt col 8): -1 unknown, 0 Normal, 1 Industrial
    m.dstn = stn      -- dock id -> { sid, station name } (docks.json cols 6/7), carried to mineDocks
  end
  return m.rows
end
-- pool rows (General tab, one row per pooled dock): stored row or the defaults pool_set would create
function K.poolRow(rows, r) return MC.pool_row(rows, r.target, r.dock) end
function K.poolNow() return MC.pool_known(MC.pool_parse(MC.get(K.mineLines(), nil).pool_rows or ""), K.knownDocks()) end
function K.poolReal()   -- PoolReal.txt "ore:dock" -> { rate, ships }, re-read at most every 2 s
  local m = S.mine
  if not m.real or os.clock() - (m.realAt or 0) > 2 then m.real = FS.pool_real(); m.realAt = os.clock() end
  return m.real
end
-- One entry per dock id (General > Docks): {id, name, kind = ore|fuel|park|misc, rows = its MC.rows, cfg = the MC row whose pool row holds
-- rate/auto/ports/belt, locked = all rows tagged}. ponytail: a dock with several ores edits the FIRST ore's pool row (shown rate = that row).
function M.mineDocks()
  local byid, docks = {}, {}
  local RN = UI.R
  for _, r in ipairs(mineRows()) do
    local key = tostring(r.dock)
    local pend = RN.pending[key]
    if pend ~= nil and RN.confirm(key, r.name) then pend = nil end   -- docks.txt shows the new name: pending done
    if not (S.gone and S.gone[key] and pend ~= nil) then   -- deleted docks stay hidden while their tags are being stripped
      local d = byid[r.dock]
      if not d then
        local st = (S.mine.dstn or {})[key]
        d = { id = r.dock, name = pend or r.name, rows = {}, locked = true, sid = st and st.sid, station = st and st.station }
        byid[r.dock] = d; docks[#docks + 1] = d
      end
      d.rows[#d.rows + 1] = r
      if not r.locked then d.locked = false end
    end
  end
  for _, d in ipairs(docks) do
    local ore, fuel, park
    for _, r in ipairs(d.rows) do
      if r.target == "park" then park = park or r
      elseif r.target == "refuel" then fuel = fuel or r
      elseif r.item then ore = ore or r end
    end
    d.kind, d.cfg = (park and "park") or (fuel and "fuel") or (ore and "ore") or "misc", (park or fuel or ore or d.rows[1])
  end
  return docks
end
-- Docks tab station selector: modal of All / stations / Other docks; repaints the list on pick
function M.pickDockStation()
  local stns = stationsNow()
  local opts = { { id = "all", text = "All stations" } }
  for _, st in ipairs(stns) do opts[#opts + 1] = { id = st.id, text = st.name, sub = (st.docks or 0) .. " docks" } end
  for _, d in ipairs(M.mineDocks()) do
    if not UI.DK.station_of(d, stns) then opts[#opts + 1] = { id = "none", text = "Other docks" }; break end
  end
  api.modalSelect{ title = "Station", options = opts, id = S.dockStation,
    empty = "No station found.",
    onPick = function(id)
      S.dockStation = id; S.mine.page = 1; S.painted.mineRows = nil; M.repaint()
    end }
end
function K.dockStationText(stns)
  local s = S.dockStation or "all"
  if s == "all" then return "All stations" end
  if s == "none" then return "Other docks" end
  for _, st in ipairs(stns) do if tostring(st.id) == tostring(s) then return st.name end end
  return "Station " .. s
end
M.DOCKBG = { grey = "555A63", green = "1F6B35", orange = "8A5A14", none = "2B2B2B" }   -- keep in sync with the legend swatches (add_role_pages.py)
-- ===== dock edit panel (Pnl_RlMDockEdit, opened by the card's Edit button). S.de = { id, name, st (D.edit_*), dirty, del, adv, kind, kind0, det, rows,
-- dk (card kind at open), cfg (pool row owner), pr (pool row at open), rateTxt, portsTxt (typed boxes), auto, belt, paintEdits } =====
K.BELT_MK = { [60] = "mk1 60/min", [120] = "mk2 120/min", [180] = "mk3 180/min" }
M.DE_CHK = { { "Chk_DeMisc", "misc" }, { "Chk_DePark", "park" }, { "Chk_DeRefuel", "refuel" }, { "Chk_DeHydrogen", "H" }, { "Chk_DeDeuterium", "D" },
  { "Chk_DeWarp", "W" }, { "Chk_DeAutoFilter", "autof" } }
function M.deKeys()   -- { widget, toggle key } for every checkbox: 9 ores (MC.TARGETS order = Chk_DeOre_1..9) then the fixed ones
  local t, k = {}, 0
  for _, tg in ipairs(MC.TARGETS) do if tg.item and tg.id ~= "refuel" then k = k + 1; t[#t + 1] = { "Chk_DeOre_" .. k, "ore:" .. tg.id } end end
  for _, c in ipairs(M.DE_CHK) do t[#t + 1] = c end
  return t
end
function M.deVal(st, k)
  if k:sub(1, 4) == "ore:" then return st.ore[k:sub(5)] == true end
  if k == "H" or k == "D" or k == "W" then return st.fuel[k] == true end
  return st[k] == true
end
function M.dockById(id) for _, d in ipairs(M.mineDocks()) do if tostring(d.id) == tostring(id) then return d end end end
function M.deRepaint()
  local de = S.de
  api.setVis(api.w("Pnl_RlMDockEdit"), de and 0 or 1)
  if not de then return end
  local pp = UI.index("Pnl_RlMDockEdit")
  api.setVis(pp("Row_DeAuto"), de.dk == "ore" and 0 or 1)   -- AUTO-FILTER box: ore docks only
  UI.text(pp("Txt_DeCur"), "Dock: " .. de.name)
  for _, c in ipairs(M.deKeys()) do UI.check_field(pp, c[1], M.deVal(de.st, c[2])) end
  UI.text(pp("Txt_DeNew"), "New name: " .. (de.dirty and UI.DK.edit_preview(de.name, de.st) or de.name))
  UI.text(pp("Txt_DeKind"), (de.kind == 1 or de.kind == 2) and MC.KIND_TEXT[de.kind] or ("Auto (" .. MC.KIND_TEXT[MC.pool_kind_eff(0, de.det)] .. ")"))
  UI.text(pp("Txt_DeAdv"), de.adv and "Advanced <" or "Advanced >")
  api.setVis(pp("Row_DeAdvBody"), de.adv and 0 or 1)
  UI.text(pp("Txt_DeDelete"), de.del and "Confirm delete" or "Delete")
  -- pool settings (ore docks: rate/auto/ports/belt, refuel docks: load ports, parking/misc: none)
  local ore, fuel = de.dk == "ore", de.dk == "fuel"
  api.setVis(pp("Txt_DeCfgHdr"), (ore or fuel) and 0 or 1)
  api.setVis(pp("Row_DeRate"), ore and 0 or 1)
  api.setVis(pp("Row_DePorts"), (ore or fuel) and 0 or 1)
  api.setVis(pp("Btn_DeBelt_Sz"), ore and 0 or 1)
  api.setVis(pp("Txt_DeBeltLbl"), ore and 0 or 1)
  UI.text(pp("Txt_DePortsLbl"), fuel and "Load ports" or "Unload ports")
  UI.text(pp("Txt_DeBelt"), K.BELT_MK[de.belt] or tostring(de.belt))
  if ore then UI.check_field(pp, "Chk_DeAuto", de.auto == 1) end
  if de.paintEdits then   -- typed boxes: written once at open (a repaint must never overwrite what the user typed)
    UI.edit_field(pp, "Edt_DeRate", de.rateTxt); UI.edit_field(pp, "Edt_DePorts", de.portsTxt)
    de.paintEdits = false
  end
end
function M.openDockEdit(dockId)
  local d = M.dockById(dockId)
  if not d then return end
  local pr = K.poolRow(K.poolNow(), d.cfg)
  S.de = { id = d.id, name = d.name, st = UI.DK.edit_from(d.name), dirty = false, del = false, adv = false, kind = pr.kind, kind0 = pr.kind,
    det = (S.mine.kinds or {})[d.id] or -1, rows = d.rows, dk = d.kind, cfg = d.cfg, pr = pr, auto = pr.auto, belt = pr.belt, paintEdits = true }
  S.de.rateTxt = string.format("%d", pr.rate)
  S.de.portsTxt = string.format("%d", MC.pool_ports_eff(pr, S.de.det))
  M.deRepaint()
end
function M.deClose() S.de = nil; M.deRepaint() end
-- checkboxes have no click event: a box differing from the state is a click (1 Hz poll). Returns the click count.
function M.dePoll()
  local de = S.de
  if not de then return 0 end
  local pp, n = UI.index("Pnl_RlMDockEdit"), 0
  for _, c in ipairs(M.deKeys()) do
    local v = UI.read_check(pp, c[1])
    if v ~= nil and v ~= M.deVal(de.st, c[2]) then UI.DK.edit_toggle(de.st, c[2]); de.dirty = true; de.del = false; n = n + 1 end
  end
  if de.dk == "ore" then   -- Auto box: a read differing from the state is a click
    local c = UI.read_check(pp, "Chk_DeAuto")
    if c ~= nil and c ~= (de.auto == 1) then de.auto = c and 1 or 0; de.autoTouched = true; de.del = false; n = n + 1 end
  end
  for _, f in ipairs({ { "Edt_DeRate", "rateTxt" }, { "Edt_DePorts", "portsTxt" } }) do   -- typed boxes: remembered for Apply
    local raw = UI.read_edit(pp, f[1], false)
    if raw ~= nil then de[f[2]] = raw end
  end
  if de.dk == "ore" and not de.autoTouched and de.auto == 1 then   -- a new rate > 0 switches the dock to manual (Auto would win over the rate)
    local rt = tostring(de.rateTxt or "")
    local v = rt:match("^%d+$") and tonumber(rt) or 0
    if v > 0 and v ~= de.pr.rate then de.auto = 0; n = n + 1 end
  end
  if n > 0 then M.deRepaint() end
  return n
end
-- pool settings of the dock (same store as before: MC.pool_set on the card's pool row; rate clamped there, 0/blank = off). Order: ports/belt first, they move the clamp.
local function deSave(de)
  local r = de.cfg
  if not r or (de.dk ~= "ore" and de.dk ~= "fuel") then return end
  local function set(field, v) MC.pool_set(r.target, r.dock, field, v, de.det) end
  local pt = tostring(de.portsTxt or "")
  if pt:match("^%d+$") and tonumber(pt) ~= MC.pool_ports_eff(de.pr, de.det) then set("ports", tonumber(pt)) end
  if de.dk ~= "ore" then return end
  if de.belt ~= de.pr.belt then set("belt", de.belt) end
  local rt = tostring(de.rateTxt or "")
  if rt:match("^%d*$") and (tonumber(rt) or 0) ~= de.pr.rate then set("rate", tonumber(rt) or 0) end
  if de.auto ~= de.pr.auto then set("auto", de.auto) end
end
function M.deApply()
  local de = S.de
  if not de then return end
  M.dePoll()   -- the 1 Hz poll may be up to a second behind a click or typing
  local spec = UI.DK.edit_spec(de.st)
  if de.dirty then
    local nm = UI.DK.apply(de.name, spec)
    if nm then UI.R.queue("dock", tostring(de.id), nm) end
  end
  if de.kind ~= de.kind0 then   -- kind override (INI kind of the dock's pool rows: 0 Auto, 1 Industrial, 2 Normal)
    local tg = {}
    if not de.dirty then for _, r in ipairs(de.rows) do tg[#tg + 1] = r.target end
    elseif spec.park then tg[1] = "park"
    elseif spec.refuel then tg[1] = "refuel"
    else for _, k in ipairs(spec.ore) do tg[#tg + 1] = k end end
    for _, t in ipairs(tg) do MC.pool_set(t, de.id, "kind", de.kind, de.det) end
  end
  deSave(de)
  S.mine.realAt = 0   -- REAL re-read now
  S.de = nil; K.mineDrop(); S.painted.mineRows = nil; M.deRepaint(); M.repaint()
end
-- Delete: second click confirms. Removes the dock from Fleet's lists + all its pool rows and strips Fleet's tags from the game name (the game dock stays)
function M.deDelete()
  local de = S.de
  if not de then return end
  if not de.del then de.del = true; M.deRepaint(); return end
  MC.dock_move_save(de.id, nil)
  local nm = UI.DK.apply(de.name, {})
  if nm then UI.R.queue("dock", tostring(de.id), nm); S.gone = S.gone or {}; S.gone[tostring(de.id)] = true end
  S.de = nil; K.mineDrop(); S.painted.mineRows = nil; M.deRepaint(); M.repaint()
end
-- Re-pick: choose another dock (same list as Add dock); INI lists + pool rows move to it and Fleet's tags move from the old dock's name to the new one's
function M.deRepick()
  local de = S.de
  if not de then return end
  local have, dopts, text = {}, {}, {}
  for _, d in ipairs(M.mineDocks()) do have[tostring(d.id)] = true end
  local all = K.optDocks()
  table.sort(all, function(a, b) return a.text:lower() < b.text:lower() end)
  for _, d in ipairs(all) do
    text[tostring(d.id)] = d.text
    if not have[tostring(d.id)] then dopts[#dopts + 1] = { id = d.id, text = d.text, sub = d.station and ("Station: " .. d.station) or nil } end
  end
  S.de = nil; M.deRepaint()   -- the picker (z 10) would draw under this panel
  api.modalSelect{ title = "Move dock settings to", options = dopts, empty = "No free dock to move to.", onPick = function(nid)
    MC.dock_move_save(de.id, nid)
    if UI.DK.apply(de.name, {}) then   -- old name carries Fleet tags: move them
      local nn = UI.DK.apply(text[tostring(nid)] or "", UI.DK.edit_spec(UI.DK.edit_from(de.name)))
      if nn then UI.R.queue("dock", tostring(nid), nn) end
      UI.R.queue("dock", tostring(de.id), UI.DK.apply(de.name, {}))
    end
    K.mineDrop(); S.painted.mineRows = nil; M.repaint()
  end }
end
function M.bindDockEdit()
  local pd = UI.index("Pnl_RlMDockEdit")
  api.setVis(api.w("Pnl_RlMDockEdit"), 1)
  for _, n in ipairs({ "Btn_DeClose", "Btn_DeOutside", "Btn_DeCancel" }) do UI.bind_button(pd, n, M.deClose) end
  UI.bind_button(pd, "Btn_DeApply", M.deApply)
  UI.bind_button(pd, "Btn_DeDelete", M.deDelete)
  UI.bind_button(pd, "Btn_DeRepick", M.deRepick)
  UI.bind_button(pd, "Btn_DeAdv", function() if S.de then S.de.adv = not S.de.adv; M.deRepaint() end end)
  UI.bind_button(pd, "Btn_DeKind", function() if S.de then S.de.kind = MC.pool_cycle_kind(S.de.kind); M.deRepaint() end end)
  UI.bind_button(pd, "Btn_DeBelt", function() if S.de then S.de.belt = MC.pool_cycle_belt(S.de.belt); M.deRepaint() end end)
end
-- Belt sector (select field): effective id lowercased ('AUTO' -> 'auto'); an edit is queued like any other Mine field
local function mineBelt()
  local m = S.mine
  local ids = selIds()
  local lines = K.mineLines()
  local o = m.ov.Belt
  local sec = ids[1] and MC.get(lines, "ship." .. ids[1]) or {}
  return tostring(o and o.ini or MC.eff(K.MF.Belt, sec, MC.get(lines, nil))):lower()
end
local function mineSetBelt(id)
  local m = S.mine
  m.ov.Belt = { disp = id, ini = id }
  local ids = selIds()
  if #ids > 0 then m.pend.Belt = ids; m.store.Belt = nil else m.store.Belt = true; m.pend.Belt = nil end
  M.repaint()
end
-- pr = Pnl_PageRole (operation fields, belt/warp), pg = Pnl_PageGeneral (gen fields, dock rows, fuel icons). pg nil = Role Mine card: gen parts skipped
-- (a gen field's widgets live only on the General page: never fall back to pr for them)
local function fieldPage(f, pr, pg)
  if f.hidden then return nil end
  if f.gen then return pg end
  return pr
end
local function paintMine(pr, pg)
  local m = S.mine
  local lines = K.mineLines()
  local ids = selIds()
  local glob = MC.get(lines, nil)
  local poolRows = MC.pool_parse(glob.pool_rows or "")
  local sec = ids[1] and MC.get(lines, "ship." .. ids[1]) or {}
  for _, f in ipairs(MC.FIELDS) do
    local fd = fieldPage(f, pr, pg)
    local key = "M." .. f.w
    local o = m.ov[f.w]
    local v = o and o.disp or MC.display(f, MC.eff(f, sec, glob))
    -- no dock-tag override: the box shows the INI value (engine still honours the dock tags)
    if not fd then
      -- gen field on the Role card: not here
    elseif f.kind == "sel" then
      -- Belt: painted by UI.sel_field below (no edit box)
    elseif f.kind == "chk" then
      S.pw = S.pw or {}; local w = fd("Chk_RlM" .. f.w)   -- widget replaced: forget the marker so it is painted again
      if w and S.pw[key] ~= w then S.pw[key] = w; S.painted[key] = nil end
      if S.painted[key] ~= v and UI.check_field(fd, "Chk_RlM" .. f.w, v == "1") then S.painted[key] = v end
      if S.painted[key] ~= v then S.sig = nil end   -- widget not found yet: tick repaints again
    else
      if not UI.focused(fd, "Edt_RlM" .. f.w) and S.painted[key] ~= v then
        UI.edit_field(fd, "Edt_RlM" .. f.w, v)
        S.painted[key] = v
      end
      if f.unit ~= "" and S.painted["U." .. f.w] ~= f.unit then UI.text(fd("Txt_RlM" .. f.w .. "Unit"), f.unit); S.painted["U." .. f.w] = f.unit end
    end
  end
  UI.sel_field(pr, "Sel_RlMBelt", { get = mineBelt, display = function(v) return SEC.label(v, secs()) end,
    open = function() openSectors(SEC.MINE_SPECIALS, mineBelt(), mineSetBelt, { ores = true, ore = FS.mine_ore(selIds()[1]) }) end, repaint = function() M.repaint() end })
  UI.DGU.paint(pr, "Miner")   -- avoid dangerous sectors (danger_ui.lua)
  if not pg then return end
  for _, g in ipairs({ "Hydrogen", "Warp", "Deuterium" }) do
    if S.painted["FI." .. g] ~= true then
      local okk, why = api.itemIconOn(pg("Img_RlMFuel" .. g), MC.FUEL_ITEMS[g])
      if okk then S.painted["FI." .. g] = true
      elseif why == "pending" then S.holoPending = true; S.painted.mineRows = nil end
    end
  end
  local DK, docks, parts, cfg = UI.DK, M.mineDocks(), {}, {}
  local stns = stationsNow()
  docks = DK.by_station(docks, S.dockStation, stns)   -- Docks tab station selector (before the card grouping)
  local real = K.poolReal()
  local m = S.mine
  for i, d in ipairs(docks) do
    local pr, det, rl = K.poolRow(poolRows, d.cfg), (m.kinds or {})[d.id] or -1, real[d.cfg.target .. ":" .. d.cfg.dock]
    cfg[d.id] = { pr = pr, det = det, rl = rl }
    local ores = {}
    for _, r in ipairs(d.rows) do if r.item and r.target ~= "refuel" then ores[#ores + 1] = r.target end end
    parts[i] = d.kind .. "|" .. d.id .. "|" .. d.name .. "|" .. (d.locked and "L" or "") .. "|" .. table.concat(ores, "+") .. "|"
      .. table.concat({ pr.rate, pr.auto, pr.kind, pr.ports, pr.belt, det, rl and rl.rate or "-", rl and rl.ships or "-" }, ",")
  end
  local dl = DK.cards(docks, S.fold)   -- docks carry .kind: grouped Ore / Fuel / Misc / Parking
  local pages = DK.pages(dl, MC.PAGE_N)
  m.page = math.max(1, math.min(m.page or 1, #pages))
  local fs = {}
  for _, l in ipairs(dl) do if l.h then fs[#fs + 1] = l.folded and "F" or "O" end end
  local sig = table.concat(parts, ";") .. "#" .. m.page .. "#" .. table.concat(fs) .. "#" .. tostring(S.dockStation)
  if S.painted.mineRows ~= sig then   -- pooled slots: repaint only when the list changed
    local pgd = pages[m.page]
    m.shown = {}
    m.hdrKey = {}
    if K.DBG then probe("dock docks=" .. #docks .. " page " .. m.page .. "/" .. #pages .. " tags=" .. (function() local t = {}; for k, v in pairs(select(2, pcall(FS.dock_tags)) or {}) do t[#t + 1] = k .. ":" .. #v end; return table.concat(t, ",") end)()) end
    local function vis(n, show) api.setVis(pg(n), show and 0 or 1) end
    for i = 1, MC.PAGE_N do
      local okr, er = pcall(function()
      local l = pgd.rows[i]
      local d = l and l.d
      vis("Sz_RlMDockHdr_" .. i, l and l.h)
      vis("Bdr_RlMDockBg_" .. i, d)
      if l and l.h then
        m.hdrKey[i] = l.key
        local base = l.h:gsub(" %(continued%)$", "")
        local sumR, sumReal = 0, 0
        if l.ore then
          for _, hd in ipairs(l.docks or {}) do
            local c2 = cfg[hd.id]
            sumR = sumR + (c2 and c2.pr.rate or 0)
            sumReal = sumReal + (c2 and c2.rl and c2.rl.rate or 0)
          end
        end
        UI.text(pg("Txt_RlMDockHdr_" .. i), (l.folded and "[+] " or "[-] ") .. base .. " (" .. l.n .. ")" .. (l.ore and (" - target " .. math.floor(sumR) .. "/min, real " .. math.floor(sumReal + 0.5) .. "/min") or "") .. (l.h ~= base and " (continued)" or ""))
      end
      if d then
        m.shown[i] = d
        local c, ore, fuel = cfg[d.id], d.kind == "ore", d.kind == "fuel"
        local names = {}
        for _, r in ipairs(d.rows) do if r.item and r.target ~= "refuel" then names[#names + 1] = r end end
        UI.text(pg("Txt_RlMDockOre_" .. i), ore and (names[1].label .. (#names > 1 and (" +" .. (#names - 1)) or "")) or "")
        for k, nm in ipairs({ "Img_RlMDockOre_", "Img_RlMDockChipB_", "Img_RlMDockChipC_" }) do
          rowIcon(pg(nm .. i), (ore and names[k] and names[k].item) or ((k == 1 and fuel) and "ITEM_HydrogenFuel" or nil))
        end
        local _, DHID = LU.colChars("dock")
        for k, cell in pairs({ kind = "Sz_RlMDockKind_", ore = "Sz_RlMDockOreTxt_" }) do vis(cell .. i, not DHID[k]) end
        UI.cell(pg("Txt_RlMDockName_" .. i), d.locked and (d.name .. "  (tag)") or d.name)
        api.setVis(pg("Btn_RlMDockDel_" .. i), d.locked and 1 or 0)   -- tagged docks: no Del (S4: delete any dock)
        -- kind auto-detection label (docks.txt col 8) for every dock; an INI override (kind 1/2) shows plainly
        local ke = MC.pool_kind_eff(c.pr.kind, c.det)
        UI.cell(pg("Txt_RlMDockKindLbl_" .. i), (c.pr.kind == 1 or c.pr.kind == 2) and MC.KIND_TEXT[c.pr.kind] or ("Auto (" .. MC.KIND_TEXT[ke] .. ")"))
        vis("Row_RlMDockCfg_" .. i, ore)   -- line 2 = MAX/REAL (ore docks only); rate/auto/ports/belt live in the edit panel
        vis("Txt_RlMDockMax_" .. i, ore)
        if ore then UI.text(pg("Txt_RlMDockMax_" .. i), MC.pool_text(c.pr, c.det, c.rl)) end
        setBrush(pg("Bdr_RlMDockBg_" .. i), M.DOCKBG[ore and DK.state(c.pr.rate, c.pr.auto == 1, c.rl and c.rl.rate or 0) or "none"])
      end
      end)
      if not okr then probe("dock row " .. i .. " paint error: " .. tostring(er)) end
    end
    UI.text(pg("Txt_RlMDockPage"), "Page " .. m.page .. " / " .. #pages)
    UI.text(pg("Txt_RlMDockStation"), K.dockStationText(stns))
    S.painted.mineRows = sig
  end
end
-- write the queued keys: pend[w] = the ship ids selected when the edit was queued (ship keys go to THOSE ships, global keys to the top level).
-- One MC.save per distinct id set. Failure: retry at most every 3 s, give up after 5 failures with a hint.
local function mineFlush()
  local m = S.mine
  local groups, order = {}, {}
  for w, ids in pairs(m.pend) do
    local sig = table.concat(ids, ",")
    if not groups[sig] then groups[sig] = { ids = ids, ws = {} }; order[#order + 1] = sig end
    local g = groups[sig].ws
    g[#g + 1] = w
  end
  for _, sig in ipairs(order) do
    local grp, global, ship, gen = groups[sig], {}, {}, {}
    for _, w in ipairs(grp.ws) do
      local o = m.ov[w]
      if o then
        if K.MF[w].gen then gen[K.MF[w].k] = o.ini else (K.MF[w].sc == "global" and global or ship)[K.MF[w].k] = o.ini end
      end
    end
    if (next(gen) == nil or MC.save_general(gen)) and MC.save(global, ship, grp.ids) then
      for _, w in ipairs(grp.ws) do m.ov[w] = nil; m.pend[w] = nil end
      m.fails = 0
    else
      m.fails = (m.fails or 0) + 1
      step("mine ini write failed")
      if m.fails >= 5 then
        m.pend = {}; m.fails = 0
        S.msg = "Could not write userConfig.json"; S.hint = true
      end
      m.wAt = os.clock()
      return false
    end
  end
  K.mineDrop(); m.wAt = os.clock()
  return true
end
-- read the Mine boxes (poll, 1 Hz): typed values are clamped and stored in S.mine.ov. Returns the change count.
-- fuelOnly: read only the fuel_* keys (General fuel box: on/threshold/amount), used by the fast poll
local function pollMineFields(pr, pg, fuelOnly)
  local m, n = S.mine, 0
  local hasSel = #selIds() > 0
  for _, f in ipairs(MC.FIELDS) do
    local fd = (not fuelOnly or f.k:match("^fuel_")) and fieldPage(f, pr, pg)
    local key, prev = "M." .. f.w, S.painted["M." .. f.w]
    if fd and f.kind == "chk" and f.k:match("^fuel_") and api.reading() and UI.read_check(fd, "Chk_RlM" .. f.w) == nil then   -- reads open but the fuel box cannot be read (a held read is not a fault): once per box, with the reason
      m.nilSeen = m.nilSeen or {}
      if not m.nilSeen[f.w] then m.nilSeen[f.w] = true; print("[FleetUI] fuel check unreadable " .. f.w .. ": " .. (api.ok(fd("Chk_RlM" .. f.w)) and "IsChecked failed" or "widget missing")) end
    end
    if fd and prev ~= nil and f.kind ~= "sel" then   -- not painted yet = nothing to compare with; Belt has no box
      local v, ini
      if f.kind == "chk" then
        local c = UI.read_check(fd, "Chk_RlM" .. f.w)
        if c ~= nil then v = c and "1" or "0"; ini = v end
      else
        local name = "Edt_RlM" .. f.w
        local raw = UI.read_edit(fd, name, false)
        local focused = raw ~= nil and UI.focused(fd, name)
        if raw == "" then
          -- at most one rewrite per 2 s per box: every rewrite closes the read gate for 0.6 s (holdReads), and a box that keeps reading empty used to keep it closed for good, so no checkbox on the page was ever read (Danger flip lost)
          S.healT = S.healT or {}
          local now = os.clock()
          if not focused and tostring(prev) ~= "" and now - (S.healT[name] or -99) >= 2 then   -- prev "" (e.g. Edt_RlMRadius, default empty): the box already shows it, nothing to restore
            if S.healT[name] == nil then print("[FleetUI] edit box reads empty, restoring " .. name .. " = " .. tostring(prev)) end
            S.healT[name] = now
            UI.edit_field(fd, name, prev)
          end
        elseif raw ~= nil and not raw:match("^%d*%.?%d*$") then
          UI.edit_field(fd, name, prev)   -- letters, '-', spaces: back to the last value
        elseif raw ~= nil and tonumber(raw) and MC.fmt(tonumber(raw)) ~= prev then
          local typed = tonumber(raw)
          local i, num = MC.from_input(f, typed)
          if not (num > typed and focused) then   -- below the minimum waits for focus loss
            v, ini = MC.fmt(num), i
            if v ~= MC.fmt(typed) then UI.edit_field(fd, name, MC.display(f, i)); n = n + 1 end   -- clamped: rewrite the box now
          end
        end
      end
      if v ~= nil and v ~= prev then
        if f.kind == "chk" and f.k:match("^fuel_") then print("[FleetUI] fuel click " .. f.k .. "=" .. v) end
        S.painted[key] = v
        m.ov[f.w] = { disp = v, ini = ini }
        if hasSel then m.pend[f.w] = selIds(); m.store[f.w] = nil
        elseif f.gen then m.pend[f.w] = {}; m.store[f.w] = nil   -- General page has no Apply: gen fields (global) are written live like with ships selected
        else m.store[f.w] = true; m.pend[f.w] = nil end
        n = n + 1
      end
    end
  end
    if not fuelOnly and next(m.pend) and os.clock() - m.wAt >= ((m.fails or 0) > 0 and 3 or 1) then mineFlush() end
  return n
end
local function pollMine(pr, pg)
  return pollMineFields(pr, pg, false)
end
-- General fuel boxes, polled every 250 ms (M.tick): a changed box is written at once, no 1 s debounce. A held read is simply read on a later poll (nothing dropped, nothing repainted over it).
local function pollFuel(pr, pg)
  local m = S.mine
  local n = pollMineFields(pr, pg, true)
  if n > 0 and next(m.pend) and ((m.fails or 0) == 0 or os.clock() - m.wAt >= 3) then mineFlush() end   -- failed write: same 3 s retry gap as pollMine
  return n
end
-- Mine role applied to ids: ship_enable each, then write the settings, then mine_start each (400 ms apart)
local function applyMine(ids)
  local m = S.mine
  local set = {}
  for w in pairs(m.store) do set[w] = true end   -- only edits typed with nothing selected; queued ones go to their own ships
  local plan = MC.start_plan(ids, 400)
  local okd, sdoc = pcall(UI.SC.read)
  if okd and sdoc then plan = UI.SC.drop_start(sdoc, plan) end   -- gen.autostart_role=false: no start step
  FS.mine_apply(plan, function()
    local global, ship, gen = {}, {}, {}
    for w in pairs(set) do
      local o = m.ov[w]
      if o then
        if K.MF[w].gen then gen[K.MF[w].k] = o.ini else (K.MF[w].sc == "global" and global or ship)[K.MF[w].k] = o.ini end
      end
    end
    if (next(gen) == nil or MC.save_general(gen)) and MC.save(global, ship, ids, { K.MF.Repeat }) then   -- Repeat: written for ships without their own value (default ON)
      for w in pairs(set) do m.ov[w] = nil; m.pend[w] = nil; m.store[w] = nil end
      K.mineDrop()
    else
      step("mine ini write failed")
    end
  end)
end
-- 'Set as default': the card values become the global defaults (top-level keys)
local function mineDefault()
  local m = S.mine
  local ids = selIds()
  local glob = MC.get(K.mineLines(), nil)
  local sec = ids[1] and MC.get(K.mineLines(), "ship." .. ids[1]) or {}
  local vals, gen = {}, {}
  for _, f in ipairs(MC.FIELDS) do
    local o = m.ov[f.w]
    local raw = o and o.ini or MC.eff(f, sec, glob)
    if raw ~= "" then (f.gen and gen or vals)[f.k] = raw end
  end
  S.msg = (MC.save_general(gen) and MC.save(vals, {}, {})) and "Saved as default" or "Could not write userConfig.json"
  S.hint = true
  K.mineDrop()
  M.repaint()
end
-- Add dock: 1) target (ore, Misc, Parking, Refuel)  2) dock (already listed ones left out, busy ones marked, PARKING/REFUEL-tagged ones hidden for ore/Misc)
local function mineAddDock()
  local opts = {}
  for _, t in ipairs(MC.TARGETS) do opts[#opts + 1] = { id = t.id, text = t.label, key = t.item } end
  api.modalSelect{ title = "Add dock for", options = opts, onPick = function(tid)
    local tags, busy, have = FS.dock_tags(), FS.dock_busy(), {}
    for _, r in ipairs(MC.rows(MC.get(MC.read(), nil), tags, {})) do if r.target == tid then have[r.dock] = true end end
    local hide = {}
    if MC.hides_special(tid) then for _, k in ipairs({ "park", "refuel" }) do for _, id in ipairs(tags[k] or {}) do hide[id] = true end end end
    local docks = {}
    for _, d in ipairs(K.optDocks()) do
      if not have[d.id] and not hide[d.id] then docks[#docks + 1] = d end
    end
    table.sort(docks, function(a, b)
      local sa, sb = a.station and a.station:lower() or "\255", b.station and b.station:lower() or "\255"
      if sa ~= sb then return sa < sb end
      return a.text:lower() < b.text:lower()
    end)
    local dopts = {}
    for _, d in ipairs(docks) do
      dopts[#dopts + 1] = { id = d.id, text = d.text .. (busy[d.id] and " (busy)" or ""), sub = d.station and ("Station: " .. d.station) or nil }
    end
    api.modalSelect{ title = "Dock for " .. MC.target(tid).label, options = dopts, empty = "No docks left to add.", onPick = function(did)
      local ok, why = MC.add_dock(tid, did, tags, {})
      if not ok then S.msg = "Dock not added: " .. tostring(why); S.hint = true end
      K.mineDrop(); M.repaint()
    end }
  end }
end

-- ===== Haul card: route editor (haul_route.lua). S.route = steps (max 12), S.routeRep = repeat; FleetHaulRoute.txt through FS =====
hint = function(msg) S.msg = msg; S.hint = true; M.repaint() end
-- ===== reason box (Pnl_Reason, z10): refuse(text or list of lines), up to 8 lines; OK / backdrop close it =====
K.RS_N = 8
local function refuse(v)
  local lines = type(v) == "table" and v or { v }
  local pr = UI.index("Pnl_Reason")
  for i = 1, K.RS_N do
    UI.text(pr("Txt_RsLine_" .. i), tostring(lines[i] or ""))
    api.setVis(pr("Txt_RsLine_" .. i), lines[i] and 0 or 1)
  end
  api.setVis(api.w("Pnl_Reason"), 0)
end
function K.refuseClose() api.setVis(api.w("Pnl_Reason"), 1) end
-- footer action on the selection; nothing selected -> reason box
local function act(find, n, fn)
  UI.bind_button(find, n, function()
    local ids = selIds()
    if #ids == 0 then refuse("Select ships first"); return end
    if ownedRefuse(ids) then return end
    fn(ids)
  end)
end
-- Reason rows from the engine (FleetReasons.txt): first poll after the window opens only sets the baseline, then new rows show here (max 8)
function K.pollReasons()
  local okr, rows = pcall(FS.reasons)
  if not okr or type(rows) ~= "table" then return end
  local last = K.SESSION.lastReason or 0
  if not S.reasonBase then
    S.reasonBase = true
    for _, r in ipairs(rows) do if r.seq and r.seq > last then last = r.seq end end
    K.SESSION.lastReason = last
    return
  end
  local lines = {}
  for _, r in ipairs(rows) do
    if r.seq and r.seq > last then
      last = math.max(last, r.seq)
      if #lines < K.RS_N then lines[#lines + 1] = tostring(r.name) .. ": " .. tostring(r.text) end
    end
  end
  K.SESSION.lastReason = last
  if #lines > 0 then refuse(lines) end
end
local function haulLoad()
  if not S.routeLoaded then
    local okl, steps, rep = pcall(FS.haul_route_load, S.hlRid)   -- S.hlRid: convoy route file (nil = legacy FleetHaulRoute.txt)
    S.route = (okl and type(steps) == "table") and steps or {}
    S.routeRep = (okl and rep) and true or false
    S.routeLoaded = true
  end
  return S.route
end
-- save at most once per second; a change inside that second stays dirty until the next poll (haulFlush) or close
local function haulFlush()
  if not S.routeDirty or os.clock() - (S.routeAt or 0) < 1 then return end
  S.routeDirty = false; S.routeAt = os.clock()
  local okc, r = pcall(FS.haul_route_save, S.route, S.routeRep, S.hlRid)
  if not (okc and r ~= false) then step("haul route save failed") end
end
local function haulSave()
  haulLoad()
  S.routeDirty = true
  S.painted.haulSig = nil
  haulFlush()
end
-- convoy route editor (S.hlRid set by Btn_GpRoute): Role-page title line
function UI.hlText()
  local n, k = 0, 0
  local okl, gs = pcall(FS.rgroups_load)
  for _, g in ipairs(okl and type(gs) == "table" and gs or {}) do
    if g.role == "Haul" then n = n + 1; if tostring(g.set.rid) == tostring(S.hlRid) then k = n end end
  end
  return "Route of convoy " .. k
end
-- leaving the Role page while editing a convoy route: save its route file + the convoy list, then drop the convoy (legacy card again)
function UI.hlLeave()
  if not S.hlRid then return end
  if S.routeLoaded then pcall(FS.haul_route_save, S.route, S.routeRep, S.hlRid) end
  S.routeDirty = false
  pcall(FS.haul_groups_save, FS.rgroups_load())   -- FleetHaulGroups.txt (rep is read back from the route file just saved)
  S.hlRid, S.hlBack, S.routeLoaded = nil, nil, false
end
-- Haul groups for the Escort Follow box ("Convoy n: route r, k ships") + each convoy's leader (first id). Re-read on every Escort repaint
function UI.hgLoad()
  S.hgs = {}
  local okh, gl = pcall(FS.rgroups_load)
  for _, g in ipairs(okh and type(gl) == "table" and gl or {}) do
    if g.role == "Haul" then
      local n = #S.hgs + 1
      S.hgs[n] = { rid = tostring(g.set.rid), lead = g.ids[1] and tostring(g.ids[1]) or nil,
                   text = "Convoy " .. n .. ": route " .. tostring(g.set.rid) .. ", " .. #g.ids .. " ships" }
    end
  end
end
function UI.hgOf(rid)
  for _, h in ipairs(S.hgs or {}) do if h.rid == tostring(rid) then return h end end
end
-- docks sorted by station then name (as mineAddDock), sub = 'Station: <name>'
function K.dockOpts()
  local docks = K.optDocks()
  table.sort(docks, function(a, b)
    local sa, sb = a.station and a.station:lower() or "\255", b.station and b.station:lower() or "\255"
    if sa ~= sb then return sa < sb end
    return a.text:lower() < b.text:lower()
  end)
  local o = {}
  for _, d in ipairs(docks) do o[#o + 1] = { id = d.id, text = d.text, sub = d.station and ("Station: " .. d.station) or nil } end
  return o
end
function K.listText(list, v) for _, o in ipairs(list) do if o.id == v then return o.text end end; return tostring(v) end
K.TRANSPARENT = { R = 0, G = 0, B = 0, A = 0 }
local function paintHaul(pr)
  local steps = haulLoad()
  local top = math.max(0, #steps - HR.POOL)
  if S.haulOff > top then S.haulOff = top end
  local off = S.haulOff
  step('paintHaul start off=' .. off)
  UI.check_field(pr, "Chk_RlHRepeat", S.routeRep)
  local docks = K.optDocks()
  local parts = { tostring(off), tostring(S.items ~= nil), tostring(#steps), tostring(#docks) }
  for _, s in ipairs(steps) do parts[#parts + 1] = HR.line(s); for _, l in ipairs(HR.lines(s)) do parts[#parts + 1] = l end end
  local sig = table.concat(parts, ";")
  UI.text(pr("Txt_RlHClear"), (S.clrAt and os.clock() - S.clrAt < 3) and "Click again to confirm" or "Remove all steps")
  if S.painted.haulSig == sig then return end
  S.painted.haulSig = sig
  local byId = {}
  for _, d in ipairs(docks) do byId[d.id] = d end
  local function dockText(id)
    if id == nil or id == "" then return "Pick dock" end
    local d = byId[id]
    return d and (d.text .. (d.station and (" (" .. d.station .. ")") or "")) or ("Dock " .. id)
  end
  local function hsel(name, title, opts, get, set, display, empty, pending)
    UI.sel_field(pr, name, { title = title, options = opts, get = get, empty = empty, pending = pending, display = display, repaint = function() M.repaint() end,
      set = function(v) set(v); haulSave() end })
  end
  local function itemText(v) if v == nil or v == "" then return "Pick item" end; return itemName(v) end
  local pending = false
  for i = 1, HR.POOL do
    local si = off + i
    local s = steps[si]
    api.setVis(pr("Row_RlHStep_" .. i), s and 0 or 1)
    api.setVis(pr("Txt_RlHStepSum_" .. i), s and 0 or 1)
    if s then
      local function mine() return S.route[si] end
      UI.text(pr("Txt_RlHStepNo_" .. i), tostring(si))
      hsel("Sel_RlHStepDock_" .. i, "Dock", K.dockOpts, function() return mine() and mine().dock end, function(v) mine().dock = v end, dockText,
        "No docks found. Build a station with a dock, then pick it here.")
      hsel("Sel_RlHStepAct_" .. i, "Action", function() return HR.ACTS end, function() return mine() and mine().act end,
        function(v)
          local st = mine()
          local was = st.act
          st.act = v
          if v == "wait" and (st.amt or 0) == 0 then st.amt = 10 elseif was == "wait" and v ~= "wait" then st.amt = 0 end
        end, function(v) return K.listText(HR.ACTS, v) end)
      hsel("Sel_RlHStepItem_" .. i, "Item", function() return optItems(true) end, function() return mine() and mine().item end, function(v) mine().item = v end, itemText, nil, itemsLoading)
      local needItem, needAmt = HR.needsItem(s.act), (s.act == "load" or s.act == "unload" or s.act == "wait")
      api.setVis(pr("Sel_RlHStepItem_" .. i), needItem and 0 or 2)   -- Hidden (2) keeps the column width
      api.setVis(pr("Edt_RlHStepAmt_" .. i), needAmt and 0 or 2)
      if needItem then
        if rowIcon(pr("Img_RlHStepItemImg_" .. i), s.item ~= "any" and s.item ~= "" and s.item or nil) then pending = true end
      else
        api.setVis(pr("Img_RlHStepItemImg_" .. i), 1)
      end
      if needAmt and not UI.focused(pr, "Edt_RlHStepAmt_" .. i) then UI.edit_field(pr, "Edt_RlHStepAmt_" .. i, s.amt) end
      local nc = #s.conds
      UI.text(pr("Txt_RlHStepIf_" .. i), nc > 0 and ("IF (" .. nc .. ")") or "IF +")
      bgOf(pr("Btn_RlHStepIf_" .. i), nc > 0 and K.GOLD or "#333333")
      UI.tint(pr("Txt_RlHStepIf_" .. i), nc > 0 and "#111111" or "#AAAAAA")
      UI.text(pr("Txt_RlHStepSum_" .. i), HR.sentence(s, itemName, dockText))
      dim(pr("Btn_RlHStepUp_" .. i), si > 1)
      dim(pr("Btn_RlHStepDn_" .. i), si < #steps)
    end
  end
  UI.text(pr("Txt_RlHStepCount"), #steps .. " steps")
  UI.text(pr("Txt_RlHPage"), "Steps " .. (#steps == 0 and 0 or off + 1) .. "-" .. math.min(off + HR.POOL, #steps) .. " of " .. #steps)
  dim(pr("Btn_RlHPgUp"), off > 0)
  dim(pr("Btn_RlHPgDn"), off < top)
  api.setVis(pr("Pnl_RlHCond"), 1)
  if pending then S.painted.haulSig = nil end
  step('paintHaul end')
end

-- ===== condition modal (Pnl_Cond): S.cd = { si = step index, st = draft copy of the step }; Save writes conds/mode/minwait back =====
local function condOpen(si)
  haulLoad()
  if not S.route[si] then return end
  S.cd = { si = si, st = HR.copy(S.route[si]) }
  local pc = UI.index("Pnl_Cond")
  UI.text(pc("Txt_CdTitle"), "Conditions - step " .. si)
  UI.text(pc("Txt_CdHelp"), "Rows are read top to bottom: AND rows must all be true, OR starts an alternative (no brackets).")
  api.holdReads()
  api.setVis(api.w("Pnl_Cond"), 0)
  M.repaint()
end
local function condClose(save)
  local cd = S.cd
  if save and cd and S.route[cd.si] then
    local r = S.route[cd.si]
    r.conds, r.mode, r.minwait = cd.st.conds, cd.st.mode, cd.st.minwait
    HR.normalize(r)
    haulSave()
  end
  S.cd = nil
  api.setVis(api.w("Pnl_Cond"), 1)
  S.painted.haulSig = nil
  M.repaint()
end
local function paintCond()
  local cd = S.cd
  if not cd then return end
  step('paintCond start')
  local pc = UI.index("Pnl_Cond")
  local st = cd.st
  local function dockText(id)
    if id == nil or id == "" then return "Pick dock" end
    for _, d in ipairs(K.optDocks()) do if d.id == id then return d.text end end
    return "Dock " .. id
  end
  local function itemText(v) if v == nil or v == "" then return "Pick item" end; return itemName(v) end
  local function csel(name, title, opts, get, set, display, pending)
    UI.sel_field(pc, name, { title = title, options = opts, get = get, pending = pending, display = display, repaint = function() M.repaint() end, set = set })
  end
  local function subjOpts() local o = {}; for _, x in ipairs(HR.SUBJECTS) do o[#o + 1] = { id = x.key, text = x.label } end; return o end
  local function subjText(v) for _, x in ipairs(HR.SUBJECTS) do if x.key == v then return x.label end end; return tostring(v) end
  for i = 1, HR.MAXC do
    local c = st.conds[i]
    api.setVis(pc("Row_CdRow_" .. i), c and 0 or 1)
    if c then
      UI.text(pc("Txt_CdConn_" .. i), i == 1 and "IF" or c.conn:upper())
      csel("Sel_CdSubj_" .. i, "Look at", subjOpts, function() return c.subj end, function(v) HR.cond_set_subject(c, v) end, subjText)
      local ni = HR.subjNeedsItem(c.subj)
      csel("Sel_CdItem_" .. i, "Item", function() return optItems(false) end, function() return c.item end, function(v) c.item = v end, itemText, itemsLoading)
      api.setVis(pc("Sel_CdItem_" .. i), ni and 0 or 2)
      if ni then
        rowIcon(pc("Img_CdItemImg_" .. i), (c.item ~= "" and c.item ~= "any") and c.item or nil)
      else
        api.setVis(pc("Img_CdItemImg_" .. i), 1)
      end
      csel("Sel_CdOp_" .. i, "Is", function() return HR.OPS end, function() return c.op end, function(v) c.op = v end, function(v) return K.listText(HR.OPS, v) end)
      if not UI.focused(pc, "Edt_CdVal_" .. i) then UI.edit_field(pc, "Edt_CdVal_" .. i, c.val) end
      UI.text(pc("Txt_CdUnit_" .. i), HR.unit(c.subj))
    end
  end
  local n = #st.conds
  UI.text(pc("Txt_CdSummary"), HR.sentence(st, itemName, dockText))
  api.setVis(pc("Txt_CdEmpty"), n == 0 and 0 or 1)
  UI.text(pc("Txt_CdEmpty"), "No conditions: the ship leaves this step right away.")
  UI.text(pc("Txt_CdCount"), n >= HR.MAXC and "Max 20" or (n .. " / 20"))
  csel("Sel_CdMode", "When false", function() return HR.MODES end, function() return st.mode end, function(v) st.mode = v end, function(v) return K.listText(HR.MODES, v) end)
  if not UI.focused(pc, "Edt_CdMin") then UI.edit_field(pc, "Edt_CdMin", st.minwait) end
  step('paintCond end')
end
function UI.routeOpen(rid)
  S.hlRid, S.routeLoaded, S.haulOff, S.routeOpen, S.cd = rid, false, 0, true, nil
  S.painted.haulSig = nil
  api.holdReads()
  api.setVis(api.w("Pnl_Route"), 0)
  M.repaint()
end
function UI.routeClose()
  if not S.routeOpen then return end
  if S.cd then condClose(false) end
  UI.hlLeave()   -- saves the route file + FleetHaulGroups.txt, clears S.hlRid / S.routeLoaded
  S.routeOpen = nil
  S.painted.haulSig = nil
  api.setVis(api.w("Pnl_Route"), 1)
  M.repaint()
end
function UI.routePaint()
  local rp = UI.index("Pnl_Route")
  UI.text(rp("Txt_RtTitle"), UI.hlText())
  paintHaul(rp)
end

-- Role tab: sub-tab row picks the one visible card (S.rlRole); fields store live into S.rv[role], no selection needed
local function repaintRole()
  local pr = UI.index("Pnl_PageRole")
  api.setVis(pr("Sz_RlSubTabs"), 1)  -- tabs replace the sub-tab row
  enable(pr("Btn_RlDefault"), not (S.rlRole == "Mine" and FS.mine_blocked()))   -- 'Set as default' would edit mining settings
  for _, role in ipairs(M.ROLE_ALL) do
    local on = role == S.rlRole
    api.setVis(pr("Pnl_Rl" .. role), on and 0 or 1)
    bgOf(pr("Btn_RlTab" .. role), on and K.GOLD or "#333333")
    if role == "Mine" then dim(pr("Btn_RlTabMine"), not FS.mine_blocked()) end   -- greyed while the standalone mining mod handles mining
    if role == "Mine" then api.setVis(pr("Ovl_MineBlock"), (on and FS.mine_blocked()) and 0 or 1) end   -- Visible (eats clicks) over every Miner card; Collapsed otherwise
    UI.tint(pr("Txt_RlTab" .. role), on and "#111111" or "#FFFFFF")
    if on then
      UI.text(pr("Txt_Rl" .. role .. "Title"), S.hlRid and UI.hlText() or (S.hint and S.msg or K.TITLES[role]))   -- convoy route mode: title line says which convoy (no Txt_RlMsg in the pak)   -- 'Select ships first' shows here (no selection bar on this tab)
      local rv = S.rv[role] or {}
      S.rv[role] = rv
      if role == "Mine" then paintMine(pr, nil) end
      for _, f in ipairs(K.FIELDS[role] or {}) do
        if f.k == "sel" and f.src == "sector" then   -- Attack search area: the shared Sector Selector
          UI.sel_field(pr, f.n, { get = function() return rv[f.key] or f.def end, display = function(v) return SEC.label(v or "whole", secs()) end,
            open = function()
              openSectors(SEC.ATTACK_SPECIALS, rv[f.key] or f.def, function(id) rv[f.key] = id; FS.pick_role(f.key); M.repaint() end)
            end, repaint = function() M.repaint() end })
        elseif f.k == "sel" then
          UI.sel_field(pr, f.n, { title = f.title, options = function() return fieldOpts(f) end, empty = f.empty,
            get = function() return rv[f.key] or f.def end,
            display = function(v)
              if v == nil then return "-" end
              for _, o in ipairs(fieldOpts(f)) do if o.id == v then return o.text end end
              return tostring(v)
            end,
            set = function(v) rv[f.key] = v; FS.pick_role(f.key) end, repaint = function() M.repaint() end })
        elseif f.k == "edit" then
          -- rewrite only when the stored value changed and the user is not typing in this box
          local v, key = rv[f.key] or f.def, role .. "." .. f.key
          if not UI.focused(pr, f.n) and S.painted[key] ~= v then
            UI.edit_field(pr, f.n, v)
            S.painted[key] = v
          end
        else
          UI.check_field(pr, f.n, rv[f.key] or false)
        end
      end
      if role == "Attack" then enable(pr("Edt_RlASearchKm"), (rv.search or "whole") == "center" or rv.search == "hold") end
      if role == "Defend" or role == "Attack" then enable(pr("Edt_Rl" .. M.FIELD_PREFIX[role] .. "Flee"), not rv.fight) end
    end
  end
  step('repaint end role')
end

-- values of one role page, read from the boxes (only when api.reading()); typed values go back into S.rv
local function collect(role)
  local pr = UI.index("Pnl_PageRole")
  local rv = S.rv[role] or {}
  S.rv[role] = rv
  local vals = {}
  for _, f in ipairs(K.FIELDS[role]) do
    local v
    if f.k == "edit" then
      local cur = rv[f.key]
      if cur == nil then cur = f.def end
      v = syncBox(pr, f.n, f, cur)
    elseif f.k == "check" then v = UI.read_check(pr, f.n) end
    if v == nil then v = rv[f.key] end
    if v == nil then v = f.def end
    rv[f.key] = v
    if f.k == "edit" then S.painted[role .. "." .. f.key] = v end  -- the box already shows this value
    vals[f.key] = v
  end
  return vals
end

-- values sent to defend_set/attack_set: the typed flee value stays in rv.flee, 'fight till the end' sends flee = 0
local function stubVals(role)
  local v = collect(role)
  if role == "Defend" or role == "Attack" then v.flee = v.fight and 0 or v.flee end
  if role == "Attack" then v.search = (S.rv.Attack or {}).search or "whole" end
  return v
end

-- roles the engine does not know (FleetRoles.txt): set/clear for ids, then save. Pruning (ids not in the current NON-EMPTY ship list) only here, on a user action
local function rolesSet(ids, role)
  local r = rolesEnsure()
  for _, id in ipairs(ids) do r[tostring(id)] = role end
end
local function rolesCommit()
  local r = rolesEnsure()
  local ships = shipsNow()
  if #ships > 0 then
    local live = {}
    for _, s in ipairs(ships) do live[s.id] = true end
    for id in pairs(r) do if not live[id] then r[id] = nil end end
  end
  pcall(FS.roles_save, r)
  S.sig = nil
end

-- Escort role: ships join the selected group; none exists -> a default 'follow captain' group is created first
local function escDefault()
  local groups = escEnsure()
  if #groups == 0 then groups[1] = EG.new(K.CAPTAIN, M.ESC_DIST_DEF, "diamond"); K.escSave() end
  if not K.escSelG() then S.escSel = 1 end
end

-- Mine needs a mining laser (can_mine == false blocks it); message shows in the selection line
-- vals (optional): per-ship settings of a role group (group_tabs.lua); true = applied, nil = refused (S.msg says why)
local function applyRole(ids, role, vals)
  S.msg = nil
  if ownedRefuse(ids) then return end
  local tPick = os.clock(); probe("role pick " .. tostring(role) .. " ids=" .. table.concat(ids, ",") .. " t=" .. string.format("%.2f", tPick))
  if role == "Defend" or role == "Attack" then
    local nw = roleBlocked(ids, role)
    if #nw > 0 and anyScanning(ids) then S.msg = table.concat(nw, ", ") .. ": scanning..."; S.hint = true; M.repaint(); return end
    if #nw > 0 then S.msg = table.concat(nw, ", ") .. ": needs a weapon"; S.hint = true; M.repaint(); return end
  end
  if role == "Clean" then
    if FS.mine_blocked() then S.msg = M.MINE_BLOCKED_TEXT; S.hint = true; M.repaint(); return end
    local nw = roleBlocked(ids, role)
    if #nw > 0 and anyScanning(ids) then S.msg = table.concat(nw, ", ") .. ": scanning..."; S.hint = true; M.repaint(); return end
    if #nw > 0 then S.msg = table.concat(nw, ", ") .. ": needs a tractor (item scooper)"; S.hint = true; M.repaint(); return end
  end
  if role == "Mine" and FS.mine_blocked() then S.msg = M.MINE_BLOCKED_TEXT; S.hint = true; M.repaint(); return end
  if role == "Mine" then
    local bad = {}
    for _, s in ipairs(shipsNow()) do
      for _, id in ipairs(ids) do
        if s.id == tostring(id) and s.can_mine == false then bad[#bad + 1] = s.name end
      end
    end
    if #bad > 0 then S.msg = table.concat(bad, ", ") .. ": needs a mining laser to mine"; S.hint = true; M.repaint(); return end
    if #ids == 0 then S.msg = "Select ships first"; S.hint = true; M.repaint(); return end   -- no selection: no write, no command
    for _, id in ipairs(ids) do if EG.groupOf(escEnsure(), tostring(id)) then escRemove(tostring(id)) end end   -- Mine leaves every escort group
    UI.GP.leave(ids)
    FS.atk_clear(ids)
    applyMine(ids); rolesSet(ids, nil); S.pendRole = S.pendRole or {}; for _, id in ipairs(ids) do S.pendRole[tostring(id)] = { role = "Mine", t = tPick } end; rolesCommit(); probe(string.format("rolesCommit done dt=%.2f", os.clock() - tPick)); S.msg = "Role Miner sent"; M.repaint(); return true
  end
  if #ids == 0 then S.msg = "Select ships first"; S.hint = true; M.repaint(); return end
  -- any role change leaves every escort group first (Escort re-joins below)
  local left = 0
  for _, id in ipairs(ids) do if EG.groupOf(escEnsure(), tostring(id)) then escRemove(tostring(id)); left = left + 1 end end
  UI.GP.leave(ids)
  FS.atk_clear(ids)
  FS.set_role(ids, role)
  if role == "Attack" then FS.attack_set(ids, vals or stubVals("Attack")) elseif role == "Defend" then FS.defend_set(ids, vals or stubVals("Defend"))
  elseif role == "Clean" then FS.clean_set(ids, vals or {}) end
  rolesSet(ids, role ~= "None" and role or nil)
  S.pendRole = S.pendRole or {}; for _, id in ipairs(ids) do S.pendRole[tostring(id)] = { role = role, t = tPick } end   -- optimistic role for every role until FleetShips.txt shows it
  if role == "Escort" then
    escDefault()
    for _, id in ipairs(ids) do escAssign(tostring(id)) end
  end
  rolesCommit(); probe(string.format("rolesCommit done dt=%.2f", os.clock() - tPick))
  do   -- autostart on role change (gen.autostart_role, default on): same start as the Start button
    local okd, sdoc = pcall(UI.SC.read)
    local d, cgo, rsm = (okd and sdoc) or UI.SC.empty(), {}, {}
    for _, id in ipairs(ids) do
      local act = (not FS.group_missing(id, role)) and UI.SC.role_start(d, role, tostring(id)) or nil
      if act == "clean" then cgo[#cgo + 1] = id elseif act == "resume" then rsm[#rsm + 1] = id end
    end
    if #cgo > 0 then FS.clean_go(cgo) end
    if #rsm > 0 then FS.escort_set(rsm) end
  end
  local nogrp = FS.group_missing(ids[1], role)
  S.msg = "Role " .. rname(tostring(role)) .. " sent" .. ((role ~= "Escort" and left > 0) and (", removed from escort group" .. (left > 1 and "s" or "")) or "") .. (nogrp and ", add it to a group to start" or "")
  M.repaint()
  return true
end

pickRoleModal = function(ids, title)
  FS.pick_role("role")
  api.modalSelect{ title = title, options = roleOpts(ids), id = nil, onPick = function(id) applyRole(ids, id) end }
end

-- Dock button: ask where to go (Automatic = engine rule: unload or park), then send to the selected ships
local function dockModal(ids)
  if ownedRefuse(ids) then return end
  if #ids == 0 then refuse("Select ships first"); return end
  local busy = FS.dock_busy()
  local opts = { { id = "auto", text = "Automatic (unload or park)" } }
  for _, d in ipairs(K.dockOpts()) do
    opts[#opts + 1] = { id = d.id, text = d.text .. (busy[d.id] and " (busy)" or ""), sub = d.sub }
  end
  api.modalSelect{ title = "Dock at", options = opts, onPick = function(did)
    if did == "auto" then FS.dock_auto(ids) else FS.dock_to(ids, did) end
    hint("Dock sent to " .. #ids .. " ship(s)")
  end }
end

-- ===== bindings (once per window open; the widgets are new each open) =====
function M.bind()
  pcall(api.holoRelease)   -- fresh open = cold hologram create
  UI.reset()   -- re-open never reuses an old index
  local pf = UI.index("Pnl_PageFleet")
  local pe = UI.index("Pnl_PageEscort")
  local pr = UI.index("Pnl_PageRole")
  local function cmd(find, n, fn) UI.bind_button(find, n, function() fn(selIds()) end) end
  -- fleet page: class strip + group, selection bar, action bar (e-stop, start, hold, dock, undock, refuel)
  -- shared footer (Bdr_FlActionBar, below PageSwitcher, same on every tab)
  local pb = UI.index("Bdr_FlActionBar")
  cmd(pb, "Btn_FlEmergencyStop", FS.emergency_stop)
  function K.onlyPiloted(ids)   -- Start on the piloted ship only (PilotedShip.txt via FS.piloted): nothing is sent
    local p = tostring(FS.piloted())
    if p == "0" then return false end
    for _, id in ipairs(ids) do if tostring(id) ~= p then return false end end
    return true
  end
  K.GROUP_TAB = { Attack = "Attackers", Defend = "Defenders", Clean = "Cleaners", Haul = "Haulers", Escort = "Escort" }
  function K.ungroupedText(role) return "Add the " .. (K.RNAME[role] or role):lower() .. " to a group first (" .. K.GROUP_TAB[role] .. " tab)" end
  act(pb, "Btn_FlStart", function(ids)
    if K.onlyPiloted(ids) then hint(K.PILOT_TEXT); S.pilotMsgAt = os.clock(); return end
    local go, bad, why = {}, 0, nil
    for _, id in ipairs(ids) do local ur = FS.ungrouped_role(id); if ur then bad = bad + 1; why = why or ur else go[#go + 1] = id end end
    if bad > 0 then hint(K.ungroupedText(why)) end
    if #go > 0 then FS.start(go) end
  end)
  act(pb, "Btn_FlUndock", FS.undock)
  act(pb, "Btn_FlRefuel", FS.refuel)
  act(pb, "Btn_FlUnload", FS.unload)
  act(pb, "Btn_FlPark", FS.park)
  -- warp footer: pick a sector (shown as WARP to ...), WARP sends it to the selection, Abort stops pending/aiming warps
  UI.bind_button(pb, "Btn_FlWarpSector", function() openSectors(SEC.WARP_SPECIALS, S.warpSec, function(id) S.warpSec = id; M.repaint() end) end)
  act(pb, "Btn_FlWarpGo", function(ids)
    local sec = S.warpSec
    if sec == "pinned" then
      sec = FS.pinned()
      if sec == 0 then refuse("No sector selected. Pin one on the map or pick one in the list."); return end
    end
    FS.warp_to(ids, sec)
    hint("Warp sent to " .. #ids .. " ship(s)")
    S.warpSec = nil; M.repaint()   -- one shot: WARP / Abort disappear after use, pick a sector again for the next warp
  end)
  act(pb, "Btn_FlWarpAbort", function(ids) FS.warp_abort(ids); hint("Abort stops pending/aiming warps only"); S.warpSec = nil; M.repaint() end)
  UI.bind_button(pf, "Btn_FlChipAll", function() setFilter(nil); M.repaint() end)
  UI.bind_button(pf, "Btn_FlChipNone", function() setFilter("none"); M.repaint() end)
  for i = 1, K.CHIP_MAX do
    UI.bind_button(pf, "Btn_FlChip_" .. i, function()
      local id = S.chipIds and S.chipIds[i]
      if id then setFilter("fleet", id); M.repaint() end
    end)
  end
  UI.bind_button(pf, "Btn_FlChipMore", function()
    local o = {}
    for _, f in ipairs(S.fleets) do o[#o + 1] = { id = f.id, text = string.format("%s (%d)", f.name, #f.ships) } end
    api.modalSelect{ title = "Fleets", options = o, onPick = function(id) setFilter("fleet", id); M.repaint() end }
  end)
  UI.bind_button(pf, "Btn_FlFleetsWin", function()
    local okf, why = FS.fleet_open_window()
    if not okf then hint(tostring(why)) end
  end)
  act(pb, "Btn_FlRecall", FS.recall)
  act(pb, "Btn_FlHold2", FS.hold)
  cmd(pb, "Btn_FlDockBtn", dockModal)
  UI.bind_button(pb, "Btn_FlSend", function() if not ownedRefuse(selIds()) then K.sendEscort() end end)
  -- Select all / Unselect all act on the ships the filter shows; to clear everything: All ships, then Unselect all
  UI.bind_button(pf, "Btn_FlSelAll", function()
    local ids = {}
    for _, sh in ipairs(inFilter(shipsNow())) do ids[#ids + 1] = sh.id end
    selectAll(ids); M.repaint()
  end)
  UI.bind_button(pf, "Btn_FlUnselAll", function()
    for _, sh in ipairs(inFilter(shipsNow())) do if S.sel[sh.id] then setSel(sh.id, false) end end
    if not next(S.sel) then FS.unselect_all() end
    M.repaint()
  end)
  UI.bind_button(pf, "Btn_FlPgPrev", function() if S.fpage > 1 then S.fpage = S.fpage - 1; S.sig = nil; M.repaint() end end)
  UI.bind_button(pf, "Btn_FlPgNext", function() S.fpage = S.fpage + 1; S.sig = nil; M.repaint() end)
  -- escort page (Pnl_PageEscort)
  UI.bind_button(pe, "Btn_FlStopAll", function()
    for _, r in ipairs(S.rowsA) do escRemove(r.item.id) end
    S.escMsg = "Group emptied"
    M.repaint()
  end)
  UI.bind_button(pe, "Btn_EsStart", function() local ids = {}; for _, r in ipairs(S.rowsA or {}) do ids[#ids + 1] = r.item.id end; if #ids > 0 then FS.start(ids); S.escMsg = "Start sent to " .. #ids .. " ships"; M.repaint() end end)
  UI.bind_button(pe, "Btn_EsStop", function() local ids = {}; for _, r in ipairs(S.rowsA or {}) do ids[#ids + 1] = r.item.id end; if #ids > 0 then FS.hold(ids); S.escMsg = "Stop sent to " .. #ids .. " ships"; M.repaint() end end)
  UI.bind_button(pe, "Btn_FlEscNew", function()
    local groups = escEnsure()
    groups[#groups + 1] = EG.new(K.CAPTAIN, M.ESC_DIST_DEF, "diamond")
    K.escSave()
    S.escSel = #groups
    M.repaint()
  end)
  -- role page: default buttons send the whole form (defend_set etc.), per-card recall/hold
  -- apply/strip buttons act on the selection with the stored values; nothing selected = 'Select ships first'
  local function rcmd(n, fn)
    UI.bind_button(pr, n, function()
      local ids = selIds()
      if #ids == 0 then S.msg = "Select ships first"; S.hint = true; M.repaint(); return end
      if ownedRefuse(ids) then return end
      fn(ids)
    end)
  end
  for _, role in ipairs(M.ROLE_ALL) do
    UI.bind_button(pr, "Btn_RlTab" .. role, function() S.rlRole = role; S.hint = nil; S.msg = nil; M.repaint() end)
  end
  -- Role footer (acts on the CURRENT selection)
  rcmd("Btn_RlRecall", FS.recall)
  rcmd("Btn_RlHold", FS.hold)
  UI.bind_button(pr, "Btn_RlDefault", function()
    local role = S.rlRole
    if role == "Mine" then if not FS.mine_blocked() then mineDefault() end; return end   -- card values -> global defaults; needs no selection
    local ids = selIds()
    if #ids == 0 then S.msg = "Select ships first"; S.hint = true; M.repaint(); return end
    if ownedRefuse(ids) then return end
    if role == "Defend" then FS.defend_set(ids, stubVals("Defend"))
    elseif role == "Attack" then FS.attack_set(ids, stubVals("Attack"))
    elseif role == "Haul" then FS.haul_set(ids, { route = haulLoad(), ["repeat"] = S.routeRep })
    elseif role == "Escort" then
      local v = collect("Escort")
      FS.escort_set(ids, { follow = v.follow, dist = v.dist })
    end
  end)
  -- General tab (Pnl_PageGeneral): dock rows + add dock, e-stop
  local pg = UI.index("Pnl_PageGeneral")
  UI.bind_button(pg, "Btn_RlMAddDock", mineAddDock)
  UI.text(pg("Txt_GnEmergencyStop"), "EMERGENCY STOP")
  UI.bind_button(pg, "Btn_GnEmergencyStop", function() FS.emergency_stop(selIds()) end)
  -- Haul route editor (pooled rows), modal panel Pnl_Route
  local rtp = UI.index("Pnl_Route")
  api.setVis(api.w("Pnl_Route"), 1)
  for _, n in ipairs({ "Btn_RtClose", "Btn_RtOutside", "Btn_RtDone" }) do UI.bind_button(rtp, n, UI.routeClose) end
  for i = 1, HR.POOL do
    local function move(d)
      haulLoad()
      if HR.move(S.route, S.haulOff + i, d) then haulSave(); M.repaint() end
    end
    UI.bind_button(rtp, "Btn_RlHStepUp_" .. i, function() move(-1) end)
    UI.bind_button(rtp, "Btn_RlHStepDn_" .. i, function() move(1) end)
    UI.bind_button(rtp, "Btn_RlHStepDel_" .. i, function()
      haulLoad()
      if HR.remove(S.route, S.haulOff + i) then haulSave(); M.repaint() end
    end)
    UI.bind_button(rtp, "Btn_RlHStepIf_" .. i, function() condOpen(S.haulOff + i) end)
  end
  UI.bind_button(rtp, "Btn_RlHAddStep", function()
    haulLoad()
    local added = HR.add(S.route)
    if not added then hint("Route is full (" .. HR.MAX .. ")"); return end
    S.haulOff = math.max(0, #S.route - HR.POOL)
    S.msg = nil; S.hint = nil
    haulSave(); M.repaint()
  end)
  UI.bind_button(rtp, "Btn_RlHClear", function()
    if S.cd then return end
    haulLoad()
    if #S.route == 0 then return end
    if S.clrAt and os.clock() - S.clrAt < 3 then S.clrAt = nil; S.route = {}; S.haulOff = 0; haulSave(); M.repaint()
    else S.clrAt = os.clock(); M.repaint() end
  end)
  UI.bind_button(rtp, "Btn_RlHPgUp", function() S.haulOff = math.max(0, S.haulOff - HR.POOL); S.painted.haulSig = nil; M.repaint() end)
  UI.bind_button(rtp, "Btn_RlHPgDn", function()
    haulLoad()
    S.haulOff = math.min(math.max(0, #S.route - HR.POOL), S.haulOff + HR.POOL); S.painted.haulSig = nil; M.repaint()
  end)
  -- condition modal (Pnl_Cond): sub-pickers use modalSelect (z 10), never close it
  local pc = UI.index("Pnl_Cond")
  api.setVis(api.w("Pnl_Cond"), 1)
  for _, n in ipairs({ "Btn_CdCancel", "Btn_CdClose", "Btn_CdOutside" }) do UI.bind_button(pc, n, function() condClose(false) end) end
  UI.bind_button(pc, "Btn_CdSave", function() condClose(true) end)
  UI.bind_button(pc, "Btn_CdAdd", function() if S.cd then HR.cond_add(S.cd.st); M.repaint() end end)
  for i = 1, HR.MAXC do
    UI.bind_button(pc, "Btn_CdConn_" .. i, function() if S.cd and i > 1 and HR.cond_toggle(S.cd.st, i) then M.repaint() end end)
    UI.bind_button(pc, "Btn_CdDel_" .. i, function() if S.cd and HR.cond_remove(S.cd.st, i) then M.repaint() end end)
  end
  -- fleet pill menu (Pnl_PillMenu): hidden at start, X / backdrop close, trash per pooled row
  local pp = UI.index("Pnl_PillMenu")
  api.setVis(api.w("Pnl_PillMenu"), 1)
  for _, n in ipairs({ "Btn_PmClose", "Btn_PmOutside" }) do UI.bind_button(pp, n, pmClose) end
  for i = 1, K.PM_N do UI.bind_button(pp, "Btn_PmDel_" .. i, function() pmDelete(i) end) end
  -- header cog: opens the settings modal Pnl_Settings (Text size [-]/[+] + a button to the Combat settings page)
  local function stClose() UI.SSU.cogClose(); api.setVis(api.w("Pnl_Settings"), 1) end
  api.setVis(api.w("Pnl_Settings"), 1)
  UI.bind_button(api.w, "Btn_Cog", function()
    if UI.dev and UI.dev.open() then return end   -- own window opened
    M.applyTextSize(true); api.setVis(api.w("Pnl_Settings"), 0); UI.SSU.cog()   -- fallback: old in-window panel
  end)
  for _, n in ipairs({ "Btn_StClose", "Btn_StOutside" }) do UI.bind_button(api.w, n, stClose) end
  UI.bind_button(api.w, "Btn_StCombat", function() stClose(); api.setTab(K.TAB_CMB) end)
  UI.bind_button(api.w, "Btn_StTsMinus", function() M.stepTextSize(-1) end)
  UI.bind_button(api.w, "Btn_StTsPlus", function() M.stepTextSize(1) end)
  api.setVis(api.w("Btn_TabCombat"), 1); api.setVis(api.w("Sp_Tab8"), 1)   -- Sp_Tab8 is never built in the pak: nil is skipped
  UI.DGU = dofile(SRC .. "danger_ui.lua")({ UI = UI, SRC = SRC, M = M, getS = function() return S end, roles = rolesEnsure, reading = function() return api.reading() end, holdInfo = function() return api.holdInfo and api.holdInfo() end, setVis = function(o, v) api.setVis(o, v) end })
  UI.SSU = dofile(SRC .. "shipset_ui.lua")({ UI = UI, api = api, SRC = SRC, hint = hint })   -- cog autostart boxes only (shipset_ui.lua)
  UI.dev = dofile(SRC .. "dev_win.lua")({ UI = UI, api = api, M = M })
  UI.dev.reg()
  local RGm, DGm = dofile(SRC .. "role_groups.lua"), dofile(SRC .. "danger_cfg.lua")
  local DG_ROLE = { mine = "miner", haul = "haul", clean = "clean", escort = "escort" }
  UI.SHW = dofile(SRC .. "ship_win.lua")({ UI = UI, api = api, SRC = SRC, dim = dim, hint = hint, fuelItems = MC.FUEL_ITEMS,
    opts = { ores = (function() local o = {}; for _, t in ipairs(MC.TARGETS) do if t.item and t.id ~= "refuel" then o[#o + 1] = { id = t.id, text = t.label, item = t.item } end end return o end)(), pick = K.PICK_OPTS, idle = K.IDLE_OPTS, loiter = { { id = "hold", text = "Hold position (idle)" }, { id = "circle", text = "Circle the anchor" }, { id = "drift", text = "Drift around the anchor" } } },   -- per-ship settings window (ship_win.lua, loader id "ship")
    dockOpts = function()   -- ship window Refuel/Park dock selectors: every dock as "station / name"
      local o = {}
      for _, d in ipairs(K.optDocks()) do o[#o + 1] = { id = tostring(d.id), text = (d.station or "No station") .. " / " .. (d.text or tostring(d.id)) } end
      return o
    end,
    selShips = function() local o = {}; for _, s in ipairs(shipsNow()) do if s.sel then o[#o + 1] = s end end return o end,
    ctxOf = function(id)
      local role; for _, s in ipairs(shipsNow()) do if tostring(s.id) == tostring(id) then role = s.role end end
      local gs = escEnsure(); local gi = EG.groupOf(gs, tostring(id))
      local rk = UI.SSU.model.ROLEKEY[role] or ""
      local c = K.gsetsC   -- group values (inherit base of the per-ship combat rows), cached 2 s
      if not c or os.clock() - c.at > 2 then
        local okg, rg = pcall(FS.rgroups_load)
        c = { at = os.clock(), rg = okg and rg or {}, dg = DGm.read() }; K.gsetsC = c
      end
      local gsets, LET = {}, { Attack = "A", Defend = "D", Haul = "H" }
      local ri = RGm.groupOf(c.rg, id)
      if ri and LET[c.rg[ri].role] then gsets[LET[c.rg[ri].role]] = c.rg[ri].set end
      gsets.E = { flee = gi and gs[gi].flee or 30, dist = gi and gs[gi].dist or M.ESC_DIST_DEF, stance = gi and gs[gi].stance or "stay", lite = gi and gs[gi].lite or 2 }
      gsets.G = { avoid = DG_ROLE[rk] == nil or c.dg[DG_ROLE[rk]] ~= 0, level = c.dg.level }
      return { sid = tostring(id), group = gi and tostring(gs[gi].target) or nil, role = rk, gsets = gsets }
    end,
    iniBase = function(id)
      local c = K.iniBaseC
      if not c or os.clock() - c.at > 2 then local lines = MC.read(); c = { at = os.clock(), lines = lines, top = MC.get(lines, nil) }; K.iniBaseC = c end
      local b = {}; for k, v in pairs(c.top) do b[k] = v end
      for k, v in pairs(MC.get(c.lines, "ship." .. tostring(id))) do b[k] = v end
      return b
    end,
    groupKey = function(id) local gs = escEnsure(); local gi = EG.groupOf(gs, tostring(id)); return gi and tostring(gs[gi].target) or nil end,
    roleOpts = roleOpts, rname = rname, applyRole = applyRole, msg = function() return S.msg end, tip = tip,
    shipName = function(id) for _, s in ipairs(shipsNow()) do if tostring(s.id) == tostring(id) then return s.name, s.role end end end,
    groups = function() local o = {}; for i, g in ipairs(escEnsure()) do o[#o + 1] = { i = i, target = tostring(g.target), text = EG.label(i, g, function(id) return S.escName and S.escName[id] end) } end return o end,
    withEscSel = function(i, fn) local old = S.escSel; S.escSel = i; local ok, r = pcall(fn); S.escSel = old; if not ok then error(r) end return r end })
  UI.SHW.reg()
  function K.openShip(id) return UI.SHW.openShip(id) end
  UI.GP = dofile(SRC .. "group_tabs.lua")({ UI = UI, api = api, FS = FS, S = S, SEC = SEC, LU = LU, SRC = SRC, M = M, applyRole = applyRole, shipsNow = shipsNow, ownedRefuse = ownedRefuse,
    secs = secs, meChunk = meChunk, openSectors = openSectors, anchorOpts = function() return fieldOpts({ src = "anchor" }) end, syncBox = syncBox, enable = enable, dim = dim, tip = tip,
    setBrush = setBrush, holo = holo, doingText = doingText, distText = distText, hsPct = hsPct, hullColour = K.hullColour, rname = rname, ROLE_COL = K.ROLE_COL,
    PICK_OPTS = K.PICK_OPTS, IDLE_OPTS = K.IDLE_OPTS, WARP_OPTS = M.WARP_OPTS, COOP_OPTS = K.COOP_OPTS, EMER_OPTS = K.EMER_OPTS, MC = MC, selectAll = selectAll, selIds = selIds, openShip = K.openShip, getS = function() return S end })
  UI.GP.bind()
  UI.MT = dofile(SRC .. "miners_tab.lua")({ UI = UI, api = api, FS = FS, S = S, LU = LU, SRC = SRC, M = M, MC = MC, ST = UI.ST, applyRole = applyRole, doingText = doingText, distText = distText, hsPct = hsPct, hullColour = K.hullColour, setBrush = setBrush, holo = holo, selectAll = selectAll, poolNow = K.poolNow, poolReal = K.poolReal, getS = function() return S end, enable = enable, dim = dim, tip = tip, rname = rname, ROLE_COL = K.ROLE_COL, mineLines = K.mineLines, dockOpts = K.dockOpts, knownDocks = K.knownDocks, mineDrop = K.mineDrop, openShip = K.openShip })
  UI.MT.bind()
  UI.bindCombat()
  for i = 1, MC.PAGE_N do
    UI.bind_button(pg, "Btn_RlMDockDel_" .. i, function()
      local d = S.mine.shown and S.mine.shown[i]   -- the dock as painted, not a re-read list
      if d and not d.locked then
        for _, r in ipairs(d.rows) do if not r.locked then MC.del_dock(r.target, r.dock) end end
        K.mineDrop(); S.painted.mineRows = nil; M.repaint()
      end
    end)
    UI.bind_button(pg, "Btn_RlMDockHdr_" .. i, function() local k = S.mine.hdrKey and S.mine.hdrKey[i]; if k then UI.fold(S.fold, k); S.painted.mineRows = nil; M.repaint() end end)
    UI.bind_button(pg, "Btn_RlMDockEdit_" .. i, function() local d = S.mine.shown and S.mine.shown[i]; if d then M.openDockEdit(d.id) end end)
  end
  M.bindDockEdit()
  for _, st in ipairs({ { "Btn_RlMDockPrev", -1 }, { "Btn_RlMDockNext", 1 } }) do
    UI.bind_button(pg, st[1], function() S.mine.page = (S.mine.page or 1) + st[2]; S.painted.mineRows = nil; M.repaint() end)
  end
  UI.bind_button(pg, "Btn_RlMDockStation", function() M.pickDockStation() end)
  -- reason box (Pnl_Reason) and log dialog (Pnl_Log): hidden at open, closed by X / backdrop
  UI.bind_button(UI.index("Pnl_Reason"), "Btn_RsClose", K.refuseClose)
  UI.bind_button(UI.index("Pnl_Reason"), "Btn_RsOutside", refuseClose)
  api.setVis(api.w("Pnl_Reason"), 1)
  local plg = UI.index("Pnl_Log")
  UI.bind_button(plg, "Btn_LgClose", function() S.log = nil; M.repaintLog() end)
  UI.bind_button(plg, "Btn_LgOutside", function() S.log = nil; M.repaintLog() end)
  api.setVis(api.w("Pnl_Log"), 1)
  -- footers of the Role and Escort tabs (the shared Bdr_FlActionBar is hidden there)
  UI.text(pr("Txt_RlEmergencyStop"), "EMERGENCY STOP")
  UI.bind_button(pr, "Btn_RlEmergencyStop", function() FS.emergency_stop(selIds()) end)
  UI.bind_button(pe, "Btn_FlTgtPrev", function() S.tpage = (S.tpage or 1) - 1; M.repaint() end)
  UI.bind_button(pe, "Btn_FlTgtNext", function() S.tpage = (S.tpage or 1) + 1; M.repaint() end)
  UI.text(pe("Txt_EsEmergencyStop"), "EMERGENCY STOP")
  UI.bind_button(pe, "Btn_EsEmergencyStop", function() FS.emergency_stop(selIds()) end)
  UI.text(pe("Txt_EsUnselectTarget"), "Unselect target")
  UI.bind_button(pe, "Btn_EsUnselectTarget", function() S.sel = {}; FS.unselect_all(); S.escMsg = "Selection cleared"; M.repaint() end)
  UI.bind_button(UI.index("Pnl_Detail"), "Btn_DetClose", function() setDetail(nil) end)
  UI.bind_button(UI.index("Pnl_Detail"), "Btn_DetOutside", function() setDetail(nil) end)
  UI.bind_button(UI.index("Pnl_Detail"), "Btn_DetLogToggle", function() S.logOpen = not S.logOpen; M.repaintDetail() end)
  M.repaintDetail()
  itemsNow()   -- prefetch for the item pickers
end

-- Tab switch (called for every setTab; i = 1..3 = Fleet, Role, Escort)
function M.onTab(i)
  if S.page == K.TAB_GEN and i ~= K.TAB_GEN then   -- leaving General: the 1 Hz poll may not have seen a just-clicked box yet, read + write it now
    pcall(function() pollMine(UI.index("Pnl_PageRole"), UI.index("Pnl_PageGeneral")); if next(S.mine.pend) then mineFlush() end end)
  end
  if S.routeOpen then UI.routeClose() end   -- route modal (Pnl_Route) ends when the tab changes: route saved, convoy dropped
  S.page = i
  if i == K.TAB_ROLE then S.rlRole = "Mine" end   -- Miners tab = the Mine card only (Haulers/Attackers/Defenders/Cleaners have their own pages); convoy route mode keeps the Haul card
  S.hint = nil; S.msg = nil; S.escMsg = nil
  if i == K.TAB_ROLE or i == K.TAB_GEN then itemsNow(true) end
  if i == K.TAB_CMB then UI.CBP.reset(UI.cbp()) end   -- re-read the INI on every visit
  S.sig = nil
  M.repaint()
end

-- repaint the page currently shown (after a click). ships = the list already built this tick, else built here
local function repaintBody(ships)
  if not S.page then return end
  ships = ships or shipsNow()
  step("repaint start page=" .. tostring(S.page))
  api.setVis(api.w("Bdr_FlActionBar"), S.page == K.TAB_FLEET and 0 or 1)   -- Role and Escort tabs have their own footers
  if S.page == K.TAB_FLEET then api.paintScope(repaintFleet, ships) elseif S.page == K.TAB_ROLE then repaintRole(); if UI.MT then UI.MT.repaint(ships) end elseif S.page == K.TAB_ESC then repaintEscort(ships)
  elseif S.page == K.TAB_GEN then paintMine(UI.index("Pnl_PageRole"), UI.index("Pnl_PageGeneral"))
  elseif S.page == K.TAB_CMB then UI.paintCombat()
  elseif S.page >= UI.TAB.HAUL then UI.GP.repaint(S.page, ships) end
  if S.cd then paintCond() end
  if S.routeOpen then UI.routePaint() end
  if S.pm then paintPill() end
  ships = inFilter(ships)
  saveSession()
  step("repaint end " .. tostring(S.page))
end
-- Window size from LU.layout (configured resolution + text scale S; window grows with S, see listutil P.layout).
-- Box_WinW = the real window (realW x realH, clipped); Sz_WinVirt (inside the ScaleBox) = virtW x virtH = real / S so the scaled content is exactly real. Old pak without them = nothing happens
function M.applyWinWidth()
  local px, py, vx, vy = LU.curWinSize()
  local bw, vb = api.w("Box_WinW"), api.w("Sz_WinVirt")
  local key = px .. "x" .. py .. "@" .. LU.pct()   -- S in the key: window size and virt size both change with it
  if not bw or (S.winKey == key and S.winWo == bw and S.winVo == vb) then return end   -- reopened window = new widget object: set again
  local ok1 = pcall(function() bw:SetMinDesiredWidth(px); bw:SetMaxDesiredWidth(px); bw:SetMinDesiredHeight(py); bw:SetMaxDesiredHeight(py) end)
  if vb then pcall(function()
    vb:SetMinDesiredWidth(vx); vb:SetMaxDesiredWidth(vx); vb:SetMinDesiredHeight(vy); vb:SetMaxDesiredHeight(vy)
  end) end
  if ok1 then S.winKey, S.winWo, S.winVo = key, bw, vb end
end
-- Text size: pref text_size_pct (FleetUiPrefs.txt next to FleetSettings.ini, Lua-written: FleetSettings.ini keys belong to the C++ config) -> pak ScaleBox Sc_TextSize.SetUserSpecifiedScale(pct/100)
-- Stored in userConfig.json section ui (key text_size_pct), GLOBAL scope (not per save). K.loadPct also runs on a store change (the importer may finish after this load).
K.UCS = dofile(SRC .. "uc_store.lua")
function K.loadPct()
  local v = K.UCS.get().get("ui", "text_size_pct", nil)
  if v then LU.setPct(LU.parsePref("\ntext_size_pct=" .. v .. "\n")) end
end
pcall(K.loadPct)
-- ONE store instance for all FleetUI modules (uc_store.lua: path beside config.json, MSCore.world key when present). Any store change (C++ write, import, save switch): reset every cache that holds config, repaint.
K.UCS.get().on_change(function()
  pcall(function() if UI.ST then UI.ST.loaded = false end end)   -- ship_tags: tags + role tags
  pcall(function() if UI.SN then UI.SN.loaded = false end end)   -- ship_numbers
  K.iniBaseC = nil; S.painted = {}; S.sig = nil; S.mnCache = nil; S.rgGroups = nil; S.escGroups = nil; S.mnPins = nil   -- per-open loads (groups, escort groups, pins) reload on next paint
  pcall(K.loadPct); pcall(M.applyTextSize, true)
  pcall(M.repaint)
end)
function M.applyTextSize(force)
  pcall(function()   -- own windows: scale + value text
    if api.subScale then api.subScale(LU.pct() / 100) end
    local f = api.subFind and api.subFind("dev"); if f then UI.text(f("Txt_StTsVal"), LU.pct() .. "%") end
  end)
  local sc = api.w("Sc_TextSize")
  if not sc then return end   -- old pak without the ScaleBox: nothing happens
  local p = LU.pct()
  if not force and S.tsO == sc and S.tsP == p then return end
  if pcall(function() sc:SetUserSpecifiedScale(p / 100) end) then S.tsO, S.tsP = sc, p end
  pcall(function() UI.text(api.w("Txt_StTsVal"), p .. "%") end)
end
function M.stepTextSize(dir)
  LU.setPct(LU.stepPct(LU.pct(), dir))
  pcall(function() K.UCS.get().set("ui", "text_size_pct", LU.pct(), "global") end)
  S.sig = nil; S.painted = {}; S.mnCache = nil   -- row limits changed: force every row/text to repaint (painted = {} also clears painted.mineRows; mnCache = miners tab data cache)
  M.applyTextSize()
  M.applyWinWidth()   -- Sz_WinVirt = W/S x H/S: the window itself keeps its size
  M.repaint()
end
function M.repaint(ships)
  pcall(M.applyWinWidth)
  pcall(M.applyTextSize)
  S.gateHold = false
  local r = table.pack(pcall(api.paintScope, function() return withPaint(repaintBody, ships) end))
  -- loader overlay: hidden once the first Fleet paint is done (or any other tab painted fine); a failed first Fleet paint keeps it with an error label
  if r[1] then
    if S.fleetPainted or S.page ~= K.TAB_FLEET then api.setVis(api.w("Pnl_FlLoading"), 1) end   -- same condition that arms the hooks below
  elseif S.page == K.TAB_FLEET and not S.fleetPainted then
    S.loadFail = true
    api.setText(api.w("Txt_FlLoading"), "Fleet failed to load. See UE4SS.log")
    api.setVis(api.w("Pnl_FlLoading"), 0)
  end
  if r[1] and not S.gateHold then S.anyPainted = true end   -- any tab, guard already restored; a calm-gate hold is not a paint
  if S.anyPainted then api.armHooks() end
  if not r[1] then error(r[2], 0) end
  return table.unpack(r, 2, r.n)
end

-- a click toggled one ship: repaint only that row + the selection texts (never the whole list)
local function repaintSelBody(id)
  if S.page ~= K.TAB_FLEET then return M.repaint() end
  step("repaintSel id=" .. tostring(id))
  for f, idx in pairs(S.entF) do
    local i = idx()
    local r = i and S.rowsF[i]
    if r and r.item and r.item.id == id then
      r.item.sel = S.sel[id] == true
          pcall(paintRow, r, f, i, S.entE[f])
    elseif r and r.k == "hdr" and r.ids then   -- role checkbox follows the ship ticks
      r.allsel = UI.JM.all_sel(r.ids, S.sel)
      pcall(paintRow, r, f, i, S.entE[f])
    end
  end
  local ships = inFilter(shipsNow())
  fleetBar(shipsNow())
  saveSession()
end
function M.repaintSel(id)
  return withPaint(repaintSelBody, id)
end

-- n0: number -> whole-number text; cm: "cur / max" text; frac: cur/max bar fraction (0 when unknown)
local function n0(v) return string.format("%d", math.floor(v + 0.5)) end
function K.frac(c, m) return (c and m and m > 0) and c / m or 0 end

-- cargo icon; true while MSCore still answers pending (never a permanent miss: the first call in a fresh state is always pending)
local function icon(img, key)
  if not api.ok(img) then return false end
  if S.iconApplied[img] == key then api.setVis(img, 0); return false end
  if S.iconMiss[key] then api.setVis(img, 2); return false end
  local tex, why = api.itemIcon(key, holoOpts())
  if api.ok(tex) and K.setTex(img, tex) then S.iconApplied[img] = key; api.setVis(img, 0); return false end
  api.setVis(img, 2)
  if why == "pending" then S.holoPending = true; return true end
  S.iconMiss[key] = true
  step("icon why=" .. tostring(why) .. " key=" .. tostring(key))
  return false
end

local function repaintDetailBody()
  local pd = api.w("Pnl_Detail")
  if not S.detail then api.setVis(pd, 1); return end
  api.setVis(pd, 0)
  step("detail")
  local ship
  for _, s in ipairs(shipsNow()) do if s.id == S.detail then ship = s; break end end
  if not ship then setDetail(nil); return end
  local f = UI.index("Pnl_Detail")
  local okd, d = pcall(FS.detail)
  if not (okd and d and d.id == S.detail) then d = {} end
  UI.text(f("Txt_DetTitle"), "Ship details")
  -- head column ~316 px (card 720): name (size 21) max 22 chars, Doing line (size 11) max 48 chars; UMG ellipsis is the second guard
  local function detFit(t, n)
    t = tostring(t or "")
    if #t <= n then return t end
    return t:sub(1, n - 3) .. "..."
  end
  UI.text(f("Txt_DetName"), detFit(ship.name, 22))
  UI.chip(f, "Bdr_DetChip", "Txt_DetRole", rname(ship.role), K.ROLE_COL[ship.role] or "A0A0A0")
  api.setVis(f("Sz_DetSpeed"), d.speed and 0 or 1)
  if d.speed then UI.text(f("Txt_DetSpeed"), n0(d.speed) .. " m/s") end
  api.setVis(f("Sz_DetDoing"), 0)
  UI.text(f("Txt_DetDoing"), detFit("Doing: " .. doingText(ship), 48))
  api.setVis(f("Row_DetPower"), d.energy and 0 or 1)
  if d.energy then
    UI.bar(f("PB_DetPower"), d.energy / 100, "C38800")
    UI.text(f("Txt_DetPowerPct"), n0(d.energy) .. "%")
  end
  UI.bar(f("PB_DetHull"), K.frac(d.hull, d.hullmax), "6AA8FF")
  UI.text(f("Txt_DetHullPct"), d.hull and (n0(d.hull) .. " / " .. (d.hullmax and n0(d.hullmax) or "--")) or "--")
  UI.bar(f("PB_DetShield"), K.frac(d.shield, d.shieldmax), "66CCDD")
  UI.text(f("Txt_DetShieldPct"), d.shield and (n0(d.shield) .. " / " .. (d.shieldmax and n0(d.shieldmax) or "--")) or "--")
  UI.bar(f("PB_DetCargo"), K.frac(d.used, d.cap), "42DA41")
  UI.text(f("Txt_DetCargoPct"), d.used and (n0(d.used) .. "/" .. (d.cap and n0(d.cap) or "--")) or "--")
  if not S.fuelAt or os.clock() - S.fuelAt > 2 then local okf, fm = pcall(FS.ship_fuel); S.fuel, S.fuelAt = (okf and type(fm) == "table") and fm or {}, os.clock() end
  local fu = (S.fuel or {})[tostring(ship.id)]
  api.setVis(f("Txt_DetFuel"), fu and 0 or 1)
  if fu then UI.text(f("Txt_DetFuel"), "Fuel " .. tostring(fu.fuel or "-") .. "    Warp " .. tostring(fu.warp or "-")) end
  api.setVis(f("Txt_DetLowPower"), d.lowpower and 0 or 1)
  local its = d.items or {}
  local GRID_COLS, GRID_N = 8, 48
  local GRID_TILE_PX = 46 -- mirror of DET_TILE in add_fleet_window.py
  local total = math.min(GRID_N, (d.invsize and d.invsize > 0) and math.floor(d.invsize) or math.max(d.cap and d.cap > 0 and math.floor(d.cap) or 0, #its))
  total = math.max(total, math.min(#its, GRID_N))
  local rows = math.ceil(total / GRID_COLS)
  local parts = { tostring(d.id), tostring(d.invsize), tostring(total), tostring(#its) }
  for _, it in ipairs(its) do parts[#parts + 1] = tostring(it.key) .. ":" .. tostring(it.amount) end
  local sg = table.concat(parts, "|")
  if S.cargoSig ~= sg or S.cargoPending then
    local pending = false
    for r = 1, GRID_N / GRID_COLS do api.setVis(f("Row_DetG_" .. r), r <= rows and 0 or 1) end
    for i = 1, GRID_N do
      local til = f("Til_DetC_" .. i)
      if i > total then
        api.setVis(til, 1)
      else
        api.setVis(til, 0)
        local it = its[i]
        setBrush(f("Bdr_DetCS_" .. i), it and "2B2B2B" or "1E1E1E")
        api.setVis(f("Txt_DetCA_" .. i), it and 0 or 1)
        if it then
          UI.text(f("Txt_DetCA_" .. i), n0(it.amount))
          if icon(f("Img_DetCI_" .. i), it.key) then pending = true end
        else
          api.setVis(f("Img_DetCI_" .. i), 1)
        end
        if api.ok(til) then pcall(function() til:SetToolTipText(FText(it and tostring(it.name or "") or "")) end) end
      end
    end
    S.cargoSig, S.cargoPending = sg, pending
  end
  -- scrollbar only on real overflow; re-evaluated every repaint (log toggle changes the visible height)
  local scr = f("Row_DetCargoScroll")
  if api.ok(scr) then
    local oka, av = pcall(function() return scr:GetCachedGeometry():GetLocalSize().Y end)
    local avail = (oka and type(av) == "number" and av > 20) and av or 150
    local want = (rows * GRID_TILE_PX > avail) and 0 or 1
    if S.cargoScroll ~= want then
      if pcall(function() scr:SetScrollBarVisibility(want) end) then S.cargoScroll = want end
    end
  end
  api.setVis(f("Txt_DetNoCargo"), (#its == 0 and not (d.cap and d.cap > 0)) and 0 or 1)
  UI.text(f("Txt_DetLog_1"), "")
  api.setVis(f("Txt_DetLog_1"), 1)
  api.setVis(f("Col_DetLogBody"), S.logOpen and 0 or 1)
  UI.text(f("Txt_DetLogChev"), S.logOpen and "v" or "^")
  if S.logOpen then
    local okl, lines = pcall(FS.log, S.detail, 9)
    if not okl then lines = {} end
    for i = 2, 10 do UI.text(f("Txt_DetLog_" .. i), lines[i - 1] or (i == 2 and "No activity yet") or "") end
  end
  holo(f("Img_DetHolo"), S.detail)
end
function M.repaintDetail()
  return withPaint(repaintDetailBody)
end

-- ===== log dialog (Pnl_Log): S.log = ship id; newest first, 30 lines; signature skip when nothing changed =====
K.LOG_N = 30
function K.repaintLogBody()
  local pl = api.w("Pnl_Log")
  if not S.log then S.logSig = nil; api.setVis(pl, 1); return end
  api.setVis(pl, 0)
  local f = UI.index("Pnl_Log")
  local name = tostring(S.log)
  for _, s in ipairs(shipsNow()) do if s.id == S.log then name = s.name end end
  local okl, lines = pcall(FS.log, S.log, K.LOG_N)
  if not okl or type(lines) ~= "table" then lines = {} end
  local sg = name .. "|" .. table.concat(lines, "\n")
  if sg == S.logSig then return end
  S.logSig = sg
  UI.text(f("Txt_LgTitle"), "Log: " .. name)
  for i = 1, K.LOG_N do
    local t = lines[i] or (i == 1 and "No activity yet") or ""
    UI.text(f("Txt_LgLine_" .. i), t)
    api.setVis(f("Txt_LgLine_" .. i), t == "" and 1 or 0)
  end
end
function M.repaintLog()
  return withPaint(K.repaintLogBody)
end
function M.openLog(id) S.log = id; M.repaintLog() end  -- Log button on any ship row (fleet, miners, escort, groups)

function M.onClose()
  pcall(function() if S.page == K.TAB_GEN then pollMine(UI.index("Pnl_PageRole"), UI.index("Pnl_PageGeneral")) end
    if next(S.mine.pend) then step("fuel flush on hide"); mineFlush() end end)
  saveSession()
  S.log = nil
  if S.detail then FS.ship_detail(0) end
  UI.hlLeave()
  if S.routeDirty then pcall(FS.haul_route_save, S.route, S.routeRep) end
  if S.cbp then pcall(UI.CBP.flush, S.cbp, true) end
  pcall(api.holoRelease)
  S = fresh()
  UI.reset()
end

-- persistent window: close only hides the instance. State and widgets stay (row signatures, pools, index); panels and engine-side detail are closed.
function M.onHide()
  pcall(function() if S.page == K.TAB_GEN then pollMine(UI.index("Pnl_PageRole"), UI.index("Pnl_PageGeneral")) end
    if next(S.mine.pend) then step("fuel flush on hide"); mineFlush() end end)
  saveSession()
  if S.routeOpen then pcall(UI.routeClose) end
  UI.hlLeave()
  if S.routeDirty then pcall(FS.haul_route_save, S.route, S.routeRep); S.routeDirty = false end
  if S.detail then pcall(setDetail, nil) end
  if S.cd then pcall(condClose, false) end
  if S.pm then pcall(pmClose) end
  if S.log then S.log = nil; pcall(M.repaintLog) end
  pcall(K.refuseClose)
  if S.de then S.de = nil; pcall(M.deRepaint) end
  S.warpSec, S.hint, S.msg, S.escMsg = nil, nil, nil, nil
end
-- crash guard reset: fleet_win M.open calls this on every open (fresh or persisted)
function M.calmReset() S.gOpenAt = nil; S.gStable = 0; S.gShipN = nil end
-- window shown again: refresh the data, rows with an unchanged signature are not repainted (no walk, no full paint)
function M.onShow()
  S.sig, S.tAt = nil, 0
  pcall(fleetsRefresh, true)
end

-- ===== Fleet tab: role-group header checkbox (select all / none of the role) =====
-- header box differing from the painted state (r.allsel, kept current by repaint) is a click: set the whole role to the box value. Polled every M.tick (250 ms)
function M.fgPoll()
  if S.page ~= K.TAB_FLEET then return 0 end
  local n = 0
  for f, idx in pairs(S.entF) do
    local i = idx()
    local r = i and S.rowsF and S.rowsF[i]
    if r and r.k == "hdr" and r.ids then
      local v = UI.read_check(f, "Chk_FgSelect")
      if v ~= nil and v ~= (r.allsel == true) then
        for _, id in ipairs(UI.JM.to_change(r.ids, S.sel, v)) do setSel(id, v) end
        if not v and not next(S.sel) then FS.unselect_all() end
        n = n + 1
      end
    end
  end
  if n > 0 then S.sig = nil; M.repaint() end
  return n
end
-- checkboxes have no click event: poll them (page visible only) and call the stub on change. Returns the change count.
-- Role page only: card checks call the card's setter. Fleet selection = Btn_FrSel (bindFleetEntry), no poll.
K.CHK_SETTER = { Defend = "defend_set", Attack = "attack_set" }
K.AMT = { min = 0, max = 9999, int = true }   -- Haul route step amount / condition number (whole numbers)
function UI.routePoll()
  local n = 0
  local rp = UI.index("Pnl_Route")
  local steps = haulLoad()
  for i = 1, HR.POOL do
    local st = steps[S.haulOff + i]
    if st and (st.act == "load" or st.act == "unload" or st.act == "wait") then
      step('poll haul amt ' .. i)
      local t = syncBox(rp, "Edt_RlHStepAmt_" .. i, K.AMT, st.amt)
      if t ~= nil then st.amt = t; haulSave(); n = n + 1 end
    end
  end
  if S.cd then   -- the draft only, never the route
    step('poll cond')
    local pc = UI.index("Pnl_Cond")
    for i, c in ipairs(S.cd.st.conds) do
      local t = syncBox(pc, "Edt_CdVal_" .. i, { min = 0, max = HR.unit(c.subj) == "%" and 100 or 999999, int = true }, c.val)
      if t ~= nil then c.val = t; n = n + 1 end
    end
    local t = syncBox(pc, "Edt_CdMin", K.AMT, S.cd.st.minwait)
    if t ~= nil then S.cd.st.minwait = t; n = n + 1 end
  end
  step('poll haul chk')
  local rv = UI.read_check(rp, "Chk_RlHRepeat")
  if rv ~= nil and rv ~= S.routeRep then S.routeRep = rv; haulSave(); n = n + 1 end
  haulFlush()
  return n
end
function M.pollChecks()
  local n, edits = 0, 0
  n = n + M.dePoll()   -- fgPoll runs every tick (M.tick), not here
  n = n + UI.SHW.poll()   -- ship settings window (only while open)
  n = n + UI.SSU.cogPoll()   -- cog autostart boxes (only while the cog panel is open)
  if UI.dev then n = n + UI.dev.tick() end
  if S.page == K.TAB_GEN then   -- General tab: Mine fields (gen ones live here), typed values stored/flushed like the Role Mine card
    local ng = pollMine(UI.index("Pnl_PageRole"), UI.index("Pnl_PageGeneral"))
    if ng > 0 then n = n + ng; M.repaint() end
  end
  if S.page == K.TAB_CMB then n = n + UI.CBP.poll(UI.cbp()) end   -- Combat tab: boxes -> INI (1 Hz, at most one write per second)
  if S.page == K.TAB_CMB then UI.CBP.chunks(UI.cbp()) end   -- Combat tab: chunk counter (ChunkStats.txt, re-read at most 1 Hz)
  if (S.page or 0) >= UI.TAB.HAUL then n = n + UI.GP.poll(S.page) end   -- group pages (Haulers/Attackers/Defenders/Cleaners): settings boxes -> group + ship files
  if S.routeOpen then n = n + UI.routePoll() end
  if S.page == K.TAB_ESC then n = n + UI.DGU.poll(UI.index("Pnl_PageEscort"), "Escort") end
  if S.page == K.TAB_ESC then   -- Other targets search box (read only, never rewritten): change -> page 1 + repaint
    local q = UI.read_edit(UI.index("Pnl_PageEscort"), "Edt_FlTgtSearch", false)
    if q ~= nil and q ~= (S.tq or "") then S.tq = q; S.tpage = 1; n = n + 1; M.repaint() end
  end
  if S.page == K.TAB_ROLE then
    local pr = UI.index("Pnl_PageRole")
    for _, role in ipairs(M.CARD_ROLES) do
      local rv = S.rv[role] or {}
      S.rv[role] = rv
      for _, f in ipairs(K.FIELDS[role]) do
        if f.k == "check" then
          local c = UI.read_check(pr, f.n)
          if c ~= nil and c ~= (rv[f.key] or false) then
            rv[f.key] = c
            n = n + 1
            if f.key == "fight" then edits = edits + 1 end   -- repaint dims/undims the flee box
            local ids = selIds()   -- the value is stored either way; only a selection gets the command
            if #ids > 0 then
              if role == "Escort" then FS.escort_set(ids, { follow = rv.follow, dist = rv.dist or M.ESC_DIST_DEF })
              elseif f.key == "fight" then FS[K.CHK_SETTER[role]](ids, { fight = c, flee = c and 0 or (rv.flee or 30) })
              else FS[K.CHK_SETTER[role]](ids, { [f.key] = c }) end
            end
          end
        elseif f.k == "edit" then   -- live store: typed number -> S.rv[role][key] (clamped, rewritten in the box at once), no selection needed
          local cur = rv[f.key]
          if cur == nil then cur = f.def end
          local t = syncBox(pr, f.n, f, cur)
          if t ~= nil then rv[f.key] = t; S.painted[role .. "." .. f.key] = t; edits = edits + 1 end
        end
      end
    end
    if S.rlRole == "Mine" then edits = edits + pollMine(pr, nil) + UI.DGU.poll(pr, "Miner") end
    if edits > 0 then n = n + edits; M.repaint() end
  end
  return n
end

-- called from the refresh loop: repaints only when the ship list text changed (window open)
function M.tick()
  local tc = M.tickCache   -- ship list read at most 1x/s, shared by ST.tick and SN.tick
  if not tc then tc = { sn = nil, at = -1e9 }; M.tickCache = tc end
  if os.clock() - tc.at >= 1 then tc.sn = shipsNow(); tc.at = os.clock() end
  local function snNow() return tc.sn end
  if os.clock() - (K.ucAt or -1e9) >= 2 then K.ucAt = os.clock(); pcall(K.UCS.get().poll) end   -- userConfig.json: pick up C++ writes, world key changes (fires the cache resets above)
  pcall(UI.ST.tick, snNow, UI.R)   -- own 1 s throttle (T.PERIOD), runs with the window closed too
  pcall(function() UI.SN = UI.SN or dofile(SRC .. "ship_numbers.lua"); UI.SN.tick(snNow, UI.R) end)   -- duplicate names -> 'Name 1/2/3' (own 1 s throttle)
  if not S.page then return end
  if S.page == K.TAB_GEN then pcall(function() if pollFuel(UI.index("Pnl_PageRole"), UI.index("Pnl_PageGeneral")) > 0 then M.repaint() end end) end   -- General fuel boxes: 250 ms poll, click written at once
  if S.page == K.TAB_FLEET and not S.fleetPainted and not S.loadFail then   -- loader dots, 250 ms
    S.ld = ((S.ld or 0) % 3) + 1
    api.setText(api.w("Txt_FlLoading"), "Loading Fleet" .. string.rep(".", S.ld))
  end
  if S.page == K.TAB_FLEET then pcall(M.fgPoll) end   -- role-header select box: 250 ms (CheckBox has no click event); everything else below on the 1 s throttle
  if os.clock() - S.tAt < (S.holoPending and 0.25 or 1) then return end
  S.tAt = os.clock()
  if S.items == nil and S.itemTries < 40 then S.itemTries = S.itemTries + 1; itemsNow() end
  if S.clrAt and os.clock() - S.clrAt >= 3 then S.clrAt = nil; M.repaint() end
  step('tick start prepass=' .. tostring(api.prepassCount and api.prepassCount() or '?'))
  step('poll start')
  M.pollChecks()
  step('poll end')
  step('fleets start')
  fleetsRefresh()   -- throttled 3 s, Fleet tab only; a change nulls S.sig so the repaint below runs
  step('fleets end')
  K.pollReasons()
  if S.detail then M.repaintDetail() end
  if S.log then M.repaintLog() end
  local ships = shipsNow()                                       -- built once per tick, after the poll
  local parts = { tostring(S.page) .. ':' .. tostring(S.fpage) }
  for _, s in ipairs(ships) do
    parts[#parts + 1] = s.id .. s.role .. s.status .. assignSig(s) .. tostring(s.cargo) .. tostring(s.hull) .. tostring(s.sel) .. tostring(S.escGroups and EG.groupOf(S.escGroups, s.id))
  end
  local okSs, ssg = pcall(function() return UI.SS.sig(FS.sector_scan_state(), FS.sector_danger()) end)   -- scan state / danger rows change -> repaint Sectors list
  parts[#parts + 1] = okSs and ssg or ""
  local sig = table.concat(parts, ";")
  if sig ~= S.sig then
    S.sig = sig
    step("tick repaint")
    M.repaint(ships)
  elseif S.holoPending then S.holoPending = false; step("tick holo retry"); M.repaint(ships)
  end
  step('tick end')
end

-- ids of the player's ships (window closed or open) for the background hologram prewarm in fleet_win. Never throws.
function M.shipIds()
  local ids = {}
  local okS, st = pcall(function() return FS and FS.get_state() end)
  if okS and type(st) == "table" then
    for _, sh in ipairs(st.ships or {}) do local n = tonumber(sh.id); if n then ids[#ids + 1] = n end end
  end
  return ids
end

function M.init(a)
  api = a
  UI.init(a)
  FS = dofile(SRC .. "fleet_stubs.lua")
  do   -- self-test controller (window binds it in S5b); a load error must not break the Fleet UI
    local okS, C = pcall(function() return dofile(SRC .. "selftest_ui.lua").new({ fleet = FS, api = api, M = M, R = UI.R, MC = MC, SC = UI.SC }) end)
    UI.selftest = okS and C or nil
    -- engine tick: always-on game-thread timer, independent of window visibility (the window only shows status)
    if UI.selftest and api.loopGT then api.loopGT(250, function() pcall(UI.selftest.tick); return false end) end
  end
  local pal = { Gold = K.GOLD }
  for k, v in pairs(K.ROLE_COL) do pal[k] = v end
  UI.palette(pal)
end

-- self-test hooks (selftest_steps_move.lua via the S5 window): role change and the selected ids
M.selftest_api = { applyRole = applyRole, selIds = selIds }

return M
