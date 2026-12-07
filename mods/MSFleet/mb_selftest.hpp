// FILE: mods/MSFleet/mb_selftest.hpp
// DEV ONLY (self-test support): st:* commands of the command bus. Read-only probes plus two game commands (st:heal, st:jc) that reuse the existing MSCore calls.
// WHAT: st_cmd(sid, cmd) runs one st: command under SEH and publishes the reply to memory as SelfTestProbe.txt ("seq=<n>" first, then k=v lines).
//       st:snap, st:probe:cfg, st:probe:caps, st:probe:repair, st:heal, st:jc, st:log:<token>, st:mark:<begin|end>.
// WHY: the in-game self-test (FleetUI selftest_engine.lua) reads the ship state and the MSCore answers through these, instead of ad hoc dev commands.
// DEPENDS ON (exact): mb_selftest_logic.hpp (st_text, st_log_token, st_mark_arg, st_filter), mb_common.hpp (log_line, seh_run, write_atomic, get_dll_dir, alive),
//                     mb_ue.hpp (find_by_id, get_obj_prop, get_int_prop, get_bool_prop, obj_id), mb_logic.hpp (eff_cfg, ss_role_of),
//                     mb_fleetcfg.hpp (fc_load, fc_flag), mb_mscore.hpp (g_ms, ms_load, ms_flight_read, ms_hull, ms_shields, ms_threat, ms_heal_ship_dock, ms_ship_repair_need),
//                     mb_attacked.hpp (ESC_THREAT_M), mb_attackrun.hpp (g_atk, g_atk_want, g_def_want, g_atk_secs, sector_of), mb_escort.hpp (g_esc_want),
//                     mb_mining.hpp (g_mine, FUEL_ITEM, FUEL_KEY, item_c, inv_total), mb_cmdstate.hpp (g_jobs), mb_dockjob.hpp (jump_cancel_try), mb_compat.hpp (g_compat).
//                     Included after mb_dockjob.hpp and before mb_devcmd.hpp (dev_cmd dispatches "st:" here).
// USED BY: mb_devcmd.hpp (dev_cmd: cmd.rfind("st:",0)==0 -> st_cmd).
// GAME FACTS: reads only, except st:heal (MSCore heal, same call as the product ghost-dock heal) and st:jc (jump_cancel_try, same gate as the dock job).
// SAFETY: the whole command runs under seh_run (a fault is logged and reported). No Inventory:AddItems, no inventory or sim writes.
//         st:inv:move is the one inventory command: InventoryInput through MSCore_inv_move_to (the game applies it; whole slot, no amount field).
#pragma once

namespace
{
    // WHAT: SelfTestProbe.txt sequence number; +1 for every publish, so the Lua side sees a new reply.
    int g_st_seq = 0;

    // WHAT: publishes lines as SelfTestProbe.txt (memory only, kLiveOnly) with "seq=<n>" first; returns the reply text.
    std::wstring st_publish(const std::vector<std::string>& lines)
    {
        ++g_st_seq;
        write_atomic(get_dll_dir() / "SelfTestProbe.txt", st_text(g_st_seq, lines));
        return STR("ok seq=") + std::to_wstring(g_st_seq);
    }

    // WHAT: "1" / "0" for a bool.
    std::string st_b(bool b) { return b ? "1" : "0"; }

