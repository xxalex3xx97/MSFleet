// FILE: mods/MSFleet/mb_attackrun.hpp
// WHAT: FleetAttack runtime (slice A1, the Attacker). Ships listed in FleetAttack.txt hunt enemies by themselves: scan (MSCore enemies), pick (mb_attack.hpp atk_pick),
//       state machine (atk_step), approach (warp or flight), fight (ft_engage = the escort's fight core), survivability ladder (escort ladder, per-ship flee value),
//       retreat (dock_refuel once, never undock until repaired), avoid of big enemies, return / idle. FleetDefend.txt is parsed and stored only (defender = slice A2).
// WHY: one per-ship step like the escort; all decisions are the pure functions of mb_attack.hpp, this file is the glue to MSCore / ShipControl / the move jobs.
// DEPENDS ON: mb_attack.hpp, mb_fight.hpp, mb_escort.hpp (g_esc, g_esc_want, g_esc_paused, g_esc_captain, g_esc_wstag, esc_mining_busy, job_ensure_ready, g_rdy, att_ship, g_att_age, act_dock),
//             mb_shipctl.hpp (g_esc_ids, sc_claim_ship), mb_steer.hpp (move_start, move_goal, mv_active), mb_warp.hpp / mb_warpreal.hpp, mb_belt.hpp (sectors_read, sector_of), mb_mscore.hpp.
// USED BY: dllmain.cpp (include after mb_escort.hpp), mb_testcmd.hpp (atk_tick from cmd_tick after escort_tick, atk_pause from act_stop, g_atk_want in mine_start).
// GAME FACTS: none. Ship / enemy ids are save object ids; every game read goes through MSCore. Log lines carry the PROBE prefix (the log filter keeps "probe").
#pragma once

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "mb_attack.hpp"
#include "mb_shipcfg_atk.hpp"
#include "mb_state.hpp"
#include "mb_fight.hpp"

namespace
{
    constexpr double ATK_SCAN_S = 1.0;          // full enemy scan period
    constexpr double ATK_STR_R_M = 3000.0;      // armed ships inside this add to our strength
    constexpr double ATK_WARP_SHORT_M = 1800.0; // a warp to an enemy lands this far short of it
    constexpr int ATK_ROWS = 64;                // rows per scan (enemies + stations)
    constexpr int ATK_ST_ROWS = 16;             // of which at most this many are station rows

    void reason_push(int sid, const std::string& act, const std::string& raw);   // mb_actions.hpp
    std::wstring act_park(int sid, int seq);                                     // mb_testcmd.hpp
    constexpr double ATK_DOCK_WAIT_PARK_S = 60.0;   // return to dock: continuous 'waiting dock' this long -> park instead
    constexpr const char* ATK_NOPARK_TXT = "return failed: no dock and no park dock";

    // one attacker ship's state
    struct AtkSt : FightBase
    {
        AtkState ast = AS_IDLE;
        std::wstring note;
        PtTarget home; bool have_home = false;   // anchor: where the ship was first seen
        CbV3 lo_pt{}; bool lo_have = false; double lo_t = 0;   // defender drift waypoint (abs m)
        PtTarget cur; double since = 0;          // move job point, seconds since its start
        int fails = 0;
        bool warp = false; double wt = 0, wcool = 0;
        EscRung rung = RUNG_CALM; double rung_t = 0, thr_calm = 0, last_sp = -1, near_d = 1e12;
        bool ret_started = false;
        bool ret_wait = false; double ret_t = 0.0;   // retreat dock: last send was 'waiting' (re-send when the job is gone), seconds since the last send
        std::wstring ret_last;                       // retreat dock: last dock_refuel result (retry logged only on change)
        int pld_why = 0;
        std::vector<double> spd_h; double spd_acc = 0; bool ppos = false; int64_t pch[3] = {0, 0, 0}; double ploc[3] = {0, 0, 0}; double ev_rot = 0;
        int ev_stuck = 0; bool ev_dock = false;   // EVADE: stuck rounds; dock_refuel issued once after 2 stuck rounds
        double scan_acc = 1e9;
        std::vector<MsEnemy> rows;               // last full scan
        std::vector<AtkRow> arows;
        std::map<int, double> max_hull;          // enemy id -> max hull seen
        std::map<int, int> task_seen;            // PROBE atk_task: last logged task byte per id
        int target = -1; double d_tgt = 0; AtkPick pick; double S = 0; ULONGLONG tgt_t0 = 0;   // tgt_t0: tick the current target was picked (preempt dwell)
        int prev_tgt = -1; double prev_d = 0.0; ULONGLONG lost_log_ms = 0; int lp_tgt = -2, lp_st = -1, la_id = -2, lt_tgt = -2; ULONGLONG lp_t = 0, la_t = 0, ls_t = 0, ldh_t = 0, ls_tk = 0, pr_t = 0; int ldh = -1;
        int role = -1;                           // 0 attacker, 1 defender (a change drops the ship first)
        std::wstring cfg_sig;                    // PROBE role line: last logged config
        std::wstring why_last;                   // PROBE atk why: last reason
        bool docked_last = false;                // last tick docked (split group skips docked ships)
        bool ret_logged = false;                 // "return_docked" logged once per RETURN
        AtkMissionSt ms = AM_GO; int st_total = 0, m_stl = 0, m_shl = 0; bool m_insec = false, m_scan_ok = false, m_swap = false, m_hold_ok = false; uint64_t m_clear_t = 0; AtkArr ar; int ar_ss = 0; std::vector<AtkEn> ar_en; bool ar_arr = false, ar_go = false; ULONGLONG ar_log_ms = 0; bool cube = false; ULONGLONG cube_chg_ms = 0; bool tgt_hold = false;   // tgt_hold: the hold is the target's chunk only; mission (E2b); cube = attacker hold is the 27-chunk cube, cube_chg_ms = last change (hysteresis)
        SweepSt sw; int64_t sw_c[3] = {0, 0, 0}, sw_lo[3] = {0, 0, 0}, sw_hi[3] = {0, 0, 0}; int sw_sys = 0, sw_kmax = 0; bool sw_far_vis = false;   // water-drop sweep of the mission sector (mb_attack.hpp sweep_step); sw_far_vis unused (latch is process-wide g_atk_far_vis)
        std::string m_sig, m_text;               // m_sig = sector|after of the running mission; m_text = UI detail (atk_mission_text)
        double m_dk_t = 1e9; std::string m_dk_text;   // return to dock: seconds since the last dock_auto try (1e9 = try now); last dock result text
        double m_dk_wait_t = -1.0;                    // return to dock: continuous seconds of 'waiting dock' (-1 = not waiting); park at ATK_DOCK_WAIT_PARK_S
    };

    std::map<int, AtkSt> g_atk;
    void atk_held_targets(std::vector<int>& out) { for (const auto& kv : g_atk) if (kv.second.ast == AS_FIGHT && kv.second.target >= 0) out.push_back(kv.second.target); }
    std::map<int, AtkAttackLine> g_atk_want;     // FleetAttack.txt
    std::map<int, AtkDefendLine> g_def_want;     // FleetDefend.txt (parsed, A2)
    std::string g_atk_text, g_def_text;
    unsigned g_atk_ss_gen = 0xFFFFFFFFu;
    bool role_busy_other(int sid) { return g_esc_want.count(sid) || g_atk_want.count(sid) || g_def_want.count(sid); }   // used by mining_tick pilot resume
    double g_atk_file_acc = 1e9;
    std::set<int> g_atk_dup_logged;              // ships whose "escort wins" line was logged
    std::map<int, std::set<int>> g_atk_prot;     // protected ship id -> enemy ids near it
    std::map<int, std::vector<int>> g_atk_stkeep;   // job station id -> keeper attacker ids (df_split_keepers), rebuilt every atk_tick
    bool atk_is_keeper(int st, int sid) { const auto it = g_atk_stkeep.find(st); return it != g_atk_stkeep.end() && std::find(it->second.begin(), it->second.end(), sid) != it->second.end(); }
    double g_atk_prot_acc = 1e9;
    std::map<int, ULONGLONG> g_atk_prot_lt;      // enemy id -> last "ATK protect" log tick (throttle)
    std::vector<SecInfo> g_atk_secs; double g_atk_secs_acc = 1e9; int s_secs_empty = 0;
    std::map<int, std::tuple<uint64_t, int, int>> g_atk_secleft;   // sector -> {GetTickCount64, stl, shl} of the last scan that counted (any ship); display only
    std::map<int, AtkDefendLine> g_atk_synth;    // defenders made by a finished mission with after=defend (survive a FleetDefend.txt re-parse)
    // SOS responders (mb_emergency.hpp): synthetic sector line overriding g_atk_want while the group answers; own anchor saved for the return
    std::map<int, AtkAttackLine> g_em_line;
    struct EmHome { PtTarget home; bool have_home = false; };
    std::map<int, EmHome> g_em_home;

    // enemy station / loose-dock base for defenders (anchor_kind 4): runtime pose and sizing, rebuilt by st_refresh every 5 s
    struct StRt { PtTarget pt; double extent = 0; int ndocks = 0; std::string name; };
    std::map<int, StRt> g_st_rt;
    std::map<int, int> g_dock_base;              // dock id -> base id (st_refresh rebuilds it every 5 s)
    double g_st_acc = 1e9;
    std::string g_st_last;
    // WHAT: rebuilds g_st_rt from the known dock positions (st_bases), writes StationAnchors.txt when the rows change.
    void st_refresh(double dt)
    {
        g_st_acc += dt;
        if (g_st_acc < 5.0) return;
        g_st_acc = 0.0;
        std::vector<StPt> pts;
        for (const auto& kv : g_net_dockpos)
        {
            if (!kv.second.known) continue;
            double a[3]; dock_abs_m(kv.second.ch, kv.second.loc, a);
            const auto si = g_dock_station.find(kv.first);
            pts.push_back(StPt{kv.first, si != g_dock_station.end() ? si->second : -1, kv.second.sys, a[0], a[1], a[2]});
        }
        std::map<int, std::string> nm;
        for (const auto& kv : g_station_names) nm[kv.first] = u8(kv.second);
        const std::vector<StBase> bs = st_bases(pts, nm);
        g_st_rt.clear();
        g_dock_base.clear();
        Rows t;
        for (StBase b : bs)
        {
            const auto dp = g_net_dockpos.find(b.first_dock);
            if (dp == g_net_dockpos.end() || !dp->second.known) continue;
            double fa[3]; dock_abs_m(dp->second.ch, dp->second.loc, fa);
            const double off[3] = {b.cx - fa[0], b.cy - fa[1], b.cz - fa[2]};
            StRt r;
            dock_add_m(dp->second.ch, dp->second.loc, off, r.pt.ch, r.pt.loc);
            r.pt.sys = b.sys;
            r.extent = b.extent;
            r.ndocks = b.ndocks;
            std::string name = b.name;
            if (name.empty())
            {
                if (b.id >= ST_CLUSTER_BASE)
                {
                    const auto dn = g_net_dock_names.find(b.first_dock);
                    name = "Docks near " + (dn != g_net_dock_names.end() && !dn->second.empty() ? dn->second : std::to_string(b.first_dock));
                }
                else name = "Station " + std::to_string(b.id);
            }
            r.name = net_clean(name);
            g_st_rt[b.id] = r;
            std::string ds;
            for (int d : b.docks) { g_dock_base[d] = b.id; ds += (ds.empty() ? "" : ",") + std::to_string(d); }
            const SecInfo* ssec = sector_of(g_atk_secs, r.pt.sys, r.pt.ch);   // col 7: sector id, 0 = unknown
            t.push_back(RowObj{ {"id", rv_str(std::to_string(b.id))}, {"name", rv_str(r.name)}, {"ndocks", rv_str(std::to_string(r.ndocks))},
                {"extent", rv_str(std::to_string(static_cast<int>(r.extent)))},
                {"at", rv_str(std::to_string(r.pt.sys) + "," + std::to_string(r.pt.ch[0]) + "," + std::to_string(r.pt.ch[1]) + "," + std::to_string(r.pt.ch[2]))},
                {"docks", rv_str(ds)}, {"sector", rv_str(std::to_string(ssec ? ssec->id : 0))} });
        }
        const std::string tj = rows_encode(t);
        if (tj != g_st_last)
        {
            g_st_last = tj;
            try { state_write(get_dll_dir() / "StationAnchors.json", tj); } catch (...) {}
        }
    }

    int atk_hold_kind(int sid, bool cube) { return !chunk_hold_has(sid) ? 0 : (cube ? 2 : 1); }   // ATK log: 0 none, 1 own, 2 cube
    void atk_log(int sid, const std::wstring& t) { log_line(STR("PROBE ATK ship=") + std::to_wstring(sid) + STR(" ") + t); }

    // WHAT: state text of one attacker ship, logged on change (and to the ship's mining log).
    void atk_note(int sid, AtkSt& s, const std::wstring& n)
    {
        if (n == s.note) return;
        s.note = n;
        atk_log(sid, STR("note=") + n);
        mlog_once(sid, widen(fl_log_norm(u8(n))));
    }

    // WHAT: PROBE atk why=<reason> once per change.
    void atk_why(int sid, AtkSt& s, const wchar_t* w)
    {
        if (s.why_last == w) return;
        s.why_last = w;
        log_line(STR("PROBE atk ship=") + std::to_wstring(sid) + STR(" why=") + w);
    }

    bool atk_any_strafing()
    {
        for (const auto& kv : g_atk) if (kv.second.strafing) return true;
        return false;
    }

    // WHAT: guns, strafe, throttle and face job off (idempotent), the move job stays.
    void atk_nofire(int sid, AtkSt& s, const wchar_t* why = STR("nofire"))
    {
        if (s.firing || s.fm_on || s.fm_face || s.strafing || s.df != DF_INSLOT) esc_fire_stop(sid, s, why);
    }
    // WHAT: nofire + our move job cancelled.
    void atk_quiet(int sid, AtkSt& s)
    {
        atk_nofire(sid, s, STR("quiet"));
        if (s.job && mv_active(sid)) mv_cancel(sid);
        s.job = false;
    }

    const wchar_t* atk_state_name(AtkState n)
    {
        static const wchar_t* const nm[] = {STR("IDLE"), STR("APPROACH"), STR("FIGHT"), STR("RETREAT"), STR("RETURN")};
        return nm[n];
    }

    void atk_state(int sid, AtkSt& s, AtkState n, const wchar_t* why)
    {
        if (n == s.ast) return;
        atk_log(sid, STR("state ") + std::wstring(atk_state_name(s.ast)) + STR("->") + atk_state_name(n) + STR(" tgt=") + std::to_wstring(s.target) + STR(" why=") + why);
        s.ast = n;
    }

