// FILE: mods/MSFleet/mb_actions.hpp
// WHAT: Fleet action runner. "do:<action>" (MiningCmd.txt) runs one Fleet action and tracks it. Refused -> one row in FleetReasons.txt
//       (the Fleet window's "Cannot do that" box reads it) and the pause the action made is undone. Accepted -> actions_tick watches it
//       until done (or failed / too long) and then undoes the pause (escort emergency-stop pause, or the mining loop Start).
// WHY separate: the tracking and the reason rows are new in E3; run_cmd (mb_testcmd.hpp) keeps the action plans.
// DEPENDS ON: mb_fleetlogic.hpp (fl_resume_kind, fl_act_resume_wanted, fl_act_done, fl_reason_text), mb_testcmd.hpp (run_cmd),
//             mb_escort.hpp (g_esc_want, g_esc_paused), mb_mining.hpp (g_mine, mine_cmd, mlog_once, net_holder_working),
//             mb_dockjob.hpp (job_running, g_job_res), mb_warpreal.hpp (warp_real_running, g_wr_wait), mb_warp.hpp (g_warp_wait),
//             mb_common.hpp (write_atomic, get_dll_dir, u8, widen).
// USED BY: dllmain.cpp (include after mb_testcmd.hpp); mb_testcmd.hpp (do_action, actions_tick, act_forget, act_forget_all: forward decls).
// GAME FACTS: none.

#pragma once

namespace
{
    constexpr double ACT_MAX_S = 900.0;   // a tracked action gives up after this long
    constexpr size_t REASON_KEEP = 20;    // FleetReasons.txt keeps the last rows

    // prev: fl_resume_kind before the action ran. job0 / mine0: result texts when it started (an old error text is not this action's).
    // seq/acc/wait_dock: a refuel that found the dock busy is queued (wait_dock), actions_tick re-sends it every dock_retry_seconds. label: log name (fl_act_label).
    struct ActSt { int prev; std::string act; double t; std::wstring job0; std::wstring mine0; int seq = 0; double acc = 0.0; bool wait_dock = false; std::string label; double rstall = 0.0, rhold = 0.0; int rmove = 0; int64_t rfuel0 = -1; bool dock_try = false; };
    std::map<int, ActSt> g_act;
    std::vector<std::string> g_reason_rows;
    struct PendCmd { int seq; std::string act; double age; double acc; };   // a command waiting for ship registration, retried every 1 s
    std::map<int, PendCmd> g_pend_cmd;
    unsigned long long g_reason_seq = GetTickCount64();   // monotonic row number; the Lua side shows rows with a higher seq

    // WHAT: ship sid is no longer tracked (its pause stays as it is).
    void act_forget(int sid) { g_act.erase(sid); g_pend_cmd.erase(sid); }
    void act_forget_all() { g_act.clear(); }

    // WHAT: undo the pause an action made. 2 = escort (ends its emergency-stop pause), 1 = mining loop (Start again).
    void act_restore(int sid, int prev)
    {
        if (prev == 2) g_esc_paused.erase(sid);
        else if (prev == 1) mine_cmd(sid, true);
    }

    // WHAT: a refused action: Log line "Refused: <text>" and one row seq|sid|ship|act|text in FleetReasons.txt (last REASON_KEEP rows).
    //       Empty text (ok / waiting) = nothing written.
    void reason_push(int sid, const std::string& act, const std::string& raw)
    {
        const std::string text = fl_reason_text(raw, act);
        if (text.empty()) return;
        mlog_once(sid, STR("Refused: ") + widen(text));
        UObject* sh = find_by_id(STR("DMSPlayerShipObject"), sid);
        const std::string name = alive(sh) ? u8(obj_display(sh)) : std::string();
        auto clean = [](std::string s) { for (char& c : s) if (c == '|' || c == '\r' || c == '\n') c = ' '; return s; };
        g_reason_rows.push_back(std::to_string(++g_reason_seq) + "|" + std::to_string(sid) + "|" + clean(name) + "|" + clean(act) + "|" + clean(text));
        if (g_reason_rows.size() > REASON_KEEP) g_reason_rows.erase(g_reason_rows.begin());
        std::string out;
        for (const auto& r : g_reason_rows) out += r + "\n";
        try { write_atomic(get_dll_dir() / "FleetReasons.txt", out); } catch (...) {}
    }

