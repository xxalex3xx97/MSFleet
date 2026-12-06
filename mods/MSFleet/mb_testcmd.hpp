// FILE: mods/MSFleet/mb_testcmd.hpp
// WHAT: the command poller (cmd_init, cmd_poll, cmd_tick) and the command dispatch (run_cmd). Dev-only commands (thr_*, rock_sel,
//       face/approach, warp tests) are in mb_devcmd.hpp (dev_cmd); thr_check runs from cmd_tick.
// WHY separate: the live command channel (MiningCmd.txt) is used by the product mining loop as well as the Test tab, so it lives here, apart from the steering and job code (mb_steer.hpp, mb_dockjob.hpp).
// DEPENDS ON: mb_common.hpp, mb_config.hpp (eff_cfg, Config), mb_ue.hpp (find_by_id, get_obj_prop, prop_int, prop_bool, inv_total,
//             call_int, set_int_prop, get_int_prop), mb_docks.hpp (find_item), mb_weapons.hpp (set_all_firing,
//             fire_input), mb_orders.hpp (order_by_id, dist_target_m, set_autopilot), mb_cmdstate.hpp (g_cmd, g_cmd_*_acc, CMD_*),
//             mb_rocks.hpp (rock_list_ensure, act_frame, act_aim, nearest_item_actor, pick_rock, rock_actor_by_id, rock_id_of,
//             rock_kind, actor_ok, g_sel_rock), mb_steer.hpp (move_start, move_tick, spd_update_sc,
//             g_mv, MoveJob, zero_all, g_last_err, MV_SPEED_ABORT), mb_dockjob.hpp (job_start, jobs_tick, g_jobs,
//             g_undock_state), mb_mining.hpp (mining_tick, mine_halt: M3 loop).
// USED BY: dllmain.cpp (cmd_init at load, cmd_tick from the engine tick hook). The Lua Test tab writes MiningCmd.txt
//          (no status file is read any more).
// GAME FACTS (fact = seen in game; ASSUMPTION = from code/notes; UNVERIFIED = not confirmed):
//   - ASSUMPTION: laser = MiningLaser class in the PRIMARY fire group (group 1); tractor = ItemScooper class in the SECONDARY group (group 2).
//     Taken from the manual-run log (2026-10-27), not re-checked.
//   - fact: the status fields (bAutopilot, DockID, TargetDockID, CurrentOrderIndex, order DockID/bHasUpdated) are native ship/order props.

#pragma once

namespace
{
    // forward decls: Fleet actions (mb_actions.hpp is included after this file; same unity TU)
    std::wstring do_action(int seq, int sid, const std::string& act);
    void actions_tick(double dt);
    void autostart_tick(double dt);   // mb_actions.hpp
    void act_forget(int sid);
    void reason_push(int sid, const std::string& act, const std::string& raw);   // mb_actions.hpp
    void act_forget_all();