    // WHAT: the snapshot lines of one ship (role maps, loop/job, autopilot, jump state, dock, ghost, sector, chunk, position, hull/shield, fuel, cargo, threat).
    // WHY: the test takes this before and after each step, and the restore is checked against it.
    // GAME FACTS: DockID / Dock / bAutopilot / bJumpTargetSet / JumpProgress / JumpAnimProgress are ship props (mb_dockjob.hpp).
    // ghost = DockID > 0 but no Dock object (same ledger rule as the undock ghost check, mb_dockjob.hpp).
    void st_snap_lines(int sid, UObject* ship, std::vector<std::string>& out)
    {
        out.push_back("sid=" + std::to_string(sid));
        out.push_back("ship_alive=" + st_b(alive(ship)));
        if (!alive(ship)) return;
        out.push_back("role=" + ss_role_of(sid));
        const auto mit = g_mine.find(sid);
        out.push_back("mine_map=" + st_b(mit != g_mine.end()));
        out.push_back("mine_run=" + st_b(mit != g_mine.end() && mit->second.run));
        out.push_back("mine_st=" + std::to_string(mit != g_mine.end() ? static_cast<int>(mit->second.st) : -1));
        out.push_back("esc_map=" + st_b(g_esc_want.count(sid) > 0));
        out.push_back("atk_map=" + st_b(g_atk.count(sid) > 0));
        out.push_back("atk_want=" + st_b(g_atk_want.count(sid) > 0));
        out.push_back("def_want=" + st_b(g_def_want.count(sid) > 0));
        bool dock_job = false;
        for (const DockJob& j : g_jobs) if (j.sid == sid) dock_job = true;
        out.push_back("dock_job=" + st_b(dock_job));
        {   // queued behind a busy dock: "wait_busy holder=<sid>", else empty
            const auto ns = g_net_ships.find(sid);
            out.push_back("net_wait=" + (ns != g_net_ships.end() && ns->second.reason == NR_WAIT_BUSY ? std::string("wait_busy holder=") + std::to_string(ns->second.blocked_by) : std::string()));
        }
        bool ap = false; get_bool_prop(ship, STR("bAutopilot"), ap);
        out.push_back("autopilot=" + st_b(ap));
        bool jset = false; get_bool_prop(ship, STR("bJumpTargetSet"), jset);
        int32_t ja = 0, jp = 0, ctj = 0;
        get_int_prop(ship, STR("JumpAnimProgress"), ja);
        get_int_prop(ship, STR("JumpProgress"), jp);
        get_int_prop(ship, STR("ChargeToJump"), ctj);
        out.push_back("jump_set=" + st_b(jset));
        out.push_back("charging=" + st_b(ja > 0 || jp > 0));
        out.push_back("charge_to_jump=" + std::to_string(ctj));
        int32_t did = 0, tdid = 0;
        get_int_prop(ship, STR("DockID"), did);
        get_int_prop(ship, STR("TargetDockID"), tdid);
        UObject* dock = get_obj_prop(ship, STR("Dock"));
        out.push_back("dock_id=" + std::to_string(did));
        out.push_back("target_dock_id=" + std::to_string(tdid));
        out.push_back("dock_obj=" + st_b(alive(dock)));
        out.push_back("ghost=" + st_b(did > 0 && !alive(dock)));
        MsFlight fe;
        if (ms_flight_read(sid, FL_POSE, fe) == 1 && (fe.flags & FF_ALIVE))
        {
            const SecInfo* sec = sector_of(g_atk_secs, fe.sys, fe.ch);
            out.push_back("sys=" + std::to_string(fe.sys));
            out.push_back("sector=" + std::to_string(sec ? sec->id : 0));
            out.push_back("chunk=" + std::to_string(fe.ch[0]) + "," + std::to_string(fe.ch[1]) + "," + std::to_string(fe.ch[2]));
            out.push_back("pos_uu=" + std::to_string(fe.act_loc[0]) + "," + std::to_string(fe.act_loc[1]) + "," + std::to_string(fe.act_loc[2]));
        }
        else out.push_back("pose=unreadable");
        int hc = -1, hm = -1, sc = -1, sm = -1;
        ms_hull(ship, hc, hm);
        ms_shields(ship, sc, sm);
        out.push_back("hull=" + std::to_string(hc) + "/" + std::to_string(hm));
        out.push_back("shield=" + std::to_string(sc) + "/" + std::to_string(sm));
        // fuel per kind (FUEL_KEY order: hydrogen, warp, deuterium)
        for (int i = 0; i < N_FUEL; ++i)
        {
            std::wstring w;
            UObject* it = item_c(FUEL_ITEM[i], w);
            out.push_back(std::string("fuel_") + FUEL_KEY[i] + "=" + (alive(it) ? std::to_string(static_cast<long long>(inv_total(ship, it))) : std::string("-1")));
        }
        // cargo: the mining resource item (the fuel kinds are above; no full inventory reader exists in MSFleet)
        const std::string res = eff_cfg(sid).resource;
        std::wstring rw;
        UObject* ri = res.empty() ? nullptr : item_c(res, rw);
        out.push_back("cargo=" + (res.empty() ? std::string("none") : res + ":" + (alive(ri) ? std::to_string(static_cast<long long>(inv_total(ship, ri))) : std::string("-1"))));
        int hostile = 0, far_n = 0, in_c = 0; double nearest = -1.0;
        const bool thr = ms_threat(sid, ESC_THREAT_M, hostile, far_n, in_c, nearest);
        out.push_back("threat_ok=" + st_b(thr));
        out.push_back("threat_hostile=" + std::to_string(hostile));
        out.push_back("threat_far=" + std::to_string(far_n));
        out.push_back("threat_combat=" + std::to_string(in_c));
        out.push_back("threat_nearest_m=" + std::to_string(nearest));
    }