    // WHAT: "do:<action>" from MiningCmd.txt. Allowed: dock_mining|dock_refuel|dock_auto|undock|park|mine_start|dock_to:*|warp_to:*.
    //       Runs it through run_cmd. Refused (error text) -> reason row, pause undone at once. Accepted -> tracked by actions_tick.
    std::wstring do_action(int seq, int sid, const std::string& act)
    {
        const bool allowed = act == "dock_mining" || act == "dock_refuel" || act == "dock_auto" || act == "undock" || act == "park" ||
                             act == "mine_start" || act == "recall" || act.rfind("dock_to:", 0) == 0 || act.rfind("warp_to:", 0) == 0;
        if (!allowed) return STR("error: unknown action");
        if (act.rfind("dock_to:", 0) == 0)
        {   // the picked dock must exist before anything (stop, undock) runs
            const int dk = std::atoi(act.c_str() + 8);
            if (dk > 0 && !alive(find_by_id(STR("Dock"), dk))) { reason_push(sid, act, "error: no such dock"); return STR("error: no such dock"); }
        }
        const auto mit = g_mine.find(sid);
        const int prev = fl_resume_kind(g_esc_want.count(sid) > 0, mit != g_mine.end() && mit->second.run);
        const std::wstring res = (g_mine_blocked && act == "mine_start") ? std::wstring(STR("error: Mining mod is handling mining")) : run_cmd(seq, sid, act);
        const bool ok = fl_act_started(u8(res));
        if (!ok && fl_cmd_pending(u8(res), 0.0))   // fresh ship not registered yet: keep the command, retry in actions_tick
        {
            if (!g_pend_cmd.count(sid)) g_pend_cmd[sid] = PendCmd{seq, act, 0.0, 0.0};
            mlog_once(sid, STR("Registering ship..."));
            act_restore(sid, prev);
            return res;
        }
        const auto jr = g_job_res.find(sid);
        const auto mr = g_mine.find(sid);
        const int role = g_esc_want.count(sid) ? 2 : g_atk_want.count(sid) ? 3 : g_def_want.count(sid) ? 4 : 0;
        ActSt a{prev, act, 0.0, jr == g_job_res.end() ? std::wstring() : jr->second, mr == g_mine.end() ? std::wstring() : mr->second.result, seq, 0.0, false, fl_act_label(act, role)};
        if (!ok && act == "dock_refuel" && res == STR("waiting dock"))
        {   // refuel dock busy: the ship stays queued and keeps its pause (an escort does not resume); actions_tick re-sends the refuel
            a.wait_dock = true;
            g_act[sid] = a;
            reason_push(sid, act, u8(res));
            return res;
        }
        if (!ok)
        {
            reason_push(sid, act, u8(res));
            act_restore(sid, prev);
            return res;
        }
        g_act[sid] = a;
        mlog_once(sid, STR("Action: ") + widen(a.label) + STR(": ") + (res == STR("waiting") ? std::wstring(STR("started")) : res));
        return res;
    }