    // ---- one implementation per action (plan: fl_action_plan, mb_fleetlogic.hpp; table of Mining-window actions there) ----
    // act_stop = Mining STOP ALL (hard stop of one ship). Idempotent: a second call finds nothing left to cancel.
    std::wstring act_stop(int sid)
    {
        if (is_piloted(sid)) return STR("error: you are piloting this ship");
        esc_pause(sid);
        atk_pause(sid);
        hl_pause(sid);
        mine_halt(sid);   g_as_done.insert(sid);   // user STOP ALL / stop_all step of a UI action: autostart must not restart it
        net_leave_slot(sid);             // queue place and dock reservation go (mb_net.hpp)
        g_unl_ores.erase(sid); g_unl_misc.erase(sid);
        g_dock_pick.erase(sid); g_park_pick.erase(sid); g_dock_plain.erase(sid);     // a Dock picker choice is for the next job only
        UObject* ship = find_by_id(STR("DMSPlayerShipObject"), sid);
        if (!alive(ship)) return STR("error: ship not found");
        int f1 = 0, f2 = 0;
        const int o1 = set_all_firing(ship, false, f1, STR("MiningLaser"));
        const int o2 = set_all_firing(ship, false, f2, STR("ItemScooper"));
        int f3 = 0;
        set_all_firing(ship, false, f3, STR("*"));   // every weapon incl. the cannon
        const bool gi = fire_input(ship, false, 0);
        for (size_t i = 0; i < g_jobs.size();)
        {
            if (g_jobs[i].sid != sid) { ++i; continue; }
            tlog(STR("dock job seq=") + std::to_wstring(g_jobs[i].seq) + STR(" cancelled by stop_all"));
            if (g_jobs[i].cmd != "undock") chunk_hold_target_clear(sid);   // same rule as job_finish: a far trip's cube target ends with the job
            man_flight_end(g_jobs[i]);
            g_jobs.erase(g_jobs.begin() + static_cast<std::ptrdiff_t>(i));
        }
        g_ob.erase(sid); g_pf.erase(sid);
        if (mv_active(sid))
        {
            const MoveJob& mv = g_mvs[sid];
            tlog(STR("move job seq=") + std::to_wstring(mv.seq) + STR(" ") + widen(mv.kind) + STR(" cancelled by stop_all"));
            mv_cancel(sid);   // stops the aim offset too (cid 0 = none)
        }
        mine_status_x_write();   // job column clears now
        std::wstring err;
        const bool ap = set_autopilot(sid, false, err);
        zero_all(ship);
        tlog(STR("stop_all lasers=") + std::to_wstring(f1 + f2) + STR(" ok=") + std::to_wstring(o1 + o2) +
             STR(" group_input_off=") + (gi ? STR("1") : STR("0")) + STR(" autopilot_off=") + (ap ? STR("1") : STR("0")));
        return ap ? std::wstring(STR("ok")) : STR("error: ") + err;
    }
    // act_dock_to = Dock picker button flow with the chosen dock (mining ship: trip/hold states). ini untouched.
    std::wstring act_dock_to(int sid, const std::string& cmd, int seq)
    {
        const int dk = std::atoi(cmd.c_str() + 8);
        if (dk <= 0) return STR("error: bad dock id");
        UObject* bship = find_by_id(STR("DMSPlayerShipObject"), sid);
        if (!alive(bship)) return STR("error: ship not found");
        mlog(sid, STR("Action: dock at ") + std::to_wstring(dk));
        if (!is_mining_ship(sid)) { g_dock_pick[sid] = dk; g_dock_plain.insert(sid); return job_start(sid, "dock_mining", seq); }
        g_dock_pick[sid] = dk;
        MineSt& bm = g_mine[sid];
        bm.run = false; bm.leave = true; bm.fin = false; bm.btn = true;
        bm.unl_prev = -1; bm.unl_undock = false;
        trip_begin(bship, sid, bm, STR("button"), "");
        return STR("ok");
    }
    // act_park = Park (any ship). mining ship: Park button trip to a parking dock (park_btn). Other ship: dock job to a parking dock, no MineSt.
    std::wstring act_park(int sid, int seq)
    {
        UObject* pship = find_by_id(STR("DMSPlayerShipObject"), sid);
        if (!alive(pship)) return STR("error: ship not found");
        g_dock_pick.erase(sid);
        if (is_mining_ship(sid)) return park_btn(pship, sid);
        if (eff_cfg(sid).park_docks.empty()) return STR("error: no parking dock");
        cancel_dock_job(pship, sid);   // an earlier dock job of this ship would refuse the park ("dock job already running")
        g_park_pick.insert(sid); g_dock_plain.insert(sid);
        return job_start(sid, "dock_mining", seq);
    }
    // act_warp_to = Warp to sector (one ship, real warp). cmd = "warp_to:<sector>".
    std::wstring act_warp_to(int sid, const std::string& cmd) { return warp_real_cmd(sid, cmd.substr(8)); }
    // act_recall_dock = recall's best-effort dock: the nearest configured dock (ore/misc/park lists) as a Dock picker choice (act_dock_to sets
    //   g_dock_pick + g_dock_plain). A picked dock skips unload_pick's empty-cargo refusal ("Nothing to unload"), so an empty ship docks too.
    std::wstring act_recall_dock(int sid, int seq)
    {
        UObject* ship = find_by_id(STR("DMSPlayerShipObject"), sid);
        if (!alive(ship)) return STR("error: ship not found");
        const int nd = nearest_cfg_dock(ship, eff_cfg(sid));
        if (nd <= 0) return STR("error: no dock configured");
        return act_dock_to(sid, "dock_to:" + std::to_string(nd), seq);
    }
    // player_sector_id: sector of the piloted ship; on foot, the sector of the DMSPlayerObject chunk (system = fallback_sys when MSCore cannot read it). UNVERIFIED mapping: logged.
    int player_sector_id(int fallback_sys)
    {
        UObject* pship = find_by_id(STR("DMSPlayerShipObject"), current_ship_id());
        if (alive(pship)) { const int s = cur_sector_id(pship); if (s > 0) return s; }
        UObject* po = first_of(STR("DMSPlayerObject"));
        if (!alive(po)) return 0;
        int64_t ch[3] = {0, 0, 0};
        if (!get_chunk(po, ch) && !sec_axes(po, STR("CurrentChunk"), ch)) { log_line(STR("RECALL on foot: player object has no chunk")); return 0; }
        int sys = sys_id(po);
        if (sys <= 0) sys = fallback_sys;   // ponytail: assumes player is in the recalled ship's system
        const std::vector<SecInfo> secs = sectors_read();
        const SecInfo* s = sector_of(secs, sys, ch);
        log_line(STR("RECALL on foot: chunk=") + trio_text(ch) + STR(" sys=") + std::to_wstring(sys) + STR(" sector=") + std::to_wstring(s ? s->id : 0));
        return s ? s->id : 0;
    }
    // act_recall = Recall (one ship): stop came first (plan). Undock if docked (waiting = warp follows via g_wr_wait); warp to the player's sector
    //   (warp_real_cmd undocks by itself); already there = no warp. The best-effort dock after it settles is in actions_tick (mb_actions.hpp).
    std::wstring act_recall(int sid, int seq)
    {
        UObject* ship = find_by_id(STR("DMSPlayerShipObject"), sid);
        if (!alive(ship)) return STR("error: ship not found");
        const int target = player_sector_id(sys_id(ship));
        if (target <= 0) return STR("error: player sector unknown");
        g_dock_pick.erase(sid); g_park_pick.erase(sid); g_dock_plain.erase(sid);
        const bool same = cur_sector_id(ship) == target;
        const std::wstring ud = job_start(sid, "undock", seq);   // "ok already free" when not docked
        if (ud == STR("waiting")) { if (!same) g_wr_wait[sid] = std::to_string(target); return STR("waiting"); }
        if (ud.rfind(STR("ok"), 0) != 0 && !(ud.find(STR("second configured dock")) != std::wstring::npos && !ship_docked(ship)))
            return STR("error: undock failed: ") + ud;   // a not-docked ship has nothing to leave
        if (same) return STR("ok already in sector");
        return warp_real_cmd(sid, std::to_string(target));
    }
    // act_dock = dock_mining (Unload) / dock_refuel (Refuel) / dock_auto (Dock) / undock. mining ship: trip/hold states like the loop; other ship: dock job, no MineSt.
    std::wstring act_dock(int sid, const std::string& cmd, int seq)
    {
        g_dock_pick.erase(sid); g_dock_plain.erase(sid);
        mlog_once(sid, STR("Action: ") + std::wstring(cmd.begin(), cmd.end()));   // user button; the stop before it only halts the loop
        UObject* bship = find_by_id(STR("DMSPlayerShipObject"), sid);
        if (cmd != "undock") for (const DockJob& j : g_jobs) if (j.sid == sid) { mlog_once(sid, STR("Dock click ignored: dock job already running")); return STR("ok"); }   // double click: quiet no-op
        if (cmd != "undock" && alive(bship) && is_mining_ship(sid))
        {
            MineSt& bm = g_mine[sid];
            bm.run = false; bm.leave = true; bm.fin = false; bm.btn = true;
            bm.unl_prev = -1; bm.unl_undock = false;
            trip_begin(bship, sid, bm, STR("button"), cmd == "dock_auto" ? "" : cmd);
            return STR("ok");
        }
        return job_start(sid, cmd, seq);
    }
    // run_action: executes the plan of one action (stop_all first where the Mining UI sends it, then the action). Result = the last step's.
    std::wstring run_action(int seq, int sid, const std::string& cmd, const std::vector<int>& plan)
    {
        std::wstring r;
        for (int st : plan)
        {
            switch (st)
            {
            case FS_STOP_ALL: r = act_stop(sid); break;
            case FS_MINE_START: r = mine_cmd(sid, true); break;
            case FS_MINE_STOP: r = mine_cmd_stop(sid); break;
            case FS_DOCK_TO: r = act_dock_to(sid, cmd, seq); break;
            case FS_PARK: r = act_park(sid, seq); break;
            case FS_WARP_TO: r = act_warp_to(sid, cmd); break;
            case FS_DOCK_TRIP: case FS_DOCK_JOB: case FS_UNDOCK: r = act_dock(sid, cmd, seq); break;
            case FS_COLLECT: r = sweep_cmd(sid); break;
            case FS_CLEAN: r = clean_cmd(sid); break;
            case FS_WARP_BELT: r = warp_belt_cmd(sid); break;
            case FS_RECALL: r = act_recall(sid, seq); break;
            default: r = alive(find_by_id(STR("DMSPlayerShipObject"), sid)) ? STR("error: not a mining ship") : STR("error: ship not found"); break;   // FS_REFUSE
            }
        }
        return r;
    }

