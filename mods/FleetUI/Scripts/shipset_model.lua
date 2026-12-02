-- Per-ship settings model (pure, no UE calls). Usage: dofile(SRC.."shipset_model.lua")(SC) with SC = shipcfg.lua (get/set/count/reset_ship only).
-- M.FIELDS = keys the engine reads (mb_shipcfg_apply.hpp). Unknown keys never write.
return function(SC, OPTS)
  OPTS = OPTS or {}
  local M = {}
  M.PAGES = SC.PAGES   -- fuel move dock combat role gen
  M.TITLE = { fuel = "Fuel", move = "Movement", dock = "Docks", combat = "Combat", role = "Role", gen = "General" }
  M.CAP = { fuel = "Fuel", move = "Move", dock = "Dock", combat = "Combat", role = "Role", gen = "Gen" }   -- widget name part
  M.ROLEKEY = { Mine = "mine", Haul = "haul", Attack = "attack", Defend = "defend", Clean = "clean", Escort = "escort" }   -- anything else = ""
  M.BOOL_OPTS = { { id = "inherit", text = "Inherit" }, { id = "on", text = "On" }, { id = "off", text = "Off" } }
  local THR = { { id = "inherit", text = "Inherit" }, { id = "best", text = "Best" }, { id = "h2", text = "Hydrogen" }, { id = "d2", text = "Deuterium" } }

  local F = {}
  local function add(t) t.page = t.key:match("^(%a+)%."); F[#F + 1] = t end
  add{ key = "fuel.thruster", type = "enum", def = "best", opts = THR, label = "Thruster fuel", tip = "Which fuel the thrusters burn: Best, Hydrogen or Deuterium. Inherit = the global setting." }
  for _, g in ipairs({ { "h2", "Hydrogen", true, "hydrogen" }, { "warp", "Warp fuel", true, "warp" }, { "d2", "Deuterium", false, "deuterium" } }) do
    add{ key = "fuel." .. g[1] .. ".on", type = "bool", def = g[3], ini = "fuel_" .. g[4] .. "_on", label = "Use " .. g[2], tip = "Use " .. g[2] .. " on this ship. Off = it never refuels with " .. g[2] .. "." }
    add{ key = "fuel." .. g[1] .. ".below", type = "num", def = 50, min = 0, max = 5000, ini = "fuel_" .. g[4] .. "_threshold", label = "min", tip = "Refuel " .. g[2] .. " when the tank drops below this amount." }
    add{ key = "fuel." .. g[1] .. ".upto", type = "num", def = 300, min = 0, max = 5000, ini = "fuel_" .. g[4] .. "_amount", label = "max", tip = "Refuel " .. g[2] .. " up to this amount." }
  end
  add{ key = "move.allow_warp", type = "bool", def = true, label = "Allow warp", tip = "Let this ship use warp at all. Off = it never warps." }
  add{ key = "move.warp_trip_km", type = "num", def = 5, min = 1, max = 100, ini = "warp_trip_km", label = "Warp for trips longer than (km)", tip = "A dock trip longer than this many km warps, if the ship has warp fuel." }
  add{ key = "dock.repair", type = "bool", def = false, ini = "fleet_repair_on_refuel", label = "Repair to full after refuel", tip = "Repair the ship to full hull after a refuel dock visit." }
  add{ key = "dock.hold_limit", type = "num", def = 300, min = 30, max = 3600, ini = "dock_hold_limit", label = "Max time at dock (s)", tip = "Seconds at a dock to unload or refuel with items left; then the ship undocks." }
  add{ key = "dock.refuel", type = "enum", dyn = true, def = "inherit", opts = { { id = "inherit", text = "Inherit" } }, label = "Refuel dock", tip = "The dock this ship refuels at. Inherit = the global setting." }
  add{ key = "dock.park", type = "enum", dyn = true, def = "inherit", opts = { { id = "inherit", text = "Inherit" } }, label = "Park dock", tip = "The parking dock this ship parks at. Inherit = the global setting." }
  add{ key = "dock.wait", type = "num", def = 10, min = 0, max = 300, ini = "wait_seconds", label = "Wait at dock after orders (s)", tip = "Seconds to wait at the dock after the order list is done." }
  add{ key = "combat.fight", type = "bool", def = true, ini = "escort_fight", label = "Fight hostiles", tip = "Attack hostiles near this ship. Off = it only follows." }
  add{ key = "combat.flee", type = "bool", def = true, ini = "flee_on_target", label = "Flee when targeted", tip = "A ship targeted by a hostile (or in combat) flees to a dock." }
  add{ key = "combat.retreat_hull", type = "num", def = 30, min = 1, max = 99, ini = "esc_retreat_hull_pct", label = "Retreat below hull %", tip = "Retreat when the hull falls below this percent." }
  add{ key = "combat.big_avoid", type = "bool", def = true, ini = "atk_big_enable", label = "Avoid big targets", tip = "Keep away from targets much stronger than this ship." }
  local function ids(list) local o = { { id = "inherit", text = "Inherit" } }; for _, x in ipairs(list or {}) do o[#o + 1] = { id = tostring(x.id), text = x.text } end return o end
  local DGL = { { id = "1", text = "Low (1+ enemies)" }, { id = "2", text = "Medium (5+)" }, { id = "3", text = "High (15+)" } }
  -- per-ship copies of every group-tab field (inherit = the group value, resolve layer "group" via ctx.gsets)
  local function num(k, lab, d, lo, hi, g, t) add{ key = k, type = "num", def = d, min = lo, max = hi, label = lab, grp = g, tip = t } end
  local function bool(k, lab, g, d, t) add{ key = k, type = "bool", def = d or false, label = lab, grp = g, tip = t } end
  local function enum(k, lab, opts, d, g, t) add{ key = k, type = "enum", def = d, opts = ids(opts), label = lab, grp = g, tip = t } end
  num("combat.atk.km", "Attack: search km", 30, 1, 1000, "A.km", "Attackers search for targets within this many km.")
  enum("combat.atk.pick", "Attack: pick target", OPTS.pick, "closest", "A.pick", "How the attack target is chosen from the enemies found. Inherit = the group value.")
  bool("combat.atk.fight", "Attack: fight to the end", "A.fight", nil, "Keep attacking the target until it is gone. Inherit = the group value.")
  num("combat.atk.flee", "Attack: flee at hull %", 30, 0, 100, "A.flee", "Flee to a dock when the hull falls below this percent. Inherit = the group value.")
  enum("combat.atk.idle", "Attack: when no enemies", OPTS.idle, "hold", "A.idle", "What the attacker does when no enemies are left. Inherit = the group value.")
  bool("combat.atk.warp", "Attack: warp to the area", "A.warp", nil, "Warp to the area of the enemies. Inherit = the group value.")
  bool("combat.atk.coop", "Attack: help teammates", "A.coop", nil, "Help teammates that are in a fight. Inherit = the group value.")
  bool("combat.atk.emer", "Attack: answer SOS calls", "A.emer", nil, "Answer emergency (SOS) calls from other ships. Inherit = the group value.")
  num("combat.def.r", "Defend: radius km", 15, 1, 1000, "D.R", "Defenders guard within this many km of the anchor. Inherit = the group value.")
  num("combat.def.giveup", "Defend: give up km", 25, 1, 1000, "D.giveup", "Stop chasing a target that gets farther than this many km. Inherit = the group value.")
  bool("combat.def.fight", "Defend: fight to the end", "D.fight", nil, "Keep fighting the target until it is gone. Inherit = the group value.")
  num("combat.def.flee", "Defend: flee at hull %", 30, 0, 100, "D.flee", "Flee to a dock when the hull falls below this percent. Inherit = the group value.")
  enum("combat.def.pick", "Defend: pick target", OPTS.pick, "closest", "D.pick", "How the defend target is chosen from the enemies found. Inherit = the group value.")
  bool("combat.def.ret", "Defend: return to anchor", "D.ret", nil, "Return to the anchor after a fight. Inherit = the group value.")
  enum("combat.def.loiter", "Defend: when idle at anchor", OPTS.loiter, "hold", "D.loiter", "What the defender does when idle at the anchor: hold, circle or drift. Inherit = the group value.")
  num("combat.def.lkm", "Defend: loiter radius km (0 = auto)", 0, 0, 100, "D.lkm", "Radius in km for circling or drifting around the anchor; 0 = automatic. Inherit = the group value.")
  num("combat.haul.spacing", "Haul: spacing m", 150, 0, 9999, "H.sp", "Distance in metres kept between hauling ships. Inherit = the group value.")
  num("combat.esc_flee", "Escort: flee at hull %", 30, 0, 100, "E.flee", "Escort flees to a dock when the hull falls below this percent. Inherit = the group value.")
  bool("combat.dg_avoid", "Danger: avoid dangerous sectors", "G.avoid", true, "Avoid sectors with enemies. Inherit = the group value.")
  enum("combat.dg_level", "Danger: avoid from level", DGL, "2", "G.level", "Lowest danger level to avoid: Low, Medium or High enemy count. Inherit = the group value.")
  -- Escort page: group values E.* (fleet_ui ctxOf gsets); labels/defaults copied from the group Escort panel (K.STANCE_OPTS, LITE_OPTS, ESC_DIST_DEF)
  num("combat.esc.dist", "Escort: keep distance m", 300, 0, 9999, "E.dist", "How far in metres the escort keeps from its leader. Inherit = the group value.")
  enum("combat.esc.stance", "Escort: when enemies come", { { id = "stay", text = "Stay in formation" }, { id = "break", text = "Break formation" } }, "stay", "E.stance", "What the escort does when enemies come: stay in formation or break formation. Inherit = the group value.")
  num("combat.esc.lite", "Escort: lite flee distance km (0 = off)", 2, 0, 100, "E.lite", "Distance in km an escort flees when a hostile gets close and the fight is off; 0 = off. Inherit = the group value.")
  -- Miner page: Inherit shows the INI value (ctx.base, "5km"/"2500m" strings parsed by f.unit)
  add{ key = "mine.radius", type = "num", def = 0, min = 0, max = 100000, ini = "radius", unit = "km", label = "Radius km (0 = unlimited)", tip = "How far in km from the dock this miner searches for asteroids; 0 = unlimited. Inherit = the Miner settings value." }
  add{ key = "mine.mdist", type = "num", def = 50, min = 1, max = 5000, ini = "mining_distance", unit = "m", label = "Mining distance m", tip = "Distance in metres the miner keeps from the asteroid while mining. Inherit = the Miner settings value." }
  add{ key = "mine.wrange", type = "num", def = 50, min = 1, max = 100000, ini = "warp_range", unit = "km", label = "Warp range km", tip = "Asteroids farther than this many km are reached by warp. Inherit = the Miner settings value." }
  add{ key = "mine.belt", type = "enum", dyn = true, words = true, def = "auto", ini = "belt_sector", opts = ids({ { id = "auto", text = "Auto" }, { id = "none", text = "None" } }), label = "Sector Selector (warp target)", tip = "Sector this miner warps to for ore: Auto, None, or a sector. Inherit = the Miner settings value." }
  -- csv set fields (role.ores / role.clean_kinds): absent = every box checked, "" = none; the window deletes the key when all are checked
  local ORES = {}; for _, o in ipairs(OPTS.ores or {}) do ORES[#ORES + 1] = { id = o.id, text = o.text, item = o.item } end
  local KINDS = { { id = "ores", text = "Ores" }, { id = "shards", text = "Relic shards" }, { id = "cores", text = "Relic cores" } }
  add{ key = "role.ores", type = "set", opts = ORES, label = "Allowed ores", role = "mine", col = "Col_SsOres", pfx = "Ore", hdr = "Txt_SsOresHdr", tip = "Ores this miner may mine. Unticked ores are skipped; all ticked = any ore." }
  add{ key = "role.clean_kinds", type = "set", opts = KINDS, label = "Cleaner collects", role = "clean", col = "Col_SsKinds", pfx = "Kinds", hdr = "Txt_SsKindsHdr", tip = "Kinds of loot this cleaner collects. Unticked kinds are left alone; all ticked = all kinds." }
  add{ key = "gen.autostart_load", type = "bool", def = true, ini = "auto_start_on_load", label = "Auto start on load", tip = "Start this ship automatically when the game or save loads." }
  add{ key = "gen.autostart_role", type = "bool", def = true, label = "Auto start on role change", tip = "Start this ship automatically when its role changes." }
  M.FIELDS = F
  M.BYKEY = {}
  for _, f in ipairs(F) do M.BYKEY[f.key] = f end

  -- "fuel.h2.below" -> "FuelH2Below"
  function M.wid(key) return (key:gsub("[%._]?(%a)(%w*)", function(a, b) return a:upper() .. b end)) end
  function M.names(f)
    if f.type == "set" then return { row = f.col } end
    local id = M.wid(f.key) .. (f.sfx or "")   -- sfx = second widget set for the same key (ship_win.lua alias rows)
    local n = { row = "Row_Ss" .. id, lbl = "Txt_SsLbl" .. id }
    if f.type == "num" then n.edt = "Edt_Ss" .. id; n.rng = "Txt_SsRng" .. id; n.inh = "Chk_SsInh" .. id; n.inhl = "Txt_SsInhLbl" .. id
    else n.sel = "Sel_Ss" .. id; n.seltxt = "Txt_SelSs" .. id end
    if f.key:match("%.upto$") then n.row = nil end   -- fuel max sits inside the Below row (add_ship_win.py fuel_reserve): no own row; paintRow never reads n.row
    return n
  end
  M.FIXED = { "Btn_FlSettings", "Chk_SsAutoLoad", "Chk_SsAutoRole", "Row_StAutoLoad", "Row_StAutoRole", "Txt_SsAutoLoadLbl", "Txt_SsAutoRoleLbl", "Row_StTags", "Chk_SsTags", "Txt_SsTagsLbl" }   -- main WBP; the window's own names: ship_win.lua + tests/data/ship_win_widgets.txt
  function M.all_names()   -- FIXED + every field row name
    local o = {}
    for _, n in ipairs(M.FIXED) do o[#o + 1] = n end
    for _, f in ipairs(F) do
      for _, n in pairs(M.names(f)) do o[#o + 1] = n end
      if f.type == "set" then
        o[#o + 1] = f.hdr
        for _, op in ipairs(f.opts) do for _, n in pairs(M.set_names(f, op.id)) do o[#o + 1] = n end end
      end
    end
    return o
  end

  function M.rows(page) local o = {}; for _, f in ipairs(F) do if f.page == page then o[#o + 1] = f end end; return o end

  local function isopt(f, id)
    if f.dyn then return type(id) == "string" and (id:match("^%d+$") ~= nil or (f.words and (id == "auto" or id == "none"))) end
    for _, o in ipairs(f.opts or {}) do if o.id == id and id ~= "inherit" then return true end end return false end
  local function typed(f, v)
    if f.type == "set" then return type(v) == "string" end
    if f.type == "bool" then return type(v) == "boolean" end
    if f.type == "num" then return type(v) == "number" and v == v and v ~= math.huge and v ~= -math.huge end
    return type(v) == "string" and isopt(f, v)
  end
  local function clampv(f, v) if f.type == "num" then return math.max(f.min, math.min(f.max, math.floor(v))) end return v end

  -- effective value for ctx = { sid, group, role }: ship -> group -> role -> global -> ini base -> default. ctx.base = {ini key = string} optional. Wrong-typed values skipped. returns value, source
  function M.resolve(doc, f, ctx)
    local layers = { { "ship", ctx.sid }, { "group", ctx.group }, { "role", ctx.role }, { "global", nil } }
    for _, l in ipairs(layers) do
      if l[1] == "global" or (l[2] ~= nil and l[2] ~= "") then
        local v = SC.get(doc, l[1], l[2], f.key)
        if typed(f, v) then return clampv(f, v), l[1] end
      end
    end
    if f.grp and ctx.gsets then
      local L, k = f.grp:match("^(%a)%.(.+)$")
      local v = ctx.gsets[L] and ctx.gsets[L][k]
      if f.type == "bool" and v ~= nil then return (v == 1 or v == true), "group" end
      if f.type == "num" and tonumber(v) then return clampv(f, tonumber(v)), "group" end
      if f.type == "enum" and v ~= nil and isopt(f, tostring(v)) then return tostring(v), "group" end
    end
    local b = ctx.base
    if b and f.ini and f.unit and type(b[f.ini]) == "string" then   -- "5km" / "2500m" / "0"
      local n, suf = b[f.ini]:match("^(%d+%.?%d*)(k?m?)$")
      if n then
        n = tonumber(n)
        if suf == "km" and f.unit == "m" then n = n * 1000 elseif suf == "m" and f.unit == "km" then n = n / 1000 end
        return clampv(f, n), "ini"
      end
    end
    if b and f.ini and f.type == "enum" and type(b[f.ini]) == "string" and isopt(f, b[f.ini]) then return b[f.ini], "ini" end
    if b and f.ini and not f.unit then
      local n = tonumber(b[f.ini])
      if n and f.type == "bool" then return n ~= 0, "ini" end
      if n and f.type == "num" then return math.floor(n), "ini" end
    end
    return f.def, "default"
  end
  -- the ship's OWN layer: "inherit" | "on" | "off" (bool) | "set" (num/enum)
  function M.state(doc, f, sid)
    local v = SC.get(doc, "ship", sid, f.key)
    if not typed(f, v) then return "inherit" end
    if f.type == "bool" then return v and "on" or "off" end
    return "set"
  end
  function M.sel_get(doc, f, sid)
    local st = M.state(doc, f, sid)
    if st == "inherit" or f.type == "bool" then return st end
    return SC.get(doc, "ship", sid, f.key)
  end
  function M.options(f) return f.type == "bool" and M.BOOL_OPTS or f.opts end
  function M.show(doc, f, ctx)
    local own = M.sel_get(doc, f, ctx.sid)
    if f.type == "bool" then
      if own == "inherit" then return "Inherit: " .. (M.resolve(doc, f, ctx) and "On" or "Off") end
      return own == "on" and "On" or "Off"
    end
    if own == "inherit" then
      if f.dyn and not f.words then return "Inherit" end
      local rv = M.resolve(doc, f, ctx)
      for _, o in ipairs(f.opts) do if o.id == rv then return "Inherit: " .. o.text end end
      return "Inherit"
    end
    if f.dyn then
      if f.words then for _, o in ipairs(f.opts) do if o.id == own then return o.text end end end
      for _, d in ipairs(ctx.docks or {}) do if tostring(d.id) == own then return d.text end end
      return tostring(own)
    end
    for _, o in ipairs(f.opts) do if o.id == own then return o.text end end
    return tostring(own)
  end
  -- the ONLY writer. bool/enum input = option id string; num = number or "inherit". true = doc changed. Unknown keys never write.
  function M.apply(doc, key, sid, input)
    local f = M.BYKEY[key]
    if not f then return false end
    local v
    if input == "inherit" then v = nil
    elseif f.type == "bool" then
      if input == "on" then v = true elseif input == "off" then v = false else return false end
    elseif f.type == "num" then
      if type(input) ~= "number" or input ~= input or input == math.huge or input == -math.huge then return false end
      v = clampv(f, input)
    else
      if not isopt(f, input) then return false end
      v = input
    end
    if SC.get(doc, "ship", sid, key) == v then return false end
    return SC.set(doc, "ship", sid, key, v)
  end
  function M.dots(doc, sid) local o = {}; for _, p in ipairs(M.PAGES) do o[p] = SC.count(doc, sid, p) end; return o end
  function M.reset(doc, sid) SC.reset_ship(doc, sid) end
  function M.copy_group(doc, sid, group)
    local n = 0
    for _, f in ipairs(F) do
      local v = SC.get(doc, "ship", sid, f.key)
      if typed(f, v) then SC.set(doc, "group", group, f.key, v); n = n + 1 end
    end
    return n
  end
  -- multi-ship (ship window): equal across ships -> that value/text, else "Mixed". num rows compare the resolved number (M.show has no num text).
  local function txt(doc, f, ctx) if f.type == "num" then return tostring((M.resolve(doc, f, ctx))) end return M.show(doc, f, ctx) end
  function M.mixed(doc, f, ctxs)
    local first
    for i, c in ipairs(ctxs) do
      local t = txt(doc, f, c)
      if i == 1 then first = t elseif t ~= first then return "Mixed" end
    end
    return first
  end
  -- "inherit" if all inherit, "mixed" if own states differ, else the common state
  function M.state_all(doc, f, sids)
    local first
    for i, sid in ipairs(sids) do
      local s = M.state(doc, f, sid)
      if i == 1 then first = s elseif s ~= first then return "mixed" end
    end
    return first
  end
  -- same value to every ship's own layer; true if any changed the doc
  function M.apply_all(doc, key, sids, input)
    local any = false
    for _, sid in ipairs(sids) do if M.apply(doc, key, sid, input) then any = true end end
    return any
  end
  -- csv set fields: widget names per option, membership (absent key = every option on), write (all on = key removed)
  function M.set_names(f, id) local p = f.pfx .. "_" .. id; return { row = "Row_Ss" .. p, chk = "Chk_Ss" .. p, lbl = "Txt_Ss" .. f.pfx .. "Lbl_" .. id, img = f.pfx == "Ore" and ("Img_SsOreIcon_" .. id) or nil } end
  local function has(csv, id) for t in tostring(csv):gmatch("[^,%s]+") do if t:lower() == id then return true end end return false end
  function M.set_has(doc, f, sid, id) local v = SC.get(doc, "ship", sid, f.key); return type(v) ~= "string" or has(v, id) end
  -- "on" | "off" | "mixed" across the ships for option id
  function M.set_state(doc, f, sids, id)
    local on, off = false, false
    for _, sid in ipairs(sids) do if M.set_has(doc, f, sid, id) then on = true else off = true end end
    return (on and off) and "mixed" or (on and "on" or "off")
  end
  function M.set_apply(doc, key, sid, id, on)
    local f = M.BYKEY[key]
    if not f or f.type ~= "set" then return false end
    local list, all, known = {}, true, false
    for _, o in ipairs(f.opts) do
      local v
      if o.id == id then known = true; v = on and true or false else v = M.set_has(doc, f, sid, o.id) end
      if v then list[#list + 1] = o.id else all = false end
    end
    if not known then return false end
    local nv = (not all) and table.concat(list, ",") or nil
    if SC.get(doc, "ship", sid, key) == nv then return false end
    return SC.set(doc, "ship", sid, key, nv)
  end
  return M
end