    // WHAT: every tracked action, once per cmd_tick step. Failed (new error text from its job or the mining loop) -> reason row, pause undone.
    //       Over ACT_MAX_S -> reason "Took too long, gave up", pause undone. Done (fl_act_done) -> pause undone when fl_act_resume_wanted, Log "Done".
    void actions_tick(double dt)
    {
        for (auto it = g_pend_cmd.begin(); it != g_pend_cmd.end();)
        {
            PendCmd& p = it->second;
            p.age += dt; p.acc += dt;
            if (p.acc < 1.0) { ++it; continue; }
            p.acc = 0.0;
            const int sid = it->first; const int seq = p.seq; const std::string act = p.act; const double age = p.age;
            g_pend_cmd.erase(it);
            const std::wstring r = do_action(seq, sid, act);   // may re-add itself (still registering)
            if (fl_cmd_pending(u8(r), 0.0))
            {
                if (age < 30.0) { auto& q = g_pend_cmd[sid]; q.age = age; }
                else { g_pend_cmd.erase(sid); reason_push(sid, act, "error: ship is not a mining ship"); }
            }
            it = g_pend_cmd.upper_bound(sid);
        }
        for (auto it = g_act.begin(); it != g_act.end();)
        {
            const int sid = it->first;
            ActSt& a = it->second;
            a.t += dt;
            if (a.wait_dock)
            {   // queued refuel: re-send every dock_retry_seconds until the dock is free; the pause stays until then
                if (a.t >= ACT_MAX_S) { net_leave_slot(sid); reason_push(sid, a.act, "error: Took too long, gave up"); act_restore(sid, a.prev); it = g_act.erase(it); continue; }
                wait_float(sid, dt);   // never hover in front of the busy dock
                a.acc += dt;
                if (a.acc < static_cast<double>(g_cfg.dock_retry_seconds)) { ++it; continue; }
                a.acc = 0.0;
                const std::wstring r = act_dock(sid, a.act, a.seq);
                if (r == STR("waiting dock")) { ++it; continue; }
                a.wait_dock = false;
                if (!fl_act_started(u8(r))) { reason_push(sid, a.act, u8(r)); act_restore(sid, a.prev); it = g_act.erase(it); continue; }
                mlog_once(sid, STR("Action: ") + widen(a.label) + STR(": dock free, started"));
                ++it; continue;
            }
            bool busy = fl_act_busy(a.act, job_running(sid), net_holder_working(sid), warp_real_running(sid), g_wr_wait.count(sid) > 0, g_warp_wait.count(sid) > 0);
            if (!busy && a.act == "recall" && !a.dock_try && a.t >= 1.5)
            {   // recall: undock + warp settled -> best-effort dock once. Its refusal is only logged (never a reason row, never aborts)
                a.dock_try = true;
                const std::wstring dr = act_recall_dock(sid, a.seq);
                mlog_once(sid, STR("Recall dock: ") + dr);
                if (fl_act_started(u8(dr))) { ++it; continue; }
                busy = false;
            }
            if (!busy && a.act == "dock_refuel")
            {
                UObject* rsh = find_by_id(STR("DMSPlayerShipObject"), sid);
                if (alive(rsh) && !is_mining_ship(sid) && ship_docked(rsh))
                {
                    std::wstring why;
                    int sm = 0;
                    const bool low = esc_fuel_short(sid, rsh, why, &sm);
                    const int64_t fs = esc_fuel_sum(sid, rsh);
                    const Config ec = eff_cfg(sid);
                    a.rstall = fl_stall_next(a.rstall, fs != a.rfuel0, dt);
                    a.rhold += dt; a.rfuel0 = fs;
                    const int rh = fl_refuel_hold(low, a.rstall, a.rhold, ec.wait_seconds, g_cfg.refuel_stall_seconds, ec.dock_hold_limit);
                    bool moved = false;
                    if (low && sm && a.rmove < 3 && (rh == RH_STALL || !fl_dock_serves(ec, g_dock_tags, net_docked_at(sid, rsh), sm)))
                    {   // this dock cannot supply a missing fuel (or it stalled): go to the dock of the next missing fuel
                        const std::wstring r = act_dock(sid, "dock_refuel", -1);
                        if (fl_act_started(u8(r))) { ++a.rmove; a.rstall = 0.0; a.rhold = 0.0; busy = true; moved = true; mlog_once(sid, STR("Refuel: moving to the dock for ") + why); }
                        else mlog_once(sid, STR("Refuel: no dock can supply ") + why + STR(" (") + r + STR(")"));
                    }
                    if (moved) {}
                    else if (rh == RH_HOLD) busy = true;
                    else if (rh == RH_STALL) mlog_once(sid, STR("Refuel stopped: fuel not rising (") + why + STR(")"));
                    else if (rh == RH_LIMIT) mlog_once(sid, STR("Refuel stopped: dock time limit ") + std::to_wstring(ec.dock_hold_limit) + STR(" s reached, not full (") + why + STR(")"));
                    if (!busy) dock_leave_tick(sid, rsh, dt, true, L"action", L"done");   // ended, still docked, not mining: undock unless parking dock
                }
            }
            std::wstring fail;
            const auto jr = g_job_res.find(sid);
            if (jr != g_job_res.end() && jr->second != a.job0 && jr->second.rfind(STR("error"), 0) == 0) fail = jr->second;
            const auto mr = g_mine.find(sid);
            if (fail.empty() && mr != g_mine.end() && mr->second.err && mr->second.result != a.mine0 && mr->second.result.rfind(STR("ERROR"), 0) == 0) fail = mr->second.result;
            if (!fail.empty())
            {
                reason_push(sid, a.act, u8(fail));
                act_restore(sid, a.prev);
                net_leave_slot(sid);
                it = g_act.erase(it);
            }
            else if (a.t >= ACT_MAX_S)
            {
                reason_push(sid, a.act, "error: Took too long, gave up");
                act_restore(sid, a.prev);
                net_leave_slot(sid);
                it = g_act.erase(it);
            }
            else if (fl_act_done(busy, a.t))
            {
                if (fl_act_resume_wanted(a.act, a.prev)) act_restore(sid, a.prev);
                mlog_once(sid, STR("Done: ") + widen(a.label));
                net_leave_slot(sid);
                it = g_act.erase(it);
            }
            else ++it;
        }
    }