    // WHAT: removes a ship from the attack AI: fire / strafe / job / warp off, claim released (only a claim we hold), logs why.
    void atk_drop(int sid, const std::wstring& why)
    {
        const auto it = g_atk.find(sid);
        if (it == g_atk.end()) return;
        AtkSt& s = it->second;
        const bool job = s.job || s.facing, wp = s.warp, claimed = g_esc_ids.count(sid) != 0;
        if (s.firing) ms_ship_fire(sid, false);
        esc_strafe_off(sid, s);
        if (s.tgt_hold) chunk_hold_target_clear(sid);
        chunk_hold_drop(sid, CHR_ATK);
        ch_sweep_release(sid);
        g_atk.erase(it);
        g_rdy.erase(sid);
        if (claimed) g_esc_ids.erase(sid);
        if (job && mv_active(sid)) mv_cancel(sid);
        if (wp) warp_cancel(sid);
        if (claimed) { if (!is_piloted(sid)) ms_zero_ship(sid); sc_release_ship(sid); }
        log_line(STR("PROBE ATK ship=") + std::to_wstring(sid) + STR(" dropped: ") + why);
        mlog_once(sid, STR("Left attack: ") + why);
    }

    // WHAT: emergency stop (act_stop): drop the attacker and keep it paused until escort_on (same pause set as the escort).
    void atk_pause(int sid)
    {
        if (!g_atk.count(sid) && !g_atk_want.count(sid) && !g_def_want.count(sid)) return;
        g_esc_paused.insert(sid);
        log_line(STR("PROBE ATK ship=") + std::to_wstring(sid) + STR(" paused (stop): press Start to resume"));
        atk_drop(sid, STR("emergency stop"));
    }

    // WHAT: Start (escort_on, mb_escort.hpp escort_cmd) on an attacker: the next tick starts its mission from GO even when FleetAttack.txt is unchanged.
    void atk_restart(int sid)
    {
        const auto it = g_atk.find(sid);
        if (it == g_atk.end()) return;
        it->second.m_sig.clear(); it->second.ms = AM_GO;
        atk_log(sid, STR("restart: mission reset"));
    }

    // WHAT: text of a store section (userConfig.json: this save's override else global; "" = absent). name = section: attack, defend, haulGroups, haulRoute, haulRoute_<rid>.
    std::string atk_read(const char* name)
    {
        try { return uc_section_text(name); }
        catch (...) {}
        return std::string();
    }

    // WHAT: reads the store sections attack / defend every ESC_FILE_S; re-parses on text change only; drops ships no longer listed.
    void atk_sync_file(double dt)
    {
        g_atk_file_acc += dt;
        if (g_atk_file_acc < ESC_FILE_S) return;
        g_atk_file_acc = 0.0;
        if (!uc_ready()) return;   // id-keyed data: wait until the save's key is known
        std::string a = atk_read("attack"), d = atk_read("defend");
        static int ma = 0, md = 0;   // one-read empty file (writer swap gap) keeps the last text
        if (a.empty() && !g_atk_text.empty()) { if (fl_keep_after_miss(++ma)) a = g_atk_text; } else ma = 0;
        if (d.empty() && !g_def_text.empty()) { if (fl_keep_after_miss(++md)) d = g_def_text; } else md = 0;
        const bool ssn = g_atk_ss_gen != g_ss_gen;   // FleetShips.json changed: overlays re-apply
        if (a != g_atk_text || ssn)
        {
            for (const auto& kv : g_atk_synth) g_def_want.erase(kv.first); g_atk_synth.clear();
            g_atk_text = a;
            std::vector<AtkAttackLine> v;
            atk_parse_attack(a, v);
            if (!ss_empty(g_ss)) for (AtkAttackLine& l : v) ss_atk_overlay(l, g_ss);
            const auto old = g_atk_want;
            g_atk_want.clear();
            for (const AtkAttackLine& l : v) g_atk_want[l.id] = l;
            for (const auto& kv : g_atk_want)   // a changed or new line starts its mission again (a DONE one too)
            {
                const AtkAttackLine& l = kv.second;
                const auto o = old.find(kv.first);
                const bool same = o != old.end() && o->second.sector == l.sector && o->second.after == l.after && o->second.search == l.search
                    && o->second.km == l.km && o->second.mission == l.mission && o->second.warp == l.warp && o->second.idle == l.idle && o->second.pick == l.pick;
                if (same) continue;
                const auto it = g_atk.find(kv.first);
                if (it != g_atk.end()) it->second.m_sig.clear();
            }
            log_line(STR("PROBE ATK file attack ships=") + std::to_wstring(g_atk_want.size()));
        }
        if (d != g_def_text || ssn)
        {
            g_def_text = d;
            std::vector<AtkDefendLine> v;
            atk_parse_defend(d, v);
            if (!ss_empty(g_ss)) for (AtkDefendLine& l : v) ss_def_overlay(l, g_ss);
            g_def_want.clear();
            for (const AtkDefendLine& l : v) g_def_want[l.id] = l;
            log_line(STR("PROBE ATK file defend ships=") + std::to_wstring(g_def_want.size()));
            for (const auto& kv : g_atk_synth) if (!g_def_want.count(kv.first)) g_def_want[kv.first] = kv.second;
        }
        g_atk_ss_gen = g_ss_gen;
        std::vector<int> gone;
        for (const auto& kv : g_atk) if (!g_atk_want.count(kv.first) && !g_def_want.count(kv.first)) gone.push_back(kv.first);
        for (int sid : gone) { atk_drop(sid, STR("removed from attack/defend list")); if (!g_esc_want.count(sid)) g_esc_paused.erase(sid); }
    }

    // WHAT: once per ATK_SCAN_S: for each protected own ship (captain, escorts, busy miners, attackers; max 8) the enemies within atk_protect_m of it.
    void atk_prot_tick(double dt)
    {
        g_atk_prot_acc += dt;
        if (g_atk_prot_acc < ATK_SCAN_S) return;
        g_atk_prot_acc = 0.0;
        std::vector<int> ids;
        auto add = [&](int id) { if (id > 0 && ids.size() < 8 && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id); };
        add(g_esc_captain);
        for (const auto& kv : g_esc) add(kv.first);
        for (const auto& kv : g_mine) if (esc_mining_busy(kv.first)) add(kv.first);
        // coop 0 (Independent) attackers protect nobody else; a ship with no FleetAttack line (mission swap) keeps the old behaviour
        for (const auto& kv : g_atk) { const auto w = g_atk_want.find(kv.first); if (w == g_atk_want.end() || w->second.coop) add(kv.first); }
        g_atk_prot.clear();
        for (int id : ids)
        {
            MsEnemy r[DF_MAX_ROWS];
            const int n = ms_enemies_near(id, static_cast<double>(g_cfg.atk_protect_m), r, DF_MAX_ROWS);
            std::set<int>& st = g_atk_prot[id];
            const bool by_atk = g_atk.count(id) != 0;
            for (int i = 0; i < n && i < DF_MAX_ROWS; ++i)
            {
                if (!atk_pad_alive(r[i].pad, r[i].hull)) continue;
                st.insert(r[i].id);
                if (!by_atk) continue;
                // ponytail: log throttle is a plain map (10 s per enemy), no per-ship state
                ULONGLONG& lt = g_atk_prot_lt[r[i].id];
                const ULONGLONG nowt = GetTickCount64();
                if (nowt - lt >= 10000) { lt = nowt; log_line(STR("ATK protect ship=") + std::to_wstring(r[i].id) + STR(" by=") + std::to_wstring(id)); }
            }
        }
    }

    // WHAT: fly to pt (approach_rock, quick profile): in-place goal update when ShipControl has it, else cancel + restart at most every 0.5 s. A finished job restarts after 0.25 s.
    void atk_go(int sid, AtkSt& s, const PtTarget& pt, double stop_m)
    {
        if (s.job && !mv_active(sid)) s.job = false;
        if (s.job)
        {
            const double shift = abs_dist_m(s.cur.ch, s.cur.loc, pt.ch, pt.loc, g_raw_per_m, DOCK_CHUNK_M);
            if (shift <= 5.0) return;
            if (sc_goal_inplace() && move_goal(sid, pt, 0, false)) { s.cur = pt; return; }
            if (s.since < 0.5) return;
            mv_cancel(sid); s.job = false;
        }
        else if (s.since < 0.25) return;
        const std::wstring r = move_start(sid, "approach_rock", -1, nullptr, &pt, nullptr, stop_m, g_cfg.esc_quick_drive ? 1 : 0, false, 0, false);
        if (r == STR("waiting")) { s.job = true; s.since = 0; s.cur = pt; s.fails = 0; }
        else { ++s.fails; atk_note(sid, s, STR("move refused: ") + r); }
    }