    // WHAT: dispatch one command line to its handler and return the result text ("ok ..." / "waiting" / "error: ...").
    //       park -> park_btn (mb_mining.hpp): Park button, button trip to a parking dock.
    //       Steps: 1 dock_mining, dock_refuel, undock -> job_start (multi-step, result set later by the job).
    //       2 thr_up, thr_down, thr_zero -> thr_cmd. 3 rock_sel ... -> rock_sel. 4 face_rock, approach_rock -> move_start (multi-step).
    //       5 laser_on/off, tractor_on/off: SetFiring on every instance of the class (set_all_firing) plus the fire group input
    //         (fire_input: laser = group 1, tractor = group 2). set_all_firing writes the weapon actor's SetFiring and the bFiring flag.
    //         No instance -> error. 6 stop_all: lasers and scooper off, group input off,
    //       dock job and move job of this ship cancelled (rotation aim zeroed), autopilot off, zero_all.
    //         Mining loop (step 0, step 1b): mine_start_all / mine_stop_all (sid 0, all mining ships), mine_start / mine_stop (one ship): mb_mining.hpp mine_cmd.
    //         Collect ore action (collect_ore): sweep_cmd (mb_mining.hpp), MS_SWEEP.
    //         Clean: clean_on -> clean_cmd (cleaner, MS_SWEEP + sector rounds).
    //         8 anything else -> unknown error.
    // WHY: one place lists every Test tab command. The multi-step commands return "waiting" and finish later through their job.
    std::wstring run_cmd(int seq, int sid, const std::string& cmd)
    {
        if (is_piloted(sid) && (cmd == "escort_on" || !fl_action_plan(cmd, true).empty())) return STR("error: you are piloting this ship");
        // Fleet action with result follow-up (mb_actions.hpp): "do:<action>" runs one action and tracks it
        if (cmd.rfind("do:", 0) == 0) return do_action(seq, sid, cmd.substr(3));
        if (cmd == "warp_abort") { act_forget(sid); warp_cancel(sid); const std::wstring r = act_stop(sid); mlog_once(sid, STR("Warp aborted")); return r; }
        if (cmd == "stop_all" || cmd == "mine_stop" || cmd == "mine_start") act_forget(sid);   // a plain command ends a tracked action
        if (cmd == "mine_start" && (g_esc_want.count(sid) || g_atk_want.count(sid) || g_def_want.count(sid))) return escort_cmd(sid, true);   // Start on an escort ship = resume its escort
        // dock pick is cleared by stop, loop start/stop and the all-ship commands
        if (cmd == "stop_all" || cmd == "mine_start" || cmd == "mine_stop") { g_dock_pick.erase(sid); g_park_pick.erase(sid); }
        if (cmd == "mine_start_all" || cmd == "mine_stop_all") g_dock_pick.clear();
        // every action of the Mining window (stop_all, mine_start/stop, dock_*, undock, park, collect_ore, warp_belt): one plan, run by run_action
        { const std::vector<int> plan = fl_action_plan(cmd, is_mining_ship(sid)); if (!plan.empty()) return run_action(seq, sid, cmd, plan); }
        // 0. Start all / Stop all (sid 0): every mining ship, before any ship lookup
        if (cmd == "mine_start_all" || cmd == "mine_stop_all") return mine_cmd_all(cmd == "mine_start_all");
        // 0b. Emergency stop, all mining ships: stop_all for each mining ship inside this one command (one tick, no 400 ms fan-out)
        if (cmd == "stop_all_ships")
        {
            const std::vector<int> ids = g_mine_ids;   // copy: the list is not changed by stop_all, kept safe anyway
            act_forget_all();
            int bad = 0;
            for (int s : ids) if (act_stop(s).rfind(STR("error"), 0) == 0) ++bad;
            tlog(STR("stop_all_ships ships=") + std::to_wstring(ids.size()) + STR(" errors=") + std::to_wstring(bad));
            return bad == 0 ? STR("ok ships=") + std::to_wstring(ids.size()) : STR("error: stop_all_ships failed for ") + std::to_wstring(bad);
        }
        // Fleet Details panel: g_detail_sid = shown ship (0 = off); the file is rewritten now and then every status tick
        if (cmd == "ship_detail") { g_detail_sid = sid > 0 ? sid : 0; fleet_detail_write(); return STR("ok"); }
        if (g_mine_blocked && cmd == "ship_enable") return STR("error: Mining mod is handling mining");
        // Block-less enable/disable (one ship): ship_enable needs MiningLaser, adds the id to g_ships_extra (MiningShipsExtra.txt); ship_disable stops it and removes it.
        if (cmd == "ship_enable" || cmd == "ship_disable")
        {
            UObject* sh = find_by_id(STR("DMSPlayerShipObject"), sid);
            if (!alive(sh)) return STR("error: ship not found");
            if (cmd == "ship_enable")
            {
                const int mc = ms_mining_caps(sh);
                if (mc < 0) return STR("error: weapons not readable yet, try again (or MSCore too old)");
                if (!(mc & 3)) return STR("error: ship lacks MiningLaser and tractor");
                g_ships_extra.insert(sid);
            }
            else
            {
                if (g_ships_extra.count(sid)) { act_stop(sid); g_esc_paused.erase(sid); }
                g_ships_extra.erase(sid);
            }
            ships_extra_save();
            tlog(widen(cmd) + STR(" ship=") + std::to_wstring(sid));
            return STR("ok");
        }
        // 2. laser and tractor on/off
        const bool is_laser = cmd.rfind("laser_", 0) == 0;
        const bool is_tractor = cmd.rfind("tractor_", 0) == 0;
        if (is_laser || is_tractor)
        {
            UObject* ship = find_by_id(STR("DMSPlayerShipObject"), sid);
            if (!alive(ship)) return STR("error: ship not found");
            const bool on = cmd.size() >= 2 && cmd.compare(cmd.size() - 2, 2, "on") == 0;
            const std::wstring sub = is_laser ? std::wstring(STR("MiningLaser")) : std::wstring(STR("ItemScooper"));
            const int group = is_laser ? 1 : 2;   // laser = primary group, scooper = secondary (manual run log)
            int found = 0;
            const int ok = set_all_firing(ship, on, found, sub);
            // laser ON goes only to the MiningLaser weapon: the primary fire group also holds the cannon on these ships. OFF still clears the group.
            const bool gi = (is_laser && on) ? false : fire_input(ship, on, group);
            tlog(widen(cmd) + STR(" found=") + std::to_wstring(found) + STR(" ok=") + std::to_wstring(ok) +
                 STR(" group_input=") + (gi ? STR("1") : STR("0")));
            if (found == 0) return STR("error: no ") + sub + STR(" on ship");
            return ok > 0 ? std::wstring(STR("ok")) : std::wstring(STR("error: SetFiring/bFiring write failed"));
        }
        // 7. Operation tab "Warp to belt": the ship's belt sector (refused while the loop runs)
        // 7b. probe avoidance: probe_avoid[:<ship>] dump, probe_avoid_watch:<ship>:<seconds> sampler, probe_collision* (mb_devcmd.hpp)
        if (cmd.rfind("probe_avoid", 0) == 0 || cmd.rfind("probe_collision", 0) == 0) return probe_avoid_cmd(sid, cmd);
        if (cmd.rfind("probe_power", 0) == 0) return probe_power_cmd(sid, cmd);   // MiningProbePower.txt, read only (mb_devcmd.hpp)
        if (cmd.rfind("probe_reactor", 0) == 0) return probe_reactor_cmd(sid, cmd);   // MiningProbeReactor.txt, read only (mb_devcmd.hpp)
        if (cmd == "escort_on") return escort_cmd(sid, true);
        // 8. dev commands (Dev Menu / Test tab only): mb_devcmd.hpp
        bool dev_handled = false;
        const std::wstring dev = dev_cmd(seq, sid, cmd, dev_handled);
        if (dev_handled) return dev;
        // 9. unknown command
        return STR("error: unknown cmd '") + widen(cmd) + STR("'");
    }

