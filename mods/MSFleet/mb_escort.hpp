// FILE: mods/MSFleet/mb_escort.hpp
// WHAT: FleetEscort AI (E1). Ships listed in FleetEscort.txt keep their distance from their group target (the piloted ship when
//       target = captain, else the ship id given). A ship out of its band is moved with move_start (approach_rock to a point, stop
//       ESC_STOP_M), claimed through ShipControl like a move job. Emergency stop (act_stop) pauses the ship until escort_on.
//       A docked ship refuels first, then undocks (job_ensure_ready) before it flies.
//       E3: a target in another system/sector is followed with warp_real_to (fuel checked, escort_follow kill switch). Follow warps of
//       several escorts run at the same time, started ESC_WARP_STAGGER_S apart. A docked escort's refuel is re-sent when its job fails or fuel stops rising.
// WHY: escort is a move job with a moving point; ShipControl does the flight and the bubble reflex, this file only picks the point and the timing.
// DEPENDS ON: mb_fleetlogic.hpp (EscGroup, fl_esc_parse, fl_esc_slot, fl_esc_decide, fl_ready_next, fl_stall_next, fl_refuel_stalled, fl_stagger_next), mb_dockjob.hpp (auto_rule, item_c),
//             mb_testcmd.hpp (act_dock, forward-declared), mb_shipctl.hpp (g_esc_ids, sc_claim_ship, sc_bubble_status),
//             mb_steer.hpp (move_start, mv_active, mv_cancel), mb_mining.hpp (g_mine, ship_docked, dock_abs_m, dock_add_m, DOCK_CHUNK_M),
//             mb_mscore.hpp (ms_flight_read, ms_zero_ship, ms_piloted_ship), mb_cmdstate.hpp (g_jobs, g_job_res), mb_logic.hpp (abs_dist_m),
//             mb_registry.hpp (reg_st), mb_registry_logic.hpp (mining_world_ready), mb_warp.hpp (warp_follow_fuel),
//             mb_warpreal.hpp (warp_real_to, warp_real_running, warp_cancel), mb_belt.hpp (sectors_read, sector_of), mb_ue.hpp (inv_total).
// USED BY: mb_testcmd.hpp (escort_tick from cmd_tick, esc_pause from act_stop, escort_cmd from run_cmd), dllmain.cpp.
// GAME FACTS: none. Ship and target ids are save object ids; positions come from MSCore flight reads.
#pragma once

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "mb_attacked.hpp"
#include "mb_defend.hpp"
#include "mb_fight.hpp"

namespace
{
    constexpr int ESC_ST_ROWS = 8;   // station rows read per call
    std::wstring act_dock(int sid, const std::string& cmd, int seq);   // mb_testcmd.hpp
    std::wstring act_park(int sid, int seq);                           // mb_testcmd.hpp

    // one escort ship's state
    struct EscSt : FightBase
    {
        double since = 0;            // seconds since the job started (or since the last move restart)
        PtTarget cur;                // the point the job flies to
        int tsid = 0;                // target ship id of the last step
        std::wstring note;           // last state text (logged on change only)
        int fails = 0;               // refused move starts in a row
        bool warp = false;           // a follow warp (warp_real_to) is running
        double wt = 0;               // seconds the follow warp runs
        ULONGLONG detour_t0 = 0;     // GetTickCount64 when the bubble-detour early return began (0 = not in detour)
        double wcool = 0;          // seconds until the next follow warp may start
        double sec_acc = 1e9;        // seconds since the sector check
        bool sec_conf = false;       // target in another sector (cached)
        int tgt_sec = 0, own_sec = 0; // sector ids of target / escort (cached with sec_conf)
        bool dg_skip = false;        // holding because the target sector is dangerous (log on change)
        bool defend = false;         // target is docked: this ship defends the dock
        const wchar_t* pg_why = nullptr;   // PROBE goal_own: last logged reason
        EscRung rung = RUNG_CALM;    // threat ladder rung (mb_attacked.hpp)
        bool ret_started = false;    // the retreat dock was started (reset when the rung leaves RETREAT)
        bool ret_wait = false; double ret_t = 0.0;   // retreat dock: last send was 'waiting' (re-send when the job is gone), seconds since the last send
        std::wstring ret_last;                       // retreat dock: last dock_refuel result (retry logged only on change)
        std::vector<double> spd_h;   // evade: speed samples (m/s, 1 s apart, last 6)
        double spd_acc = 0.0;        // evade: seconds since the last speed sample
        bool ppos = false; int64_t pch[3] = {0, 0, 0}; double ploc[3] = {0, 0, 0};   // evade: position at the last speed sample
        int ev_stuck = 0; bool ev_dock = false;   // evade: stuck rounds; dock_refuel issued once after 2 stuck rounds
        double rung_t = 0.0;         // s in the current rung
        bool zone_out = false;       // escort is beyond esc_defend_zone_m of the escorted ship (hysteresis 0.9)
        bool cap_fire = false;       // captain under fire: latched while captain attackers exist, cleared when the captain is quiet
        std::wstring pc_sig;         // last captain pick signature (PROBE fight pick)
        std::map<int, std::pair<double, int>> tgt_c;   // captain under fire: enemy id -> (time s, its TargetID, -1 none)
        bool recalled = false;       // hard recall: escort beyond esc_recall_mult x zone of the escorted ship, stays until back within 1.0 x zone
        ULONGLONG pz_t = 0;          // last PROBE fight zone
        double thr_calm = 0.0;       // s since an enemy was last within ESC_THREAT_M of this escort or its captain
        double last_sp = -1.0;       // last good shield % (-1 none)
        int pg_ffv = -1, pg_ff = 0;   // PROBE esc_goal: last ffv / ff_cms logged
        ULONGLONG pev_t = 0; int pld_why = 0;   // PROBE evade: last log tick; ladder: last dwell-hold flag
        EscPose prev_capt{}; bool have_prev = false; ULONGLONG prev_t_ms = 0;   // captain pose of the previous tick (change detect)
        double capt_vel[3] = {0, 0, 0};   // smoothed captain velocity m/s (follow lead)
        int ff = 0; bool ffv = false;   // feed-forward last sent to the running job (cm/s, valid)
        ULONGLONG react_t = 0; EscChange react_trig = ECH_NONE;   // tick of the first unanswered captain change (0 = none)
        std::vector<EscVelSample> vh; double vt_s = 0; bool vmoving = false, shave = false; double sfw[3] = {0, 0, 0};   // captain velocity history, slot-frame state
        bool in_zone = false;   // dead zone around the slot
        int st_reach = -1; double st_reach_d = 0.0; int st_reach_hull = 0; ULONGLONG st_reach_t = 0;   // station in weapon reach (id, d_self, hull, GetTickCount64 of the last registration); read by atk_split_tick (station split / finish)
    };

    std::map<int, EscSt> g_esc;                                 // escort ships with state
    // WHAT: escort ship is fighting (rung FIGHT or a live fight target). WHY: the bubble ladder must not hold or brake a fighter for friendly ships (one escort never fought).
    void atk_held_targets(std::vector<int>& out);   // mb_attackrun.hpp: targets of attackers / defenders in the FIGHT state
    bool atk_is_keeper(int st, int sid);   // mb_attackrun.hpp: sid is a keeper of station st (g_atk_stkeep)
    std::string hl_convoy_text();   // mb_haulrun.hpp: FleetEscort lines of haul convoys
    bool esc_fighting(int sid) { const auto it = g_esc.find(sid); return it != g_esc.end() && (it->second.rung == RUNG_FIGHT || it->second.df_t >= 0); }
    std::map<int, std::pair<int, double>> g_role_fault;   // sid -> (fault count, retry-not-before in s)
    std::set<int> g_esc_paused;                                 // ships stopped by an emergency stop (until escort_on)
    double g_esc_file_acc = 1e9;                                // seconds since the last FleetEscort.txt read
    bool g_esc_world_wait = false;                              // true while the escort waits for the world (logged once)
    int g_esc_captain = 0;                                      // ship id the player pilots (0 = none)
    double g_esc_wstag = 0.0;                                   // seconds until the next follow-warp start is allowed (stagger)
    std::string g_esc_text;                                     // last FleetEscort.txt text
    std::map<int, std::pair<EscGroup, int>> g_esc_want;         // ship id -> (its group, index in the group)

    // WHAT: true while the mining loop drives this ship (run, sweep or a non-idle state). Escort does not move a mining ship.
    bool esc_mining_busy(int sid)
    {
        const auto it = g_mine.find(sid);
        return it != g_mine.end() && (it->second.run || it->second.sweep || (it->second.st != MS_HALT && it->second.st != MS_OFF));
    }

    // WHAT: enabled fuels still below their amount (unreadable item = short). txt = "hydrogen 46/300" of the short ones.
    // WHY: an escort refuel holds the ship at the dock until this is false (mining hold rule: have < amount), not until the low threshold.
    bool esc_fuel_short(int sid, UObject* ship, std::wstring& txt, int* mask = nullptr)
    {
        const Config c = eff_cfg(sid);
        bool any = false;
        txt.clear();
        for (int i = 0; i < N_FUEL; ++i)
        {
            if (!c.fuel[i].on) continue;
            std::wstring w;
            UObject* it = item_c(FUEL_ITEM[i], w);
            const int64_t have = alive(it) ? inv_total(ship, it) : -1;
            if (!fl_fuel_needed(have, c.fuel[i].amount, c.fuel[i].on)) continue;
            if (any) txt += STR(", ");
            txt += widen(FUEL_KEY[i]) + STR(" ") + i64w(have) + STR("/") + std::to_wstring(c.fuel[i].amount);
            any = true;
            if (mask) *mask |= FUEL_BIT[i];
        }
        return any;
    }

    // WHAT: sum of the ship's enabled fuel items in cargo (unreadable item counts 0). WHY: refuel progress = this number changes.
    int64_t esc_fuel_sum(int sid, UObject* ship)
    {
        const Config c = eff_cfg(sid);
        int64_t t = 0;
        for (int i = 0; i < N_FUEL; ++i)
        {
            if (!c.fuel[i].on) continue;
            std::wstring w;
            UObject* it = item_c(FUEL_ITEM[i], w);
            if (alive(it)) { const int64_t v = inv_total(ship, it); if (v > 0) t += v; }
        }
        return t;
    }

    // WHAT: true when the ship is docked at one of its refuel docks (a retreat settles there: no dock_refuel re-send, the repair path runs). Docked elsewhere = false: the retreat sends dock_refuel (undock, then the refuel dock).
    // WHY: the retry gate read "docked" as settled, so a ship docked at a non-refuel dock was never re-sent (2026-11-27 attackers 189494/198495).
    bool esc_docked_at_refuel(int sid, UObject* ship)
    {
        if (!ship_docked(ship)) return false;
        std::wstring w;
        const Config c = eff_cfg(sid);
        const std::vector<int> rc = refuel_candidates(c, w);
        const int at = net_docked_at(sid, ship);
        return at > 0 && std::find(rc.begin(), rc.end(), at) != rc.end();
    }

