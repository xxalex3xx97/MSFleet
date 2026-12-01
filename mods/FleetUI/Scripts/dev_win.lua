-- Dev settings window (WBP_FleetDevSettings): cog options + Combat/engine page, moved 1:1. Loader says unavailable -> D.open() false -> caller uses the old in-window UI.
return function(X)
  local UI, api, M = X.UI, X.api, X.M
  local D = {}
  function D.find() return api.subShown and api.subShown("dev") and api.subFind("dev") or nil end   -- nil = old UI is the active surface
  function D.open() return api.subOpen ~= nil and api.subOpen("dev") == true end
  function D.reg()   -- register with the sub-window loader (idempotent; closures reach D by indirection)
    if api.subReg then api.subReg("dev", { pkg = "/Game/FleetUI/WBP_FleetDevSettings", name = "WBP_FleetDevSettings_C", scale = "Sc_TextSize",
      must = { "Btn_DvClose", "Btn_DvOutside", "Btn_StTsPlus", "Chk_SsAutoLoad", "Btn_CbSec_1", "Edt_CbVal_16", "Txt_CbChunks" },
      bind = function(f) D.bind(f) end, onShow = function() D.show() end, onHide = function() D.hide() end }) end
  end
  function D.bind(f)   -- once, at creation
    UI.sub_find(f)
    UI.bind_button(f, "Btn_DvClose", function() api.subClose("dev") end)
    UI.bind_button(f, "Btn_DvOutside", function() api.subClose("dev") end)
    UI.bind_button(f, "Btn_StTsMinus", function() M.stepTextSize(-1) end)
    UI.bind_button(f, "Btn_StTsPlus", function() M.stepTextSize(1) end)
    UI.bindCombat(f, function() D.paint() end)
  end
  function D.paint() if D.find() then api.paintScope(UI.paintCombat) end end
  function D.show() UI.SSU.cog(); UI.CBP.reset(UI.cbp()); M.applyTextSize(true); D.paint() end
  function D.hide() UI.SSU.cogClose(); pcall(UI.CBP.flush, UI.cbp(), true) end   -- flush on hide
  function D.tick() if not D.find() then return 0 end; local n = UI.CBP.poll(UI.cbp()); UI.CBP.chunks(UI.cbp()); D.paint(); return n end
  return D
end