    // WHAT: read the first line of MiningCmd.txt ("<seq>|<ship>|<cmd>"). Runs the command when seq is above the last executed seq.
    //       Malformed lines are logged once. Writes the status file after every command.
    // WHY: the Lua side writes a new line with a higher seq for each button press; the seq check stops a command from running twice.
    void cmd_poll()
    {
        if (g_cmd_inflight_sid != 0)   // the previous command never returned: a fault (SEH in compat_run) unwound cmd_tick
        {
            const int fs = g_cmd_inflight_sid; const std::string fc = g_cmd_inflight_cmd;
            g_cmd_inflight_sid = 0;
            log_line(STR("COMPAT command faulted ship=") + std::to_wstring(fs) + STR(" cmd=") + widen(fc));
            act_forget(fs);   // no tracked "Done" for a command that did not finish
            reason_push(fs, fc, "error: command failed (fault)");
        }
        std::string line;
        if (!read_cmd_line(line) || line.empty()) return;
        int seq = 0, sid = 0;
        std::string cmd;
        if (!parse_cmd_line(line, seq, sid, cmd))
        {
            if (line != g_cmd.bad_line) { g_cmd.bad_line = line; tlog(STR("malformed line ignored: '") + widen(line) + STR("'")); }
            return;
        }
        if (!cmd_seq_is_new(seq, g_cmd.seq)) return;   // WHY ==: a "<=" test silently dropped commands after the 9-digit seq wrapped (every ~11.5 days)
        g_cmd.seq = seq;
        g_cmd.ship = sid;
        g_cmd.last_cmd = cmd;
        g_cmd.order_id = 0;
        g_cmd.result = STR("waiting");
        tlog(STR("seq=") + std::to_wstring(seq) + STR(" ship=") + std::to_wstring(sid) + STR(" cmd=") + widen(cmd));
        std::wstring res;
        g_cmd_inflight_sid = sid; g_cmd_inflight_cmd = cmd;
        try { res = run_cmd(seq, sid, cmd); }
        catch (...) { res = STR("error: exception in command"); }
        g_cmd_inflight_sid = 0;
        g_cmd.result = res;
        tlog(STR("seq=") + std::to_wstring(seq) + STR(" result: ") + res);
    }