    // WHAT: repair-on-refuel for ships NOT in the mining loop (escort/attacker/defender). Docked at a refuel dock, flag on, MSCore exports present: send MSCore creative repair, verify later (retry <= 2 more, then give up). true = still repairing (caller must keep the ship docked).
    // WHY: the generic dock job ends at "docked", the mining st_hold repair never runs for these roles. Same texts/rules as mb_mining.hpp st_hold.
    struct RepSt { bool pend = false, fin = false, logged = false; int tries = 0, h0 = 0; ULONGLONG t = 0; };
    std::map<int, RepSt> g_rep;
    bool dock_repair_step(int sid, UObject* ship, std::wstring& txt)
    {
        if (!ship_docked(ship) || esc_mining_busy(sid)) { g_rep.erase(sid); return false; }
        for (const DockJob& j : g_jobs) if (j.sid == sid) return false;
        const Config c = eff_cfg(sid);
        if (!g_rep[sid].logged && (g_rep[sid].logged = true)) mlog(sid, STR("[FLEET] repair decision ship=") + std::to_wstring(sid) + STR(" flag=") + std::to_wstring(c.fleet_repair_on_refuel ? 1 : 0) + STR(" refuel=1 exports=") + std::to_wstring(ms_repair_ok() ? 1 : 0) + STR(" need=") + std::to_wstring(ms_ship_repair_need(sid)));
        if (!fl_repair_wanted(c.fleet_repair_on_refuel, true, ms_repair_ok()))
        {
            if (c.fleet_repair_on_refuel && !g_repair_off_logged) { g_repair_off_logged = true; mlog(sid, STR("[FLEET] repair on refuel off: MSCore too old (no ship_repair)")); }
            return false;
        }
        RepSt& r = g_rep[sid];
        if (r.fin) return false;
        const int at = net_docked_at(sid, ship);
        std::wstring w;
        const std::vector<int> rc = refuel_candidates(c, w);
        if (at <= 0 || std::find(rc.begin(), rc.end(), at) == rc.end()) return false;   // only a refuel dock repairs
        const ULONGLONG now = GetTickCount64();
        const double since = r.pend ? static_cast<double>(now - r.t) / 1000.0 : 1e9;
        if (r.pend && since < 1.0) { txt = STR("refuelling: repairing hull at dock"); return true; }
        const int need = ms_ship_repair_need(sid);
        if (!r.pend)
        {
            if (need < 0) { r.fin = true; mlog(sid, STR("[FLEET] repair need unreadable ship=") + std::to_wstring(sid)); return false; }
            if (need == 0) { r.fin = true; return false; }
            int32_t h0 = 0; bool hgot = false;
            if (!int_prop_seh(ship, STR("Health"), h0, hgot)) { h0 = 0; mlog(sid, STR("[FLEET] repair health read fault ship=") + std::to_wstring(sid)); }
            r.h0 = h0;
            std::wstring rerr;
            if (!ms_ship_repair(sid, need, true, rerr)) mlog(sid, STR("[FLEET] repair send failed ship=") + std::to_wstring(sid) + STR(": ") + rerr);
            r.t = now; r.tries = 1; r.pend = true;
            txt = STR("refuelling: repairing hull at dock");
            return true;
        }
        int32_t hnow = 0; get_int_prop(ship, STR("Health"), hnow);
        const int act = fl_repair_next(need < 0 ? 1 : need, r.tries, since);
        if (act == 2) { r.pend = false; r.fin = true; mlog(sid, STR("[FLEET] repair on refuel ship=") + std::to_wstring(sid) + STR(" hull ") + std::to_wstring(r.h0) + STR("->") + std::to_wstring(hnow)); return false; }
        if (act == 3) { r.pend = false; r.fin = true; mlog(sid, STR("[FLEET] repair incomplete ship=") + std::to_wstring(sid) + STR(" need=") + std::to_wstring(need)); return false; }
        if (act == 1) { std::wstring rerr; ms_ship_repair(sid, need > 0 ? need : 1, true, rerr); r.t = now; ++r.tries; }
        txt = STR("refuelling: repairing hull at dock");
        return true;
    }
    // WHAT: repair-on-refuel sweep for EVERY role (1 s pass): docked, not piloted ships at a refuel dock get dock_repair_step.
    // WHY: dock_repair_step only ran inside the escort/attack job paths; a plain docked miner or idle ship never got repaired.
    double g_rep_sweep_t = 0.0;
    void repair_all_tick(double dt)
    {
        g_rep_sweep_t += dt;
        if (g_rep_sweep_t < 1.0) return;
        g_rep_sweep_t = 0.0;
        std::vector<UObject*> ships;
        if (!find_all_seh(STR("DMSPlayerShipObject"), ships)) return;
        for (UObject* s : ships) { if (!alive(s)) continue; const int sid = obj_id(s); if (sid <= 0 || is_piloted(sid)) continue; std::wstring t; dock_repair_step(sid, s, t); }
    }
    // WHAT: role-agnostic "ship has a job" hook. Docked ship: refuel first when auto_rule says dock_refuel (existing thresholds), then undock, then READY.
    //       txt = status text for the UI (note prefixes refuelling / undocking / blocked are read by esc_write_state). Piloted ship: never touched.
    // WHY: one place for every role; no per-role copies. Uses act_dock (Refuel / Undock button path) and auto_rule only.
    struct RdySt { int kind = 0; double retry = 0.0; std::wstring err; int64_t fuel0 = -1; double stall = 0.0; double hold = 0.0; bool gaveup = false; };
    std::map<int, RdySt> g_rdy;
    int job_ensure_ready(int sid, UObject* ship, double dt, std::wstring& txt)
    {
        txt.clear();
        if (is_piloted(sid)) { txt = STR("docked: you are piloting it"); return RDY_WAIT; }
        RdySt& r = g_rdy[sid];
        if (r.retry > 0.0) r.retry -= dt;
        const bool docked = ship_docked(ship);
        if (!docked) r.gaveup = false;
        bool busy = esc_mining_busy(sid);
        for (const DockJob& j : g_jobs) if (j.sid == sid) busy = true;
        std::wstring why;
        bool low = false;
        int64_t fs = -1;
        if (docked || r.kind == 1) { low = auto_rule(sid, ship, why) == "dock_refuel"; fs = esc_fuel_sum(sid, ship); }   // ponytail: fuel read only while docked or after we sent a refuel
        if (r.kind == 1) low = esc_fuel_short(sid, ship, why);   // refuel sent: stay until every enabled fuel is at its amount (mining hold rule)
        if (r.gaveup) low = false;   // refuel given up (stall or dock limit): leave the dock, no new refuel
        if (!busy)
        {
            if (r.kind == 2) { r.kind = 0; if (docked) { r.retry = static_cast<double>(g_cfg.dock_retry_seconds); r.err = STR("undock ended, ship still docked"); } }
            if (r.kind == 1 && docked && !low) { r.kind = 0; r.stall = 0.0; r.err.clear(); }   // refuelled to target
            else if (r.kind == 1 && docked)   // refuel job ended, ship still docked and short: the order list fuels it, or it failed / stalled / hit the dock limit
            {
                const auto jr = g_job_res.find(sid);
                const std::wstring res = jr == g_job_res.end() ? std::wstring() : jr->second;
                const Config ec = eff_cfg(sid);
                r.stall = fl_stall_next(r.stall, fs != r.fuel0, dt);
                r.hold += dt;
                std::wstring fail, giveup;
                if (!res.empty() && !ok_res(res)) fail = STR("refuel job ended: ") + (res.rfind(STR("error: "), 0) == 0 ? res.substr(7) : res);
                else if (fl_refuel_done(low, r.stall, ec.wait_seconds, g_cfg.refuel_stall_seconds)) giveup = STR("refuel stalled, fuel not rising (") + why + STR(")");
                else if (ec.dock_hold_limit > 0 && r.hold >= ec.dock_hold_limit) giveup = STR("dock time limit ") + std::to_wstring(ec.dock_hold_limit) + STR(" s reached, not full (") + why + STR(")");
                if (!fail.empty())
                {
                    r.kind = 0; r.retry = static_cast<double>(g_cfg.dock_retry_seconds); r.stall = 0.0; r.err = fail;
                    log_line(STR("READY ship=") + std::to_wstring(sid) + STR(" ") + fail);
                    mlog_once(sid, STR("Ready check: ") + fail);
                }
                else if (!giveup.empty())   // release: undock next, no new refuel (r.gaveup), never held forever
                {
                    r.kind = 0; r.gaveup = true; r.retry = 0.0; r.stall = 0.0; r.err.clear();
                    log_line(STR("READY ship=") + std::to_wstring(sid) + STR(" ") + giveup + STR(", undocking"));
                    mlog_once(sid, STR("Ready check: ") + giveup + STR(", undocking"));
                }
            }
            r.fuel0 = fs;
        }
        if (docked && !busy && dock_repair_step(sid, ship, txt)) return RDY_WAIT;   // repair first: never undock a ship the cheat is still repairing
        const int a = fl_ready_next(docked, busy, low, r.kind, r.retry <= 0.0);
        if (a == RDY_READY) { r.kind = 0; r.err.clear(); return a; }
        if (a == RDY_REFUELLING) { txt = STR("refuelling before escort") + (why.empty() ? std::wstring() : STR(": ") + why); return a; }
        if (a == RDY_UNDOCKING) { txt = STR("undocking"); return a; }
        if (a == RDY_REFUEL_START || a == RDY_UNDOCK_START)
        {
            const bool rf = a == RDY_REFUEL_START;
            r.err.clear(); r.stall = 0.0; r.hold = 0.0; r.fuel0 = fs; if (rf) g_job_res.erase(sid);
            const std::wstring res = act_dock(sid, rf ? "dock_refuel" : "undock", -1);
            log_line(STR("READY ship=") + std::to_wstring(sid) + (rf ? STR(" refuel: ") : STR(" undock: ")) + res);
            mlog_once(sid, STR("Ready check: ") + std::wstring(rf ? STR("refuel: ") : STR("undock: ")) + res);
            if (!rf && res != STR("waiting") && ok_res(res)) { r.kind = 0; return RDY_READY; }   // "ok already free"
            if (res == STR("waiting") || (rf && ok_res(res))) { r.kind = rf ? 1 : 2; txt = rf ? STR("refuelling before escort") + (why.empty() ? std::wstring() : STR(": ") + why) : STR("undocking"); return rf ? RDY_REFUELLING : RDY_UNDOCKING; }
            r.retry = static_cast<double>(g_cfg.dock_retry_seconds);
            r.err = res;
            if (rf && res == STR("waiting dock")) { txt = STR("refuelling before escort: refuel dock busy"); return RDY_WAIT; }
            txt = STR("blocked: ") + (res.rfind(STR("error: "), 0) == 0 ? res.substr(7) : res);
            return RDY_WAIT;
        }
        // RDY_WAIT: a retry is pending (show why) or another job holds the docked ship
        txt = r.err.empty() ? (docked ? STR("docked: other job running") : STR("refuelling before escort: waiting to retry")) : STR("blocked: ") + r.err;
        return a;
    }

    // WHAT: idle role ship docked at a NON-parking dock: undock, then park (free parking dock) or float. Stays while a job/repair/refuel runs. true = handling the dock (caller returns).
    // WHY: one shared rule for every role; undock = act_dock "undock" (same path as job_ensure_ready), park = act_park (only parking docks, so no re-dock loop at the same dock).
    std::map<int, double> g_leave_t;   // seconds since the last undock attempt, -1 = never
    std::set<int> g_leave_park;        // undocked by us, park trip still to send
    bool dock_leave_tick(int sid, UObject* ship, double dt, bool idle, const wchar_t* role, const wchar_t* why)
    {
        if (!alive(ship) || is_piloted(sid)) { g_leave_t.erase(sid); g_leave_park.erase(sid); return false; }
        if (!idle) { g_leave_park.erase(sid); g_leave_t.erase(sid); return false; }
        const std::wstring ids = std::to_wstring(sid);
        bool busy = esc_mining_busy(sid);
        for (const DockJob& j : g_jobs) if (j.sid == sid) busy = true;
        const auto rit = g_rdy.find(sid);
        if (rit != g_rdy.end() && rit->second.kind != 0) busy = true;
        auto tit = g_leave_t.find(sid);
        if (tit != g_leave_t.end() && tit->second >= 0.0) tit->second += dt;
        if (!ship_docked(ship))
        {
            if (!g_leave_park.count(sid) || busy) return false;
            g_leave_park.erase(sid);
            const std::wstring r = act_park(sid, -1);
            log_line(STR("DOCKLEAVE ship=") + ids + STR(" role=") + role + STR(" park -> ") + r);
            return true;
        }
        std::wstring rtxt;
        const bool repairing = !busy && dock_repair_step(sid, ship, rtxt);
        const int at = net_docked_at(sid, ship);
        const std::vector<int> park = eff_cfg(sid).park_docks;
        if (!fl_must_leave_dock(idle, busy, repairing, at, park)) return false;
        double& t = g_leave_t.emplace(sid, -1.0).first->second;
        if (!fl_leave_due(t, static_cast<double>(g_cfg.dock_retry_seconds))) return true;
        t = 0.0;
        const std::wstring res = act_dock(sid, "undock", -1);
        const bool okr = ok_res(res) || res == STR("waiting");
        if (okr && !park.empty()) g_leave_park.insert(sid);
        log_line(STR("DOCKLEAVE ship=") + ids + STR(" role=") + role + STR(" dock=") + std::to_wstring(at) + STR(" why=") + why + STR(" undock: ") + res + (okr ? (park.empty() ? STR(" -> float") : STR(" -> park")) : STR(" -> retry")));
        return true;
    }

    // WHAT: sets the state text of one escort ship and logs it when it changes.
    void esc_note(int sid, EscSt& s, const std::wstring& n)
    {
        if (n == s.note) return;
        s.note = n;
        log_line(STR("ESCORT ship=") + std::to_wstring(sid) + STR(" ") + n);
        mlog_once(sid, widen(fl_log_norm(u8(n))));
    }