    // WHAT: st:probe:cfg lines: config.json present and its debug_probes flag, the effective config of the ship (fields the self-test uses), leftover *_off.txt markers.
    void st_cfg_lines(int sid, std::vector<std::string>& out)
    {
        const auto mod_dir = get_dll_dir().parent_path();
        const auto cfg = mod_dir / L"config.json";
        std::error_code ec;
        const bool exists = std::filesystem::exists(cfg, ec);
        const std::string text = fc_load(cfg);
        out.push_back("config_exists=" + st_b(exists));
        out.push_back("debug_probes=" + st_b(fc_flag(text, "debug_probes", false)));
        const Config c = eff_cfg(sid);
        out.push_back("resource=" + c.resource);
        out.push_back("amount=" + std::to_string(c.amount));
        out.push_back("dock_hold_limit=" + std::to_string(c.dock_hold_limit));
        out.push_back("park_docks=" + std::to_string(c.park_docks.size()));
        out.push_back("flee_on_target=" + std::to_string(c.flee_on_target));
        const std::filesystem::path dirs[2] = {mod_dir, mod_dir.parent_path() / L"FleetUI"};
        int n_off = 0;
        for (const auto& d : dirs)
        {
            for (const auto& e : std::filesystem::directory_iterator(d, ec))
            {
                const std::string nm = e.path().filename().string();
                if (nm.size() > 8 && nm.compare(nm.size() - 8, 8, "_off.txt") == 0) { out.push_back("off_marker=" + nm); ++n_off; }
            }
        }
        out.push_back("off_markers=" + std::to_string(n_off));
    }

    // WHAT: st:probe:caps lines: ms_load result, MSCore API level, optional export presence, compat rows.
    void st_caps_lines(std::vector<std::string>& out)
    {
        std::wstring why;
        const bool loaded = ms_load(why);
        out.push_back("ms_loaded=" + st_b(loaded));
        if (!loaded) out.push_back("ms_why=" + std::string(st_narrow(why)));
        out.push_back("api=" + std::to_string(loaded && g_ms.api ? g_ms.api() : -1));
        out.push_back("export_heal=" + st_b(loaded && g_ms.heal_ship_dock));
        out.push_back("export_jump_cancel=" + st_b(loaded && g_ms.jump_cancel));
        out.push_back("export_threat=" + st_b(loaded && g_ms.ship_threat));
        out.push_back("export_repair=" + st_b(loaded && g_ms.ship_repair_need));
        out.push_back("compat_rows=" + std::to_string(g_compat.rows.size()));
        out.push_back("compat_done=" + st_b(g_compat.done));
        out.push_back(st_kv_flag("kill_switch", g_cfg.kill_switch));   // same flag the mod loop reads (mod_mine.hpp)
    }