    // WHAT: at load, remember the seq already in MiningCmd.txt (without running it).
    // WHY: so a restart of the game does not replay the last command from the file.
    void cmd_init()
    {
        std::string line, cmd;
        int seq = 0, sid = 0;
        if (read_cmd_line(line) && parse_cmd_line(line, seq, sid, cmd)) g_cmd.seq = seq;
        tlog(STR("poller ready, last seq=") + std::to_wstring(g_cmd.seq));
    }

    // WHAT: registry inputs of this tick: mining ships (position from MineSt::anchor, system from sys_id every 2 s per ship) and their rocks.
    // WHY: the MSCore registry (mb_registry.hpp) is fed here because g_mine is declared after it.
    void registry_frame()
    {
        static std::map<int, std::pair<ULONGLONG, int>> sys_cache;   // sid -> (GetTickCount64 of the read, sys)
        std::vector<MsRegShip> ships;
        std::vector<int> targets;
        const ULONGLONG now = GetTickCount64();
        for (const auto& kv : g_mine)
        {
            if (kv.second.st == MS_OFF) continue;
            auto& c = sys_cache[kv.first];
            if (c.first == 0 || now - c.first >= REG_SYS_MS) { UObject* sh = find_by_id(STR("DMSPlayerShipObject"), kv.first); c = {now, sh ? sys_id(sh) : 0}; }
            if (c.second <= 0) continue;
            MsRegShip r{};
            r.sid = kv.first;
            r.sys = c.second;
            for (int k = 0; k < 3; ++k) r.p[k] = kv.second.anchor[k] / MV_UU_PER_M;
            ships.push_back(r);
            if (kv.second.rock > 0) targets.push_back(kv.second.rock);
        }
        for (const auto& kv : g_mvs) if (kv.second.rock_id > 0) targets.push_back(kv.second.rock_id);
        // approach segments: ship -> target rock centre (MSCore reads their radius first)
        for (MsRegShip& r : ships)
        {
            auto mv = g_mvs.find(r.sid);
            if (mv == g_mvs.end() || mv->second.kind != "approach_rock" || mv->second.rock_id <= 0) continue;
            RegRock tr;
            if (!reg_get(mv->second.rock_id, tr)) continue;
            r.has_seg = 1;
            std::copy(tr.c, tr.c + 3, r.q);
        }
        reg_feed(2, ships, targets);
    }