    // WHAT: true while any escort holds a dodge strafe: cmd_tick then calls ms_strafe_tick every engine frame.
    bool esc_any_strafing()
    {
        for (const auto& kv : g_esc) if (kv.second.strafing) return true;
        return false;
    }

    // WHAT: escort wrapper of ft_strafe_update: blocked while a dev test holds the ship or an emergency stop paused it.
    void esc_strafe_update(int sid, EscSt& s, double dt) { ft_strafe_update(sid, s, dt, g_esc_test_hold.count(sid) || g_esc_paused.count(sid)); }

    // WHAT: removes a ship from the escort AI: cancels its job, releases the claim (unless mining uses the ship), logs why.
    void esc_drop(int sid, const std::wstring& why)
    {
        g_rdy.erase(sid);
        const auto it = g_esc.find(sid);
        if (it == g_esc.end()) return;
        const bool job = it->second.job || it->second.facing;
        const bool wp = it->second.warp;
        if (it->second.firing) ms_ship_fire(sid, false);
        esc_strafe_off(sid, it->second);
        g_esc.erase(it);
        g_esc_ids.erase(sid);
        if (job && mv_active(sid)) mv_cancel(sid);
        if (wp) warp_cancel(sid);
        { if (!is_piloted(sid)) ms_zero_ship(sid); sc_release_ship(sid); }
        log_line(STR("ESCORT ship=") + std::to_wstring(sid) + STR(" dropped: ") + why);
        mlog_once(sid, STR("Left escort: ") + why);
    }

    // WHAT: emergency stop of one escort ship (act_stop): drop it and keep it paused until escort_on.
    void esc_pause(int sid)
    {
        if (g_esc.count(sid) || g_esc_want.count(sid)) { g_rdy.erase(sid); g_esc_paused.insert(sid); log_line(STR("ESCORT ship=") + std::to_wstring(sid) + STR(" paused (stop): press Start to resume")); esc_drop(sid, STR("emergency stop")); }
    }

    void atk_restart(int sid);   // mb_attackrun.hpp

    // WHAT: escort_on command: un-pauses the ship. The engine re-reads FleetEscort.txt; the next tick moves the ship again. Attackers restart their mission.
    std::wstring escort_cmd(int sid, bool on)
    {
        (void)on;
        g_esc_paused.erase(sid); g_role_fault.erase(sid);   // Start clears the fault count of every role (escort, attack, defend all come through here)
        atk_restart(sid);
        log_line(STR("ESCORT ship=") + std::to_wstring(sid) + STR(" escort_on (un-paused)"));
        return STR("ok");
    }

    // WHAT: reads FleetEscort.txt every ESC_FILE_S. Changed text: re-parses the groups, rebuilds g_esc_want, drops ships no longer listed.
    void esc_sync_file(double dt)
    {
        g_esc_file_acc += dt;
        if (g_esc_file_acc < ESC_FILE_S) return;
        g_esc_file_acc = 0.0;
        std::string text;
        try
        {
            std::ifstream f(get_dll_dir() / "FleetEscort.txt", std::ios::binary);
            if (f) text.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
        }
        catch (...) {}
        {   // a one-read empty file (writer swap gap) keeps the last text; Lua writer = tmp + rename, 1 s read period
            static std::string last_file; static int miss = 0;
            if (text.empty() && !last_file.empty()) { if (fl_keep_after_miss(++miss)) text = last_file; }
            else { miss = 0; last_file = text; }
        }
        {   // haul convoys (mb_haulrun.hpp) appended; fl_esc_parse skips an id already seen, so a user FleetEscort.txt line wins
            const std::string cv = hl_convoy_text();
            if (!cv.empty()) text += ((text.empty() || text.back() == '\n') ? "" : "\n") + cv;
        }
        if (text == g_esc_text) return;
        g_esc_text = text;
        const std::vector<EscGroup> groups = fl_esc_parse(text);
        g_esc_want.clear();
        for (const EscGroup& g : groups)
            for (size_t i = 0; i < g.ids.size(); ++i) g_esc_want[g.ids[i]] = std::make_pair(g, static_cast<int>(i));
        g_esc_flee.clear();
        g_esc_lite.clear();
        // keyed by the escorted ship (group target): the flee gate protects the target, not the escorts
        for (const EscGroup& g : groups) if (!g.ids.empty() && fl_esc_is_int(g.target)) g_esc_flee.emplace(std::atoi(g.target.c_str()), g.flee);
        for (const EscGroup& g : groups) if (!g.ids.empty() && fl_esc_is_int(g.target)) { const int ts = std::atoi(g.target.c_str()); g_esc_lite[ts] = ss_int(g_ss, ts, "", "", "combat.esc.lite", g.lite, 0, 1000); }
        log_line(STR("ESCORT file: groups=") + std::to_wstring(groups.size()) + STR(" ships=") + std::to_wstring(g_esc_want.size()));
        std::vector<int> gone;
        for (const auto& kv : g_esc) if (!g_esc_want.count(kv.first)) gone.push_back(kv.first);
        for (int sid : gone) { esc_drop(sid, STR("removed from group")); g_esc_paused.erase(sid); }
    }

    // WHAT: reads the piloted ship (the captain) every ESC_CAPT_S.
    void esc_captain(double dt)
    {
        (void)dt;
        if (g_piloted_sid > 0) g_esc_captain = g_piloted_sid; // WHY: keep the last good captain; a 0 read (unknown) must not wipe it
        static int last = -1;
        if (g_piloted_sid != last)
        {
            last = g_piloted_sid;
            log_line(STR("ESCORT captain=") + std::to_wstring(g_piloted_sid));
            try { write_atomic(get_dll_dir() / "PilotedShip.txt", std::to_string(g_piloted_sid) + "\n"); } catch (...) {}   // FleetUI: Start refuses the piloted ship
        }
    }

    bool grp_attacked(const EscGroup& g);   // defined below (att_tick block)
    double grp_calm_s(const EscGroup& g, int sid);   // defined below
    bool att_ship(int sid);                 // defined below
    double grp_hit_s(const EscGroup& g, int sid);   // defined below

    struct EscStepCtx { int sid; EscSt* s; const EscGroup* g; int idx; int n; double dt; };