    // ---- load-time auto start (AUTOSTART) ----------------------------------------------------------------------------------
    // WHAT: once per load, while the world is ready (120 s window, retries inside it): a clean ship gets clean_on, a pool miner gets mine_cmd(start),
    //       escort / attack / defend ships get escort_cmd(start); haul groups only log (they run on load already). Emergency stops in a session are not undone (done set stays).
    std::set<int> g_as_seen;   // done: ship ids handled this load (haul leaders 1000000000+rid); seen: ids already counted for the window re-arm
    bool g_as_ready = false, g_as_first = true, g_as_lost = false;
    double g_as_win = 0;         // seconds left in the retry window (counts only after the docks are read)
    double g_as_secs = 0;        // seconds since the load became ready
    int g_as_walk0 = 0;          // g_dock_walk_n at that moment
    bool g_as_dock_ok = false, g_as_wait_logged = false;
    double g_as_nok = 0;
    void autostart_tick(double dt)
    {
        const RegState wst = reg_state();
        const bool as_load = ss_autostart_load(g_ss, g_cfg.auto_start_on_load != 0);
        const bool as_any = as_load || ss_any_true(g_ss, "gen.autostart_load");   // some ship may opt in while the global is off
        g_as_nok = fl_as_lost_step(g_as_nok, wst.world_ok, dt); if (fl_as_lost(g_as_nok)) g_as_lost = true;   // world really lost (save load / menu): the next ready is a new load
        const bool rdy = mining_world_ready(wst.world_ok, wst.world_wait);
        if (rdy && !g_as_ready)
        {
            if (fl_as_new_load(g_as_first, g_as_lost))
            { g_as_done.clear(); g_pilot_halted.clear(); g_as_seen.clear(); g_as_win = 120; g_as_secs = 0; g_as_walk0 = g_dock_walk_n; g_as_dock_ok = false; g_as_wait_logged = false; log_line(STR("AUTOSTART new load")); }
            g_as_first = false; g_as_lost = false;
        }
        g_as_ready = rdy;
        g_dock_fast = fl_dock_fast(as_any ? 1 : 0, rdy, g_as_dock_ok, g_as_secs);   // 2 s dock walks only while the autostart waits for docks: off when the world is lost, auto start is off, or 45 s passed
        if (!rdy) return;
        g_as_secs += dt;
        if (!g_as_dock_ok)
        {
            if (!fl_docks_ready(g_dock_walk_n - g_as_walk0, g_dock_seen_n, g_as_secs))
            {
                if (!g_as_wait_logged && as_load) { g_as_wait_logged = true; log_line(STR("AUTOSTART waiting: docks not read yet")); }
                return;
            }
            g_as_dock_ok = true;
            if (g_as_wait_logged) log_line(STR("AUTOSTART docks ready (") + std::to_wstring(g_dock_seen_n) + STR(" docks, ") + std::to_wstring(static_cast<int>(g_as_secs)) + STR(" s), starting"));
        }
        if (!as_any) return;
        std::set<int> cand(g_mine_ids.begin(), g_mine_ids.end());
        for (const auto& kv : g_esc_want) cand.insert(kv.first);
        for (const auto& kv : g_atk_want) cand.insert(kv.first);
        for (const auto& kv : g_def_want) cand.insert(kv.first);
        for (const auto& kv : g_hlr) for (int id : kv.second.g.ids) cand.insert(id);
        for (int sid : cand) if (g_as_seen.insert(sid).second && g_as_win < 60) g_as_win = 60;   // a ship that shows up later gets at least 60 s
        if (g_as_win <= 0) return;
        g_as_win -= dt;
        for (int sid : cand)
        {
            if (!ss_autostart_ship(g_ss, sid, ss_group_of(sid), ss_role_of(sid), as_load)) continue;   // per-ship autostart off: no start, not halted, not done
            if (g_as_done.count(sid)) continue;
            { const auto aw = g_atk_want.find(sid); if (aw != g_atk_want.end() && !atk_has_group(aw->second.grp)) continue; }
            if (clean_listed(sid) && !clean_grouped(sid)) continue;
            bool hl_in = false;
            for (const auto& kv : g_hlr) for (int id : kv.second.g.ids) if (id == sid) hl_in = true;
            const std::string rn = fl_autostart_role_name(g_esc_want.count(sid) > 0, g_atk_want.count(sid) > 0, g_def_want.count(sid) > 0, hl_in);
            const bool role = !rn.empty();
            const int k = fl_autostart_kind(role, clean_listed(sid), g_clean_only.count(sid) > 0, is_piloted(sid));
            if (k == 0)
            {
                if (!role && is_piloted(sid) && !clean_listed(sid) && !g_clean_only.count(sid)) g_pilot_halted.insert(sid);   // started when the player leaves the ship (mining_tick) // kept on purpose: autostart would have started this pool miner (fl_autostart_kind would be 1), so it is started when the player leaves it
                g_as_done.insert(sid); continue;
            }
            if (k == 3)
            {
                g_as_done.insert(sid);
                const std::wstring rr = escort_cmd(sid, true);
                log_line(STR("AUTOSTART ship=") + std::to_wstring(sid) + STR(" role=") + std::wstring(rn.begin(), rn.end()) + STR(" start result=") + rr);
                continue;
            }
            if (esc_mining_busy(sid)) { g_as_done.insert(sid); continue; }
            const std::wstring r = k == 2 ? run_cmd(-1, sid, "clean_on") : mine_cmd(sid, true);
            if (fl_autostart_retry(u8(r))) continue;   // not ready yet: next tick, inside the window
            g_as_done.insert(sid);
            log_line(STR("AUTOSTART ship=") + std::to_wstring(sid) + STR(" role=") + (k == 2 ? STR("clean") : STR("mine")) + STR(" result=") + r);
        }
        for (const auto& kv : g_hlr)
        {
            const int key = 1000000000 + kv.first;
            if (kv.second.leader < 0 || g_as_done.count(key)) continue;
            g_as_done.insert(key);
            log_line(STR("AUTOSTART ship=") + std::to_wstring(kv.second.leader) + STR(" role=haul (started)"));
        }
    }
}