    // WHAT: engine tick driver for the Test tab. Steps: 1 bump the actor_ok() frame (set rebuilt once per tick).
    //       2 move job, every tick. 3 accumulate the poll timer. 4 every CMD_POLL_S (0.25 s): thr readback,
    //       speed monitor, command poll, dock/undock jobs.
    // WHY: work is spread over different periods so no single tick does everything (perf lessons: heavy reads caused freezes).
    void cmd_tick(double dt)
    {
        // WHAT: heartbeat for the freeze watchdog (mb_watchdog.hpp): one beat per game-thread frame, plus this thread's id.
        g_heartbeat.fetch_add(1, std::memory_order_relaxed);
        g_game_tid.store(static_cast<std::uint32_t>(GetCurrentThreadId()), std::memory_order_relaxed);
        LARGE_INTEGER t0;
        QueryPerformanceCounter(&t0);
        // 1. every line sets g_last_step first: a fault line (compat_run) names the part that ran
        set_last_step(STR("rock_drain_dead"));
        rock_drain_dead();   // deleted actors queued by the engine listener are removed every tick, also while no ship asks for rocks
        ++g_actor_frame;   // invalidates the actor_ok() set: it is rebuilt at most once per engine tick
        path_tick_begin();   // path check: one periodic check per tick (mb_mining.hpp)
        // 2.
        set_last_step(STR("move_tick"));
        move_tick(dt);   // move jobs run every engine tick
        if (esc_any_strafing() || (g_atk_any_strafing && g_atk_any_strafing())) ms_strafe_tick();   // escort dodge strafe: MSCore keep-alive every engine frame
        strafe_test_tick(dt);   // dev strafe_test: every engine frame (MSCore resend + watchdog refresh), real dt (mb_devcmd.hpp)
        // 3.
        g_cmd_poll_acc += dt;
        // 4.
        if (g_cmd_poll_acc >= CMD_POLL_S)
        {
            const double step = g_cmd_poll_acc;
            g_cmd_poll_acc = 0.0;
            set_last_step(STR("thr_check"));
            thr_check();
            set_last_step(STR("spd_update"));
            spd_update_sc(step);
            set_last_step(STR("pin_hook_ensure"));
            pin_hook_ensure();   // retried until the AddInputCommand hook is armed (MapPin id, mb_pin.hpp)
            piloted_refresh(step);
            set_last_step(STR("cmd_poll"));
            cmd_poll();
            set_last_step(STR("warp_check"));
            warp_check(step);
            set_last_step(STR("warp_real_tick"));
            warp_real_tick(step);
            set_last_step(STR("chunk_hold_sweep"));
            chunk_hold_sweep(step);   // travel holds of real warps (mb_chunkhold.hpp), 1 s pass
            set_last_step(STR("pin_file_tick"));
            pin_file_tick();
            set_last_step(STR("jobs_tick"));
            jobs_tick(step);
            set_last_step(STR("warp_wait_tick"));
            warp_wait_tick();
            set_last_step(STR("fast_watch_tick"));   // hull/shield samples every 0.25 s for ships near rock (mb_mining.hpp)
            fast_watch_tick();
            set_last_step(STR("probe_avoid_tick"));
            probe_avoid_tick(step);   // MiningProbeAvoid.txt sampler, idle unless a watch runs (mb_devcmd.hpp)
            probe_power_tick(step);   // MiningProbePower.txt watch (probe_power_watch), idle unless a watch runs
            set_last_step(STR("bubble_tick"));   // bubble reflex for every manual move (mb_bubble.hpp): before the state machines, so a flown waypoint resumes first
            bubble_tick(step);
            set_last_step(STR("beam_tick"));   // laser hold while another mining ship is in a mining beam (mb_bubble.hpp)
            beam_tick(step);
            set_last_step(STR("mining_tick"));   // per-ship labels are set inside (mine ship=N state)
            mining_tick(step);
            set_last_step(STR("escort_tick")); escort_tick(step);
            set_last_step(STR("atk_tick")); atk_tick(step);
            set_last_step(STR("haul_tick")); haul_tick(step);
            set_last_step(STR("actions_tick")); actions_tick(step);
            set_last_step(STR("autostart_tick")); autostart_tick(step);
            set_last_step(STR("repair_all_tick")); repair_all_tick(step);
            set_last_step(STR("registry_frame"));   // rock registry (mb_registry.hpp): one updater per 0.25 s
            registry_frame();
            set_last_step(STR("station_destroy_tick"));
            station_destroy_tick(step);
            turn_test_tick(step);   // dev PROBE job (mb_devcmd.hpp)
        }
        timing_log(STR("cmd_tick"), perf_ms_since(t0), g_rock_actors.size());
    }
}
