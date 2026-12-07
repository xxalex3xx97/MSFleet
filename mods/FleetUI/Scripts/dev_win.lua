-- Dev settings window (WBP_FleetDevSettings): cog options + Combat/engine page, moved 1:1. Loader says unavailable -> D.open() false -> caller uses the old in-window UI.
return function(X)
  local UI, api, M = X.UI, X.api, X.M
  local SRC = debug.getinfo(1, "S").source:match("^@(.*[/\\])") or ""
  local okBT, BT = pcall(dofile, SRC .. "body_tp.lua")
  if not (okBT and type(BT) == "table") then BT = nil end
  local D = {}
  function D.find() return api.subShown and api.subShown("dev") and api.subFind("dev") or nil end   -- nil = old UI is the active surface
  function D.open() return api.subOpen ~= nil and api.subOpen("dev") == true end
  function D.reg()   -- register with the sub-window loader (idempotent; closures reach D by indirection)
    if api.subReg then api.subReg("dev", { pkg = "/Game/FleetUI/WBP_FleetDevSettings", name = "WBP_FleetDevSettings_C", scale = "Sc_TextSize",
      must = { "Btn_DvClose", "Btn_DvOutside", "Btn_StTsPlus", "Chk_SsAutoLoad", "Btn_CbSec_1", "Edt_CbVal_16", "Txt_CbChunks" },
      bind = function(f) D.bind(f) end, onShow = function() D.show() end, onHide = function() D.hide() end }) end
  end
  -- Self-test panel (controller UI.selftest, selftest_ui.lua). Every widget lookup is guarded: an old pak without them shows nothing.
  local ST = { confirm = false, title = "", body = "", ship = "", msg = nil, last = {}, lastState = nil }
  local function stBusy(s) return s == "checking" or s == "confirm" or s == "running" or s == "restoring" end
  local function stList(why) if type(why) ~= "table" then return tostring(why) end; local t = {}; for i, v in ipairs(why) do t[i] = tostring(v) end; return table.concat(t, "; ") end
  local function stVis(f, nm, on)   -- ESlateVisibility: 0 Visible, 1 Collapsed
    local v = on and 0 or 1
    if ST.last[nm] == v then return end
    local o = f(nm); if o and api.ok(o) then pcall(function() o:SetVisibility(v) end); ST.last[nm] = v end
  end
  local function stTxt(f, nm, s)
    if ST.last[nm] == s then return end
    local o = f(nm); if o and api.ok(o) then UI.text(o, s); ST.last[nm] = s end
  end
  local function stStart(resume)
    if not UI.selftest or stBusy(UI.selftest.status().state) then return end
    local r = resume and UI.selftest.resume_request() or UI.selftest.start_request()
    if not r.ok then ST.msg = "Refused: " .. stList(r.why); return end
    ST.msg, ST.confirm, ST.title, ST.body, ST.ship = nil, true, r.title, r.body, r.title
  end
  function D.selfPaint()
    local f = D.find(); if not f or not UI.selftest then return end
    local s = UI.selftest.status()
    if s.state ~= ST.lastState then ST.msg, ST.lastState = nil, s.state end
    if s.state ~= "checking" and s.state ~= "confirm" then ST.confirm = false end
    stVis(f, "Btn_StSelfTest", not stBusy(s.state))
    stVis(f, "Btn_StSelfStop", s.state == "checking" or s.state == "running" or s.state == "restoring")
    stVis(f, "Btn_StSelfRestore", s.restore_now == true)
    local rl = UI.selftest.resume_label and UI.selftest.resume_label() or ""
    stVis(f, "Btn_StSelfResume", rl ~= "" and not stBusy(s.state))
    stTxt(f, "Txt_StSelfResume", rl)
    stVis(f, "Pnl_StSelfConfirm", ST.confirm)
    stTxt(f, "Txt_StSelfConfTitle", ST.title); stTxt(f, "Txt_StSelfConfBody", ST.body)
    stTxt(f, "Txt_StSelfShip", ST.ship)
    stTxt(f, "Txt_StSelfProg", s.progress or "")
    local sum = ST.msg or s.summary or ""
    if s.unwired and #s.unwired > 0 then sum = sum .. "\nUnwired (SKIP): " .. table.concat(s.unwired, ", ") end
    stTxt(f, "Txt_StSelfSum", sum)
    stTxt(f, "Txt_StSelfPath", s.report and ("Report: " .. s.report) or "")
  end
  function D.bind(f)   -- once, at creation
    UI.sub_find(f)
    UI.bind_button(f, "Btn_DvClose", function() api.subClose("dev") end)
    UI.bind_button(f, "Btn_DvOutside", function() api.subClose("dev") end)
    UI.bind_button(f, "Btn_StTsMinus", function() M.stepTextSize(-1) end)
    UI.bind_button(f, "Btn_StTsPlus", function() M.stepTextSize(1) end)
    UI.bind_button(f, "Btn_StSelfTest", function() stStart() end)
    UI.bind_button(f, "Btn_StSelfResume", function() stStart(true) end)
    UI.bind_button(f, "Btn_StSelfStop", function() if UI.selftest then UI.selftest.stop() end end)
    UI.bind_button(f, "Btn_StSelfRestore", function()
      if not UI.selftest then return end
      local ok, info = UI.selftest.restore_now()
      ST.msg = ok and tostring(info) or ("Restore failed: " .. tostring(info))
    end)
    UI.bind_button(f, "Btn_StSelfConfRun", function()
      if not UI.selftest then return end
      local ok, why = UI.selftest.confirm()
      if ok then ST.confirm = false else ST.msg = tostring(why) end
    end)
    UI.bind_button(f, "Btn_StSelfConfCancel", function()
      if not UI.selftest then return end
      local ok, why = UI.selftest.cancel()
      ST.confirm = false
      if not ok then ST.msg = tostring(why) end
    end)
    UI.bind_button(f, "Btn_DvBodyTp", function()
      local okR, res, msg = pcall(function() if not BT then return false, "body teleport module missing" end; return BT.go() end)
      local txt = okR and tostring(msg) or tostring(res)
      pcall(function() local o = f("Txt_DvBodyTp"); if o and api.ok(o) then UI.text(o, txt) end end)
    end)
    UI.bindCombat(f, function() D.paint() end)
  end
  function D.paint() if D.find() then api.paintScope(UI.paintCombat); D.selfPaint() end end
  function D.show() UI.SSU.cog(); UI.CBP.reset(UI.cbp()); M.applyTextSize(true); ST.last = {}; D.paint() end
  function D.hide() UI.SSU.cogClose(); pcall(UI.CBP.flush, UI.cbp(), true) end   -- flush on hide
  function D.tick()
    if not D.find() then return 0 end; local n = UI.CBP.poll(UI.cbp()); UI.CBP.chunks(UI.cbp()); D.paint(); return n end
  return D
end