    // WHAT: one escort step of one ship: aliveness, target, skips (docked, dock job, mining, other move job), claim,
    //       bubble detour, keep point (fl_esc_slot), decide (fl_esc_decide), start or retarget the move job.
    void esc_step_fn(void* p)
    {
        auto* c = static_cast<EscStepCtx*>(p);
        const int sid = c->sid;
        if (g_esc_test_hold.count(sid)) return;   // dev strafe_test holds this ship: escort logic must not drive it
        EscSt& s = *c->s;
        const EscGroup& g = *c->g;
        const double dt = c->dt;
        const int ret_hull = eff_cfg(sid).esc_retreat_hull_pct; const bool esc_fight_on = eff_cfg(sid).escort_fight != 0;

        // 1 aliveness
        MsFlight fe;
        UObject* ship = find_by_id(STR("DMSPlayerShipObject"), sid);
        if (!alive(ship) || ms_flight_read(sid, FL_POSE, fe) != 1 || !(fe.flags & FF_ALIVE)) { esc_note(sid, s, STR("ship not found")); return; }
        // 2 target
        const int tsid = g.target == "captain" ? g_esc_captain : std::atoi(g.target.c_str());
        s.tsid = tsid;
        if (tsid <= 0) { esc_note(sid, s, STR("no target (captain not piloting)")); dock_leave_tick(sid, ship, dt, true, L"escort", L"idle"); return; }
        if (tsid == sid || sid == g_esc_captain) { esc_note(sid, s, STR("is the target/captain")); return; }
        // 3 skips
        { std::wstring rt; const int rd = job_ensure_ready(sid, ship, dt, rt);
          if (rd != RDY_READY) { esc_note(sid, s, rt); return; }
          if (s.note.rfind(L"refuelling", 0) == 0 || s.note.rfind(L"undocking", 0) == 0 || s.note.rfind(L"blocked", 0) == 0) esc_note(sid, s, STR("ready")); }   // clears the stale text once the ship is free
        for (const DockJob& j : g_jobs) if (j.sid == sid) { esc_note(sid, s, STR("dock job")); return; }
        if (esc_mining_busy(sid)) { esc_note(sid, s, STR("mining run")); return; }
        if (mv_active(sid) && !s.job && !s.facing && !s.fm_face)
        {
            auto bj = g_mvs.find(sid);
            if (bj != g_mvs.end() && bj->second.bub)
            {
                // ShipControl bubble waypoint job: no escort flag owns it, so time-box it here (same limit as step 5)
                const ULONGLONG nowb = GetTickCount64();
                if (s.detour_t0 == 0) s.detour_t0 = nowb;
                const bool fnow = s.rung == RUNG_FIGHT || s.df_t >= 0;
                if (fl_detour_hold(fnow, static_cast<double>(nowb - s.detour_t0) / 1000.0, spd_get(sid).v / g_raw_per_m)) { esc_note(sid, s, STR("bubble detour")); s.since += dt; return; }
                mv_cancel(sid); ms_zero_ship(sid);
                s.detour_t0 = 0; s.job = false;
                log_line(STR("ESCORT ship=") + std::to_wstring(sid) + (fnow ? STR(" bubble job dropped: fighting") : STR(" bubble job timeout/stalled, cancelled")));
            }
            else
            {
                if (ft_rl(s, STR("esc_skip"), 2000)) log_line(STR("PROBE esc_skip other_move_job ship=") + std::to_wstring(sid) + STR(" facing=") + std::to_wstring(s.facing ? 1 : 0) + STR(" job=") + std::to_wstring(s.job ? 1 : 0) + STR(" fm_face=") + std::to_wstring(s.fm_face ? 1 : 0));
                esc_note(sid, s, STR("other move job")); return;
            }
        }
        if (s.job && !mv_active(sid)) s.job = false;
        // 3b follow warp (E3): decrement the cooldown, wait while the warp runs, note its end
        if (s.wcool > 0.0) s.wcool -= dt;
        if (s.warp)
        {
            if (warp_real_running(sid)) { s.wt += dt; esc_note(sid, s, STR("following: warping to the target")); return; }
            s.warp = false;
            s.wcool = static_cast<double>(g_cfg.escort_warp_gap_s);
            esc_note(sid, s, STR("follow warp ended after ") + std::to_wstring(static_cast<int>(s.wt)) + STR(" s"));
        }
        // 4 claim
        if (!g_esc_ids.count(sid))
        {
            std::wstring w;
            if (!sc_policy_ok()) { esc_note(sid, s, SC_NEED_TEXT); return; }
            if (!sc_claim_ship(sid, &w)) { esc_note(sid, s, w); return; }
            g_esc_ids.insert(sid);
            mine_fire(sid, false);   // escort never mines: laser + tractor off once on claim
            log_line(STR("PROBE laser_off ship=") + std::to_wstring(sid) + STR(" caller=esc_claim"));
        }
        // 5 bubble detour in progress
        ScBubbleStatus b = {};
        if (sc_bubble_status(sid, b) && b.have && (b.braking || b.pending || b.wp || b.resume))
        {
            const ULONGLONG nowd = GetTickCount64();
            if (s.detour_t0 == 0) s.detour_t0 = nowd;
            const bool fnow = s.rung == RUNG_FIGHT || s.df_t >= 0;
            if (fl_detour_hold(fnow, static_cast<double>(nowd - s.detour_t0) / 1000.0, spd_get(sid).v / g_raw_per_m)) { esc_note(sid, s, STR("bubble detour")); s.since += dt; return; }
            mv_cancel(sid);
            s.detour_t0 = 0; s.job = false;
            log_line(STR("ESCORT ship=") + std::to_wstring(sid) + (fnow ? STR(" detour dropped: fighting") : STR(" detour timeout/stalled, cancelled")));
        }
        else s.detour_t0 = 0;
        // 6 poses
        MsFlight ft;
        const bool ok_t = ms_flight_read(tsid, FL_POSE, ft) == 1 && (ft.flags & FF_OBJ_POSE) != 0;
        if (!ok_t || (fe.flags & FF_OBJ_POSE) == 0 || fe.sys <= 0 || ft.sys <= 0)
        { esc_note(sid, s, STR("target unreadable")); return; }
        // 6b target in its own warp: wait until it has landed
        { MsFlight tst; if (ms_flight_read(tsid, FL_STATE, tst) == 1 && (tst.flags & FF_TRAVELLING) != 0) { esc_note(sid, s, STR("following: target is warping, waiting")); return; } }
        // 6c target docked (defend dock): hold at the dock area; resume the normal follow when it undocks
        bool defend = false;
        if (g_cfg.escort_defend != 0)
        {
            UObject* tship = find_by_id(STR("DMSPlayerShipObject"), tsid);
            const int tdock = alive(tship) ? net_docked_at(tsid, tship) : 0;
            defend = tdock > 0;
            if (defend != s.defend)
            {
                s.defend = defend;
                log_line(STR("ESCORT ship=") + std::to_wstring(sid) + (defend ? std::wstring(STR(" defend dock=")) + std::to_wstring(tdock) + STR(" target=") + std::to_wstring(tsid)
                                                                              : std::wstring(STR(" target undocked, following again target=")) + std::to_wstring(tsid)));
                mlog_once(sid, defend ? std::wstring(STR("Target docked: defending the dock")) : std::wstring(STR("Target undocked: following again")));
            }
        }
        else s.defend = false;
        // 7 distance, other system / other sector (sector check cached 2 s, only when far)
        const bool other_sys = fe.sys != ft.sys;
        const double d = other_sys ? 1e12 : abs_dist_m(fe.ch, fe.loc_raw, ft.ch, ft.loc_raw, g_raw_per_m, DOCK_CHUNK_M);
        s.sec_acc += dt;
        if (!other_sys && d <= ESC_MAX_M) { s.sec_conf = false; s.sec_acc = 1e9; s.tgt_sec = s.own_sec = 0; }
        else if (s.sec_acc >= 2.0)
        {
            s.sec_acc = 0.0;
            const std::vector<SecInfo> secs = sectors_read();
            const SecInfo* ss = sector_of(secs, fe.sys, fe.ch);
            const SecInfo* ds = sector_of(secs, ft.sys, ft.ch);
            s.own_sec = ss ? ss->id : 0;
            s.tgt_sec = ds ? ds->id : 0;
            s.sec_conf = !other_sys && sectors_conflict(s.own_sec, s.tgt_sec);
        }
        if (other_sys) s.sec_conf = false;
        const bool far_real = fl_far_real(other_sys, s.sec_conf, d, eff_cfg(sid).warp_trip_km);
        // 8a captain change (move / rotate) + smoothed captain velocity (windowed)
        const ULONGLONG tnow = GetTickCount64();
        EscChange trig = ECH_NONE;
        {
            EscPose cur{};
            dock_abs_m(ft.ch, ft.loc_raw, cur.p);
            cur.ok = !defend && (ft.flags & FF_ACTOR_FRAME) != 0;
            if (cur.ok) std::copy(ft.fw, ft.fw + 3, cur.fw);
            if (cur.ok) { s.vt_s += dt; double v[3]; esc_vel_update(s.vh, s.vt_s, cur.p, s.capt_vel, v); std::copy(v, v + 3, s.capt_vel); }
            else { s.vh.clear(); s.capt_vel[0] = s.capt_vel[1] = s.capt_vel[2] = 0.0; }
            if (s.have_prev) trig = esc_captain_changed(s.prev_capt, cur);
            if (trig != ECH_NONE && s.react_t == 0) { s.react_t = tnow; s.react_trig = trig; }
            s.prev_capt = cur; s.have_prev = true; s.prev_t_ms = tnow;
        }
        // 8 keep point
        double ae[3], at[3];
        dock_abs_m(fe.ch, fe.loc_raw, ae);
        dock_abs_m(ft.ch, ft.loc_raw, at);
        double radial[3] = {ae[0] - at[0], ae[1] - at[1], ae[2] - at[2]};
        if (far_real) radial[0] = radial[1] = radial[2] = 0.0;   // positions of two systems / sectors give no direction
        const double zero[3] = {0.0, 0.0, 0.0};
        const double* fw = zero;
        const double* rt = zero;
        double fw2[3], R2[3];
        if (!defend && (ft.flags & FF_ACTOR_FRAME))
        {   // slot frame from the captain's velocity: moving = laid out along the movement, only rotating = slots stay
            esc_slot_frame(s.capt_vel, ft.fw, ft.R, s.vmoving, s.shave, s.sfw, fw2, R2);
            fw = fw2; rt = R2;
        }
        double off[3];
        fl_esc_slot(g.form, c->idx, c->n, fw, rt, radial, ss_esc_dist(g_ss, sid, g.dist), off);
        // 9 point
        PtTarget pt;
        pt.sys = ft.sys;
        dock_add_m(ft.ch, ft.loc_raw, off, pt.ch, pt.loc);
        const PtTarget pt0 = pt;   // plain slot point: fallback when a fight/evade goal would equal the escort's own position
        // 9-ladder: threat ladder of this escort (hull of the escort itself, attacked state of the group)
        {
            int hc = -1, hm = -1;
            ms_hull(ship, hc, hm);
            const double hp = (hc >= 0 && hm > 0) ? 100.0 * hc / hm : -1.0;
            int sc = -1, sm = -1;
            ms_shields(ship, sc, sm);
            const double sp = esc_shield_pct(sc, sm, s.last_sp);   // cur < 0 = unknown: previous value
            const bool shm = sp >= 0;                              // max <= 0 or never read = no shields
            {   // threat near this escort or its captain (EVADE needs one; calm 4 s returns to CALM)
                MsEnemy tr[DF_MAX_ROWS];
                const bool nr_thr = ms_enemies_near(sid, ESC_THREAT_M, tr, DF_MAX_ROWS) > 0 || (tsid > 0 && ms_enemies_near(tsid, ESC_THREAT_M, tr, DF_MAX_ROWS) > 0);
                s.thr_calm = nr_thr ? 0.0 : s.thr_calm + dt;
            }
            s.rung_t += dt;
            const bool thr = s.thr_calm < 0.5;
            const bool atk = grp_attacked(g) || att_ship(sid);
            const double cs = grp_calm_s(g, sid);
            const EscRung nr = esc_ladder(hp, atk, cs, s.rung, sp, shm, g_cfg.esc_evade_hull_pct, g_cfg.esc_evade_shield_pct, ret_hull, g_cfg.esc_retreat_hull_noshield_pct,
                                          thr, s.thr_calm, s.rung_t, g_cfg.esc_evade_shield_hull_pct);
            const EscRung want = esc_ladder(hp, atk, cs, s.rung, sp, shm, g_cfg.esc_evade_hull_pct, g_cfg.esc_evade_shield_pct, ret_hull, g_cfg.esc_retreat_hull_noshield_pct,
                                            thr, s.thr_calm, 1e9, g_cfg.esc_evade_shield_hull_pct);
            const int dw = want != nr ? 1 : 0;
            if (dw != s.pld_why) { s.pld_why = dw; if (dw) log_line(STR("ESCORT ladder ship=") + std::to_wstring(sid) + STR(" hold rung ") + std::to_wstring(static_cast<int>(nr)) + STR(" why=dwell")); }
            if (nr != s.rung)
            {
                static const wchar_t* const nm[] = {STR("CALM"), STR("FIGHT"), STR("EVADE"), STR("RETREAT")};
                const wchar_t* why = nr < s.rung ? STR("calm") : (hp >= 0 && hp < g_cfg.esc_evade_hull_pct) ? STR("hull") : nr == RUNG_FIGHT ? STR("attacked") : STR("shield");
                log_line(STR("ESCORT ladder ship=") + std::to_wstring(sid) + STR(" rung=") + nm[nr] + STR(" hull=") + std::to_wstring(static_cast<int>(hp)) + STR(" shield=") + std::to_wstring(sc) + STR("/") + std::to_wstring(sm) + STR(" why=") + why);
                if (nr == RUNG_CALM) { esc_fire_stop(sid, s, STR("calm")); s.ev_stuck = 0; s.ev_dock = false; s.spd_h.clear(); s.ppos = false; s.since = 1e3; }   // calm return: no fight/evade state blocks the follow
                s.rung = nr; s.rung_t = 0.0;
            }
            if (s.rung != RUNG_RETREAT) { s.ret_started = false; s.ret_wait = false; s.ret_t = 0.0; }
        }
        // RETREAT: the retreat block (dock once) runs AFTER the fight block below: the guns keep firing at a living threat in the gate while the ship flies off (rule: movement never suppresses fire)
        // 9a defend (S5): armed escort fights enemies near the followed ship. Any missing MSCore export = no fight (fail closed).
        if (esc_fight_on && !defend && !far_real)
        {
            const double dslot0 = abs_dist_m(fe.ch, fe.loc_raw, pt.ch, pt.loc, g_raw_per_m, DOCK_CHUNK_M);
            MsEnemy fr[DF_MAX_ROWS], sr[DF_MAX_ROWS];
            // an escort detaches only when a group member is attacked; otherwise the threat list stays empty (df returns to INSLOT, fire stops below)
            const bool engage_ok = esc_fight_allowed(esc_fight_on, defend, far_real, grp_attacked(g)) ; // every rung: the rung decides the movement, not the guns (EVADE / RETREAT keep aim + fire; fight movement stays FIGHT-only inside ft_engage)
            const double zone = static_cast<double>(g_cfg.esc_defend_zone_m);
            {   // HARD RECALL (wins over every fight state): too far from the escorted ship -> blacklist the target, everything off, the follow below flies back (warp rules unchanged)
                const double rmult = g.recall > 0.0 ? g.recall : static_cast<double>(g_cfg.esc_recall_mult_x10) / 10.0;   // per-group FleetEscort.txt field, else INI
                const bool was_rc = s.recalled;
                s.recalled = df_recall(d, zone, rmult, s.recalled);
                if (s.recalled)
                {
                    if (!was_rc)
                    {
                        if (s.df_t >= 0) df_black_add_s(s.black, s.df_t, static_cast<double>(GetTickCount64()) / 1000.0, static_cast<double>(g_cfg.esc_zone_blacklist_s));
                        log_line(STR("PROBE fight recall ship=") + std::to_wstring(sid) + STR(" d_followed=") + std::to_wstring(static_cast<int>(d)) + STR(" limit=") + std::to_wstring(static_cast<int>(rmult * zone)));
                    }
                    esc_fight_move_off(sid, s);   // recall: fight MOVEMENT off (the follow flies back); the guns stay on a living threat in reach (target chosen below, blacklist honoured)
                    s.resume_pend = true;
                }
            }
            {   // (a recalled escort still aims + fires, see above)
            const int nf = engage_ok ? ms_enemies_near(tsid, zone + 1000.0, fr, DF_MAX_ROWS) : 0;   // +1000 m: a target that just left the zone stays visible (leash switch)
            const int ns = nf > 0 ? ms_enemies_near(sid, zone + 1000.0 + d, sr, DF_MAX_ROWS) : 0;
            std::vector<DfRow> vf, vs;
            for (int i = 0; i < nf && i < DF_MAX_ROWS; ++i) vf.push_back({fr[i].id, fr[i].d_m, CbV3{fr[i].rel_m[0], fr[i].rel_m[1], fr[i].rel_m[2]}, fr[i].hull, (fr[i].pad & 4) != 0});
            for (int i = 0; i < ns && i < DF_MAX_ROWS; ++i) vs.push_back({sr[i].id, sr[i].d_m, CbV3{sr[i].rel_m[0], sr[i].rel_m[1], sr[i].rel_m[2]}, sr[i].hull, (sr[i].pad & 4) != 0});
            DfIn di{};
            di.enabled = true;
            di.caps = ms_ship_caps(ship);
            di.stance = ss_str(g_ss, sid, "", "", "combat.esc.stance", g.stance) == "break" ? DF_BREAK : DF_STAY;
            di.state = s.df;
            di.cur_target = s.df_t;
            di.cur_oor_s = s.oor_s;
            di.sticky_m = static_cast<double>(g_cfg.esc_target_sticky_m);
            di.self_to_slot_m = dslot0;
            // weapon range unknown (<=0): Stay returns target -1 and Break never moves (keeps slot). Fail closed, intended.
            const DfBallistics bal = ft_bal(sid);
            const double reach_n = df_reach_learned(bal.range_m, static_cast<double>(g_cfg.esc_target_radius_m), static_cast<double>(g_cfg.esc_bullet_radius_m));
            di.reach_m = reach_n;
            di.weapon_range_m = df_range_m(static_cast<double>(g_cfg.escort_fight_range_m), bal.range_m > 0 ? reach_n : ms_weapon_range(sid));
            const double tgt_leash = (di.stance == DF_BREAK) ? std::min(static_cast<double>(g_cfg.escort_fight_leash_m), zone) : zone;   // target choice: Break = fight leash from the CAPTAIN, Stay = zone
            di.engage_m = tgt_leash;   // defend zone around the ESCORTED ship (see mb_defend.hpp)
            di.giveup_m = tgt_leash;
            std::vector<DfThreat> th_all = df_merge(vf, vs);
            if (fe.flags & FF_ACTOR_FRAME) for (DfThreat& t : th_all) t.ang_deg = cb_angle_deg(CbV3{fe.fw[0], fe.fw[1], fe.fw[2]}, t.rel);   // front-first pick
            const double now_s = static_cast<double>(GetTickCount64()) / 1000.0;
            df_black_prune(s.black, now_s);
            {   // captain attackers: an enemy whose own TargetID is the escorted ship (captain). MSCore enemy_motion, cached 0.3 s, <= 8 calls per tick
                if (s.tgt_c.size() > 64) s.tgt_c.clear();
                int calls = 0;
                for (DfThreat& t : th_all)
                {
                    if (t.hull <= 0 || !t.mobile || t.d_followed > zone) continue;
                    auto it = s.tgt_c.find(t.id);
                    const bool stale = it == s.tgt_c.end() || now_s - it->second.first >= 0.3;
                    if (stale && calls < 8)
                    {
                        ++calls;
                        EnemyMotion m; const int tid = ms_enemy_motion(tsid, t.id, m) ? m.target_id : -1;
                        const int prev = it == s.tgt_c.end() ? -2 : it->second.second;
                        if (tid != prev) log_line(STR("PROBE fight tgt ship=") + std::to_wstring(sid) + STR(" enemy=") + std::to_wstring(t.id) + STR(" tgt=") + std::to_wstring(tid) + STR(" captain=") + std::to_wstring(tsid));
                        s.tgt_c[t.id] = {now_s, tid};
                        t.tgt_cap = tid == tsid;
                    }
                    else if (it != s.tgt_c.end()) t.tgt_cap = it->second.second == tsid;
                }
            }
            const bool any_cap = !df_captain_list(th_all, tgt_leash).empty();
            const bool cap_hot = any_cap || att_ship(tsid);   // captain attackers, or the captain is under fire: non-shooters are not candidates
            if (any_cap) s.cap_fire = true;
            else if (!att_ship(tsid)) s.cap_fire = false;
            const bool quiet = !any_cap && s.cap_fire && !att_ship(sid);   // captain attackers gone, captain was under fire, this escort not attacked: fly back, no fight
            const bool was_out = s.zone_out;
            s.zone_out = df_zone_out(s.zone_out, d, zone);
            const bool cur_out = df_zone_cur_out(th_all, s.df_t, zone);
            const bool brk = s.df_t >= 0 && (cur_out || (s.zone_out && !was_out));   // leash break-off this tick
            if (brk)
            {
                df_black_add_s(s.black, s.df_t, now_s, static_cast<double>(g_cfg.esc_zone_blacklist_s));
                double dtf = -1.0;
                for (const DfThreat& t : th_all) if (t.id == s.df_t) dtf = t.d_followed;
                log_line(STR("PROBE fight zone_break ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(s.df_t) + STR(" d_followed=") + std::to_wstring(static_cast<int>(dtf)) + STR(" zone=") + std::to_wstring(static_cast<int>(zone)) + STR(" d_escort_followed=") + std::to_wstring(static_cast<int>(d)));
            }
            const bool away = s.zone_out || s.recalled;   // outside the zone / recalled: no fight movement (the follow flies back) but the guns pick a living threat in reach
            if (away || quiet) di.th = {};
            else if (cap_hot) di.th = df_cap_only(th_all, tgt_leash);   // blacklist ignored for captain shooters; empty list -> no target, back to the slot
            else di.th = df_zone_filter(df_black_filter(th_all, s.black, now_s), tgt_leash);
            {   // spread (same idea as the miners' rock claims): enemies already held by another fighting escort are left out of this ship's pick.
                // A new pick avoids all of them; a ship that already has a target keeps it (sticky) unless a lower-id ship holds the same one (that one keeps it).
                std::vector<int> taken;
                for (const auto& kv : g_esc)
                {
                    if (kv.first == sid || kv.second.df_t < 0 || kv.second.rung != RUNG_FIGHT) continue;
                    if (s.df_t < 0 || (s.df_t == kv.second.df_t && kv.first < sid)) taken.push_back(kv.second.df_t);
                }
                if (s.df_t < 0) atk_held_targets(taken);   // attackers / defenders fighting: a new pick avoids their targets too
                di.th = df_spread(di.th, taken);
            }
            DfOut o = df_step(di);
            if (!away)
            {   // PROBE fight pick: captain-first pick (why=captain_attacker) and the list it picked from
                const std::vector<int> cl = df_captain_list(di.th, zone);
                std::wstring ids;
                for (size_t i = 0; i < cl.size(); ++i) { if (i) ids += L","; ids += std::to_wstring(cl[i]); }
                if (std::strcmp(o.why, "captain_attacker") == 0)
                {
                    const std::wstring sig = std::to_wstring(o.target) + L"/" + ids;
                    if (sig != s.pc_sig) { s.pc_sig = sig; log_line(STR("PROBE fight pick ship=") + std::to_wstring(sid) + STR(" why=captain_attacker tgt=") + std::to_wstring(o.target) + STR(" list=") + ids); }
                }
                else if (cl.empty() && !s.pc_sig.empty())
                {
                    s.pc_sig.clear();
                    log_line(STR("PROBE fight cap_list ship=") + std::to_wstring(sid) + STR(" empty quiet=") + std::to_wstring(quiet ? 1 : 0));
                }
            }
            if (away)
            {   // aim+fire target: sticky current, else nearest living non-blacklisted threat within the weapon reach; state RETURN keeps the movement with the follow
                std::vector<DfThreat> th_r;
                const std::vector<DfThreat> th_src = cap_hot ? df_cap_only(th_all, tgt_leash) : df_black_filter(th_all, s.black, now_s);
                for (const DfThreat& t : th_src) if (t.d_self <= di.weapon_range_m) th_r.push_back(t);
                bool kp = false; const int ft = df_pick_nearest(th_r, s.df_t, {}, 1e9, &kp, di.weapon_range_m);   // th_r is already limited to the weapon reach; no leash filter here
                o = DfOut{DF_RETURN, ft, false, kp, o.why};
                di.th = th_r;
            }
            if (brk) { o.why = "leash"; }
            std::vector<DfThreat> th_ft = di.th;       // ft_engage inputs (th_vis, th_all) + the station row when a station is picked
            std::vector<DfThreat> th_ft_all = th_all;
            const bool st_ok = esc_fight_allowed(esc_fight_on, defend, far_real, true);   // a station in reach is shot attacked or not: calm escorts do not detach (st_hold = no approach)
            if (ft_rl(s, STR("st_gate"), 4000)) log_line(STR("PROBE station_gate ship=") + std::to_wstring(sid) + STR(" atk=") + std::to_wstring(g_cfg.atk_stations) + STR(" st_ok=") + std::to_wstring(st_ok ? 1 : 0) + STR(" away=") + std::to_wstring(away ? 1 : 0) + STR(" quiet=") + std::to_wstring(quiet ? 1 : 0) + STR(" cap_hot=") + std::to_wstring(cap_hot ? 1 : 0) + STR(" range=") + std::to_wstring(static_cast<int>(di.weapon_range_m)) + STR(" tgt=") + std::to_wstring(o.target) + STR(" defend=") + std::to_wstring(defend ? 1 : 0) + STR(" far=") + std::to_wstring(far_real ? 1 : 0));
            s.st_reach_t = 0;   // not registered unless the block below finds a station in reach this tick
            if (g_cfg.atk_stations != 0 && st_ok && !away && di.weapon_range_m > 0.0)
            {   // station in weapon reach from where the escort already is: never leaves the slot / zone. A ship target from df_step wins unless this escort is a station keeper (atk_is_keeper) that is not under fire. quiet (fly back after a captain fight) does not stop a station in reach. cap_hot only stops a NON-keeper from picking the station; the keeper ignores it (spawned ships keep the captain hot).
                MsEnemy fs[ESC_ST_ROWS], ss[ESC_ST_ROWS];
                const int nfs = ms_stations_as_enemies(tsid, zone + 1000.0, fs, ESC_ST_ROWS);
                const int nss = nfs > 0 ? ms_stations_as_enemies(sid, zone + 1000.0 + d, ss, ESC_ST_ROWS) : 0;
                std::vector<DfThreat> stv;
                for (int i = 0; i < nfs && i < ESC_ST_ROWS; ++i)
                    for (int j = 0; j < nss && j < ESC_ST_ROWS; ++j)
                        if (ss[j].id == fs[i].id)
                        {
                            DfThreat t{fs[i].id, fs[i].d_m, ss[j].d_m, CbV3{ss[j].rel_m[0], ss[j].rel_m[1], ss[j].rel_m[2]}, ss[j].hull, true, false};
                            t.station = true;
                            const auto si = g_st_info.find(fs[i].id);
                            t.radius = (si != g_st_info.end() && si->second.radius_m > 0.0) ? si->second.radius_m : 0.0;
                            stv.push_back(t);
                            break;
                        }
                stv = df_black_filter(stv, s.black, now_s);
                if (ft_rl(s, STR("st_scan"), 4000)) log_line(STR("PROBE station_scan ship=") + std::to_wstring(sid) + STR(" nfs=") + std::to_wstring(nfs) + STR(" nss=") + std::to_wstring(nss) + STR(" stv=") + std::to_wstring(stv.size()) + STR(" zone=") + std::to_wstring(static_cast<int>(zone)) + STR(" reach=") + std::to_wstring(static_cast<int>(di.weapon_range_m + 2.0)) + (stv.empty() ? std::wstring() : STR(" first=") + std::to_wstring(stv[0].id) + STR(" d_self=") + std::to_wstring(static_cast<int>(stv[0].d_self)) + STR(" d_fol=") + std::to_wstring(static_cast<int>(stv[0].d_followed)) + STR(" hull=") + std::to_wstring(stv[0].hull)));
                bool skp = false;
                const int sid_pick = df_pick_station_reach(stv, s.df_t, di.weapon_range_m + 2.0, zone, &skp);
                for (const DfThreat& t : stv) if (sid_pick >= 0 && t.id == sid_pick) { s.st_reach = sid_pick; s.st_reach_d = t.d_self; s.st_reach_hull = t.hull; s.st_reach_t = GetTickCount64(); }   // register for the station split
                if (sid_pick >= 0 && ((o.target < 0 && !cap_hot) || (!att_ship(sid) && atk_is_keeper(sid_pick, sid))))
                {
                    o = DfOut{DF_ENGAGE, sid_pick, false, skp, "station"};
                    for (const DfThreat& t : stv) if (t.id == sid_pick)
                    {
                        th_ft.push_back(t); th_ft_all.push_back(t);
                        if (ft_rl(s, STR("st_tgt"), 5000))
                            log_line(STR("PROBE station_target ship=") + std::to_wstring(sid) + STR(" st=") + std::to_wstring(t.id) + STR(" d=") + std::to_wstring(static_cast<int>(t.d_self)) + STR(" hp=") + std::to_wstring(t.hull) + STR("/") +
                                     std::to_wstring(g_st_info.count(t.id) ? g_st_info[t.id].max_hull : 0) + STR(" radius=") + std::to_wstring(static_cast<int>(t.radius)) + STR(" tier=3 band=hold"));
                    }
                }
            }
            s.st_hold = true;   // escorts never approach a station (hold band)
            if ((s.df_t >= 0 || s.zone_out) && GetTickCount64() - s.pz_t >= 2000)
            {   // PROBE fight zone: 2 s beat while a target exists or the escort is out of the zone
                s.pz_t = GetTickCount64();
                double dtf = -1.0;
                for (const DfThreat& t : th_all) if (t.id == s.df_t) dtf = t.d_followed;
                log_line(STR("PROBE fight zone ship=") + std::to_wstring(sid) + STR(" d_escort_followed=") + std::to_wstring(static_cast<int>(d)) + STR(" zone=") + std::to_wstring(static_cast<int>(zone)) + STR(" tgt_followed=") + std::to_wstring(static_cast<int>(dtf)) + STR(" out=") + std::to_wstring(s.zone_out ? 1 : 0));
            }
            const ULONGLONG pnow = GetTickCount64();
            {   // PROBE enemies: on change of n / nearest id + 5 s heartbeat
                const int nid = nf > 0 ? fr[0].id : -1;
                if (nf != s.pe_n || nid != s.pe_id || pnow - s.pe_t >= 5000)
                {
                    s.pe_n = nf; s.pe_id = nid; s.pe_t = pnow;
                    std::wstring r;
                    for (int i = 0; i < nf && i < 4 && i < DF_MAX_ROWS; ++i)
                        r += STR(" ") + std::to_wstring(fr[i].id) + STR(":") + std::to_wstring(static_cast<int>(fr[i].d_m)) + STR(":") + std::to_wstring(fr[i].hull) + STR(":rel=") +
                             std::to_wstring(static_cast<int>(fr[i].rel_m[0])) + STR(",") + std::to_wstring(static_cast<int>(fr[i].rel_m[1])) + STR(",") + std::to_wstring(static_cast<int>(fr[i].rel_m[2]));
                    log_line(STR("PROBE enemies ship=") + std::to_wstring(sid) + STR(" n=") + std::to_wstring(nf) + r);
                }
                // PROBE fight_none: once per change of reason
                const wchar_t* why = !engage_ok ? STR("calm") : !df_armed(di.caps) ? STR("caps") : di.weapon_range_m <= 0 ? STR("range0") : nf == 0 ? STR("no_threat") : STR("");
                if (s.pn_why != why) { s.pn_why = why; if (*why) log_line(STR("PROBE fight_none ship=") + std::to_wstring(sid) + STR(" why=") + why); }
            }
            if (o.state != s.df)
                log_line(STR("ESCORT ship=") + std::to_wstring(sid) + STR(" fight state ") + std::to_wstring(static_cast<int>(s.df)) + STR("->") + std::to_wstring(static_cast<int>(o.state)) + STR(" target=") + std::to_wstring(o.target));
            const double leash_m = df_zone_leash(di.stance, FIGHT_LEASH_STAY_M, zone);   // Stay: tighter, never above the zone; Break: the zone
            s.tg_gone_on = true;   // escort: end the fight at once when the target is gone (stolen kill)
            s.since_hit_s = grp_hit_s(g, sid);
            const FtOut fo = ft_engage(sid, s, fe, ae, o.target, o.kept, static_cast<int>(o.state), th_ft, th_ft_all, away ? RUNG_EVADE : s.rung, dslot0, leash_m, dt, o.why);   // o.why = "leash" on a zone break-off
            if (fo.fmove && o.target >= 0) { esc_note(sid, s, STR("fighting")); return; }   // fight movement owns the ship (only with a live target): no follow job this tick
            }   // aim + fire block
        }
        else if (!esc_fight_on && s.pn_why != STR("fight_off")) { s.pn_why = STR("fight_off"); log_line(STR("PROBE fight_none ship=") + std::to_wstring(sid) + STR(" why=fight_off")); }
        if (s.rung == RUNG_RETREAT)
        {   // hull < 30: cancel the move, dock once (dock_refuel); no slot follow until the ladder lets go. Fire is NOT stopped here: the fight block above keeps aim+fire (no fight movement outside FIGHT)
            if (s.firing && (defend || far_real || !esc_fight_on) && ms_ship_fire(sid, false)) s.firing = false;   // the fight block did not run (docked / far / fight off): nothing to aim at, guns off
            const bool settled = esc_docked_at_refuel(sid, ship);
            const bool ret_due = fl_retreat_retry_due(s.ret_t, dt, static_cast<double>(g_cfg.dock_retry_seconds), job_running(sid), settled) && s.ret_wait;
            if (!s.ret_started || ret_due)
            {   // first send, or a re-send every dock_retry_seconds (refused, 'waiting dock', or a job that ended not at a refuel dock)
                const bool again = s.ret_started;
                s.ret_started = true; s.ret_t = 0.0;
                if (s.job && mv_active(sid)) mv_cancel(sid);
                s.job = false;
                const std::wstring rr = act_dock(sid, "dock_refuel", -1);
                s.ret_wait = true;   // always re-armed: a refused send is retried; a settled refuel dock stops it (settled gate)
                if (fl_retreat_log_due(again, s.ret_last, rr)) log_line(std::wstring(again ? STR("ESCORT retreat retry ship=") : STR("ESCORT retreat ship=")) + std::to_wstring(sid) + STR(" dock_refuel -> ") + rr);
                s.ret_last = rr;
            }
            if (!settled) wait_float(sid, dt);   // refuel dock busy: float, never hover in front of it
            esc_note(sid, s, STR("retreating: docking"));
            return;
        }
        if (s.resume_pend)
        {   // a fight just ended (target gone / recall): the follow logic below runs now, with no gap wait
            s.resume_pend = false; s.since = 1e3;
            log_line(STR("PROBE fight follow_resume ship=") + std::to_wstring(sid) + STR(" d_followed=") + std::to_wstring(static_cast<int>(d)));
        }
        // 9a2 evade: hull < 50: fly straight away from the nearest threat, leashed to the captain; stuck twice -> dock once (dock_refuel), as the attacker does
        if (s.rung == RUNG_EVADE && !far_real && !defend)
        {
            if (s.ev_dock) { esc_note(sid, s, STR("evade stuck: docking")); return; }
            s.spd_acc += dt;
            if (s.spd_acc >= 1.0)
            {
                if (s.ppos) { s.spd_h.push_back(abs_dist_m(fe.ch, fe.loc_raw, s.pch, s.ploc, g_raw_per_m, DOCK_CHUNK_M) / s.spd_acc); if (s.spd_h.size() > 6) s.spd_h.erase(s.spd_h.begin()); }
                std::copy(fe.ch, fe.ch + 3, s.pch); std::copy(fe.loc_raw, fe.loc_raw + 3, s.ploc); s.ppos = true; s.spd_acc = 0.0;
                if (speed_stuck(s.spd_h))
                {
                    s.spd_h.clear(); ++s.ev_stuck;
                    log_line(STR("ESCORT evade ship=") + std::to_wstring(sid) + STR(" standing still n=") + std::to_wstring(s.ev_stuck));
                    if (s.ev_stuck >= 2)
                    {   // stuck twice: stop evading on foot, dock once
                        s.ev_stuck = 0; s.ev_dock = true;
                        if (s.job && mv_active(sid)) mv_cancel(sid);
                        s.job = false;
                        const std::wstring rr = act_dock(sid, "dock_refuel", -1);
                        log_line(STR("ESCORT evade_stuck_dock ship=") + std::to_wstring(sid) + STR(" dock_refuel -> ") + rr);
                        esc_note(sid, s, STR("evade stuck: docking"));
                        return;
                    }
                }
            }
            MsEnemy er[DF_MAX_ROWS];
            const int ne = ms_enemies_near(sid, ESC_THREAT_M, er, DF_MAX_ROWS);
            int bi = -1;
            for (int i = 0; i < ne && i < DF_MAX_ROWS; ++i) if (bi < 0 || er[i].d_m < er[bi].d_m) bi = i;
            if (bi >= 0)   // no threat known: keep the slot point
            {
                const CbV3 rel{er[bi].rel_m[0], er[bi].rel_m[1], er[bi].rel_m[2]};
                const CbV3 cr{at[0] - ae[0], at[1] - ae[1], at[2] - ae[2]};   // captain relative to the escort
                const CbV3 eo = esc_evade_goal(rel, ESC_EVADE_FLEE_M, 20.0, cr, ESC_EVADE_LEASH_M);
                if (GetTickCount64() - s.pev_t >= 2000)
                {
                    s.pev_t = GetTickCount64();
                    log_line(STR("PROBE esc_evade ship=") + std::to_wstring(sid) + STR(" thr_d=") + std::to_wstring(static_cast<int>(er[bi].d_m)) + STR(" goal_d=") + std::to_wstring(static_cast<int>(cb_len(eo))) +
                             STR(" job=") + std::to_wstring(s.job ? 1 : 0) + STR(" mv=") + std::to_wstring(mv_active(sid) ? 1 : 0) + STR(" stuck=") + std::to_wstring(s.ev_stuck));
                }
                const double eoff[3] = {eo.x, eo.y, eo.z};
                dock_add_m(fe.ch, fe.loc_raw, eoff, pt.ch, pt.loc);
                pt.sys = fe.sys;
            }
        }
        else { s.spd_h.clear(); s.ppos = false; s.spd_acc = 0.0; s.ev_stuck = 0; s.ev_dock = false; }
        // 9b follow (E3): target in another system / sector -> real warp to the slot point next to it
        if (far_real)
        {
            const bool dg = s.tgt_sec != 0 && s.tgt_sec != s.own_sec && danger_avoid(3, s.tgt_sec, sid);   // never pulled out of a dangerous sector we are already in
            if (dg != s.dg_skip)
            {
                s.dg_skip = dg;
                if (dg) log_line(STR("DANGER skip ship=") + std::to_wstring(sid) + STR(" sec=") + std::to_wstring(s.tgt_sec) + STR(" n=") + std::to_wstring(g_dg[s.tgt_sec].count) + STR(" role=escort"));
            }
            if (dg) { esc_note(sid, s, STR("avoiding danger")); return; }
            if (g_cfg.escort_follow != 0 && !g_compat.usable(F_WARPREAL)) { esc_note(sid, s, STR("following: warp unavailable (COMPAT)")); return; }
            bool fuel_ok = false;
            long long drive = -1, need = -1;
            if (g_cfg.escort_follow != 0 && s.wcool <= 0.0 && g_esc_wstag <= 0.0)
                fuel_ok = warp_follow_fuel(ship, !other_sys, other_sys ? 0.0 : d / DOCK_CHUNK_M, ft.sys, pt.ch, drive, need);
            const FolAct fa = fl_follow_decide(true, g_cfg.escort_follow != 0, s.wcool, g_esc_wstag > 0.0, fuel_ok);
            if (fa == FOL_OFF) { esc_note(sid, s, STR("target in another system or too far (follow off)")); return; }
            if (fa == FOL_WAIT_COOL) { esc_note(sid, s, STR("following: warp cooldown")); return; }
            if (fa == FOL_WAIT_BUSY) { esc_note(sid, s, STR("following: waiting for another warp")); return; }
            if (fa == FOL_NO_FUEL) { esc_note(sid, s, STR("following: no warp fuel (have ") + std::to_wstring(drive) + STR(", need ") + std::to_wstring(need) + STR(")")); return; }
            if (s.job && mv_active(sid)) mv_cancel(sid);
            s.job = false;
            g_esc_ids.erase(sid);
            ms_zero_ship(sid);
            sc_release_ship(sid);
            const int64_t arr[3] = {static_cast<int64_t>(pt.loc[0]), static_cast<int64_t>(pt.loc[1]), static_cast<int64_t>(pt.loc[2])};
            const std::wstring wr = warp_real_to(sid, pt.sys, pt.ch, arr, true);
            if (wr == STR("ok"))
            {
                g_esc_wstag = ESC_WARP_STAGGER_S;
                s.warp = true; s.wt = 0.0;
                esc_note(sid, s, STR("following: warping to the target"));
                log_line(STR("ESCORT ship=") + std::to_wstring(sid) + STR(" follow warp target=") + std::to_wstring(tsid) + STR(" sys=") + std::to_wstring(ft.sys) +
                         STR(" d=") + (other_sys ? std::wstring(STR("other system")) : std::to_wstring(static_cast<int>(d))) + STR(" fuel=") + std::to_wstring(drive) + STR("/") + std::to_wstring(need));
                mlog_once(sid, STR("Warping to follow the target"));
            }
            else
            {
                s.wcool = static_cast<double>(g_cfg.escort_warp_gap_s);
                esc_note(sid, s, STR("following: warp refused: ") + (wr.rfind(STR("error: "), 0) == 0 ? wr.substr(7) : wr));
            }
            return;
        }
        // 9c tripwire: a fight/evade goal on the escort's own spot would give HOLD (= stops following). Never after the fix.
        const bool fev = s.rung != RUNG_CALM || s.df != DF_INSLOT;
        if (fev && abs_dist_m(fe.ch, fe.loc_raw, pt.ch, pt.loc, g_raw_per_m, DOCK_CHUNK_M) < 20.0 && abs_dist_m(pt0.ch, pt0.loc, pt.ch, pt.loc, g_raw_per_m, DOCK_CHUNK_M) > 1.0)
        {
            pt = pt0;
            const wchar_t* why = s.rung == RUNG_EVADE ? STR("evade") : STR("engage");
            if (s.pg_why != why) { s.pg_why = why; log_line(STR("PROBE goal_own ship=") + std::to_wstring(sid) + STR(" why=") + why); }
        }
        else s.pg_why = nullptr;
        // 10 shift of the running job's point
        const double shift = s.job ? abs_dist_m(s.cur.ch, s.cur.loc, pt.ch, pt.loc, g_raw_per_m, DOCK_CHUNK_M) : 0.0;
        s.since += dt;
        const double dslot = abs_dist_m(fe.ch, fe.loc_raw, pt.ch, pt.loc, g_raw_per_m, DOCK_CHUNK_M);
        // 10a dead zone: inside 30 m of the slot (leaves beyond 35 m) no driving; Stay stance faces the target, else the captain heading
        {
            const bool zone_ok = !defend && !far_real && s.rung != RUNG_EVADE && s.df != DF_ENGAGE;
            if (zone_ok)
            {
                s.in_zone = esc_zone_step(dslot, s.in_zone);
                if (s.facing && !mv_active(sid)) s.facing = false;
                if (s.in_zone)
                {
                    if (s.job && mv_active(sid) && !s.facing) { mv_cancel(sid); s.job = false; ms_zero_ship(sid); }
                    bool want_face = false; double fa = 0; double fv[3] = {0, 0, 0};
                    if (!s.vmoving && (ft.flags & FF_ACTOR_FRAME) && (fe.flags & FF_ACTOR_FRAME))
                    {
                        fa = cb_angle_deg(CbV3{fe.fw[0], fe.fw[1], fe.fw[2]}, CbV3{ft.fw[0], ft.fw[1], ft.fw[2]});
                        want_face = true; for (int i = 0; i < 3; ++i) fv[i] = ft.fw[i] * 1000.0;
                    }
                    if (want_face && esc_face_need(fa, s.facing))
                    {
                        PtTarget fp; dock_add_m(fe.ch, fe.loc_raw, fv, fp.ch, fp.loc); fp.sys = fe.sys;
                        if (s.facing) move_goal(sid, fp, 0, false);   // job running: update the aim point in place
                        else if (move_start(sid, "face_rock", -1, nullptr, &fp, nullptr, 0.0, 0) == STR("waiting"))
                        {
                            s.facing = true;
                            log_line(STR("PROBE face ship=") + std::to_wstring(sid) + STR(" ang=") + std::to_wstring(static_cast<int>(fa)) + STR(" why=captain"));
                        }
                    }
                    esc_note(sid, s, STR("holding in zone"));
                    return;
                }
                if (s.facing) { mv_cancel(sid); s.facing = false; }
            }
            else if (s.facing) { mv_cancel(sid); s.facing = false; }
        }
        // 11 decide
        if (trig == ECH_NONE && dslot <= g_cfg.escort_band_m && !s.job) s.react_t = 0;   // no stale timestamps
        const double cspd = std::sqrt(s.capt_vel[0] * s.capt_vel[0] + s.capt_vel[1] * s.capt_vel[1] + s.capt_vel[2] * s.capt_vel[2]);
        const double gap = std::max(0.25, esc_gap_s(cspd, fev, g_cfg.escort_gap_s));
        // a pending (unanswered) change keeps triggering until a command is issued; ShipControl has no in-place goal update: restart = mv_cancel + move_start, bounded by gap (>= 0.25 s) and the shift threshold
        const EscChange ptrig = s.react_t != 0 ? s.react_trig : trig;
        const EscAct act = fl_esc_react(dslot, fev ? 20.0 : g_cfg.escort_band_m, shift, s.job, s.since, gap, ptrig);
        const int ff_cms = 0; const bool ffv = false;   // speed-matching follow dropped: discrete driving
        // 10c in-place goal update (API 7): rewrite the running job instead of cancel + restart; shift > 5 m or an ff change; no gap
        if (s.job && sc_goal_inplace() && mv_active(sid))
        {
            const bool ffchg = ffv != s.ffv || (ffv && std::abs(ff_cms - s.ff) > 100);
            if (!(shift > 5.0 || ffchg)) return;
            if (move_goal(sid, pt, ff_cms, ffv))
            {
                if ((ffv ? 1 : 0) != s.pg_ffv || std::abs(ff_cms - s.pg_ff) > 300)
                {
                    s.pg_ffv = ffv ? 1 : 0; s.pg_ff = ff_cms;
                    log_line(STR("PROBE esc_goal ship=") + std::to_wstring(sid) + STR(" ffv=") + std::to_wstring(ffv ? 1 : 0) + STR(" ff_cms=") + std::to_wstring(ff_cms) + STR(" fev=") + std::to_wstring(fev ? 1 : 0));
                }
                s.cur = pt; s.ff = ff_cms; s.ffv = ffv;
                const ULONGLONG un = GetTickCount64(); s.up_t.push_back(un);
                if (s.react_t != 0) { log_line(STR("ESCORT react dt=") + std::to_wstring(static_cast<long long>(un - s.react_t)) + STR(" trigger=") + (s.react_trig == ECH_ROTATE ? STR("rotate") : STR("move")) + STR(" ship=") + std::to_wstring(sid)); s.react_t = 0; }
                return;
            }   // refused (job gone / other owner): old cancel + restart below
        }
        if (act == ESC_FAR) { esc_note(sid, s, STR("target too far (>3 km), no action")); return; }
        if (act == ESC_HOLD) { esc_note(sid, s, STR("holding d=") + std::to_wstring(static_cast<int>(d)) + STR(" m")); return; }
        if (act == ESC_WAIT) return;
        const ULONGLONG rn = GetTickCount64();
        if (act == ESC_RETARGET) { mv_cancel(sid); s.rs_t.push_back(rn); }
        s.rs_t.push_back(rn);
        log_line(STR("PROBE esc_start ship=") + std::to_wstring(sid) + STR(" profile=") + std::to_wstring(g_cfg.esc_quick_drive ? 1 : 0) + STR(" follow=") + std::to_wstring(ffv && g_cfg.esc_quick_drive ? 1 : 0) +
                 STR(" ffv=") + std::to_wstring(ffv ? 1 : 0) + STR(" ff_cms=") + std::to_wstring(ff_cms) + STR(" quick_drive=") + std::to_wstring(g_cfg.esc_quick_drive));
        const std::wstring r = move_start(sid, "approach_rock", -1, nullptr, &pt, nullptr, ESC_STOP_M, g_cfg.esc_quick_drive ? 1 : 0, ffv && g_cfg.esc_quick_drive, ff_cms, ffv);
        if (r == STR("waiting"))
        {
            s.job = true;
            s.since = 0;
            s.cur = pt;
            s.ff = ff_cms; s.ffv = ffv;
            s.fails = 0;
            if (s.react_t != 0)
            {
                log_line(STR("ESCORT react dt=") + std::to_wstring(static_cast<long long>(GetTickCount64() - s.react_t)) + STR(" trigger=") + (s.react_trig == ECH_ROTATE ? STR("rotate") : STR("move")) + STR(" ship=") + std::to_wstring(sid));
                s.react_t = 0;
            }
            log_line(STR("ESCORT ship=") + std::to_wstring(sid) + (act == ESC_START ? STR(" start") : STR(" retarget")) +
                     STR(" target=") + std::to_wstring(tsid) + STR(" d=") + std::to_wstring(static_cast<int>(d)) +
                     STR(" keep=") + std::to_wstring(g.dist));
        }
        else
        {
            ++s.fails;
            esc_note(sid, s, STR("move refused: ") + r);
        }
    }

    // WHAT: EscortState.txt "<ship id>|<state>|<target ship id>|<detail>" per listed escort ship, written only when changed. state = paused|moving|holding|waiting|refuelling|undocking|blocked|following|defending.
    void esc_write_state()
    {
        static std::string last = "\x01";
        std::string t;
        for (const auto& kv : g_esc_want)
        {
            const int sid = kv.first;
            const auto it = g_esc.find(sid);
            const bool has = it != g_esc.end();
            std::string st = "waiting";
            if (g_esc_paused.count(sid)) st = "paused";
            else if (has && it->second.job) st = "moving";
            else if (has && it->second.note.rfind(L"following", 0) == 0) st = "following";
            else if (has && it->second.note.rfind(L"holding", 0) == 0) st = "holding";
            else if (has && it->second.note.rfind(L"refuelling", 0) == 0) st = "refuelling";
            else if (has && it->second.note.rfind(L"undocking", 0) == 0) st = "undocking";
            else if (has && it->second.note.rfind(L"blocked", 0) == 0) st = "blocked";
            if (has && it->second.defend && (st == "moving" || st == "holding" || st == "waiting")) st = "defending";
            const std::string& tg = kv.second.first.target;
            const int tsid = (has && it->second.tsid > 0) ? it->second.tsid : (tg == "captain" ? g_esc_captain : std::atoi(tg.c_str()));
            std::string det;
            if (has && (st == "refuelling" || st == "blocked" || st == "following")) { const std::wstring& n = it->second.note; const size_t k = n.find(L": "); if (k != std::wstring::npos) for (wchar_t ch : n.substr(k + 2)) det += (ch > 31 && ch < 127 && ch != L'|') ? static_cast<char>(ch) : '?'; }
            if (det.empty() && has && it->second.rung != RUNG_CALM) det = std::string("rung=") + (it->second.rung == RUNG_FIGHT ? "FIGHT" : it->second.rung == RUNG_EVADE ? "EVADE" : "RETREAT");
            t += std::to_string(sid) + "|" + st + "|" + std::to_string(tsid) + "|" + det + "\n";
        }
        if (t == last) return;
        last = t;
        try { write_atomic(get_dll_dir() / "EscortState.txt", t); } catch (...) {}
    }

    // WHAT: ShipDist.txt "<ship id>|<metres>" per live ship every 2 s, written on change (metres via fl_dist_q; -1 unknown, -2 other system).
    //       Reference = the ship's escort target, else the captain. Poses via ms_flight_read (MSCore), never a per-frame game call.
    void esc_write_dist(double dt)
    {
        static double acc = 1e9;
        static std::string last = "\x01";
        acc += dt;
        if (acc < 2.0) return;
        acc = 0.0;
        std::string t;
        try
        {
            for (int id : g_scan_ids)
            {
                const auto w = g_esc_want.find(id);
                const int tsid = w != g_esc_want.end() ? (w->second.first.target == "captain" ? g_esc_captain : std::atoi(w->second.first.target.c_str())) : g_esc_captain;
                long m = -1;
                MsFlight fe, ft;
                if (tsid > 0 && tsid != id && ms_flight_read(id, FL_POSE, fe) == 1 && ms_flight_read(tsid, FL_POSE, ft) == 1 &&
                    (fe.flags & FF_OBJ_POSE) && (ft.flags & FF_OBJ_POSE) && fe.sys > 0 && ft.sys > 0)
                    m = fe.sys != ft.sys ? -2 : fl_dist_q(abs_dist_m(fe.ch, fe.loc_raw, ft.ch, ft.loc_raw, g_raw_per_m, DOCK_CHUNK_M));
                t += std::to_string(id) + "|" + std::to_string(m) + "\n";
            }
        }
        catch (...) { return; }
        if (t == last) return;
        last = t;
        try { write_atomic(get_dll_dir() / "ShipDist.txt", t); } catch (...) {}
    }

    // WHAT: PROBE log lines (1 s tick): per escort ship bFiring of every weapon (only on change + 60 s heartbeat); pairs (escorts + target) closer than 150 m with closing speed; hull % change per escort ship.
    void esc_probe(double dt)
    {
        static double acc = 0.0;
        static std::map<int, int> hull;
        static std::map<std::pair<int, int>, double> pd;
        acc += dt;
        if (acc < 1.0) return;
        const double el = acc;
        acc = 0.0;
        try
        {
            std::set<int> ids = fl_esc_blk_ids(g_esc_ids, 0);
            std::set<int> all = ids;
            for (int id : ids) { const auto it = g_esc.find(id); if (it != g_esc.end() && it->second.tsid > 0) all.insert(it->second.tsid); }
            for (int id : ids)
            {
                UObject* ship = find_by_id(STR("DMSPlayerShipObject"), id);
                if (!alive(ship)) continue;
                TArray<UObject*>* wa = weapon_array(ship);
                std::vector<std::pair<std::string, bool>> w;
                for (int32_t i = 0; wa && i < wa->Num(); ++i)
                {
                    UObject* wp = (*wa)[i];
                    if (!alive(wp)) continue;
                    bool b = false;
                    get_bool_prop(wp, STR("bFiring"), b);
                    w.emplace_back(to_utf8(wp->GetClassPrivate()->GetName()), b);
                }
                static std::map<int, std::pair<std::string, ULONGLONG>> fire_last;   // esc_fire: only on change + 60 s heartbeat per ship
                const std::string sig = fl_fire_compact(w);
                const ULONGLONG fnow = GetTickCount64();
                auto& fl = fire_last[id];
                if (fl_fire_due(fl.first, sig, fl.second, fnow)) { fl = {sig, fnow}; log_line(STR("PROBE esc_fire ship=") + std::to_wstring(id) + STR(" ") + widen(sig)); }
                const int h = fleet_hull_pct(ship);
                auto hi = hull.find(id);
                if (hi != hull.end() && hi->second != h) log_line(STR("PROBE esc_hull ship=") + std::to_wstring(id) + STR(" ") + std::to_wstring(hi->second) + STR("->") + std::to_wstring(h) + STR(" src=unknown (see MiningCombat.txt)"));
                hull[id] = h;
            }
            for (auto a = all.begin(); a != all.end(); ++a)
                for (auto b = std::next(a); b != all.end(); ++b)
                {
                    MsFlight fa, fb;
                    if (ms_flight_read(*a, FL_POSE, fa) != 1 || ms_flight_read(*b, FL_POSE, fb) != 1) continue;
                    if (!(fa.flags & FF_OBJ_POSE) || !(fb.flags & FF_OBJ_POSE) || fa.sys != fb.sys || fa.sys <= 0) continue;
                    const double d = abs_dist_m(fa.ch, fa.loc_raw, fb.ch, fb.loc_raw, g_raw_per_m, DOCK_CHUNK_M);
                    const auto key = std::make_pair(*a, *b);
                    const auto pi = pd.find(key);
                    const double rel = pi != pd.end() ? (pi->second - d) / el : 0.0;   // m/s, >0 closing
                    pd[key] = d;
                    static std::map<std::pair<int, int>, ULONGLONG> near_t;   // esc_near: at most once per 5 s per pair
                    const ULONGLONG nowm = GetTickCount64();
                    if (d < 150.0 && nowm - near_t[key] >= 5000) { near_t[key] = nowm; log_line(STR("PROBE esc_near a=") + std::to_wstring(*a) + STR(" b=") + std::to_wstring(*b) + STR(" d=") + std::to_wstring(static_cast<int>(d)) + STR("m closing=") + std::to_wstring(static_cast<int>(rel)) + STR("m/s")); }
                }
        }
        catch (...) {}
    }

    std::map<int, double> g_att_age;   // ship id -> seconds since the last attack sign (ATT_NEVER_S = never)
    std::map<int, double> g_hit_age;   // ship id -> seconds since the last hull or shield DROP (not 'targeted'): the weave window (ATT_NEVER_S = never); filled by att_tick, shared by escorts and attackers
    double hit_age(int sid) { const auto it = g_hit_age.find(sid); return it != g_hit_age.end() ? it->second : ATT_NEVER_S; }
    // WHAT: seconds since the last hull / shield drop of sid, the escorted ship or any listed escort (smallest age).
    double grp_hit_s(const EscGroup& g, int sid)
    {
        double m = hit_age(sid);
        const int t = g.target == "captain" ? g_esc_captain : std::atoi(g.target.c_str());
        if (t > 0) m = std::min(m, hit_age(t));
        for (int id : g.ids) m = std::min(m, hit_age(id));
        return m;
    }

    // WHAT: attacked state of one ship: age under ATT_DECAY_S. Unknown ship = not attacked.
    bool att_ship(int sid) { const auto it = g_att_age.find(sid); return it != g_att_age.end() && att_attacked(it->second); }

    // WHAT: seconds since the latest attack sign in the group (target, listed escorts, sid): the smallest age. ATT_NEVER_S when none.
    double grp_calm_s(const EscGroup& g, int sid)
    {
        auto age = [](int id) { const auto it = g_att_age.find(id); return it != g_att_age.end() ? it->second : ATT_NEVER_S; };
        double m = age(sid);
        const int t = g.target == "captain" ? g_esc_captain : std::atoi(g.target.c_str());
        if (t > 0) m = std::min(m, age(t));
        for (int id : g.ids) m = std::min(m, age(id));
        return m;
    }

    // WHAT: group attacked = the escorted ship or any listed escort is attacked.
    bool grp_attacked(const EscGroup& g)
    {
        if (att_ship(g.target == "captain" ? g_esc_captain : std::atoi(g.target.c_str()))) return true;
        for (int id : g.ids) if (att_ship(id)) return true;
        return false;
    }

    // WHAT: 1 s step of the attacked timers for every escort ship and every escort target. Sign = hull drop, shield drop or a hostile in ESC_THREAT_M. Logs ATT on state change. No behaviour change.
    void att_tick(double dt)
    {
        static double acc = 0.0;
        static std::map<int, std::pair<double, double>> prev;   // sid -> prev hull, prev shield (-1 unknown)
        acc += dt;
        if (acc < 1.0) return;
        const double el = acc;
        acc = 0.0;
        try
        {
            std::set<int> ids = fl_esc_blk_ids(g_esc_ids, 0);
            for (int id : g_esc_ids) { const auto it = g_esc.find(id); if (it != g_esc.end() && it->second.tsid > 0) ids.insert(it->second.tsid); }
            for (auto it = g_att_age.begin(); it != g_att_age.end();) { if (!ids.count(it->first)) { prev.erase(it->first); g_hit_age.erase(it->first); it = g_att_age.erase(it); } else ++it; }
            const std::wstring scls = ms_ship_cls();
            if (scls.empty()) return;
            for (int id : ids)
            {
                UObject* ship = find_by_id(scls.c_str(), id);
                if (!alive(ship)) continue;
                int hc = -1, hm = -1, sc = -1, sm = -1;
                ms_hull(ship, hc, hm);
                ms_shields(ship, sc, sm);
                { const auto pq = prev.find(id); if (sc < 0 && pq != prev.end()) sc = static_cast<int>(pq->second.second); }   // unknown shield (-1): keep the previous value, no fake drop
                int hn = 0, fn = 0, ic = 0;
                double nd = -1.0;
                ms_threat(id, ESC_THREAT_M, hn, fn, ic, nd);
                const auto pi = prev.find(id);
                const double ph = pi != prev.end() ? pi->second.first : -1.0, ps = pi != prev.end() ? pi->second.second : -1.0;
                const bool hull_s = ph >= 0 && hc < ph, shield_s = ps >= 0 && sc < ps, targ_s = hn > 0;
                const bool sign = att_sign(ph, hc, ps, sc, hn);
                prev[id] = {static_cast<double>(hc), static_cast<double>(sc)};
                const auto ai = g_att_age.find(id);
                const double old_age = ai != g_att_age.end() ? ai->second : ATT_NEVER_S;
                const double age = att_next(old_age, el, sign);
                g_att_age[id] = age;
                g_hit_age[id] = (hull_s || shield_s) ? 0.0 : std::min(ATT_NEVER_S, hit_age(id) + el);
                if (att_attacked(old_age) != att_attacked(age))
                    log_line(STR("ATT ship=") + std::to_wstring(id) + STR(" attacked=") + (att_attacked(age) ? STR("1") : STR("0")) + STR(" why=") + (hull_s ? STR("hull") : shield_s ? STR("shield") : targ_s ? STR("targeted") : STR("decay")) +
                             STR(" hull=") + std::to_wstring(hc) + STR("/") + std::to_wstring(hm) + STR(" shield=") + std::to_wstring(sc) + STR("/") + std::to_wstring(sm) + STR(" hostile=") + std::to_wstring(hn));
            }
        }
        catch (...) {}
    }

    // WHAT: refills g_esc_blk: every escort ship and every escort target as a ship-sized sphere (m), read by seg_blocker for escort askers.
    void esc_blk_fill()
    {
        g_esc_blk.clear();
        const std::wstring scls = ms_ship_cls();
        if (scls.empty()) return;
        std::set<int> want = fl_esc_blk_ids(g_esc_ids, 0);
        for (int id : g_esc_ids) { const auto it = g_esc.find(id); if (it != g_esc.end() && it->second.tsid > 0) want.insert(it->second.tsid); }
        for (int id : want)
        {
            UObject* sh = find_by_id(scls.c_str(), id);
            ActFrame f;
            if (!alive(sh) || !act_frame(sh, f)) continue;
            ShipBlk& sb = g_esc_blk[id];
            sb.sys = sys_id(sh);
            for (int i = 0; i < 3; ++i) sb.c[i] = f.loc[i] / MV_UU_PER_M;
        }
    }

    // WHAT: escort tick (cmd_tick, after mining_tick). escort_on = 0: every escort ship is dropped. Otherwise file, captain,
    //       then each listed, unpaused ship runs under seh_run. A fault or exception drops the ship and pauses it.
    void escort_tick(double dt)
    {
        if (g_cfg.escort_on == 0)
        {
            while (!g_esc.empty()) esc_drop(g_esc.begin()->first, STR("escort_on=0"));
            g_esc_want.clear();
            g_esc_flee.clear();
            g_esc_lite.clear();
            g_esc_text.clear();
            g_esc_wstag = 0.0;
            esc_write_state();
            esc_write_dist(dt);
            return;
        }
        esc_blk_fill();
        set_last_step(STR("escort_file"));
        g_esc_wstag = fl_stagger_next(g_esc_wstag, dt);
        esc_sync_file(dt);
        set_last_step(STR("escort_captain"));
        esc_captain(dt);
        if (g_piloted_sid > 0 && g_esc.count(g_piloted_sid)) esc_drop(g_piloted_sid, STR("you are piloting it"));
        const RegState wst = reg_state();
        if (!mining_world_ready(wst.world_ok, wst.world_wait)) { if (!g_esc_world_wait && !g_esc_want.empty()) { g_esc_world_wait = true; log_line(STR("ESCORT waiting: world not ready")); } esc_write_state(); return; } g_esc_world_wait = false;
        const double now_s = GetTickCount64() / 1000.0;
        for (const auto& kv : g_esc_want)
        {
            const int sid = kv.first;
            if (g_esc_paused.count(sid)) continue;
            { const auto f = g_role_fault.find(sid); if (f != g_role_fault.end() && now_s < f->second.second) continue; }
            if (is_piloted(sid)) { const auto pit = g_esc.find(sid); if (pit != g_esc.end()) esc_strafe_off(sid, pit->second); continue; }
            EscSt& s = g_esc[sid];
            set_last_step(STR("escort ship=") + std::to_wstring(sid));
            EscStepCtx c{sid, &s, &kv.second.first, kv.second.second, static_cast<int>(kv.second.first.ids.size()), dt};
            s.fight_seen = false; s.stf_ok = false;
            try
            {
                if (!seh_run(esc_step_fn, &c))
                {
                    log_line(STR("ESCORT ship=") + std::to_wstring(sid) + STR(" SEH fault, dropped"));
                    esc_drop(sid, STR("fault"));
                    { auto& f = g_role_fault[sid]; ++f.first; const double dl = fl_role_fault_delay(f.first);
                      if (dl > 0) { f.second = now_s + dl; log_line(STR("ESCORT ship=") + std::to_wstring(sid) + STR(" fault ") + std::to_wstring(f.first) + STR(", retry in ") + std::to_wstring(static_cast<int>(dl)) + STR(" s")); }
                      else { g_esc_paused.insert(sid); log_line(STR("ESCORT ship=") + std::to_wstring(sid) + STR(" paused after 3 faults: press Start to resume")); } }
                }
                else { const auto f = g_role_fault.find(sid); if (f != g_role_fault.end() && now_s > f->second.second + 300) g_role_fault.erase(f); }
            }
            catch (...)
            {
                esc_drop(sid, STR("exception"));
                { auto& f = g_role_fault[sid]; ++f.first; const double dl = fl_role_fault_delay(f.first);
                  if (dl > 0) { f.second = now_s + dl; log_line(STR("ESCORT ship=") + std::to_wstring(sid) + STR(" fault ") + std::to_wstring(f.first) + STR(", retry in ") + std::to_wstring(static_cast<int>(dl)) + STR(" s")); }
                  else { g_esc_paused.insert(sid); log_line(STR("ESCORT ship=") + std::to_wstring(sid) + STR(" paused after 3 faults: press Start to resume")); } }
            }
            // s may be gone after esc_drop: look the ship up again before the fight reset
            const auto fit = g_esc.find(sid);
            if (fit != g_esc.end()) esc_strafe_update(sid, fit->second, dt);
            if (fit != g_esc.end()) ft_sweep(sid, fit->second, dt, fit->second.rung == RUNG_FIGHT);
        }
        esc_write_state();
        esc_write_dist(dt);
        esc_probe(dt);
        att_tick(dt);
    }
}