    // WHAT: real warp to pt (escort 9b rules: escort_follow kill switch, COMPAT, cooldown, stagger, fuel). true = the ship is handed to the warp (claim released) or the start failed
    //       and the next tick re-claims; false = not possible now, the caller flies.
    bool atk_warp(int sid, AtkSt& s, UObject* ship, const PtTarget& pt, bool same_sys, double d_m, const wchar_t* why)
    {
        if (g_cfg.escort_follow == 0 || !g_compat.usable(F_WARPREAL)) return false;
        if (s.wcool > 0.0 || g_esc_wstag > 0.0) return false;
        long long drive = -1, need = -1;
        if (!warp_follow_fuel(ship, same_sys, same_sys ? d_m / DOCK_CHUNK_M : 0.0, pt.sys, pt.ch, drive, need)) return false;
        if (mv_active(sid)) mv_cancel(sid);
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
            atk_note(sid, s, STR("warping (") + std::wstring(why) + STR(")"));
            atk_log(sid, STR("warp why=") + std::wstring(why) + STR(" d=") + std::to_wstring(static_cast<int>(same_sys ? d_m : -1.0)) + STR(" fuel=") + std::to_wstring(drive) + STR("/") + std::to_wstring(need));
        }
        else
        {
            s.wcool = static_cast<double>(g_cfg.escort_warp_gap_s);
            atk_note(sid, s, STR("warp refused: ") + (wr.rfind(STR("error: "), 0) == 0 ? wr.substr(7) : wr));
        }
        return true;
    }

    // WHAT: idle mode follow (2) / center (3): fly to a point and hold inside a dead zone, no strafe, no fire. follow = ATK_FOLLOW_BACK_M behind the piloted ship;
    //       center = centroid of the other attackers / escorts in this system. false = no point known (caller falls back to home).
    bool atk_idle_move(int sid, AtkSt& s, const MsFlight& fe, const double ae[3], int mode)
    {
        CbV3 tgt{}; bool have = false;
        if (mode == 2)
        {
            MsFlight ft;
            if (g_esc_captain > 0 && g_esc_captain != sid && ms_flight_read(g_esc_captain, FL_POSE, ft) == 1 && (ft.flags & FF_OBJ_POSE) && ft.sys == fe.sys)
            {
                double ta[3]; dock_abs_m(ft.ch, ft.loc_raw, ta);
                tgt = atk_follow_slot(CbV3{ta[0], ta[1], ta[2]}, (ft.flags & FF_ACTOR_FRAME) ? CbV3{ft.fw[0], ft.fw[1], ft.fw[2]} : CbV3{}, CbV3{ae[0], ae[1], ae[2]}, ATK_FOLLOW_BACK_M);
                have = true;
            }
        }
        else
        {
            std::vector<CbV3> pts;
            auto addo = [&](int oid)
            {
                MsFlight fo;
                if (oid == sid || ms_flight_read(oid, FL_POSE, fo) != 1 || !(fo.flags & FF_OBJ_POSE) || fo.sys != fe.sys) return;
                double oa[3]; dock_abs_m(fo.ch, fo.loc_raw, oa);
                pts.push_back(CbV3{oa[0], oa[1], oa[2]});
            };
            for (const auto& kv : g_atk) addo(kv.first);
            for (const auto& kv : g_esc) addo(kv.first);
            if (!pts.empty()) { tgt = atk_centroid(pts); have = true; }
        }
        if (!have) return false;
        const CbV3 off{tgt.x - ae[0], tgt.y - ae[1], tgt.z - ae[2]};
        atk_nofire(sid, s, STR("idle_move"));
        if (cb_len(off) <= ATK_DEAD_ZONE_M)
        {
            if (s.job && mv_active(sid)) mv_cancel(sid);
            s.job = false;
            atk_note(sid, s, mode == 2 ? STR("idle: following the captain (in zone)") : STR("idle: at the group centre"));
            return true;
        }
        const double o3[3] = {off.x, off.y, off.z};
        PtTarget pt; dock_add_m(fe.ch, fe.loc_raw, o3, pt.ch, pt.loc); pt.sys = fe.sys;
        atk_go(sid, s, pt, ESC_STOP_M);
        atk_note(sid, s, mode == 2 ? STR("idle: following the captain") : STR("idle: moving to the group centre"));
        return true;
    }

    // WHAT: defender loiter around its anchor (D->loiter): 1 circle = ring of r_m, 2 drift = random point in a cube of r_m, a new one when reached or after ATK_DRIFT_MAX_S.
    //       false = not possible now (no home / other system / hold), the caller idles as before.
    bool atk_loiter(int sid, AtkSt& s, const MsFlight& fe, const double ae[3], int mode, double r_m, double dt)
    {
        if (mode == 0 || !s.have_home || s.home.sys != fe.sys) return false;
        double hab[3]; dock_abs_m(s.home.ch, s.home.loc, hab);
        const CbV3 hc{hab[0], hab[1], hab[2]};
        const CbV3 a{ae[0], ae[1], ae[2]};
        CbV3 tgt{};
        if (mode == 1) tgt = cb_add(hc, atk_circle_point(cb_sub(a, hc), r_m, ATK_CIRCLE_LEAD_DEG));
        else
        {
            s.lo_t += dt;
            if (!s.lo_have || cb_len(cb_sub(s.lo_pt, a)) <= ATK_LOITER_REACH_M || s.lo_t >= ATK_DRIFT_MAX_S)
            {
                auto rnd = []() { return static_cast<double>(std::rand()) / (static_cast<double>(RAND_MAX) + 1.0); };
                s.lo_pt = cb_add(hc, atk_drift_point(r_m, rnd(), rnd(), rnd()));
                s.lo_have = true; s.lo_t = 0.0;
            }
            tgt = s.lo_pt;
        }
        const CbV3 o = cb_sub(tgt, a);
        const double o3[3] = {o.x, o.y, o.z};
        atk_nofire(sid, s, STR("loiter"));
        PtTarget pt; dock_add_m(fe.ch, fe.loc_raw, o3, pt.ch, pt.loc); pt.sys = fe.sys;
        atk_go(sid, s, pt, 60.0);
        atk_note(sid, s, mode == 1 ? STR("loitering: circling the anchor") : STR("loitering: drifting around the anchor"));
        return true;
    }

    struct AtkCtx { int sid; AtkSt* s; const AtkAttackLine* L; const AtkDefendLine* D; double dt; };

    // WHAT: one attacker step of one ship, see the file header for the order: pose, skips, hull, repair hold, scan + pick, ready, claim, ladder, retreat, evade, state machine.
    void atk_step_fn(void* p)
    {
        auto* c = static_cast<AtkCtx*>(p);
        const int sid = c->sid;
        if (g_esc_test_hold.count(sid)) return;   // dev strafe_test holds this ship
        AtkSt& s = *c->s;
        const AtkDefendLine* D = c->D;
        const bool def = D != nullptr;
        const StRt* st_rt = nullptr;
        if (def && D->anchor_kind == 4) { const auto it = g_st_rt.find(D->anchor_id); if (it != g_st_rt.end()) st_rt = &it->second; }
        const bool d_ret = def && (D->ret || D->loiter != 0);
        const double lo_r = def ? atk_loiter_r_m(D->lkm, D->anchor_kind == 4, st_rt ? st_rt->extent : 0.0) : 0.0;
        const double home_m = (def && D->loiter != 0) ? std::max(ATK_HOME_M, lo_r + ATK_HOME_M) : ATK_HOME_M;
        const int trip_km = eff_cfg(sid).warp_trip_km;
        AtkAttackLine L;   // the defender is the attacker in hold mode: radius = engage area, anchor = its anchor
        if (def) { L.id = D->id; L.search = "hold"; L.km = st_rt ? st_search_m(st_rt->extent) / 1000.0 : D->radius_km; L.pick = D->pick; L.flee = D->flee; L.idle = 0; L.big = true; }
        else L = *c->L;
        const double warp_thr = atk_warp_thr_m(def ? true : (L.warp || (L.mission && L.search == "sector")), trip_km);
        const bool mis = !def && L.mission && L.search == "sector";   // mission layer on
        if (mis) L.idle = (L.after == 0) ? 1 : 0;   // return = come home and dock; defend / stay = hold
        const bool want_dock = mis && L.after == 0 && L.idle == 1 && !eff_cfg(sid).park_docks.empty();   // mission return = dock (the dock job ends the return)
        const double dt = c->dt;
        const double engage = static_cast<double>(g_cfg.atk_engage_m);
        const bool hold = L.search == "hold";
        const double ft_leash = def ? std::max(D->giveup_km * 1000.0, st_rt ? 1.5 * st_search_m(st_rt->extent) : 0.0) : (hold ? L.km * 1000.0 : 1e9);   // fight leash around the anchor
        const double st_leash = (def && !d_ret) ? 0.0 : (def || hold ? ft_leash : 0.0);       // leash of the state machine (0 = none)
        const bool anc_step = !(def && !d_ret);                                                // state machine knows an anchor
        const double now_s = static_cast<double>(GetTickCount64()) / 1000.0;
        const ULONGLONG pnow = GetTickCount64();
        s.since += dt;
        if (s.wcool > 0.0) s.wcool -= dt;

        // 1 alive / pose
        MsFlight fe;
        UObject* ship = find_by_id(STR("DMSPlayerShipObject"), sid);
        if (!alive(ship) || ms_flight_read(sid, FL_POSE, fe) != 1 || !(fe.flags & FF_ALIVE)) { atk_quiet(sid, s); atk_note(sid, s, STR("ship not found")); return; }
        if (!(fe.flags & FF_OBJ_POSE) || fe.sys <= 0) { atk_note(sid, s, STR("pose unreadable")); return; }
        double ae[3];
        dock_abs_m(fe.ch, fe.loc_raw, ae);
        if (def)
        {   // defender anchor: a ship (its current pose) or a dock (known dock position); without one: hold in place, no fire
            bool ok = false;
            PtTarget ap;
            if (D->anchor_kind == 1)
            {
                MsFlight fa;
                if (ms_flight_read(D->anchor_id, FL_POSE, fa) == 1 && (fa.flags & FF_OBJ_POSE) && fa.sys > 0)
                { const double z[3] = {0, 0, 0}; dock_add_m(fa.ch, fa.loc_raw, z, ap.ch, ap.loc); ap.sys = fa.sys; ok = true; }
            }
            else if (D->anchor_kind == 2)
            {
                const auto pi = g_net_dockpos.find(D->anchor_id);
                if (pi != g_net_dockpos.end() && pi->second.known) { ap.sys = pi->second.sys; std::copy(pi->second.ch, pi->second.ch + 3, ap.ch); std::copy(pi->second.loc, pi->second.loc + 3, ap.loc); ok = true; }
            }
            else if (D->anchor_kind == 3)
            {   // sector centre chunk (loc 0); g_atk_secs refreshed by atk_tick below
                for (const SecInfo& e : g_atk_secs)
                    if (e.id == D->anchor_id) { ap.sys = e.sys; std::copy(e.ch, e.ch + 3, ap.ch); ap.loc[0] = ap.loc[1] = ap.loc[2] = 0.0; ok = true; break; }
            }
            else if (D->anchor_kind == 4) { if (st_rt) { ap = st_rt->pt; ok = true; } }
            const std::wstring sig = std::to_wstring(D->anchor_kind) + STR(":") + std::to_wstring(D->anchor_id) + STR(" r=") + std::to_wstring(D->radius_km) + STR(" g=") + std::to_wstring(D->giveup_km);
            if (sig != s.cfg_sig)
            {
                s.cfg_sig = sig;
                atk_log(sid, STR("role=defender anchor=") + std::to_wstring(D->anchor_kind) + STR(":") + std::to_wstring(D->anchor_id) + STR(" radius=") + std::to_wstring(static_cast<int>(D->radius_km)) + STR(" giveup=") + std::to_wstring(static_cast<int>(D->giveup_km)));
            }
            if (!ok) { atk_quiet(sid, s); atk_state(sid, s, AS_IDLE, STR("no anchor")); atk_note(sid, s, STR("needs an anchor")); return; }
            s.home = ap; s.have_home = true;
        }
        if (!s.have_home)
        {
            const double z[3] = {0, 0, 0};
            dock_add_m(fe.ch, fe.loc_raw, z, s.home.ch, s.home.loc);
            s.home.sys = fe.sys; s.have_home = true;
            atk_log(sid, STR("home set sys=") + std::to_wstring(fe.sys));
        }
        if (mis)
        {
            const std::string sg = std::to_string(L.sector) + "|" + std::to_string(L.after);
            if (sg != s.m_sig)
            {   // new mission: home = where the ship is now, state GO
                s.m_sig = sg; s.ms = AM_GO; s.st_total = 0; s.m_stl = s.m_shl = 0; s.m_insec = false; s.m_scan_ok = false; s.m_hold_ok = false; s.m_clear_t = 0; s.ar = AtkArr{}; s.ar_ss = 0; s.ar_en.clear(); s.ar_arr = false; s.ar_go = false; s.cube = false; s.cube_chg_ms = 0; s.tgt_hold = false; chunk_hold_target_clear(sid); s.m_swap = false; s.m_text.clear();
                s.sw = SweepSt{}; for (int k = 0; k < 3; ++k) s.sw_c[k] = s.sw_lo[k] = s.sw_hi[k] = 0; s.sw_sys = 0; s.sw_kmax = 0; s.sw_far_vis = false; ch_sweep_release(sid);
                s.m_dk_t = 1e9; s.m_dk_text.clear(); s.m_dk_wait_t = -1.0;
                const double z[3] = {0, 0, 0};
                dock_add_m(fe.ch, fe.loc_raw, z, s.home.ch, s.home.loc);
                s.home.sys = fe.sys; s.have_home = true;
                atk_log(sid, STR("mission start sector=") + std::to_wstring(L.sector) + STR(" after=") + std::to_wstring(L.after));
            }
        }
        else if (!def) { s.m_sig.clear(); s.m_text.clear(); }
        // 1b a warp of ours runs: wait for it
        if (s.warp)
        {
            if (warp_real_running(sid)) { s.wt += dt; atk_note(sid, s, STR("warping")); return; }
            s.warp = false;
            s.wcool = static_cast<double>(g_cfg.escort_warp_gap_s);
            atk_note(sid, s, STR("warp ended after ") + std::to_wstring(static_cast<int>(s.wt)) + STR(" s"));
            log_line(STR("ATK warp_end ship=") + std::to_wstring(sid) + STR(" s=") + std::to_wstring(static_cast<int>(s.wt)) + STR(" chunk=") + std::to_wstring(fe.ch[0]) + STR(",") + std::to_wstring(fe.ch[1]) + STR(",") + std::to_wstring(fe.ch[2]));
        }
        // 2 skips
        const int caps = ms_ship_caps(ship);
        if (!df_armed(caps)) { atk_quiet(sid, s); atk_state(sid, s, AS_IDLE, STR("unarmed")); atk_why(sid, s, STR("unarmed")); atk_note(sid, s, STR("idle: unarmed")); return; }
        if (esc_mining_busy(sid)) { atk_note(sid, s, STR("mining run")); return; }
        if (mv_active(sid) && !s.job && !s.facing)
        {   // a foreign move job (fight face / ShipControl bubble) gets a short grace, then it is cancelled so the ship can run its mission
            const auto bi = g_mvs.find(sid);
            if (bi != g_mvs.end() && bi->second.t < 2.0) { atk_note(sid, s, STR("other move job")); return; }
            if (bi != g_mvs.end()) log_line(STR("PROBE atk stale_mv ship=") + std::to_wstring(sid) + STR(" bub=") + std::to_wstring(bi->second.bub ? 1 : 0) + STR(" t=") + std::to_wstring(bi->second.t));
            mv_cancel(sid); ms_zero_ship(sid);
        }
        if (s.job && !mv_active(sid)) s.job = false;
        // 2b hull / shield
        int hc = -1, hm = -1;
        ms_hull(ship, hc, hm);
        const double hp = (hc >= 0 && hm > 0) ? 100.0 * hc / hm : -1.0;
        int sc = -1, sm = -1;
        ms_shields(ship, sc, sm);
        const double sp = esc_shield_pct(sc, sm, s.last_sp);
        const bool shm = sp >= 0;
        const AtkThr th = atk_thr(L.flee, g_cfg.esc_evade_hull_pct, g_cfg.esc_evade_shield_pct, g_cfg.esc_retreat_hull_noshield_pct);
        const bool docked = ship_docked(ship);
        s.docked_last = docked;
        const bool settled = esc_docked_at_refuel(sid, ship);   // docked at a refuel dock: the retreat settles here
        const double ret_period = static_cast<double>(g_cfg.dock_retry_seconds);
        auto retreat_send = [&](const wchar_t* pre)
        {   // dock_refuel for a retreat or a docked hold: first send, or a re-send every dock_retry_seconds. A retry is logged only when its result changed.
            const bool again = s.ret_started;
            s.ret_started = true; s.ret_t = 0.0;
            if (s.job && mv_active(sid)) mv_cancel(sid);
            s.job = false;
            const std::wstring rr = act_dock(sid, "dock_refuel", -1);
            s.ret_wait = true;   // always re-armed: a refused send is retried; a settled refuel dock stops it (settled gate)
            if (fl_retreat_log_due(again, s.ret_last, rr)) log_line(std::wstring(pre) + (again ? STR(" retry") : STR("")) + STR(" ship=") + std::to_wstring(sid) + STR(" dock_refuel -> ") + rr);
            s.ret_last = rr;
        };
        // 2c repair hold (risk R1): a latched retreat (or a start below the flee value) never undocks until the hull is back
        const bool repair_hold = docked && hp >= 0 && ((s.rung == RUNG_RETREAT && hp < ESC_RESUME_HULL_PCT) || (L.flee > 0 && hp < L.flee));
        if (docked && hp >= ESC_RESUME_HULL_PCT && s.rung == RUNG_RETREAT) { s.rung = RUNG_CALM; s.rung_t = 0.0; }   // repaired: release the retreat latch so the idle gate can undock without a dock_refuel re-send (no ping-pong)
        if (docked && hp >= 0 && !repair_hold && s.rung != RUNG_RETREAT) { s.ret_started = false; s.ret_wait = false; s.ret_t = 0.0; }   // repaired and released (not retreating): the next hold starts a fresh refuel send
        if (repair_hold)
        {
            const int ip = static_cast<int>(hp);
            if (ip != s.ldh || pnow - s.ldh_t >= 10000) { s.ldh = ip; s.ldh_t = pnow; log_line(STR("PROBE atk dockhull ship=") + std::to_wstring(sid) + STR(" hull=") + std::to_wstring(ip)); }
            // docked at a NON-refuel dock while held (retreat, or hull < flee on any rung): send dock_refuel (undock, then the refuel dock) on the same retry timer; this hold returns before the retreat block below
            if (fl_hold_needs_refuel(s.rung == RUNG_RETREAT, settled, L.flee, hp) && (!s.ret_started || fl_retreat_retry_due(s.ret_t, dt, ret_period, job_running(sid), false))) retreat_send(STR("ATTACK hold refuel"));
            { std::wstring rt; dock_repair_step(sid, ship, rt); }   // perform the repair the hold waits for
            atk_nofire(sid, s, STR("dock_repair"));
            atk_note(sid, s, STR("repairing at dock"));
            return;
        }
        for (const DockJob& j : g_jobs) if (j.sid == sid) { atk_note(sid, s, STR("dock job")); return; }

        // attacker owns the chunk hold while it hunts (not at the dock, not while idle); mining's keep_only leaves it
        // own chunk only; the cube while an edge is within weapon reach (+margin) or the target may sit in the next chunk (hysteresis, one change per ATK_CUBE_DWELL_MS)
        // tgt_cross: the scan rows carry no target chunk, so a target within engage+500 m counts as cross-chunk when an edge is within its distance (+100 m)
        {
            const double dt_in = s.target >= 0 && s.d_tgt <= engage + 500.0 ? s.d_tgt + 100.0 : 0.0;
            const bool near_in = fl_edge_near(fe.ch, fe.loc_raw, ATK_CUBE_IN_M, g_raw_per_m), near_out = fl_edge_near(fe.ch, fe.loc_raw, ATK_CUBE_OUT_M, g_raw_per_m);
            const bool tgt_cross = dt_in > 0.0 && fl_edge_near(fe.ch, fe.loc_raw, dt_in, g_raw_per_m);
            const ULONGLONG tnow = GetTickCount64();
            const bool wc = fl_want_cube(s.cube, near_in, near_out, tgt_cross, tnow - s.cube_chg_ms, ATK_CUBE_DWELL_MS);
            if (wc != s.cube) { s.cube = wc; s.cube_chg_ms = tnow; }
        }
        const bool want_cube = s.cube;
        if (mis && !docked && (s.ms == AM_GO || s.ms == AM_FIGHT))
        {
            s.tgt_hold = fl_hold_on_target(s.tgt_hold, s.target >= 0, s.d_tgt, engage);
            const AtkRow* tr = nullptr;
            if (s.tgt_hold) for (const AtkRow& r : s.arows) if (r.id == s.target && r.sys > 0) { tr = &r; break; }
            if (tr) { chunk_hold_target(sid, tr->sys, tr->ch); chunk_hold_update(sid, ship, true, CHR_ATK); }   // one chunk: the target's, no cube
            else { chunk_hold_target_clear(sid); chunk_hold_update(sid, ship, !want_cube, CHR_ATK); }
        }
        else { if (s.tgt_hold) { s.tgt_hold = false; chunk_hold_target_clear(sid); } if (mis || chunk_hold_has(sid, CHR_ATK)) chunk_hold_drop(sid, CHR_ATK); }   // also when the mission line was switched off while the hold stood

        // 3 scan + pick
        MsEnemy buf[ATK_ROWS];
        int scan_rc = 0;   // raw ms_enemies_st return of this tick's scan (before the ATK_ROWS cap), ATK log only
        std::vector<MsEnemy> cur;   // rows fresh this tick (empty = none)
        s.scan_acc += dt;
        bool scan = s.scan_acc >= ATK_SCAN_S;
        {
            int n = 0;
            if (scan) n = ms_enemies_st(sid, 1e7, buf, ATK_ROWS - ATK_ST_ROWS, ATK_ST_ROWS, g_cfg.atk_stations != 0);
            else if (s.target >= 0) n = ms_enemies_st(sid, std::max(std::max(engage + 500.0, s.d_tgt + 1000.0), ESC_THREAT_M), buf, ATK_ROWS - ATK_ST_ROWS, ATK_ST_ROWS, g_cfg.atk_stations != 0);
            if (n < 0)
            {
                atk_quiet(sid, s); s.target = -1; s.rows.clear(); s.arows.clear(); s.pick = AtkPick{};
                if (n == -2)
                {   // MSCore combat module off (combat module disabled: Mods\MSCore\combat_off.txt or module_disable)
                    atk_state(sid, s, AS_IDLE, STR("combat_module_off")); atk_why(sid, s, STR("combat_module_off")); atk_note(sid, s, STR("idle: MSCore combat module is disabled (delete Mods\\MSCore\\combat_off.txt) or MSCore too old"));
                }
                else
                {   // -1: MSCore too old or enemies export missing
                    atk_state(sid, s, AS_IDLE, STR("no_enemies_export")); atk_why(sid, s, STR("no_enemies_export")); atk_note(sid, s, STR("idle: MSCore too old or enemies export missing - update MSCore"));
                }
                return;
            }
            scan_rc = n;
            if (n > ATK_ROWS) n = ATK_ROWS;
            cur.assign(buf, buf + n);
            if (scan) { s.scan_acc = 0.0; s.rows = cur; }
            if (scan || s.target >= 0) { s.near_d = 1e12; for (const MsEnemy& r : cur) if (atk_pad_alive(r.pad, r.hull) && !atk_pad_station(r.pad) && r.d_m < s.near_d) s.near_d = r.d_m; }
        }
        auto bigof = [&](int id) { for (const AtkRow& a : s.arows) if (a.id == id) return a.big; return false; };
        auto findrow = [&](int id) -> const MsEnemy* { for (const MsEnemy& r : cur) if (r.id == id) return &r; return nullptr; };
        for (const MsEnemy& r : cur)
        {   // PROBE atk_task: the CurrentTask byte of enemies within 1500 m (learn the ATTACK value, never branched on)
            if (r.d_m > 1500.0 || !atk_pad_alive(r.pad, r.hull) || atk_pad_station(r.pad)) continue;
            const int tk = atk_pad_task(r.pad);
            const auto ti = s.task_seen.find(r.id);
            if (ti == s.task_seen.end() || ti->second != tk)
            {
                if (s.task_seen.size() > 256) s.task_seen.clear();
                s.task_seen[r.id] = tk;
                log_line(STR("PROBE atk_task id=") + std::to_wstring(r.id) + STR(" task=") + std::to_wstring(tk) + STR(" d_own=") + std::to_wstring(static_cast<int>(r.d_m)));
            }
        }
        if (!scan && s.target >= 0)
        {   // fresh target data between scans; a missing / dead target forces a pick next tick
            const MsEnemy* tr = findrow(s.target);
            if (!tr || !atk_pad_alive(tr->pad, tr->hull))
            {   // kill: re-scan this tick and pick the next target before any RETURN
                if (s.target >= 0) { s.prev_tgt = s.target; s.prev_d = s.d_tgt; }
                s.target = -1; s.scan_acc = 1e9; if (s.firing || s.df != DF_INSLOT) esc_fire_stop(sid, s, STR("kill"));
                scan = true;
                int n2 = ms_enemies_st(sid, 1e7, buf, ATK_ROWS - ATK_ST_ROWS, ATK_ST_ROWS, g_cfg.atk_stations != 0);
                if (n2 < 0) n2 = 0;
                if (n2 > ATK_ROWS) n2 = ATK_ROWS;
                cur.assign(buf, buf + n2); s.rows = cur; s.scan_acc = 0.0;
            }
            else s.d_tgt = tr->d_m;
        }
        if (scan)
        {
            df_black_prune(s.black, now_s);
            std::set<int> bl;
            for (const auto& kv : s.black) bl.insert(kv.first);
            const SecInfo* ss = sector_of(g_atk_secs, fe.sys, fe.ch);
            const int self_sec = ss ? ss->id : 0;
            std::set<int> prot;
            const auto self_w = g_atk_want.find(sid);
            const bool joins = self_w == g_atk_want.end() || self_w->second.coop;   // coop 0 (Independent) never joins a teammate's fight
            for (const auto& kv : g_atk_prot) if (kv.first != sid && (joins || !g_atk_want.count(kv.first))) prot.insert(kv.second.begin(), kv.second.end());
            s.arows.clear();
            if (s.max_hull.size() > 512) s.max_hull.clear();
            struct PrbRow { double d; int id; int esec; int64_t ech[3]; };
            const SecInfo* wsec = nullptr;   // the attack line's sector (mission area box, PROBE)
            for (const SecInfo& w : g_atk_secs) if (w.id == L.sector) { wsec = &w; break; }
            static bool g_atk_far_vis = false;   // process-wide: a mission-sector enemy was seen from outside the sector => rows are visible from afar, the scan alone is authoritative (no sweep)
            AtkArr ca{}; ca.rc = scan_rc; ca.near_m = 1e12;   // ATK go/arrive/clear log counters (pure logging)
            std::vector<AtkEn> cen;
            std::vector<PrbRow> prb;   // PROBE atk_area: area test inputs of the rows (3 nearest logged, 5 s)
            for (const MsEnemy& r : cur)
            {
                AtkRow a{};
                a.id = r.id; a.d_self = r.d_m;
                double mh = s.max_hull[r.id];
                if (r.hull > mh) mh = s.max_hull[r.id] = r.hull;
                a.hull = r.hull; a.max_hull = mh;
                a.alive = atk_pad_alive(r.pad, r.hull);
                a.station = atk_pad_station(r.pad);
                if (a.station) { const auto si = g_st_info.find(r.id); a.radius = (si != g_st_info.end() && si->second.radius_m > 0.0) ? si->second.radius_m : 0.0; }
                if (a.station && !def) { const DfBallistics zb = ft_bal(sid); a.st_zone = atk_st_zone(r.d_m, df_station_band(a.radius, zb.range_m > 0.0 ? zb.range_m : DF_REACH_M).hi, s.target == r.id); }   // range rule: station inside 2 x fire reach (1.25 x for the current target)
                a.big = !a.station && atk_pad_big(r.pad, mh);
                a.protect = !a.station && (prot.count(r.id) != 0 || (def && a.d_anchor <= static_cast<double>(g_cfg.atk_protect_m)));   // (existing quirk: d_anchor is assigned below, left as is)
                const double rel[3] = {r.rel_m[0], r.rel_m[1], r.rel_m[2]};
                PtTarget ep; dock_add_m(fe.ch, fe.loc_raw, rel, ep.ch, ep.loc); ep.sys = r.sys > 0 ? r.sys : fe.sys;
                a.d_anchor = (s.have_home && s.home.sys == ep.sys) ? abs_dist_m(ep.ch, ep.loc, s.home.ch, s.home.loc, g_raw_per_m, DOCK_CHUNK_M) : 1e12;
                for (int k = 0; k < 3; ++k) a.ch[k] = ep.ch[k];
                a.sys = ep.sys;
                int esec = 0;
                if (mis || L.search == "sector" || L.search == "adjacent") { const SecInfo* es = sector_of(g_atk_secs, ep.sys, ep.ch); esec = es ? es->id : 0; }
                if (mis)
                {   // mission sector: sector match, or (ship in the sector) enemy near the sector box / within 5 km (mb_attack.hpp atk_area_margin_ok)
                    const bool near_box = wsec && ep.sys == wsec->sys && atk_box_margin_ok(ep.ch, wsec->ch, wsec->he, 1);
                    a.in_area = atk_area_margin_ok(esec, L.sector, self_sec == L.sector, r.d_m, near_box);
                }
                else a.in_area = atk_area_ok(L.search, L.km, a.d_anchor, esec, self_sec, L.sector);
                prb.push_back(PrbRow{r.d_m, r.id, esec, {ep.ch[0], ep.ch[1], ep.ch[2]}});
                if (mis)
                {
                    ++ca.tot; if (esec == L.sector) ++ca.sec;
                    if (esec == L.sector && self_sec != L.sector && !g_atk_far_vis) { g_atk_far_vis = true; log_line(STR("ATK far_visible ship=") + std::to_wstring(sid) + STR(" sec=") + std::to_wstring(L.sector)); }
                    if (!a.alive) ++ca.d_dead; else if (!a.in_area) ++ca.d_area;
                    else
                    {
                        if (a.station) ++ca.st; else ++ca.sh;
                        if (a.d_self < ca.near_m) ca.near_m = a.d_self;
                        AtkEn en; en.id = r.id; en.esec = esec; en.hull = r.hull; en.d_m = r.d_m;
                        for (int k = 0; k < 3; ++k) { en.ch[k] = ep.ch[k]; en.loc[k] = ep.loc[k]; en.rel[k] = r.rel_m[k]; }
                        cen.push_back(en);
                    }
                }
                if (def && a.station)
                {   // defender: a station only inside weapon reach from where it is (15% hysteresis for the current target); unknown range = out
                    const DfBallistics sb = ft_bal(sid);
                    const double wr = sb.range_m > 0.0 ? sb.range_m : static_cast<double>(ms_weapon_range(sid));
                    const double reach_st = wr > 0.0 ? wr + 2.0 : -1.0;
                    const double dsurf = r.d_m - a.radius;
                    a.in_area = a.in_area && reach_st > 0.0 && dsurf <= (s.target == r.id ? reach_st * 1.15 : reach_st);
                }
                if (fe.flags & FF_ACTOR_FRAME) a.ang_deg = cb_angle_deg(CbV3{fe.fw[0], fe.fw[1], fe.fw[2]}, CbV3{rel[0], rel[1], rel[2]});   // front-first pick
                s.arows.push_back(a);
            }
            if (!prb.empty() && pnow - s.pr_t >= 5000)
            {   // PROBE atk_area: the area test inputs of the 3 nearest rows (behaviour unchanged)
                s.pr_t = pnow;
                std::sort(prb.begin(), prb.end(), [](const PrbRow& x, const PrbRow& y) { return x.d < y.d; });
                const SecInfo* ws = wsec;
                auto trio = [](const int64_t* v) { return std::to_wstring(v[0]) + STR(",") + std::to_wstring(v[1]) + STR(",") + std::to_wstring(v[2]); };
                const std::wstring he = ws ? trio(ws->he) : STR("none");
                for (size_t i = 0; i < prb.size() && i < 3; ++i)
                    log_line(STR("PROBE atk_area ship=") + std::to_wstring(sid) + STR(" esec=") + std::to_wstring(prb[i].esec) + STR(" self_sec=") + std::to_wstring(self_sec) +
                             STR(" want=") + std::to_wstring(L.sector) + STR(" ech=") + trio(prb[i].ech) + STR(" sch=") + trio(fe.ch) + STR(" he=") + he);
            }
            if (mis)
            {
                int stl = 0, shl = 0;
                for (const AtkRow& a : s.arows)
                    if (a.alive && a.hull > 0 && a.in_area && !bl.count(a.id)) { if (a.station) ++stl; else ++shl; }
                s.m_insec = self_sec == L.sector; s.m_stl = stl; s.m_shl = shl;
                s.m_hold_ok = chunk_hold_scan_ready(sid, ship, want_cube);   // no scan counts on a sector the hold has not loaded yet
                {   // water-drop sweep of the mission sector (rings from the ship's chunk); far-visible rows => scan alone is authoritative, no sweep
                    const uint64_t tnow = static_cast<uint64_t>(GetTickCount64());
                    const bool sweep_enabled = !g_atk_far_vis;
                    const bool active = s.m_insec && (s.ms == AM_GO || s.ms == AM_FIGHT) && sweep_enabled && wsec != nullptr;
                    const bool fighting = (stl + shl) > 0 || s.target >= 0;
                    const bool tgt_covered = s.tgt_hold;   // ponytail: only the exact target-chunk hold counts as covered (false = safe); own-chunk proximity not approximated
                    SweepIn si{active, s.m_hold_ok, stl + shl, fighting, tgt_covered, s.sw_kmax, tnow};
                    if (active && s.sw.ph == SW_WAIT && s.sw.k == 0)
                    {   // possible start of a sweep: (re)capture centre = the ship's chunk now, box offsets, kmax
                        for (int a = 0; a < 3; ++a) { s.sw_c[a] = fe.ch[a]; s.sw_lo[a] = (wsec->ch[a] - wsec->he[a]) - fe.ch[a]; s.sw_hi[a] = (wsec->ch[a] + wsec->he[a]) - fe.ch[a]; }
                        s.sw_sys = fe.sys; s.sw_kmax = sweep_kmax(s.sw_lo, s.sw_hi); si.kmax = s.sw_kmax;
                    }
                    const SweepOut so = sweep_step(s.sw, si);
                    const std::wstring tg = STR(" ship=") + std::to_wstring(sid);
                    if (so.act == SA_PLACE)
                    {
                        const size_t nc = sweep_ring_cubes(so.ring, s.sw_lo, s.sw_hi).size();
                        if (nc >= SWEEP_SLOTS) s.sw.partial = true;   // ponytail: ring hit the slot cap = possibly truncated; clear falls back to the grace rule
                        ch_sweep_place(sid, s.sw_sys, s.sw_c, so.ring, s.sw_lo, s.sw_hi);
                        log_line(STR("ATK sweep") + tg + STR(" ring=") + std::to_wstring(so.ring) + STR("/") + std::to_wstring(s.sw_kmax) + STR(" cubes=") + std::to_wstring(nc));
                    }
                    else if (so.act == SA_FOUND) log_line(STR("ATK sweep found") + tg + STR(" ring=") + std::to_wstring(so.ring));
                    else if (so.act == SA_COMPLETE) { ch_sweep_release(sid); log_line(STR("ATK sweep complete") + tg + STR(" clear=") + std::to_wstring(s.sw.swept_clear ? 1 : 0)); }
                    else if (so.act == SA_RELEASE_ALL) ch_sweep_release(sid);
                    if (atk_clear_rule(sweep_enabled, chunk_hold_usable(), s.sw.partial) == ACR_SWEEP)
                    {
                        s.m_scan_ok = s.m_hold_ok && s.m_insec && (stl + shl) == 0 && s.sw.swept_clear;
                        s.m_clear_t = 0;
                    }
                    else s.m_scan_ok = atk_clear_grace(s.m_clear_t, s.m_hold_ok, s.m_insec, stl + shl, tnow, ATK_CLEAR_GRACE_MS);
                }
                if (s.m_hold_ok) g_atk_secleft[L.sector] = std::make_tuple(static_cast<uint64_t>(GetTickCount64()), stl, shl);
                if (stl > s.st_total) s.st_total = stl;
                s.ar_ss = self_sec; s.ar = ca; if (ca.near_m > 1e11) s.ar.near_m = -1.0;
                std::sort(cen.begin(), cen.end(), [](const AtkEn& x, const AtkEn& y) { return x.d_m < y.d_m; });
                if (cen.size() > 3) cen.resize(3);
                s.ar_en = cen;
                auto arlog = [&](const wchar_t* tag)
                {
                    log_line(atk_arr_line(tag, sid, L.sector, self_sec, s.m_insec, g_atk_secs.size(), s.ar.rc, s.ar.tot, s.ar.sec, s.ar.sh, s.ar.st, s.ar.d_area, s.ar.d_dead, s.ar.near_m, stl + shl, s.m_hold_ok, atk_hold_kind(sid, s.cube)));
                    for (const AtkEn& e : s.ar_en) log_line(atk_enemy_line(tag, sid, e, static_cast<unsigned long long>(GetTickCount64())));
                };
                if (pnow - s.ar_log_ms >= 2000)
                {
                    if (!s.ar_go && s.ms == AM_GO) { s.ar_go = true; s.ar_log_ms = pnow; arlog(L"go"); }
                    else if (s.m_insec && !s.ar_arr) { s.ar_arr = true; s.ar_log_ms = pnow; arlog(L"arrive"); }
                }
            }
            // strength: armed ships within ATK_STR_R_M (self, other attackers, escorts)
            std::vector<AtkShip> sh;
            sh.push_back({static_cast<double>(hc > 0 ? hc : 0), true});
            auto addo = [&](int oid)
            {
                if (oid == sid) return;
                MsFlight fo;
                if (ms_flight_read(oid, FL_POSE, fo) != 1 || !(fo.flags & FF_OBJ_POSE) || fo.sys != fe.sys) return;
                if (abs_dist_m(fe.ch, fe.loc_raw, fo.ch, fo.loc_raw, g_raw_per_m, DOCK_CHUNK_M) > ATK_STR_R_M) return;
                UObject* os = find_by_id(STR("DMSPlayerShipObject"), oid);
                if (!alive(os) || !df_armed(ms_ship_caps(os))) return;
                int oh = -1, om = -1;
                ms_hull(os, oh, om);
                if (oh > 0) sh.push_back({static_cast<double>(oh), true});
            };
            for (const auto& kv : g_atk) addo(kv.first);
            for (const auto& kv : g_esc) addo(kv.first);
            s.S = atk_strength(sh);
            AtkCfg ac{hold ? 1 : 0, L.km * 1000.0, L.big && eff_cfg(sid).atk_big_enable != 0, g_cfg.atk_big_ratio_pct, static_cast<double>(g_cfg.atk_big_avoid_m), L.pick};
            bool keeper = false;
            for (const auto& kv : g_atk_stkeep) if (std::find(kv.second.begin(), kv.second.end(), sid) != kv.second.end()) keeper = true;   // attackers AND defenders
            if (att_ship(sid)) keeper = false;   // a ship under fire fights back
            ac.near_m = engage; ac.keeper = keeper; ac.station_hold = !L.coop;   // Fix 2b: Independent (coop 0) keeps its current station
            ac.station_first = !def;   // attackers: range rule (station in zone = tier 1, ships otherwise), regardless of coop
            std::string why;
            ac.dwell_s = s.target >= 0 ? static_cast<double>(pnow - s.tgt_t0) / 1000.0 : 0.0;
            {   // spread (like the miners' rock claims): enemies already fought by another ship are left out; a ship with a target keeps it unless a lower-id attacker holds the same one
                std::set<int> bl2 = bl;
                for (const auto& kv : g_atk)
                {
                    if (kv.first == sid || kv.second.ast != AS_FIGHT || kv.second.target < 0) continue;
                    if (s.target < 0 || (s.target == kv.second.target && kv.first < sid)) bl2.insert(kv.second.target);
                }
                for (const auto& kv : g_esc)
                {
                    if (kv.second.df_t < 0 || kv.second.rung != RUNG_FIGHT) continue;
                    if (s.target < 0 || s.target == kv.second.df_t) bl2.insert(kv.second.df_t);   // escorts keep theirs
                }
                s.pick = atk_pick(s.arows, ac, s.S, s.target, keeper ? bl : bl2, &why);   // keepers ignore the spread (their station would be blacklisted by it)
                if (!keeper && s.pick.id < 0 && bl2.size() > bl.size()) s.pick = atk_pick(s.arows, ac, s.S, s.target, bl, &why);   // nothing else left: share a target
            }
            {   // always on (Fix 2c): why the pick ended where it did (station rows never showed in cand=); one line per ship per 5 s
                static std::map<int, ULONGLONG> last_pick_log;
                ULONGLONG& lpl = last_pick_log[sid];
                if (pnow - lpl >= 5000)
                {
                    lpl = pnow;
                    log_line(STR("ATK pick ship=") + std::to_wstring(sid) + STR(" cur_tier=") + std::to_wstring(s.pick.cur_tier) + STR(" best_tier=") + std::to_wstring(s.pick.tier) + STR(" st_any=") + std::to_wstring(s.pick.st_any ? 1 : 0) + STR(" keeper=") + std::to_wstring(keeper ? 1 : 0) + STR(" preempt=") + std::to_wstring(strcmp(s.pick.why, "preempt") == 0 ? 1 : 0));
                }
            }
            if (mis && (s.ms == AM_RETURN || s.ms == AM_DONE)) s.pick = AtkPick{};
            if (s.pick.id != s.target) s.tgt_t0 = pnow;
            if (s.target >= 0) { s.prev_tgt = s.target; s.prev_d = s.d_tgt; }
            s.target = s.pick.id;
            s.d_tgt = 0;
            for (const AtkRow& a : s.arows) if (a.id == s.target) s.d_tgt = a.d_self;
            if (s.target != s.lp_tgt || pnow - s.lp_t >= 5000)
            {
                s.lp_tgt = s.target; s.lp_t = pnow;
                if (why.size() > 400) why = why.substr(0, 400) + "...";
                log_line(STR("PROBE atk_pick ship=") + std::to_wstring(sid) + STR(" n=") + std::to_wstring(s.arows.size()) + STR(" cand=") + widen(why));
                for (const AtkRow& a : s.arows) if (a.id == s.target && a.station)
                {
                    const auto si = g_st_info.find(a.id);
                    const DfBallistics sb = ft_bal(sid);
                    const DfBand sbd = df_station_band(a.radius, sb.range_m > 0.0 ? sb.range_m : DF_REACH_M);
                    log_line(STR("PROBE station_target ship=") + std::to_wstring(sid) + STR(" st=") + std::to_wstring(a.id) + STR(" d=") + std::to_wstring(static_cast<int>(a.d_self)) + STR(" hp=") + std::to_wstring(static_cast<int>(a.hull)) + STR("/") +
                             std::to_wstring(si != g_st_info.end() ? si->second.max_hull : 0) + STR(" radius=") + std::to_wstring(static_cast<int>(a.radius)) + STR(" tier=") + std::to_wstring(s.pick.tier) + STR(" band=") + std::to_wstring(static_cast<int>(sbd.lo)) + STR(",") + std::to_wstring(static_cast<int>(sbd.hi)) + STR(" zone=") + std::to_wstring(a.st_zone ? 1 : 0));
                }
            }
            const AtkRow* bigr = nullptr;
            for (const AtkRow& a : s.arows) if (a.alive && a.big && (!bigr || a.d_self < bigr->d_self)) bigr = &a;
            if (bigr && pnow - s.ls_t >= 5000)
            {
                s.ls_t = pnow;
                log_line(STR("PROBE atk_strength ship=") + std::to_wstring(sid) + STR(" S=") + std::to_wstring(static_cast<int>(s.S)) + STR(" bighull=") + std::to_wstring(static_cast<int>(bigr->max_hull)) +
                         STR(" ok=") + (atk_big_ok(s.S, bigr->max_hull, g_cfg.atk_big_ratio_pct) ? STR("1") : STR("0")));
            }
            if (s.pick.avoid) s.scan_acc = 1e9;   // avoid: fresh rows every tick
        }
        if (s.pick.avoid && !scan) s.scan_acc = 1e9;
        const bool has_pick = s.target >= 0;

        // 4 ready: a docked ship without a job to do stays docked (idle dock); with one it refuels / undocks first
        // a finished job at a non-parking dock: undock, then park / float (dock_leave_tick); stays only at a parking dock or while repair / a job runs
        const bool idle_now = !has_pick && s.rung != RUNG_RETREAT && !(mis && (s.ms == AM_GO || (want_dock && s.ms == AM_RETURN)));
        if (dock_leave_tick(sid, ship, dt, idle_now, L"attack", L"idle")) { atk_quiet(sid, s); atk_state(sid, s, AS_IDLE, STR("idle")); atk_note(sid, s, STR("idle: leaving dock")); return; }
        if (docked && idle_now) { atk_quiet(sid, s); atk_state(sid, s, AS_IDLE, STR("docked")); atk_note(sid, s, STR("idle: docked")); return; }
        if (atk_ready_skip(docked, mis, want_dock, s.ms))
        {
            if (!s.ret_logged)
            {
                s.ret_logged = true;
                const int dk = net_docked_at(sid, ship);
                const auto& pd = eff_cfg(sid).park_docks;
                atk_log(sid, STR("return: docked at ") + std::to_wstring(dk) + STR(" parking=") + (std::find(pd.begin(), pd.end(), dk) != pd.end() ? STR("1") : STR("0")) + STR(", ready undock skipped"));
                log_line(STR("ATK return_docked ship=") + std::to_wstring(sid) + STR(" dock=") + std::to_wstring(dk));
            }
        }
        else
        {
            std::wstring rt;
            const int rd = job_ensure_ready(sid, ship, dt, rt);
            if (rd != RDY_READY) { atk_quiet(sid, s); atk_note(sid, s, rt); return; }
            if (s.note.rfind(L"refuelling", 0) == 0 || s.note.rfind(L"undocking", 0) == 0 || s.note.rfind(L"blocked", 0) == 0) atk_note(sid, s, STR("ready"));
        }
        if (s.ms != AM_RETURN) s.ret_logged = false;
        for (const DockJob& j : g_jobs) if (j.sid == sid) { atk_note(sid, s, STR("dock job")); return; }

        // 5 claim
        if (!g_esc_ids.count(sid))
        {
            std::wstring w;
            if (!sc_policy_ok()) { atk_note(sid, s, SC_NEED_TEXT); return; }
            if (!sc_claim_ship(sid, &w)) { atk_note(sid, s, w); return; }
            g_esc_ids.insert(sid);
            mine_fire(sid, false);   // an attacker never mines: laser + tractor off once on claim
            log_line(STR("PROBE laser_off ship=") + std::to_wstring(sid) + STR(" caller=atk_claim"));
        }

        // aim + fire part of the fight for EVADE / RETREAT / avoid (rule: movement never suppresses fire; the rung decides the movement, not the guns): ft_engage with a rung != FIGHT runs no fight movement. false = no living target (the caller stops the guns).
        s.since_hit_s = hit_age(sid);   // weave gate of ft_engage: seconds since this ship lost hull / shield
        s.st_hold = def;   // defender never approaches a station (hold band around the current distance)
        auto mkth = [&](const MsEnemy& r) -> DfThreat
        {
            const bool stn = atk_pad_station(r.pad);
            DfThreat t{r.id, r.d_m, r.d_m, CbV3{r.rel_m[0], r.rel_m[1], r.rel_m[2]}, atk_pad_alive(r.pad, r.hull) ? r.hull : 0, true, !stn && atk_pad_big(r.pad, s.max_hull.count(r.id) ? s.max_hull[r.id] : 0.0)};
            if (stn) { t.station = true; const auto si = g_st_info.find(r.id); t.radius = (si != g_st_info.end() && si->second.radius_m > 0.0) ? si->second.radius_m : 0.0; }
            return t;
        };
        auto atk_aimfire = [&](double dslot, int avoid_id) -> bool
        {
            const MsEnemy* tr = (s.target >= 0 && s.target != avoid_id) ? findrow(s.target) : nullptr;
            if (!tr || !atk_pad_alive(tr->pad, tr->hull)) return false;
            if (tr->d_m > engage + 500.0) return false;   // target not in th_v (junk aim at a far station)
            std::vector<DfThreat> th_a;
            for (const MsEnemy& r : cur)
                if (r.d_m <= engage + 500.0) th_a.push_back(mkth(r));
            const std::vector<DfThreat> th_v = df_black_filter(th_a, s.black, now_s);
            const FtOut fo = ft_engage(sid, s, fe, ae, s.target, s.pick.kept, DF_ENGAGE, th_v, th_a, s.rung, dslot, ft_leash, dt, s.pick.why);
            if (fo.target < 0) { s.target = -1; s.scan_acc = 1e9; }
            return true;
        };

        // 6 ladder (escort ladder, thresholds from the flee value)
        {
            s.thr_calm = s.near_d <= ESC_THREAT_M ? 0.0 : s.thr_calm + dt;
            s.rung_t += dt;
            const bool thr = s.thr_calm < 0.5;
            const bool atkd = att_ship(sid) || (s.target >= 0 && s.d_tgt <= engage);
            const auto ai = g_att_age.find(sid);
            const double cs = ai != g_att_age.end() ? ai->second : ATT_NEVER_S;
            const EscRung nr = esc_ladder(hp, atkd, cs, s.rung, sp, shm, th.evade, th.evade_shield, th.retreat, th.noshield, thr, s.thr_calm, s.rung_t, g_cfg.esc_evade_shield_hull_pct);
            const EscRung want = esc_ladder(hp, atkd, cs, s.rung, sp, shm, th.evade, th.evade_shield, th.retreat, th.noshield, thr, s.thr_calm, 1e9, g_cfg.esc_evade_shield_hull_pct);
            const int dw = want != nr ? 1 : 0;
            if (dw != s.pld_why) { s.pld_why = dw; if (dw) atk_log(sid, STR("ladder hold rung ") + std::to_wstring(static_cast<int>(nr)) + STR(" why=dwell")); }
            if (nr != s.rung)
            {
                static const wchar_t* const nm[] = {STR("CALM"), STR("FIGHT"), STR("EVADE"), STR("RETREAT")};
                atk_log(sid, std::wstring(STR("ladder rung=")) + nm[nr] + STR(" hull=") + std::to_wstring(static_cast<int>(hp)) + STR(" shield=") + std::to_wstring(sc) + STR("/") + std::to_wstring(sm) + STR(" flee=") + std::to_wstring(L.flee));
                if (nr == RUNG_CALM) { esc_fire_stop(sid, s, STR("calm")); s.ev_rot = 0.0; s.ev_stuck = 0; s.ev_dock = false; s.spd_h.clear(); s.ppos = false; }
                s.rung = nr; s.rung_t = 0.0;
            }
            if (s.rung != RUNG_RETREAT) { s.ret_started = false; s.ret_wait = false; s.ret_t = 0.0; }
        }
        if (s.rung == RUNG_RETREAT)
        {   // stop fire / strafe / job, dock once (dock_refuel); the repair hold above keeps it docked until repaired
            if (!atk_aimfire(0.0, -1)) atk_nofire(sid, s, STR("retreat"));   // the guns keep a living target in reach
            const bool ret_due = fl_retreat_retry_due(s.ret_t, dt, ret_period, job_running(sid), settled) && s.ret_wait;
            if (!s.ret_started || ret_due) retreat_send(STR("ESCORT retreat"));   // first send, or a re-send every dock_retry_seconds
            atk_state(sid, s, AS_RETREAT, STR("rung"));
            atk_note(sid, s, STR("retreating: docking"));
            return;
        }

        // 7 evade: hull below the evade threshold: no fire, fly away from the nearest threat
        double d_anchor = 1e12;
        CbV3 anchor_rel{};
        if (s.have_home && s.home.sys == fe.sys)
        {
            d_anchor = abs_dist_m(fe.ch, fe.loc_raw, s.home.ch, s.home.loc, g_raw_per_m, DOCK_CHUNK_M);
            double hab[3]; dock_abs_m(s.home.ch, s.home.loc, hab);
            anchor_rel = CbV3{hab[0] - ae[0], hab[1] - ae[1], hab[2] - ae[2]};
        }
        if (s.rung == RUNG_EVADE)
        {
            if (!atk_aimfire(hold ? d_anchor : 0.0, -1)) atk_nofire(sid, s, STR("evade"));
            if (s.ev_dock) { atk_note(sid, s, STR("evade stuck: docking")); return; }
            s.spd_acc += dt;
            if (s.spd_acc >= 1.0)
            {
                if (s.ppos) { s.spd_h.push_back(abs_dist_m(fe.ch, fe.loc_raw, s.pch, s.ploc, g_raw_per_m, DOCK_CHUNK_M) / s.spd_acc); if (s.spd_h.size() > 6) s.spd_h.erase(s.spd_h.begin()); }
                std::copy(fe.ch, fe.ch + 3, s.pch); std::copy(fe.loc_raw, fe.loc_raw + 3, s.ploc); s.ppos = true; s.spd_acc = 0.0;
                if (speed_stuck(s.spd_h))
                {
                    s.spd_h.clear(); ++s.ev_stuck;
                    atk_log(sid, STR("evade standing still n=") + std::to_wstring(s.ev_stuck));
                    if (s.ev_stuck >= 2)
                    {   // stuck twice: stop evading on foot, dock (RETREAT-like); no orbit
                        s.ev_stuck = 0; s.ev_dock = true;
                        if (s.job && mv_active(sid)) mv_cancel(sid);
                        s.job = false;
                        const std::wstring rr = act_dock(sid, "dock_refuel", -1);
                        log_line(STR("ESCORT evade_stuck_dock ship=") + std::to_wstring(sid) + STR(" dock_refuel -> ") + rr);
                        atk_state(sid, s, AS_RETREAT, STR("evade stuck"));
                        atk_note(sid, s, STR("evade stuck: docking"));
                        return;
                    }
                }
            }
            MsEnemy er[DF_MAX_ROWS];
            const int ne = ms_enemies_near(sid, ESC_THREAT_M, er, DF_MAX_ROWS);
            int bi = -1;
            for (int i = 0; i < ne && i < DF_MAX_ROWS; ++i) if (atk_pad_alive(er[i].pad, er[i].hull) && (bi < 0 || er[i].d_m < er[bi].d_m)) bi = i;
            if (bi < 0) { atk_note(sid, s, STR("evading: no threat known")); return; }
            const CbV3 rel{er[bi].rel_m[0], er[bi].rel_m[1], er[bi].rel_m[2]};
            const bool lim = (def || hold) && s.have_home && s.home.sys == fe.sys;   // hold: the evade point stays inside the hold leash around home
            // straight flee: goal opposite the threat, past the threat ring (no orbit, the old rotating goal could sit still forever)
            const double away = std::max(ESC_THREAT_M + 500.0 - cb_len(rel), 600.0);
            CbV3 eo = cb_len(rel) < 1e-9 ? CbV3{away, 0.0, 0.0} : cb_mul(cb_unit(rel), -away);
            if (lim) { const CbV3 cc = cb_sub(eo, anchor_rel); const double l = cb_len(cc); if (l > ft_leash) eo = cb_add(anchor_rel, cb_mul(cc, ft_leash / l)); }
            const double eoff[3] = {eo.x, eo.y, eo.z};
            PtTarget pt; dock_add_m(fe.ch, fe.loc_raw, eoff, pt.ch, pt.loc); pt.sys = fe.sys;
            atk_go(sid, s, pt, ESC_STOP_M);
            { static std::map<int, ULONGLONG> last_ev; ULONGLONG& le = last_ev[sid]; if (pnow - le >= 2000) { le = pnow; log_line(STR("PROBE atk_evade ship=") + std::to_wstring(sid) + STR(" thr_d=") + std::to_wstring(static_cast<int>(er[bi].d_m)) + STR(" goal_d=") + std::to_wstring(static_cast<int>(cb_len(eo))) + STR(" job=") + std::to_wstring(s.job ? 1 : 0) + STR(" mv=") + std::to_wstring(mv_active(sid) ? 1 : 0) + STR(" stuck=") + std::to_wstring(s.ev_stuck)); } }
            atk_note(sid, s, STR("evading"));
            return;
        }
        s.spd_h.clear(); s.ppos = false; s.spd_acc = 0.0; s.ev_rot = 0.0; s.ev_stuck = 0; s.ev_dock = false;

        // 8 state machine
        if (d_ret && s.ast == AS_IDLE && s.target < 0 && d_anchor > 2.0 * home_m) atk_state(sid, s, AS_RETURN, STR("to anchor"));
        if (mis)
        {
            AtkMissionIn mi{s.ms, s.m_insec, s.m_stl + s.m_shl, s.m_scan_ok, s.have_home && s.home.sys == fe.sys && d_anchor <= ATK_HOME_M, L.after != 0, docked, want_dock};   // defend / stay finish in place; return to dock finishes docked
            const AtkMissionSt nm = atk_mission_step(mi);
            s.m_scan_ok = false;   // a scan counts once
            s.sw.swept_clear = false;   // the next clear needs a fresh sweep
            if (nm != s.ms)
            {
                if (s.ms == AM_FIGHT && (nm == AM_RETURN || nm == AM_DONE))
                {   // ATK clear: the scan that ended the fight (not rate limited, once per transition)
                    log_line(atk_arr_line(L"clear", sid, L.sector, s.ar_ss, s.m_insec, g_atk_secs.size(), s.ar.rc, s.ar.tot, s.ar.sec, s.ar.sh, s.ar.st, s.ar.d_area, s.ar.d_dead, s.ar.near_m, s.m_stl + s.m_shl, s.m_hold_ok, atk_hold_kind(sid, s.cube)));
                    for (const AtkEn& e : s.ar_en) log_line(atk_enemy_line(L"clear", sid, e, static_cast<unsigned long long>(GetTickCount64())));
                }
                static const wchar_t* const mn[] = {STR("GO"), STR("FIGHT"), STR("RETURN"), STR("DONE")};
                atk_log(sid, std::wstring(STR("mission ")) + mn[s.ms] + STR("->") + mn[nm] + STR(" left=") + std::to_wstring(s.m_stl + s.m_shl));
                s.ms = nm;
                if (nm == AM_DONE && L.after == 1) s.m_swap = true;   // atk_tick makes it a defender after the job loop
            }
            const std::pair<int, int> shown = atk_secleft_show(g_atk_secleft, L.sector, static_cast<uint64_t>(GetTickCount64()), 5000, s.m_stl, s.m_shl);
            s.m_text = atk_mission_text(s.ms, L.sector, shown.first, s.st_total, shown.second);
            if (s.sw.ph == SW_SETTLE && (s.ms == AM_GO || s.ms == AM_FIGHT)) s.m_text = "Sweeping sector (ring " + std::to_string(s.sw.k) + "/" + std::to_string(s.sw_kmax) + ")";
            if (want_dock && s.ms == AM_DONE) s.m_text = (docked && std::find(eff_cfg(sid).park_docks.begin(), eff_cfg(sid).park_docks.end(), net_docked_at(sid, ship)) != eff_cfg(sid).park_docks.end()) ? "Parked" : (docked ? "Docked" : "Floating at home");
            if (s.ms == AM_RETURN && s.target < 0 && s.ast != AS_RETURN && s.ast != AS_RETREAT) atk_state(sid, s, AS_RETURN, STR("mission"));
        }
        AtkIn in{};
        in.st = s.ast; in.target = s.target; in.d_target = s.target >= 0 ? s.d_tgt : 0.0;
        in.d_anchor = d_anchor; in.has_anchor = anc_step && s.have_home && s.home.sys == fe.sys;
        in.leash_m = st_leash;
        in.home_m = (want_dock && s.ms == AM_RETURN) ? -1.0 : home_m;   // return to dock never ends at home: the dock job does

        in.engage_m = engage; in.warp_min_m = warp_thr;
        in.rung = s.rung; in.avoid = s.pick.avoid; in.idle_mode = L.idle;
        in.hunt = atk_mission_hunting(mis, s.ms);
        const AtkOut o = atk_step(in);
        if (in.hunt && in.target < 0 && (s.ast == AS_APPROACH || s.ast == AS_FIGHT) && pnow - s.lost_log_ms >= 2000)
        {
            s.lost_log_ms = pnow; int ar_n = 0; for (const AtkRow& a : s.arows) if (a.alive && a.in_area) ++ar_n;
            std::set<int> blx; for (const auto& kv : s.black) blx.insert(kv.first);
            log_line(STR("ATK approach_lost ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(s.prev_tgt) + STR(" rows=") + std::to_wstring(s.arows.size()) + STR(" in_area=") + std::to_wstring(ar_n) + STR(" d_tgt=") + std::to_wstring(static_cast<int>(s.prev_d)) + STR(" scan_rc=") + std::to_wstring(s.ar.rc) + STR(" self_sec=") + std::to_wstring(s.ar_ss) + STR(" want=") + std::to_wstring(L.sector) + STR(" ms=") + std::to_wstring(static_cast<int>(s.ms)) + STR(" why=") + widen(atk_lost_why(s.arows, s.prev_tgt, blx)));
        }
        if (o.st != s.ast)
            atk_state(sid, s, o.st, o.drop_target ? STR("leash") : in.target >= 0 ? STR("target") : STR("no target"));
        if (o.drop_target) { s.target = -1; s.scan_acc = 1e9; atk_nofire(sid, s, STR("drop")); }
        if (s.ast != AS_FIGHT) atk_nofire(sid, s, STR("not_fight"));

        // 9 avoid: a big enemy we cannot take is near: flee (aim + fire only at another living target in reach)
        if (s.pick.avoid)
        {
            const MsEnemy* ar = findrow(s.pick.avoid_id);
            if (ar)
            {
                const CbV3 rel{ar->rel_m[0], ar->rel_m[1], ar->rel_m[2]};
                const CbV3 eo = esc_evade_goal(rel, static_cast<double>(g_cfg.atk_big_avoid_m), 20.0);
                const double eoff[3] = {eo.x, eo.y, eo.z};
                PtTarget pt; dock_add_m(fe.ch, fe.loc_raw, eoff, pt.ch, pt.loc); pt.sys = fe.sys;
                if (s.pick.avoid_id != s.la_id || pnow - s.la_t >= 5000)
                {
                    s.la_id = s.pick.avoid_id; s.la_t = pnow;
                    double mh = 0; const auto mi = s.max_hull.find(ar->id); if (mi != s.max_hull.end()) mh = mi->second;
                    log_line(STR("PROBE atk_avoid ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(ar->id) + STR(" d=") + std::to_wstring(static_cast<int>(ar->d_m)) + STR(" reach=") + std::to_wstring(g_cfg.atk_big_avoid_m) +
                             STR(" why=big_weak S=") + std::to_wstring(static_cast<int>(s.S)) + STR(" need=") + std::to_wstring(static_cast<int>(mh * g_cfg.atk_big_ratio_pct / 100.0)));
                }
                if (!atk_aimfire(hold ? d_anchor : 0.0, s.pick.avoid_id)) atk_nofire(sid, s, STR("avoid"));   // never at the avoided big enemy
                atk_go(sid, s, pt, ESC_STOP_M);
                atk_note(sid, s, STR("avoiding a big enemy"));
                return;
            }
        }

        if (mis && s.target < 0 && (s.ms == AM_GO || (s.ms == AM_FIGHT && !s.m_insec)))
        {   // no enemy known in the sector yet: fly to the sector centre (defender anchor-3 point rule)
            PtTarget cp; bool okc = false;
            std::set<int> bl;
            df_black_prune(s.black, now_s);
            for (const auto& kv : s.black) bl.insert(kv.first);
            const int ni = atk_nearest_known(s.arows, bl);   // fly to the nearest known enemy's chunk, else the sector centre
            if (ni >= 0 && s.arows[ni].sys > 0) { cp.sys = s.arows[ni].sys; std::copy(s.arows[ni].ch, s.arows[ni].ch + 3, cp.ch); cp.loc[0] = cp.loc[1] = cp.loc[2] = 0.0; okc = true; }
            else for (const SecInfo& e : g_atk_secs)
                if (e.id == L.sector) { cp.sys = e.sys; std::copy(e.ch, e.ch + 3, cp.ch); cp.loc[0] = cp.loc[1] = cp.loc[2] = 0.0; okc = true; break; }
            if (!okc) { atk_quiet(sid, s); atk_note(sid, s, STR("mission: sector unknown")); return; }
            const bool same = cp.sys == fe.sys;
            const double dm = same ? abs_dist_m(fe.ch, fe.loc_raw, cp.ch, cp.loc, g_raw_per_m, DOCK_CHUNK_M) : 1e12;
            if (!same || dm > warp_thr) if (atk_warp(sid, s, ship, cp, same, dm, STR("mission"))) return;
            atk_go(sid, s, cp, ESC_STOP_M);
            atk_note(sid, s, STR("flying to sector ") + std::to_wstring(L.sector));
            return;
        }
        if (mis && s.target < 0 && s.ms == AM_FIGHT) { atk_quiet(sid, s); atk_note(sid, s, STR("sector: waiting for the clear scan")); return; }
        if ((s.ast == AS_RETURN || s.ast == AS_IDLE) && !def && (L.idle == 2 || L.idle == 3) && atk_idle_move(sid, s, fe, ae, L.idle)) return;
        switch (s.ast)
        {
        case AS_FIGHT:
        {
            std::vector<DfThreat> th_all;
            for (const MsEnemy& r : cur)
                if (r.d_m <= engage + 500.0) th_all.push_back(mkth(r));
            const std::vector<DfThreat> th_vis = df_black_filter(th_all, s.black, now_s);
            const FtOut fo = ft_engage(sid, s, fe, ae, s.target, s.pick.kept, DF_ENGAGE, th_vis, th_all, s.rung, hold ? d_anchor : 0.0, ft_leash, dt, s.pick.why);
            if (fo.target < 0) { s.target = -1; s.scan_acc = 1e9; }
            if (s.target != s.lt_tgt || pnow - s.ls_tk >= 5000)
            {
                s.lt_tgt = s.target; s.ls_tk = pnow;
                log_line(STR("PROBE atk ship=") + std::to_wstring(sid) + STR(" st=FIGHT tgt=") + std::to_wstring(s.target) + STR(" d=") + std::to_wstring(static_cast<int>(s.d_tgt)) + STR(" tier=") + std::to_wstring(s.pick.tier) +
                         STR(" big=") + std::to_wstring(bigof(s.target) ? 1 : 0) + STR(" str=") + std::to_wstring(static_cast<int>(s.S)));
            }
            atk_note(sid, s, fo.fmove ? STR("attacking") : STR("attacking: no movement"));
            return;
        }
        case AS_APPROACH:
        {
            const MsEnemy* tr = findrow(s.target);
            if (!tr) { atk_note(sid, s, STR("approach: target row missing")); return; }
            const CbV3 rel{tr->rel_m[0], tr->rel_m[1], tr->rel_m[2]};
            if (s.target != s.lt_tgt || pnow - s.ls_tk >= 5000)
            {
                s.lt_tgt = s.target; s.ls_tk = pnow;
                log_line(STR("PROBE atk ship=") + std::to_wstring(sid) + STR(" st=APPROACH tgt=") + std::to_wstring(s.target) + STR(" d=") + std::to_wstring(static_cast<int>(s.d_tgt)) + STR(" tier=") + std::to_wstring(s.pick.tier) +
                         STR(" big=") + std::to_wstring(bigof(s.target) ? 1 : 0) + STR(" str=") + std::to_wstring(static_cast<int>(s.S)));
            }
            if (o.warp)
            {
                const CbV3 wo = atk_stop_off(rel, ATK_WARP_SHORT_M);
                const double woff[3] = {wo.x, wo.y, wo.z};
                PtTarget wp; dock_add_m(fe.ch, fe.loc_raw, woff, wp.ch, wp.loc); wp.sys = fe.sys;
                if (atk_warp(sid, s, ship, wp, true, s.d_tgt, STR("approach"))) return;
            }
            const CbV3 go = atk_stop_off(rel, engage * 0.8);
            const double goff[3] = {go.x, go.y, go.z};
            PtTarget pt; dock_add_m(fe.ch, fe.loc_raw, goff, pt.ch, pt.loc); pt.sys = fe.sys;
            atk_go(sid, s, pt, ESC_STOP_M);
            atk_note(sid, s, STR("approaching target ") + std::to_wstring(s.target));
            return;
        }
        case AS_RETURN:
        {
            if (!s.have_home) { atk_note(sid, s, STR("return: no home")); return; }
            if (want_dock)
            {   // return to dock: dock_auto flies the ship there (no flight to s.home). Sent again every dock_retry_seconds while not docked and no dock job runs.
                // 'waiting dock' for ATK_DOCK_WAIT_PARK_S in a row -> act_park (Park button path); no park dock either -> keep retrying dock, say so.
                s.m_dk_t += dt;
                if (docked) { s.m_dk_text = "return: docked"; s.m_dk_wait_t = -1.0; }
                else if (s.m_dk_wait_t >= 0.0) s.m_dk_wait_t += dt;
                if (!docked && !job_running(sid) && s.m_dk_t >= static_cast<double>(g_cfg.dock_retry_seconds))
                {
                    s.m_dk_t = 0.0;
                    bool parked = false, no_park = false;
                    if (atk_dock_wait_expired(s.m_dk_wait_t, ATK_DOCK_WAIT_PARK_S))
                    {
                        const std::wstring pr = act_park(sid, -1);
                        atk_log(sid, STR("return park -> ") + pr);
                        const std::string prr = u8(pr);
                        if (pr == STR("error: no parking dock")) no_park = true;
                        else
                        {
                            parked = true;
                            if (fl_act_started(prr)) { s.m_dk_wait_t = -1.0; s.m_dk_text = "return: docks busy, parking"; }
                            else if (pr == STR("waiting dock")) s.m_dk_text = "return: docks busy, parking";
                            else
                            {
                                const std::string why = "return failed: " + fl_reason_text(prr, "park");
                                if (why != s.m_dk_text) reason_push(sid, "park", prr);   // once per distinct refusal
                                s.m_dk_text = why;
                            }
                        }
                    }
                    if (!parked)
                    {
                        if (no_park && s.m_dk_text != ATK_NOPARK_TXT) reason_push(sid, "park", "error: no parking dock");   // once
                        const std::wstring r = act_park(sid, -1);
                        atk_log(sid, STR("return park -> ") + r);
                        const std::string rr = u8(r);
                        if (r == STR("waiting dock"))
                        {
                            if (s.m_dk_wait_t < 0.0) s.m_dk_wait_t = 0.0;   // first 'waiting dock' starts the park clock
                            s.m_dk_text = no_park ? ATK_NOPARK_TXT : "return: dock busy, waiting";
                        }
                        else if (fl_act_started(rr)) { s.m_dk_wait_t = -1.0; s.m_dk_text = "returning to dock"; }
                        else
                        {
                            s.m_dk_wait_t = -1.0;
                            const std::string why = "return failed: " + fl_reason_text(rr, "dock_auto");
                            if (why != s.m_dk_text) reason_push(sid, "dock_auto", rr);   // once per distinct refusal
                            s.m_dk_text = why;
                        }
                    }
                }
                if (!docked) wait_float(sid, dt);   // dock busy: float away from the dock approach, not in front of it
                s.m_text = s.m_dk_text;
                atk_note(sid, s, widen(s.m_dk_text));
                return;
            }
            if (s.home.sys != fe.sys || d_anchor > warp_thr)
                if (atk_warp(sid, s, ship, s.home, s.home.sys == fe.sys, d_anchor, STR("return"))) return;
            atk_go(sid, s, s.home, def ? 100.0 : ESC_STOP_M);
            atk_note(sid, s, STR("returning to the anchor"));
            return;
        }
        default:   // IDLE (and RETREAT, handled above)
            if (def && D->loiter != 0 && atk_loiter(sid, s, fe, ae, D->loiter, lo_r, dt)) return;
            s.lo_have = false;
            atk_quiet(sid, s);
            if (o.do_idle_action && (!want_dock || s.ms == AM_DONE) && !eff_cfg(sid).park_docks.empty())   // return to dock owns its park (AS_RETURN above); no parking dock = float
            {
                const std::wstring r = act_park(sid, -1);
                atk_log(sid, STR("idle park -> ") + r);
            }
            {
                bool any_in = false; int n_st = 0, n_st_in = 0;
                for (const AtkRow& a : s.arows) { if (a.in_area) any_in = true; if (a.station) { ++n_st; if (a.in_area) ++n_st_in; } }
                static std::map<int, ULONGLONG> last_idle_log;   // ATK idle (not PROBE, so it shows without probes): one line per ship per 5 s
                if (pnow - last_idle_log[sid] >= 5000)
                {
                    last_idle_log[sid] = pnow;
                    log_line(STR("ATK idle ship=") + std::to_wstring(sid) + STR(" rows=") + std::to_wstring(s.arows.size()) + STR(" st=") + std::to_wstring(n_st) + STR(" st_in_area=") + std::to_wstring(n_st_in) + STR(" black=") + std::to_wstring(s.black.size()) + STR(" ms=") + std::to_wstring(static_cast<int>(s.ms)) + STR(" target=") + std::to_wstring(s.target));
                }
                if (s.arows.empty() || any_in) atk_note(sid, s, STR("idle"));
                else if (L.search == "sector" && chunk_hold_settling(sid)) atk_note(sid, s, STR("idle: waiting for the sector to load"));
                else if (L.search == "sector") atk_note(sid, s, STR("idle: no known enemy in sector ") + std::to_wstring(L.sector));
                else atk_note(sid, s, STR("idle: no enemies in the search area"));
            }
            return;
        }
    }

    // WHAT: split of attackers on the same station job: job = nearest eligible station (alive, in area, not blacklisted) in the ship's last scan. Group = attackers, defenders (their station rows are already reach-gated) and escorts that registered a station in reach (EscSt.st_reach*), not docked, not retreating, rung CALM or FIGHT.
    //       Keepers (df_split_keepers: floor(n/2) when n >= 2) stay on the station; rebuilt from the previous keepers every tick (stable). PROBE station_split on change only.
    void atk_split_tick()
    {
        const double now_s = static_cast<double>(GetTickCount64()) / 1000.0;
        const ULONGLONG tnow = GetTickCount64();
        std::map<int, std::vector<DfStRow>> grp;
        std::map<int, int> sthull;   // station id -> current hull (finish rule)
        for (const auto& kv : g_atk)
        {
            const AtkSt& s = kv.second;
            if (s.docked_last || s.ast == AS_RETREAT || s.rung == RUNG_EVADE || s.rung == RUNG_RETREAT) continue;
            const AtkRow* job = nullptr;
            for (const AtkRow& a : s.arows)
            {
                if (!a.station || !a.alive || a.hull <= 0 || !a.in_area) continue;
                const auto bi = s.black.find(a.id);
                if (bi != s.black.end() && bi->second > now_s) continue;
                if (!job || a.d_self < job->d_self) job = &a;
            }
            if (job) { grp[job->id].push_back(DfStRow{kv.first, job->d_self}); sthull[job->id] = static_cast<int>(job->hull); }
        }
        for (const auto& kv : g_esc)
        {   // escorts that found a station in weapon reach (registered by the escort block within the last second)
            const EscSt& e = kv.second;
            if (g_atk.count(kv.first) || e.st_reach < 0 || e.st_reach_t == 0 || tnow - e.st_reach_t > 1000 || e.rung == RUNG_EVADE || e.rung == RUNG_RETREAT) continue;
            grp[e.st_reach].push_back(DfStRow{kv.first, e.st_reach_d});
            sthull[e.st_reach] = e.st_reach_hull;
        }
        std::map<int, std::vector<int>> nk;
        static std::map<int, std::wstring> sig, fsig;
        for (const auto& kv : grp)
        {
            const auto pi = g_atk_stkeep.find(kv.first);
            std::vector<int> ks_v = df_split_keepers(kv.second, pi != g_atk_stkeep.end() ? pi->second : std::vector<int>());
            const auto si = g_st_info.find(kv.first);
            const int mx = si != g_st_info.end() ? si->second.max_hull : 0;
            const bool fin = df_station_finish(sthull[kv.first], mx, g_cfg.atk_station_finish_pct);
            if (fin) { ks_v.clear(); for (const DfStRow& r : kv.second) ks_v.push_back(r.id); }   // finish: every ship in reach shoots the station
            nk[kv.first] = ks_v;
            std::wstring ks;
            for (int id : ks_v) ks += (ks.empty() ? STR("") : STR(",")) + std::to_wstring(id);
            const std::wstring sg = std::to_wstring(kv.second.size()) + STR("/") + ks;
            if (sig[kv.first] != sg)
            {
                sig[kv.first] = sg;
                log_line(STR("PROBE station_split station=") + std::to_wstring(kv.first) + STR(" n=") + std::to_wstring(kv.second.size()) + STR(" k=") + std::to_wstring(ks_v.size()) + STR(" keepers=") + ks);
            }
            const std::wstring fg = fin ? sg : STR("");
            if (fsig[kv.first] != fg)
            {
                fsig[kv.first] = fg;
                if (fin) log_line(STR("PROBE station_finish station=") + std::to_wstring(kv.first) + STR(" hp=") + std::to_wstring(sthull[kv.first]) + STR("/") + std::to_wstring(mx) + STR(" ships=") + ks);
            }
        }
        for (auto i = sig.begin(); i != sig.end();) i = grp.count(i->first) ? std::next(i) : sig.erase(i);
        for (auto i = fsig.begin(); i != fsig.end();) i = grp.count(i->first) ? std::next(i) : fsig.erase(i);
        g_atk_stkeep = nk;
    }

    // WHAT: attack tick (cmd_tick, right after escort_tick). atk_on = 0: every attacker is dropped. Otherwise files, protect scan, then each listed, unpaused ship runs under seh_run.
    //       A fault or exception drops the ship and pauses it (escort_on resumes it).
    // WHAT: AttackState.txt for the Lua UI, one row per attacker/defender: sid|A or D|state|note|detail (detail = mission text).
    //       A wanted ship (FleetAttack/FleetDefend line) that is not running yet: sid|A or D|WAITING||. Note chars outside 32..126 and '|' become '?'.
    void atk_write_state()
    {
        static std::string last = "\x01";
        auto clean = [](const std::wstring& w) { std::string o; for (wchar_t ch : w) o += (ch > 31 && ch < 127 && ch != L'|') ? static_cast<char>(ch) : '?'; return o; };
        std::string t;
        std::set<int> seen;
        for (const auto& kv : g_atk)
        {
            seen.insert(kv.first);
            t += std::to_string(kv.first) + "|" + (kv.second.role == 1 ? "D" : "A") + "|" + clean(atk_state_name(kv.second.ast)) + "|" + clean(kv.second.note) + "|" + kv.second.m_text + "\n";
        }
        for (const auto& kv : g_atk_want) if (seen.insert(kv.first).second) t += std::to_string(kv.first) + "|A|WAITING||\n";
        for (const auto& kv : g_def_want) if (seen.insert(kv.first).second) t += std::to_string(kv.first) + "|D|WAITING||\n";
        if (t == last) return;
        last = t;
        try { write_atomic(get_dll_dir() / "AttackState.txt", t); } catch (...) {}
    }

    // WHAT: SOS responder group leaves its answer: each ship gets its own line back, its own anchor and mission restart. The event is kept or closed by the caller.
    void em_release_group(const EmEvent& ev)
    {
        for (int sid : ev.ships)
        {
            g_em_line.erase(sid);
            const auto hi = g_em_home.find(sid);
            const auto gi = g_atk.find(sid);
            if (gi != g_atk.end())
            {
                if (hi != g_em_home.end()) { gi->second.home = hi->second.home; gi->second.have_home = hi->second.have_home; }
                gi->second.m_sig.clear(); gi->second.ms = AM_GO;
            }
            if (hi != g_em_home.end()) g_em_home.erase(hi);
        }
        log_line(STR("SOS return group=") + std::to_wstring(ev.grp) + STR(" emergency=") + std::to_wstring(ev.id));
    }

    // WHAT: SOS responder tick (after atk_prot_tick). 1) free emer groups (lines with emer and grp, not escort/paused/piloted, not already answering). 2) oldest open emergency gets one free group. 3) assigned: group gone -> release; timeout -> give up (hazard stays); sector quiet for sos_clear_quiet_s -> hazard rocks cleared, group returns. 4) g_em_line = synthetic sector mission for every answering ship.
    void em_tick(double dt)
    {
        const double now = static_cast<double>(GetTickCount64()) / 1000.0;
        std::map<int, std::vector<int>> byg;
        for (const auto& kv : g_atk_want)
        {
            const AtkAttackLine& L = kv.second;
            if (!L.emer || L.grp <= 0) continue;
            if (g_esc_want.count(kv.first) || g_esc_paused.count(kv.first) || is_piloted(kv.first)) continue;
            byg[L.grp].push_back(kv.first);
        }
        for (const EmEvent& e : g_em.open) if (e.grp != 0) byg.erase(e.grp);
        std::vector<std::pair<int, std::vector<int>>> fg(byg.begin(), byg.end());
        for (int id : em_assign(g_em, fg, now))
        {
            for (const EmEvent& e : g_em.open)
            {
                if (e.id != id) continue;
                log_line(STR("SOS assigned group=") + std::to_wstring(e.grp) + STR(" emergency=") + std::to_wstring(e.id) + STR(" sector=") + std::to_wstring(e.sector));
                for (int sid : e.ships)
                {
                    const auto gi = g_atk.find(sid);
                    if (gi != g_atk.end()) g_em_home[sid] = EmHome{gi->second.home, gi->second.have_home};
                }
            }
        }
        std::vector<int> ids;
        for (const EmEvent& e : g_em.open) ids.push_back(e.id);
        for (int id : ids)
        {
            EmEvent* ep = nullptr;
            for (EmEvent& e : g_em.open) if (e.id == id) ep = &e;
            if (!ep || ep->grp == 0) continue;
            const EmEvent ev = *ep;
            bool any = false;
            for (int sid : ev.ships) { const auto li = g_atk_want.find(sid); if (li != g_atk_want.end() && li->second.emer) any = true; }
            if (!any) { log_line(STR("SOS release emergency=") + std::to_wstring(id) + STR(" no group left")); em_release(g_em, id); continue; }
            if (em_timed_out(ev, now, g_tun.sos_timeout_s))
            {
                log_line(STR("SOS timeout emergency=") + std::to_wstring(id));
                em_release_group(ev);
                em_close(g_em, id);
                continue;
            }
            const auto sc = g_atk_secleft.find(ev.sector);
            const uint64_t tnow = static_cast<uint64_t>(GetTickCount64());
            bool fresh = sc != g_atk_secleft.end() && tnow - std::get<0>(sc->second) <= 5000;
            bool insec = false;
            for (int sid : ev.ships) { const auto gi = g_atk.find(sid); if (gi != g_atk.end() && gi->second.m_insec) insec = true; }
            const int left = sc != g_atk_secleft.end() ? std::get<1>(sc->second) + std::get<2>(sc->second) : 0;
            if (em_clear_step(*ep, fresh && insec, left, dt, g_tun.sos_clear_quiet_s))
            {
                for (int r : ev.rocks)
                {
                    g_hazard_rocks.erase(r);
                    log_line(STR("SOS clear rock=") + std::to_wstring(r) + STR(" sector=") + std::to_wstring(ev.sector));
                }
                em_release_group(ev);
                em_close(g_em, id);
            }
        }
        g_em_line.clear();
        for (const EmEvent& e : g_em.open)
        {
            if (e.grp == 0) continue;
            for (int sid : e.ships)
            {
                const auto li = g_atk_want.find(sid);
                if (li == g_atk_want.end()) continue;
                AtkAttackLine L = li->second;
                L.search = "sector"; L.sector = e.sector; L.mission = true; L.after = 2; L.warp = true; L.emer = false;
                g_em_line[sid] = L;
            }
        }
    }

    // WHAT: EmergencyState.txt for the UI: `E|<open>|<assigned>|<em_text>`, then `<id>|<sector>|<caller>|<grp or 0>|<age s>|<rocks>` per open event. Written on change only.
    void em_write_state()
    {
        static std::string last = "\x01";   // WHY: sentinel, so the first call always writes (same as atk_write_state)
        const double now = static_cast<double>(GetTickCount64()) / 1000.0;
        int assigned = 0;
        for (const EmEvent& e : g_em.open) if (e.grp != 0) ++assigned;
        std::string t = "E|" + std::to_string(g_em.open.size()) + "|" + std::to_string(assigned) + "|" + em_text(g_em) + "\n";
        for (const EmEvent& e : g_em.open)
            t += std::to_string(e.id) + "|" + std::to_string(e.sector) + "|" + std::to_string(e.caller) + "|" + std::to_string(e.grp) + "|" + std::to_string(static_cast<int>(now - e.t_raise)) + "|" + std::to_string(e.rocks.size()) + "\n";
        if (t == last) return;
        last = t;
        try { write_atomic(get_dll_dir() / "EmergencyState.txt", t); } catch (...) {}
    }

    void atk_tick(double dt)
    {
        static bool hooked = false;
        if (!hooked) { hooked = true; g_atk_any_strafing = &atk_any_strafing; }
        if (g_cfg.atk_on == 0)
        {
            while (!g_atk.empty()) atk_drop(g_atk.begin()->first, STR("atk_on=0"));
            g_atk_want.clear(); g_def_want.clear(); g_atk_text.clear(); g_def_text.clear(); g_atk_synth.clear();
            g_atk_stkeep.clear();
            g_em_line.clear(); g_em_home.clear();
            for (EmEvent& e : g_em.open) { e.grp = 0; e.ships.clear(); e.quiet_t = 0.0; }   // emergencies stay queued
            em_write_state();
            return;
        }
        if (g_cfg.escort_on == 0) { esc_blk_fill(); att_tick(dt); }   // escort_tick does both while escort_on = 1; attackers need the attacked state and the no-go spheres either way
        set_last_step(STR("atk_file"));
        atk_sync_file(dt);
        const RegState wst = reg_state();
        static bool world_was_ready = false;   // WHY: 'ATK world ready' logs at each flip to ready
        static double world_wait_s = 0.0;      // WHY: time spent not ready in this outage
        static bool world_warned = false;      // WHY: the 'waiting for world' line logs once per outage
        if (!mining_world_ready(wst.world_ok, wst.world_wait))
        {
            atk_write_state();   // WHY: like esc_write_state on the escort wait path, the UI must not show the previous session's text
            em_write_state();
            world_wait_s += dt;
            if (world_wait_s >= 30.0 && !world_warned)
            {
                world_warned = true;
                log_line(STR("ATK waiting for world (world_ok=") + std::to_wstring(wst.world_ok ? 1 : 0) + STR(" world_wait=") + std::to_wstring(wst.world_wait ? 1 : 0) + STR(")"));
            }
            world_was_ready = false;
            return;
        }
        world_wait_s = 0.0;
        world_warned = false;
        if (!world_was_ready) { world_was_ready = true; log_line(STR("ATK world ready")); }
        st_refresh(dt);
        bool need_sec = false;
        for (const auto& kv : g_atk_want) if (kv.second.search == "sector" || kv.second.search == "adjacent") need_sec = true;
        for (const auto& kv : g_def_want) if (kv.second.anchor_kind == 3) need_sec = true;
        g_atk_secs_acc += dt;
        if (need_sec && g_atk_secs_acc >= 2.0)
        {
            g_atk_secs_acc = 0.0;
            auto sv = sectors_read();
            if (!sv.empty()) { g_atk_secs = sv; s_secs_empty = 0; }
            else if (!fl_keep_after_miss(++s_secs_empty)) g_atk_secs.clear();   // first empty read = loading: keep the old list; the second in a row is believed
        }
        else if (!need_sec) s_secs_empty = 0;
        atk_prot_tick(dt);
        em_tick(dt);
        atk_split_tick();
        struct Job { int sid; const AtkAttackLine* L; const AtkDefendLine* D; };
        std::vector<Job> jobs;
        for (const auto& kv : g_atk_want) { const auto el = g_em_line.find(kv.first); jobs.push_back({kv.first, el != g_em_line.end() ? &el->second : &kv.second, nullptr}); }
        for (const auto& kv : g_def_want)
        {
            if (g_atk_want.count(kv.first))
            {   // role is exclusive: attack wins over defend
                if (g_atk_dup_logged.insert(kv.first + 1000000000).second) log_line(STR("PROBE ATK ship=") + std::to_wstring(kv.first) + STR(" in FleetAttack.txt and FleetDefend.txt: attack wins, defend line ignored"));
                continue;
            }
            jobs.push_back({kv.first, nullptr, &kv.second});
        }
        const double now_s = GetTickCount64() / 1000.0;
        for (const Job& jb : jobs)
        {
            const int sid = jb.sid;
            if (g_destroyed.count(sid)) continue;
            {   // always on (not PROBE): one line per ship per 10 s, before the escort-wins skip so every assigned ship shows
                static std::map<int, ULONGLONG> last_logged;
                ULONGLONG& lt = last_logged[sid];
                if (GetTickCount64() - lt >= 10000)
                {
                    lt = GetTickCount64();
                    log_line(STR("ATK tick ship=") + std::to_wstring(sid) + STR(" role=") + (jb.D ? STR("defend") : STR("attack")) + STR(" mission=") + std::to_wstring(jb.L && jb.L->mission ? 1 : 0) + STR(" escort=") + std::to_wstring(g_esc_want.count(sid) ? 1 : 0) + STR(" paused=") + std::to_wstring(g_esc_paused.count(sid) ? 1 : 0));
                }
            }
            if (g_esc_want.count(sid))
            {   // role is exclusive: the escort wins
                if (g_atk_dup_logged.insert(sid).second) log_line(STR("PROBE ATK ship=") + std::to_wstring(sid) + STR(" also in FleetEscort.txt: escort wins, attack/defend line ignored"));
                if (g_atk.count(sid)) atk_drop(sid, STR("escort role"));
                continue;
            }
            g_atk_dup_logged.erase(sid);
            if (g_esc_paused.count(sid)) continue;
            if (jb.L)
            {
                const auto gw = g_atk_want.find(sid);
                if (gw != g_atk_want.end() && !atk_has_group(gw->second.grp))
                {
                    if (g_atk.count(sid)) atk_drop(sid, STR("not in a group"));
                    mlog_once(sid, STR("Attacker not in a group: add it to a group first"));
                    continue;
                }
            }
            if (jb.D && !atk_has_group(jb.D->grp))
            {
                if (g_atk.count(sid)) atk_drop(sid, STR("not in a group"));
                mlog_once(sid, STR("Defender not in a group: add it to a group first"));
                continue;
            }
            { const auto f = g_role_fault.find(sid); if (f != g_role_fault.end() && now_s < f->second.second) continue; }
            if (is_piloted(sid)) { if (g_atk.count(sid)) atk_drop(sid, STR("you are piloting it")); continue; }
            const int role = jb.D ? 1 : 0;
            { const auto ex = g_atk.find(sid); if (ex != g_atk.end() && ex->second.role != role) atk_drop(sid, STR("role changed")); }
            AtkSt& s = g_atk[sid];
            s.role = role;
            set_last_step(STR("atk ship=") + std::to_wstring(sid));
            AtkCtx c{sid, &s, jb.L, jb.D, dt};
            s.fight_seen = false; s.stf_ok = false;
            try
            {
                if (!seh_run(atk_step_fn, &c))
                {
                    log_line(STR("PROBE ATK ship=") + std::to_wstring(sid) + STR(" SEH fault, dropped"));
                    atk_drop(sid, STR("fault"));
                    { auto& f = g_role_fault[sid]; ++f.first; const double dl = fl_role_fault_delay(f.first);
                      if (dl > 0) { f.second = now_s + dl; log_line(STR("ATTACK ship=") + std::to_wstring(sid) + STR(" fault ") + std::to_wstring(f.first) + STR(", retry in ") + std::to_wstring(static_cast<int>(dl)) + STR(" s")); }
                      else { g_esc_paused.insert(sid); log_line(STR("ATTACK ship=") + std::to_wstring(sid) + STR(" paused after 3 faults: press Start to resume")); } }
                }
                else { const auto f = g_role_fault.find(sid); if (f != g_role_fault.end() && now_s > f->second.second + 300) g_role_fault.erase(f); }
            }
            catch (...)
            {
                atk_drop(sid, STR("exception"));
                { auto& f = g_role_fault[sid]; ++f.first; const double dl = fl_role_fault_delay(f.first);
                  if (dl > 0) { f.second = now_s + dl; log_line(STR("ATTACK ship=") + std::to_wstring(sid) + STR(" fault ") + std::to_wstring(f.first) + STR(", retry in ") + std::to_wstring(static_cast<int>(dl)) + STR(" s")); }
                  else { g_esc_paused.insert(sid); log_line(STR("ATTACK ship=") + std::to_wstring(sid) + STR(" paused after 3 faults: press Start to resume")); } }
            }
            const auto fit = g_atk.find(sid);   // s may be gone after atk_drop
            if (fit != g_atk.end()) ft_strafe_update(sid, fit->second, dt, g_esc_test_hold.count(sid) != 0 || g_esc_paused.count(sid) != 0);
            if (fit != g_atk.end()) ft_sweep(sid, fit->second, dt, fit->second.rung == RUNG_FIGHT);
        }
        {
            std::vector<int> sw;
            for (const auto& kv : g_atk) if (kv.second.m_swap) sw.push_back(kv.first);
            for (int sid : sw)
            {
                const auto ai = g_atk_want.find(sid);
                const auto gi = g_atk.find(sid);
                if (gi == g_atk.end()) continue;
                gi->second.m_swap = false;
                if (ai == g_atk_want.end()) continue;
                AtkDefendLine D; D.id = sid; D.anchor_kind = 3; D.anchor_id = ai->second.sector; D.flee = ai->second.flee; D.pick = ai->second.pick; D.grp = ai->second.grp;
                g_atk_want.erase(ai);
                g_def_want[sid] = D; g_atk_synth[sid] = D;
                log_line(STR("PROBE ATK ship=") + std::to_wstring(sid) + STR(" mission done: now defender of sector ") + std::to_wstring(D.anchor_id));
            }
        }
        atk_write_state();
        em_write_state();
    }
}