    // WHAT: id of the local DMSPlayerObject (the InventoryInput receiver). 0 when none. Same lookup as mb_devcmd.hpp.
    int st_player_obj_id()
    {
        UObject* po = first_of(STR("DMSPlayerObject"));
        return po && alive(po) ? obj_id(po) : 0;
    }

    // WHAT: the st: command body (runs inside seh_run). Returns the reply; the probe text is published as a side effect.
    std::wstring st_run(int sid, const std::string& cmd)
    {
        std::vector<std::string> lines;
        if (cmd == "st:snap")
        {
            UObject* ship = find_by_id(STR("DMSPlayerShipObject"), sid);
            st_snap_lines(sid, ship, lines);
            return st_publish(lines);
        }
        if (cmd == "st:probe:cfg")
        {
            st_cfg_lines(sid, lines);
            return st_publish(lines);
        }
        if (cmd == "st:probe:caps")
        {
            st_caps_lines(lines);
            return st_publish(lines);
        }
        if (cmd == "st:probe:repair")
        {
            lines.push_back("sid=" + std::to_string(sid));
            lines.push_back("repair_need=" + std::to_string(ms_ship_repair_need(sid)));
            return st_publish(lines);
        }
        if (cmd == "st:heal")
        {
            // same call and same 5 s throttle as the product ghost-dock heal (ms_heal_ship_dock); 0 = clean, export missing or throttled
            lines.push_back("sid=" + std::to_string(sid));
            lines.push_back("heal_r=" + std::to_string(ms_heal_ship_dock(sid, L"selftest")));
            return st_publish(lines);
        }
        if (cmd == "st:jc")
        {
            // same gate as the dock job (jump_cancel_try): armed target, not piloted, dock job, not charging. The reply says whether the cancel was sent.
            UObject* ship = find_by_id(STR("DMSPlayerShipObject"), sid);
            if (!alive(ship)) { lines.push_back("error=ship not found"); return st_publish(lines); }
            bool dock_job = false;
            for (const DockJob& j : g_jobs) if (j.sid == sid) dock_job = true;
            const bool sent = jump_cancel_try(ship, sid, dock_job, false, L"selftest");
            bool jset = false; get_bool_prop(ship, STR("bJumpTargetSet"), jset);
            lines.push_back("sid=" + std::to_string(sid));
            lines.push_back("dock_job=" + st_b(dock_job));
            lines.push_back("jump_set=" + st_b(jset));
            lines.push_back("sent=" + st_b(sent));
            return st_publish(lines);
        }
        if (cmd == "st:inv:ids")
        {
            // MSCore_ship_inv_ids (API 33): cargo, WarpDrive, Blueprint Unit, player inventory ids. ok = all three needed ids read.
            std::wstring why;
            if (!ms_load(why) || !g_ms.ship_inv_ids) { lines.push_back("ok=0"); lines.push_back("why=" + std::string(st_narrow(why.empty() ? std::wstring(L"export missing") : why))); return st_publish(lines); }
            int ids[4] = {0, 0, 0, 0};
            const int rc = g_ms.ship_inv_ids(sid, ids);
            lines.push_back("sid=" + std::to_string(sid));
            lines.push_back("rc=" + std::to_string(rc));
            lines.push_back("ok=" + st_b(rc == 1 && ids[0] > 0 && ids[1] > 0 && ids[2] > 0));
            lines.push_back("cargo=" + std::to_string(ids[0]));
            lines.push_back("warp=" + std::to_string(ids[1]));
            lines.push_back("unit=" + std::to_string(ids[2]));
            lines.push_back("player=" + std::to_string(ids[3]));
            lines.push_back("player_obj=" + std::to_string(st_player_obj_id()));
            return st_publish(lines);
        }
        if (cmd.rfind("st:inv:slots:", 0) == 0)
        {
            // MSCore_inv_slots (API 33): one "row=<slot>\t<item>\t<qty>" per non-empty slot of inventory <inv>. rows < 0 = unreadable.
            std::wstring why;
            const int inv = std::atoi(cmd.c_str() + 13);
            lines.push_back("inv=" + std::to_string(inv));
            if (!ms_load(why) || !g_ms.inv_slots) { lines.push_back("rows=-9"); lines.push_back("why=export missing"); return st_publish(lines); }
            std::vector<wchar_t> buf(8192, L'\0');
            const int rc = g_ms.inv_slots(inv, buf.data(), static_cast<int>(buf.size()));
            lines.push_back("rows=" + std::to_string(rc));
            if (rc > 0)
            {
                const std::wstring text(buf.data());
                size_t p = 0;
                while (p < text.size())
                {
                    size_t e = text.find(L'\n', p);
                    if (e == std::wstring::npos) e = text.size();
                    const std::wstring row = text.substr(p, e - p);
                    p = e + 1;
                    if (!row.empty()) lines.push_back("row=" + st_narrow(row));
                }
            }
            return st_publish(lines);
        }
        if (cmd.rfind("st:inv:move:", 0) == 0)
        {
            // st:inv:move:<primary>:<secondary>:<slot>:<action> -> MSCore_inv_move_to with receiver = the DMSPlayerObject id (receiver 0 is dropped by the game).
            int v[4] = {0, 0, 0, 0};
            const char* p = cmd.c_str() + 12;
            bool parsed = true;
            for (int n = 0; n < 4 && parsed; ++n)
            {
                char* e = nullptr;
                v[n] = static_cast<int>(std::strtol(p, &e, 10));
                if (e == p) parsed = false;
                p = e;
                if (n < 3) { if (*p != ':') parsed = false; else ++p; }
            }
            if (!parsed) { lines.push_back("ok=0"); lines.push_back("why=bad args"); return st_publish(lines); }
            std::wstring why;
            const int recv = st_player_obj_id();
            if (!ms_load(why) || !g_ms.inv_move_to) { lines.push_back("ok=0"); lines.push_back("why=export missing"); return st_publish(lines); }
            if (recv <= 0) { lines.push_back("ok=0"); lines.push_back("why=no player object"); return st_publish(lines); }
            std::vector<wchar_t> eb(256, L'\0');
            const int rc = g_ms.inv_move_to(v[0], v[1], v[2], v[3], recv, eb.data(), static_cast<int>(eb.size()));
            lines.push_back("ok=" + st_b(rc == 1));
            lines.push_back("rc=" + std::to_string(rc));
            lines.push_back("receiver=" + std::to_string(recv));
            lines.push_back("err=" + st_narrow(std::wstring(eb.data())));
            return st_publish(lines);
        }
        if (cmd.rfind("st:log:", 0) == 0)
        {
            const std::string tok = st_log_token(cmd);
            lines.push_back("token=" + tok);
            for (const auto& l : st_filter(g_st_ring, tok)) lines.push_back("log=" + l);
            return st_publish(lines);
        }
        const int mk = st_mark_arg(cmd);
        if (mk < 0) return STR("error: unknown st cmd '") + widen(cmd) + STR("'");
        g_st_on = mk == 1;
        if (mk == 1) g_st_ring.clear();
        lines.push_back(std::string("mark=") + (mk == 1 ? "begin" : "end"));
        lines.push_back("ring_lines=" + std::to_string(g_st_ring.size()));
        return st_publish(lines);
    }

    struct StCtx { int sid; const std::string* cmd; std::wstring out; };
    void st_run_fn(void* p) { auto* c = static_cast<StCtx*>(p); c->out = st_run(c->sid, *c->cmd); }

    // WHAT: one st: command under SEH. A fault is logged and the reply says so; the game goes on.
    std::wstring st_cmd(int sid, const std::string& cmd)
    {
        StCtx c{sid, &cmd, std::wstring()};
        if (!seh_run(st_run_fn, &c))
        {
            log_line(STR("SELFTEST probe fault cmd=") + widen(cmd));
            return STR("error: selftest probe fault");
        }
        log_line(STR("SELFTEST ") + widen(cmd) + STR(" ship=") + std::to_wstring(sid) + STR(" -> ") + c.out);
        return c.out;
    }
}
