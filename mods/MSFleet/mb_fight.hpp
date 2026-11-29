// FILE: mods/MSFleet/mb_fight.hpp
// WHAT: shared fight/strafe core for every armed role (escort today, attacker later): FightBase state, fight movement (face job + Throttle band),
//       dodge strafe, fire stop, and ft_engage (the per-tick engage block: target velocity/lead, leash, give-up, fire edge, move/strafe, PROBE lines).
// WHY: one copy of the fight code; roles keep only their own target pick (df_step) and their own state log lines / notes.
// DEPENDS ON: mb_defend.hpp, mb_attacked.hpp, mb_mscore.hpp (ms_strafe*, ms_set_throttle, ms_ship_fire, ms_zero_ship, ms_weapon_range, MsFlight),
//             mb_steer.hpp (move_start, move_goal, mv_active, mv_cancel), mb_dockjob.hpp (dock_add_m, DOCK_CHUNK_M), mb_fleetlogic.hpp (esc_face_need), mb_config.hpp (g_cfg).
// USED BY: mb_escort.hpp (EscSt : FightBase, esc_* wrappers, ft_engage call).
//
// Zone (esc_defend_zone_m): the escort glue passes why_hint="leash" on a break-off and leash_m = df_zone_leash(...); see the zone block in mb_defend.hpp.
// ft_engage CONTRACT (the attacker glue calls it once per tick after its own df_step):
//   in : sid, s (the role's FightBase), fe (flight read of this ship), ae[3] (this ship's absolute position m),
//        target = df_step target, kept = df_step "kept current target", dfstate = df_step state,
//        th_vis = threats the pick saw (blacklist-filtered), th_all = all threats (kill? probe), rung (RUNG_FIGHT = guns/movement allowed),
//        d_leash_m = distance of this ship to the point the leash is measured from (escort: its slot), leash_m = leash radius in m, dt = tick seconds.
//   out: FtOut.target = target after give-up (-1 none), FtOut.fmove = fight movement owns the ship this tick (the role must not run its follow/move job).
//   The caller logs its own fight-state change line and its own status note; the call sets s.df/s.df_t/s.fight_seen/s.stf_ok. The caller runs ft_strafe_update after its step.
//   g_cfg reads inside: esc_fight_range_lo_m / hi_m (throttle band), esc_fight_strafe (strafe_update).
//   LOS hold: a rock on the shooter->target segment (seg_blocker) holds fire; the ship flies to the next approach angle (los_angle_point) until clear.
//   Blacklist only after fight_los_timeout_s blocked with all angles tried. fight_los_hold 0 = off.
#pragma once

#include <algorithm>
#include <climits>
#include <map>
#include <string>
#include <vector>

#include "mb_attacked.hpp"
#include "mb_defend.hpp"
#include "mb_deadrows.hpp"

namespace
{
    // fight/strafe state of one armed ship (role-agnostic part of EscSt)
    struct FightBase
    {
        int cannons = 1;             // cannon-class weapons of this ship for est_shots (TODO: no MSCore export of the weapon count yet; set here when one exists)
        DfBallistics bal;            // learned bullet speed / lifetime / reach of the fire group (ft_bal)
        double shot_period_s = ESC_SHOT_PERIOD_S;   // learned shot period (TimeBetweenShots / sim rate), fallback ESC_SHOT_PERIOD_S
        double dmg_t = 0, dmg_g = 0, dmg_slow = 0, dmg_fast = 0;   // PROBE dmg: hull drop (damage) of the current target / global / per speed class
        bool job = false;            // a move job of the role's AI is running for this ship
        bool firing = false;         // fire is on (MSCore_ship_fire)
        bool ff_held = false;        // friendly-fire hold on: the fire decision kept the guns off for a friendly ship in the line (df_friendly_block, FF_HOLD_EXTRA_M hysteresis)
        bool los_blk = false; ULONGLONG los_ms = 0; double los_blk_s = 0.0, los_att_s = 0.0, los_stk_s = 0.0; int los_att = 0, los_tgt = -1; unsigned los_mask = 0; double los_pt[3]{};   // line-of-fire hold: rock blocks the shot; approach angle index, angles tried (bit mask), point to fly to, timers
        bool fight_seen = false;     // the fight block ran this tick
        DfState df = DF_INSLOT;      // fight state (mb_defend.hpp)
        int df_t = -1;               // enemy id the fight targets (-1 none)
        DfProg prog;                 // per-target progress (give-up)
        std::map<int, double> black; // given-up enemy id -> expiry (s)
        int vt = -1; bool vhave = false; double vp[3] = {0, 0, 0}; CbV3 vel{};   // target velocity: previous absolute position + smoothed m/s
        int ppick = -1, phull = INT_MIN;   // PROBE: last pick, last target hull
        // PROBE state (log on change + heartbeat only)
        int pe_n = -1, pe_id = -1; ULONGLONG pe_t = 0;           // enemies: last n, nearest id, last log tick
        int pf_st = -1, pf_t = -2, pf_fire = -1; ULONGLONG pf_tk = 0;   // fight: last st/tgt/fire, last log tick
        std::wstring pn_why;                                      // fight_none: last reason
        std::vector<ULONGLONG> rs_t, up_t;   // PROBE aim: tick of each move_start/cancel and each in-place goal update (last 1 s)
        double aim_acc = 0.0; bool aim_have = false; double aim_fw[3] = {0, 0, 0};   // PROBE aim: nose at the last sample
        bool vmsc = false;           // target velocity comes from MSCore_enemy_velocity this tick (else position delta)
        double ovp[3] = {0, 0, 0}; bool ovhave = false; CbV3 ovel{};   // own velocity (m/s) from successive absolute positions (retired: bullets never inherit ship velocity, so the lead is target velocity x flight time, strafe weave does not hurt accuracy)
        bool stf_hold = false; int pf_sh = -1;       // strafe aim hold: no new strafe phase this tick / last logged
        double hr_fs_slow = 0, hr_fs_fast = 0; int hr_hits_slow = 0, hr_hits_fast = 0; bool hr_fast = false; double shot_acc = 0, tv_acc = 0; CbV3 tv_v{}; bool tv_have = false;   // per speed class (fire-on s, hits), current class, PROBE shot / tv timers
        double hr_fs_t = 0, hr_fs_g = 0, hr_acc = 0; int hr_hits_t = 0, hr_hits_g = 0; int ea_t = -1;   // hit ratio: fire-on seconds + hull-drop hits per target / global per escort, 5 s timer; target whose enemy_aim was logged
        double unseen_s = 0.0;       // consecutive seconds the fight block was not run while a fight was active (sweep grace)
        std::map<std::wstring, ULONGLONG> rl_t;   // PROBE rate limits by key (fight_reset why, goal_upd, idle_guard, esc_skip)
        double acc_ema = 0.0; CbV3 vprev{}; bool dodge = false;   // target acceleration EMA (m/s^2) + dodge flag
        int ig_thr = 0; bool stf_force = false;   // idle guard: Throttle floor (+-1) for the next move step, force a strafe phase now
        bool facing = false;         // face-in-place job running
        bool tg_gone_on = false;     // the role wants the target-gone reset (escort sets it before ft_engage; attackers keep their own kill handling)
        bool st_hold = false;        // the role never approaches a station target (escort, defender): band = current distance +-50 m, so the face job still aims but no throttle is applied. Attackers in hunt mode leave it false.
        bool resume_pend = false;    // a fight just ended (target gone / recall): the role logs PROBE fight follow_resume when its follow logic runs again
        double pz_ds = 0.0;          // escort distance to its slot at the last live tick (pause detector: the slot moving = world not paused)
        bool paused = false, pz_have = false, pz_fmove = false; int pz_n = 0, pz_t = -1, pz_ticks = 0; double pz_pose[3] = {0, 0, 0}; CbV3 pz_rel{}, pz_v{}; double pz_acc = 0.0, pz_sup_until = 0.0;   // world-paused detection (identical samples) + fmove of the last live tick
        double rot_fw[3] = {0, 0, 0}; bool rot_have = false; double rot_dps = 0.0;   // measured nose rotation (deg/s, EMA per tick)
        double as_best = 1e9, as_t = 0.0, nm_s = 0.0, oor_s = 0.0;   // frozen watchdogs: best lead angle / time without improvement, idle seconds; seconds the target was beyond reach
        // fight movement (face job + Throttle band + strafe): fm_on = we wrote Throttle (zero it on exit), fm_face = the face job is the fight's, fm_out = past the leash (follow takes over)
        bool fm_on = false, fm_face = false, fm_out = false, thr_err = false, pn_drop = false; int thr = 0, pf_thr = 99, pf_sr = 9, pf_su = 9, pf_face = -1;
        double thr_t = 0, thr_ref = 0, fr_fire = 0, fr_tgt = 0, fr_acc = 0;   // Throttle sent / since last change / since last refresh; fire_ratio seconds (guns on, target alive) + log timer
        CbV3 vm_v{}; double vm_p[3] = {0, 0, 0}, vm_acc = 0.0; bool vm_have = false; int vsrc = 0; bool v_agree = true; CbV3 v_cached{}; bool v_cached_have = false;   // measured target velocity (position deltas), validation of the MSCore one
        int fz_n = 0; double fz_t = 0.0, as2_best = 1e9, as2_t = 0.0; CbV3 fz_dir{}; bool fz_dir_have = false;   // frozen escalation per target: trigger count, seconds since the first, ang-not-improving watchdog
        DfMotion mo; EnemyMotion em; DfPred pred; double ae_acc = 0.0, bias_yaw = 0.0, bias_pit = 0.0; bool bias_have = false; int bias_t = -1;   // pass 16: enemy AI state (MSCore_enemy_motion), motion-model prediction, signed aim error rate limit + 5 s running bias
        int stf_dir = 0; double f_reach = 700.0; bool f_fast = false;   // strafe sign against the target circle (0 = weave only); reach / fast class of this tick for the Throttle
        double aim_rel[3] = {0, 0, 0}; bool aim_rel_have = false; int fb_ang = 0, fb_range = 0, fb_none = 0, fb_other = 0, fb_reach = 0, fb_far = 0; double fb_acc = 0.0;   // PROBE aim angular rate, PROBE fire_block counters
        double since_hit_s = 1e9; int pw_on = -1, fb_supp = 0;   // seconds since hull/shield drop of this ship or its group (set by the role before ft_engage), last logged weave state, PROBE fire_suppressed count (5 s)
        DfStrafe stf; bool strafing = false, stf_ok = false, stf_err = false; int sr = 0, su = 0, psr = 9, psu = 9; double st_refresh = 0, stf_cool = 0, stf_ang = 0, stf_d = 0;   // dodge strafe (mb_defend.hpp DfStrafe): plan, held, fight says ok this tick, error logged, held pair, last logged pair, refresh timer, retry pause, ang/d for the log
        double turn_cap_dps = DF_TURN_RATE_INIT_DPS; double turn_s = 0.0;   // S7: learned nose turn capacity (deg/s, kept across targets), turn time the current aim includes (s)
        DfTurnEst turn_est;          // Q2: windowed turn-rate samples (df_turn_est_push / _rate), feeds turn_cap_dps
        CbV3 lag_lead{}, lag_rel{}; bool lag_have = false; int lag_tgt = -1, lag_n = 0, lag_neg = 0; double lag_sum = 0.0;   // Q1 lag probe: lead / rel of the last tick, per-engagement along sums (deg)
    };

    // attacker registry hook: returns true while any attacker holds a dodge strafe (set by the attacker module; cmd_tick keeps MSCore's strafe alive)
    inline bool (*g_atk_any_strafing)() = nullptr;

    // WHAT: stop the dodge strafe of one ship (idempotent): zero it in MSCore and reset the plan.
    void esc_strafe_off(int sid, FightBase& s)
    {
        if (s.strafing) ms_strafe_zero(sid);
        s.strafing = false; s.sr = s.su = 0; s.psr = s.psu = 9; s.st_refresh = 0; s.stf = DfStrafe{};
    }

    // WHAT: after the role's step: strafe (dodge) while the fight held the nose on the target (s.stf_ok), else zero it. Refreshes both axes every 0.25 s.
    //       blocked = the role holds this ship (test hold / emergency stop): strafe off.
    void ft_strafe_update(int sid, FightBase& s, double dt, bool blocked)
    {
        if (s.paused) return;   // world paused: hold the plan, do not advance its timers
        if (s.stf_cool > 0.0) s.stf_cool -= dt;
        if (!s.stf_ok || g_cfg.esc_fight_strafe == 0 || s.stf_cool > 0.0 || blocked) { esc_strafe_off(sid, s); return; }
        int r = 0, u = 0;
        if (s.stf_hold && !s.stf_force && (!s.stf.init || s.stf.t_phase + dt >= s.stf.dur)) { r = u = 0; }   // aim off (esc_strafe_aim_hold): no NEW phase, coast with zero thrust until the aim is back
        else df_strafe_step(s.stf, dt, sid, r, u);
        if (s.stf_dir != 0 && r != 0) r = s.stf_dir;   // fast target: the lateral sign opposes its circle direction (phases still flip per df_strafe_step)
        const bool first = !s.strafing;
        s.st_refresh += dt;
        const bool refresh = s.st_refresh >= 0.25;
        std::wstring err;
        bool ok = true;
        if (first || r != s.sr || refresh) ok = ms_strafe(sid, 0, r, err);
        if (ok && (first || u != s.su || refresh)) ok = ms_strafe(sid, 1, u, err);
        if (!ok)
        {
            if (!s.stf_err) { s.stf_err = true; log_line(STR("PROBE strafe_esc ship=") + std::to_wstring(sid) + STR(" err=") + err); }
            s.strafing = true; esc_strafe_off(sid, s);   // zero what may be held
            s.stf_cool = 5.0;
            return;
        }
        if (refresh) s.st_refresh = 0.0;
        s.strafing = true; s.sr = r; s.su = u;
        if (r != s.psr || u != s.psu)
        {
            s.psr = r; s.psu = u;
            log_line(STR("PROBE strafe_esc ship=") + std::to_wstring(sid) + STR(" right=") + std::to_wstring(r) + STR(" up=") + std::to_wstring(u) + STR(" phase_t=") + std::to_wstring(s.stf.t_phase) +
                     STR(" ang=") + std::to_wstring(static_cast<int>(s.stf_ang)) + STR(" d=") + std::to_wstring(static_cast<int>(s.stf_d)));
        }
    }

    // WHAT: rate limited log (1 per gap_ms per ship per key).
    inline bool ft_rl(FightBase& s, const std::wstring& key, ULONGLONG gap_ms)
    {
        const ULONGLONG n = GetTickCount64();
        ULONGLONG& t = s.rl_t[key];
        if (t != 0 && n - t < gap_ms) return false;
        t = n; return true;
    }
    // WHAT: PROBE fight_reset: the tripwire at every site that resets the fight state (only when something was active; 1 per 2 s per ship per why).
    inline void ft_reset_log(int sid, FightBase& s, const wchar_t* why)
    {
        if (!(s.firing || s.fm_on || s.fm_face || s.strafing || s.df != DF_INSLOT || s.df_t >= 0)) return;
        if (ft_rl(s, std::wstring(STR("reset:")) + why, 2000))
            log_line(STR("PROBE fight_reset ship=") + std::to_wstring(sid) + STR(" why=") + why + STR(" fire=") + std::to_wstring(s.firing ? 1 : 0) + STR(" df=") + std::to_wstring(static_cast<int>(s.df)) + STR(" thr=") + std::to_wstring(s.thr) + STR(" face=") + std::to_wstring(s.fm_face ? 1 : 0));
    }
    // WHAT: leave the fight movement of one ship (idempotent): zero strafe, cancel the fight's face job, zero the Throttle we wrote.
    void esc_fight_move_off(int sid, FightBase& s)
    {
        esc_strafe_off(sid, s);
        if (s.fm_face) { if ((s.facing || !s.job) && mv_active(sid)) { auto bi = g_mvs.find(sid); if (!(bi != g_mvs.end() && bi->second.bub)) mv_cancel(sid); } s.facing = false; s.fm_face = false; }   // also when a failed goal update cleared s.facing: the face job would stay as an unowned move job and block the follow (esc_step 'other move job')
        if (s.fm_on) { std::wstring e; ms_set_throttle(sid, 0, e); s.fm_on = false; }
        s.thr = 0; s.thr_t = 0; s.thr_ref = 0; s.thr_err = false;
    }

    // WHAT: one tick of the fight movement. Nose: track job, no START/STOP hysteresis when esc_fight_face_quick=1 (goal rewritten in place every tick, restarted only when it ended).
    //       esc_fight_face_quick=0 keeps the START/STOP hysteresis (face_rock, mode 0).
    //       Position: Throttle band (df_fight_thr) sent through ms_set_throttle at most every FIGHT_THR_GAP_S, refreshed every 0.25 s (ShipControl zeroes Throttle when a face job ends). Strafe: ft_strafe_update via s.stf_ok.
    void esc_fight_move(int sid, FightBase& s, const MsFlight& fe, CbV3 lrel, double ang, double ang_raw, double dist, double dt, DfBand bd)
    {
        if (s.facing && !mv_active(sid)) { s.facing = false; s.thr_t = 1e9; }   // face job ended: re-apply our Throttle now
        if (s.job && mv_active(sid) && !s.facing) { mv_cancel(sid); s.job = false; ms_zero_ship(sid); }   // a follow job must not run during the fight
        else if (s.job && !mv_active(sid)) s.job = false;
        const double fv[3] = {lrel.x, lrel.y, lrel.z};
        PtTarget fp; dock_add_m(fe.ch, fe.loc_raw, fv, fp.ch, fp.loc); fp.sys = fe.sys;
        if (s.facing)
        {
            const double gvv[3] = {s.vel.x, s.vel.y, s.vel.z};   // lead point velocity (world m/s): ShipControl extrapolates the goal every tick (level 8)
            if (move_goal(sid, fp, 0, false, s.vsrc == 2 ? nullptr : gvv)) s.up_t.push_back(GetTickCount64());   // in-place goal update (counted)
            else { s.facing = false; if (ft_rl(s, STR("goal_upd"), 2000)) log_line(STR("PROBE fight goal_upd ok=0 ship=") + std::to_wstring(sid)); }
        }
        else if (!mv_active(sid) && (g_cfg.esc_fight_face_quick != 0 || esc_face_need(ang, false, FIGHT_FACE_START_DEG, FIGHT_FACE_STOP_DEG)) && move_start(sid, "face_rock", -1, nullptr, &fp, nullptr, 0.0, g_cfg.esc_fight_face_quick != 0 ? 2 : 0) == STR("waiting"))
        { s.facing = true; s.fm_face = true; s.rs_t.push_back(GetTickCount64()); }
        int want = df_fight_thr2(dist, std::min(ang, ang_raw), bd.lo, bd.hi, FIGHT_THR_CAP, s.f_reach, s.f_fast, static_cast<double>(g_cfg.esc_min_dist_m));   // forward at any angle beyond 1.1*hi, else needs the nose near the lead point OR the target
        // line-of-fire hold: throttle from the approach point (lrel), not the target; closer than the minimum distance the target rule (reverse) stays
        if (s.los_blk && (fe.flags & FF_ACTOR_FRAME) && dist >= std::min(static_cast<double>(g_cfg.esc_min_dist_m), s.f_reach))
            want = df_los_thr(cb_len(lrel), cb_angle_deg(CbV3{fe.fw[0], fe.fw[1], fe.fw[2]}, lrel), FIGHT_THR_CAP);
        if (s.ig_thr > 0 && want < 1) want = 1; else if (s.ig_thr < 0 && want > -1) want = -1;   // idle guard floor
        s.thr_t += dt; s.thr_ref += dt;
        if ((want != s.thr && s.thr_t >= FIGHT_THR_GAP_S) || s.thr_ref >= 0.25 || s.thr_t >= 1e8)
        {
            std::wstring e;
            if (ms_set_throttle(sid, want, e)) { s.thr = want; s.fm_on = true; }
            else if (!s.thr_err) { s.thr_err = true; log_line(STR("PROBE fight thr_err ship=") + std::to_wstring(sid) + STR(" err=") + e); }
            s.thr_t = 0; s.thr_ref = 0;
        }
    }

    // WHAT: learned ballistics of one ship (0.1 s cache per sid): ms_ship_guns first (it samples the sim rate), then ms_sim_rate; df_ballistics picks learned -> last good -> INI.
    DfBalState g_bal_state;
    DfBallistics ft_bal(int sid)
    {
        struct BalC { bool have = false; ULONGLONG at = 0; DfBallistics v; };
        static std::map<int, BalC> cache;
        const ULONGLONG now = GetTickCount64();
        BalC& c = cache[sid];
        if (c.have && now - c.at < 100) return c.v;
        MsGuns g;
        const bool hg = ms_ship_guns(sid, g);
        double tps = 0.0, age = 0.0; int n = 0;
        const bool ht = ms_sim_rate(tps, n, age);
        c.v = df_ballistics(ht, tps, age, hg, g.speed_mpf, g.life_frames, g.tbs_frames, static_cast<double>(g_cfg.esc_bullet_mps), g_cfg.esc_bullet_learn != 0, g_bal_state);
        c.v.cannons = hg ? g.n : 0;
        c.at = now; c.have = true;
        return c.v;
    }

    // WHAT: PROBE fight hit_ratio: shots = fire-on seconds / learned shot period (s.shot_period_s), hits = hull-drop events while firing; per target (cumulative) and global per escort.
    void ft_hr_log(int sid, const FightBase& s, int tgt, const wchar_t* why)
    {
        {   // damage-based estimate: hits = hull drop / bullet damage, shots = fire-on s * 12 * cannons
            const double eh = df_est_hits(s.dmg_t, DF_BULLET_DMG), es = df_est_shots(s.hr_fs_t, s.cannons, s.shot_period_s);
            log_line(STR("PROBE fight dmg ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(tgt) + STR(" dmg_total=") + std::to_wstring(static_cast<int>(s.dmg_t)) + STR(" dmg_per_s=") + std::to_wstring(static_cast<int>(s.hr_fs_t > 0.0 ? s.dmg_t / s.hr_fs_t : 0.0)) +
                     STR(" est_hits=") + std::to_wstring(static_cast<int>(eh)) + STR(" est_shots=") + std::to_wstring(static_cast<int>(es)) + STR(" acc=") + std::to_wstring(static_cast<int>(df_acc_pct(eh, es))) + STR("% cannons=") + std::to_wstring(s.cannons) + STR(" dmg_per_hit=") + std::to_wstring(DF_BULLET_DMG) +
                     STR(" g_dmg_slow=") + std::to_wstring(static_cast<int>(s.dmg_slow)) + STR(" g_dmg_fast=") + std::to_wstring(static_cast<int>(s.dmg_fast)) + STR(" g_dmg=") + std::to_wstring(static_cast<int>(s.dmg_g)) + STR(" why=") + why);
        }
        log_line(STR("PROBE fight hit_ratio ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(tgt) + STR(" fast=") + std::to_wstring(s.hr_fast ? 1 : 0) + STR(" samples=") + std::to_wstring(static_cast<int>(df_shots(s.hr_fs_t, s.shot_period_s))) +
                 STR(" hull_events=") + std::to_wstring(s.hr_hits_t) + STR(" ratio=") + std::to_wstring(static_cast<int>(df_hit_pct(s.hr_fs_t, s.hr_hits_t))) + STR("% g_samples=") + std::to_wstring(static_cast<int>(df_shots(s.hr_fs_g, s.shot_period_s))) +
                 STR(" g_hull_events=") + std::to_wstring(s.hr_hits_g) + STR(" g_ratio=") + std::to_wstring(static_cast<int>(df_hit_pct(s.hr_fs_g, s.hr_hits_g))) + STR("% g_slow_samples=") + std::to_wstring(static_cast<int>(df_shots(s.hr_fs_slow, s.shot_period_s))) + STR(" g_slow_hits=") + std::to_wstring(s.hr_hits_slow) + STR(" g_fast_samples=") + std::to_wstring(static_cast<int>(df_shots(s.hr_fs_fast, s.shot_period_s))) + STR(" g_fast_hits=") + std::to_wstring(s.hr_hits_fast) +
                 STR(" lag_n=") + std::to_wstring(s.lag_n) + STR(" lag_mean=") + std::to_wstring(s.lag_n > 0 ? s.lag_sum / s.lag_n : 0.0) + STR(" lag_pct=") + std::to_wstring(static_cast<int>(s.lag_n > 0 ? 100.0 * s.lag_neg / s.lag_n : 0.0)) +
                 STR(" why=") + why);
    }
    // WHAT: close the per-target hit counters (log when we fired at it).
    void ft_hr_close(int sid, FightBase& s, int tgt, const wchar_t* why)
    {
        if (tgt >= 0 && s.hr_fs_t > 0.0) ft_hr_log(sid, s, tgt, why);
        s.hr_fs_t = 0; s.hr_hits_t = 0; s.hr_acc = 0; s.dmg_t = 0;
        s.lag_n = 0; s.lag_neg = 0; s.lag_sum = 0.0;
    }

    // friendly-fire snapshot of the live ships: ONE shared read per FF_REFRESH_MS (not per shooter). Absolute position, docked, smoothed velocity, radius.
    struct FfShip { double p[3]{}; ULONGLONG t = 0; CbV3 v{}; bool vhave = false, ok = false, docked = false; int sys = 0; double r = FF_MIN_R_M; bool rd = false; };
    inline std::map<int, FfShip> g_ff;
    inline ULONGLONG g_ff_at = 0;
    constexpr ULONGLONG FF_REFRESH_MS = 200;
    constexpr double FF_RANGE_M = 1500.0;   // friendly ships farther than this from the shooter are not checked
    constexpr double FF_JUMP_M = 1000.0;    // a position jump this big between two reads (warp, teleport): velocity restarts

    // WHAT: refresh the snapshot when FF_REFRESH_MS passed: pose (FL_POSE), docked (ship_docked), velocity (position delta, EMA 0.5), radius once per ship (FL_STATE CollisionRadius, floor FF_MIN_R_M).
    void ff_refresh(ULONGLONG now)
    {
        if (g_ff_at != 0 && now - g_ff_at < FF_REFRESH_MS) return;
        g_ff_at = now;
        for (auto it = g_ff.begin(); it != g_ff.end();) it = std::find(g_scan_ids.begin(), g_scan_ids.end(), it->first) == g_scan_ids.end() ? g_ff.erase(it) : std::next(it);
        for (int id : g_scan_ids)
        {
            FfShip& f = g_ff[id];
            MsFlight pf;
            if (ms_flight_read(id, FL_POSE, pf) != 1 || !(pf.flags & FF_OBJ_POSE) || pf.sys <= 0) { f.ok = false; f.t = 0; f.vhave = false; f.v = CbV3{}; continue; }
            double q[3];
            dock_abs_m(pf.ch, pf.loc_raw, q);
            if (f.t == 0) { f.v = CbV3{}; f.vhave = false; }
            else if (now > f.t)
            {
                const CbV3 dp{q[0] - f.p[0], q[1] - f.p[1], q[2] - f.p[2]};
                if (cb_len(dp) > FF_JUMP_M) { f.v = CbV3{}; f.vhave = false; }
                else { const CbV3 nv = cb_mul(dp, 1000.0 / static_cast<double>(now - f.t)); f.v = f.vhave ? df_vel_smooth(f.v, nv, 0.5) : nv; f.vhave = true; }
            }
            std::copy(q, q + 3, f.p); f.t = now; f.ok = true; f.sys = pf.sys;
            UObject* sh = find_by_id(STR("DMSPlayerShipObject"), id);
            f.docked = alive(sh) && ship_docked(sh);
            if (!f.rd)
            {
                MsFlight st;
                if (ms_flight_read(id, FL_STATE, st) == 1 && (st.flags & FF_COLL))
                {
                    const double raw_r = static_cast<double>(st.coll_radius_raw) / 65536.0;
                    f.r = std::max(FF_MIN_R_M, raw_r); f.rd = true;
                    log_line(STR("PROBE ff_radius ship=") + std::to_wstring(id) + STR(" r=") + std::to_wstring(f.r) + STR(" src=") + (raw_r >= FF_MIN_R_M ? STR("coll") : STR("min")));
                }
            }
        }
    }

    // WHAT: friendly ships that can be in the line of fire of shooter sid: other ships of the same system, not docked, within FF_RANGE_M.
    //       rel = position extrapolated to now (v x age) minus the shooter's absolute position ae.
    std::vector<DfFriend> ff_list(int sid, const MsFlight& fe, const double ae[3], ULONGLONG now)
    {
        std::vector<DfFriend> o;
        for (const auto& kv : g_ff)
        {
            const FfShip& f = kv.second;
            if (kv.first == sid || !f.ok || f.docked || f.sys != fe.sys) continue;
            const double age = now > f.t ? static_cast<double>(now - f.t) / 1000.0 : 0.0;
            const CbV3 pos{f.p[0] + f.v.x * age, f.p[1] + f.v.y * age, f.p[2] + f.v.z * age};
            const CbV3 rel = cb_sub(pos, CbV3{ae[0], ae[1], ae[2]});
            if (cb_len(rel) > FF_RANGE_M) continue;
            DfFriend d; d.id = kv.first; d.rel = rel; d.vel = f.v; d.r = f.r;
            o.push_back(d);
        }
        return o;
    }

    // WHAT: fire off and reset the fight state of one ship (idempotent).
    void esc_fire_stop(int sid, FightBase& s, const wchar_t* why = STR("unspecified"))
    {
        ft_reset_log(sid, s, why);
        ft_hr_close(sid, s, s.vt, STR("stop")); s.ovhave = false; s.ovel = CbV3{}; s.vmsc = false; s.ea_t = -1;
        esc_fight_move_off(sid, s);
        s.fr_fire = s.fr_tgt = s.fr_acc = 0; s.fm_out = false; s.mo = DfMotion{}; s.em = EnemyMotion{}; s.pred = DfPred{}; s.bias_have = false;
        if (s.firing) { ms_ship_fire(sid, false); s.firing = false; }
        s.ff_held = false;
        s.los_blk = false; s.los_ms = 0; s.los_blk_s = 0.0; s.los_att = 0; s.los_mask = 0; s.los_att_s = 0.0; s.los_tgt = -1; s.los_pt[0] = s.los_pt[1] = s.los_pt[2] = 0.0;
        s.df = DF_INSLOT; s.df_t = -1;
        s.prog = DfProg{}; s.vt = -1; s.vhave = false; s.vel = CbV3{}; s.phull = INT_MIN; s.acc_ema = 0.0; s.dodge = false; s.ig_thr = 0; s.stf_force = false; s.unseen_s = 0.0;
        s.paused = false; s.pz_have = false; s.pz_n = 0; s.pz_t = -1; s.pz_ticks = 0; s.pz_acc = 0.0; s.pz_sup_until = 0.0; s.rot_have = false; s.rot_dps = 0.0; s.as_best = 1e9; s.as_t = 0.0; s.nm_s = 0.0; s.oor_s = 0.0; s.turn_s = 0.0;
    }

    // WHAT: end-of-tick sweep of an armed role: a fight that was active but not run this tick is reset only after DF grace seconds of consecutive skips (a one-tick early return never resets).
    //       why: sweep_rung when the ladder left FIGHT, else sweep_skip.
    inline void ft_sweep(int sid, FightBase& s, double dt, bool rung_fight)
    {
        const bool active = s.firing || s.df != DF_INSLOT || s.fm_on || s.fm_face;
        if (df_sweep_reset(s.fight_seen, active, s.unseen_s, dt)) esc_fire_stop(sid, s, rung_fight ? STR("sweep_skip") : STR("sweep_rung"));
    }

    struct FtOut { int target; bool fmove; };

    // WHAT: the engage block of one tick (see the contract in the file header). Body = the former escort block, unchanged.
    FtOut ft_engage(int sid, FightBase& s, const MsFlight& fe, const double ae[3], int target, bool kept, int dfstate, const std::vector<DfThreat>& th_vis, const std::vector<DfThreat>& th_all,
                    EscRung rung, double d_leash_m, double leash_m, double dt, const char* why_hint = nullptr)
    {
        const double dslot0 = d_leash_m;
        const double now_s = static_cast<double>(GetTickCount64()) / 1000.0;
        const ULONGLONG pnow = GetTickCount64();
        const int prev_t = s.df_t;
        // kill?: d = last known distance from the escort, after_s = seconds engaged on it. Logged once per kill by whichever path (target_gone / pick switch) sees it first, BEFORE the fight state is reset.
        auto kill_log = [&]() {
            const double dk = s.vhave ? std::sqrt((s.vp[0] - ae[0]) * (s.vp[0] - ae[0]) + (s.vp[1] - ae[1]) * (s.vp[1] - ae[1]) + (s.vp[2] - ae[2]) * (s.vp[2] - ae[2])) : -1.0;
            log_line(dr_kill_line(prev_t, static_cast<int>(dk), static_cast<int>(s.prog.engaged)));
            if (s.phull != INT_MIN && s.phull > 0 && s.vt == prev_t) { s.dmg_t += s.phull; s.dmg_g += s.phull; (s.hr_fast ? s.dmg_fast : s.dmg_slow) += s.phull; s.phull = 0; }   // the final drop to 0 (row already gone) is real damage
            log_line(STR("PROBE fight kill_time_s ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(prev_t) + STR(" t_s=") + std::to_wstring(static_cast<int>(s.prog.engaged)) + STR(" dmg_total=") + std::to_wstring(static_cast<int>(s.dmg_t)) + STR(" est_hits=") + std::to_wstring(static_cast<int>(df_est_hits(s.dmg_t, DF_BULLET_DMG))));
        };
        s.fight_seen = true;
        if (s.tg_gone_on && prev_t >= 0 && target != prev_t)
        {   // TARGET GONE (stolen kill / removed / invalid): the pick dropped the old target; end its fight now so no state depends on it (strafe, throttle, face job, fire, df INSLOT, prog, velocity)
            DfGone gw = df_target_gone(th_all, prev_t, 1e9);
            // absent_s = 1e9: th_all holds every row read this tick, a missing id is gone now (stricter than the 0.5 s default of the pure function)
            if (gw == DFG_ABSENT && g_dr_dead.count(prev_t)) gw = DFG_HULL0;   // the row was dropped as a corpse (Health 0): a kill / stolen kill, not a vanish
            if (gw != DFG_NONE)
            {
                if ((gw == DFG_HULL0 || gw == DFG_ABSENT) && s.prog.tgt == prev_t && s.prog.fired) kill_log();   // esc_fire_stop below resets s.prog: the later kill? block would never see it
                log_line(STR("PROBE fight target_gone ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(prev_t) + STR(" why=") + widen(df_gone_why(gw)));
                esc_fire_stop(sid, s, STR("target_gone"));
                if (target < 0) { s.resume_pend = true; s.fight_seen = true; return {-1, false}; }
            }
        }
        CbV3 rel{}; int thull = 1; bool tbig = false; bool tstat = false; double trad = 0.0;
        for (const DfThreat& t : th_vis) if (t.id == target) { rel = t.rel; thull = t.hull; tbig = t.big; tstat = t.station; trad = t.radius; }
        {   // world pause: escort pose, target rel and target velocity identical for DF_PAUSE_TICKS ticks -> hold everything (no timers, no counters, face job and targets kept)
            CbV3 vraw{};
            if (target >= 0 && !tstat)
            {
                double mv[3];
                if (ms_enemy_velocity(target, mv)) vraw = CbV3{mv[0], mv[1], mv[2]};
                else if (s.vhave && dt > 0.01) vraw = CbV3{(ae[0] + rel.x - s.vp[0]) / dt, (ae[1] + rel.y - s.vp[1]) / dt, (ae[2] + rel.z - s.vp[2]) / dt};
            }
            int pn = 0; bool pz = false;
            if (target >= 0 && s.pz_have && s.pz_t == target) { pn = s.pz_n; pz = df_paused_update(s.pz_pose, ae, s.pz_rel, rel, pn, s.pz_v, vraw, s.pz_ds, dslot0); }
            if (pz && !df_pause_may_count(s.los_blk, s.stf_d, s.f_reach, s.thr != 0 || s.sr != 0 || s.su != 0, now_s < s.pz_sup_until)) pz = false;   // Fix 1a: LOS hold is not a pause; 1d: out of reach or commanding move is not a pause (stf_d/f_reach/thr/sr/su = last tick); 1b: no re-detection after a cap release
            s.pz_ds = dslot0; s.pz_n = pn; s.pz_t = target; s.pz_have = target >= 0; std::copy(ae, ae + 3, s.pz_pose); s.pz_rel = rel; s.pz_v = vraw;
            if (pz) ++s.pz_ticks;
            if (df_pause_cap_update(s.pz_acc, s.paused, dt) && pz)   // Fix 1b: paused > DF_PAUSE_CAP_S: force the pause off, clear the detector, suppress re-detection
            {
                pz = false; s.pz_have = false; s.pz_n = 0; s.pz_ticks = 0; s.pz_sup_until = now_s + DF_PAUSE_SUPPRESS_S;
                log_line(STR("PROBE fight pause_cap ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target));
            }
            if (pz != s.paused)
            {
                s.paused = pz;
                log_line(STR("PROBE fight paused ship=") + std::to_wstring(sid) + STR(" ticks=") + std::to_wstring(pz ? s.pz_ticks : s.pz_ticks) + STR(" ev=") + (pz ? STR("enter") : STR("exit")) + STR(" tgt=") + std::to_wstring(target));
                if (!pz) s.pz_ticks = 0;
            }
            if (pz && target >= 0) { ++s.fb_supp; if (ft_rl(s, STR("supp:pause"), 1000)) log_line(STR("PROBE fire_suppressed ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" why=pause ang=-1 d=") + std::to_wstring(static_cast<int>(cb_len(rel)))); }
            if (pz) return {target, s.pz_fmove && target >= 0};   // never fight movement without a target
        }
        if (prev_t >= 0 && target != prev_t)
        {   // sticky target switched: log why, reset the phase timers, retarget the face job
            std::wstring w = widen(why_hint ? why_hint : "none");
            const auto bi = s.black.find(prev_t);
            if (bi != s.black.end() && bi->second > now_s && w != STR("leash")) w = STR("blacklist");
            log_line(STR("PROBE fight target_switch ship=") + std::to_wstring(sid) + STR(" old=") + std::to_wstring(prev_t) + STR(" new=") + std::to_wstring(target) + STR(" why=") + w);
            s.nm_s = 0.0; s.as_t = 0.0; s.as_best = 1e9; s.oor_s = 0.0;
            if (s.facing && mv_active(sid)) mv_cancel(sid);
            s.facing = false; s.thr_t = 1e9;
        }
        // kill?: the target we fired at is gone or dead
        if (prev_t >= 0 && prev_t != target && s.prog.tgt == prev_t && s.prog.fired)
        {
            bool alive_t = false;
            for (const DfThreat& t : th_all) if (t.id == prev_t && t.hull > 0) alive_t = true;
            if (!alive_t) kill_log();
        }
        // target velocity (m/s) from successive absolute positions (rel + own abs); reset on target change
        if (target != s.vt) { ft_hr_close(sid, s, s.vt, STR("switch")); s.vt = target; s.vhave = false; s.vel = CbV3{}; s.vmsc = false; s.acc_ema = 0.0; s.vprev = CbV3{}; s.dodge = false; s.tv_have = false; s.shot_acc = 0.0; s.tv_acc = 0.0; s.vm_have = false; s.vm_acc = 0.0; s.vsrc = 0; s.v_agree = true; s.v_cached_have = false; s.fz_n = 0; s.fz_t = 0.0; s.as2_best = 1e9; s.as2_t = 0.0; s.fz_dir_have = false; s.aim_rel_have = false; }
        if (target >= 0)
        {
            const double ta[3] = {ae[0] + rel.x, ae[1] + rel.y, ae[2] + rel.z};
            // measured velocity: absolute position deltas over >= 0.4 s windows, EMA 0.5. Validates the MSCore CachedVelocity (stale on parked / guarding enemies).
            if (tstat)
            {   // station: static world object. No velocity / motion / aim calls (they only know ships): zero velocity -> enemy_predict source ZERO, aim = raw point
                s.vel = CbV3{}; s.vmsc = false; s.vm_have = false; s.vm_acc = 0.0; s.v_cached = CbV3{}; s.v_cached_have = false; s.vsrc = 0; s.v_agree = true;
                s.mo = DfMotion{}; s.em = EnemyMotion{}; s.acc_ema = 0.0; s.vprev = CbV3{}; s.dodge = false;
                std::copy(ta, ta + 3, s.vp); s.vhave = true;
            }
            else
            {
            if (s.vhave)
            {
                s.vm_acc += dt;
                if (s.vm_acc >= 0.4) { const CbV3 nv{(ta[0] - s.vm_p[0]) / s.vm_acc, (ta[1] - s.vm_p[1]) / s.vm_acc, (ta[2] - s.vm_p[2]) / s.vm_acc}; s.vm_v = s.vm_have ? df_vel_smooth(s.vm_v, nv, 0.5) : nv; s.vm_have = true; std::copy(ta, ta + 3, s.vm_p); s.vm_acc = 0.0; }
            }
            else { std::copy(ta, ta + 3, s.vm_p); s.vm_acc = 0.0; }
            double mv[3];
            const bool hc = ms_enemy_velocity(target, mv);   // MSCore (API 23) velocity
            s.v_cached = hc ? CbV3{mv[0], mv[1], mv[2]} : CbV3{}; s.v_cached_have = hc;
            if (hc || s.vm_have)
            {
                const DfVelV vv = df_vel_validate(s.v_cached, hc, s.vm_v, s.vm_have);
                s.vsrc = vv.src; s.v_agree = vv.agree;
                s.vel = vv.src == 2 ? CbV3{} : (s.vmsc ? df_vel_smooth(s.vel, vv.v, 0.5) : vv.v); s.vmsc = true;
            }
            std::copy(ta, ta + 3, s.vp); s.vhave = true;
            s.acc_ema = df_acc_update(s.vprev, s.vel, dt, s.acc_ema); s.vprev = s.vel;
            s.dodge = df_dodge(s.acc_ema, static_cast<double>(g_cfg.esc_dodge_accel_mps2));
            s.mo = DfMotion{}; s.em = EnemyMotion{};
            if (ms_enemy_motion(sid, target, s.em))
            {   // enemy AI state (MSCore API 24, optional): task, attack speed, fatigue / fly-away / avoid, its own target location (relative to this escort = same frame as rel)
                s.mo.have = true; s.mo.task = s.em.task; s.mo.attack_mps = s.em.attack_speed_mps; s.mo.fatigue = s.em.fatigue; s.mo.fatigue_frames = s.em.fatigue_frames; s.mo.flyaway = s.em.flyaway_frames; s.mo.avoid = s.em.avoid_frames;
                s.mo.loc_ok = s.em.loc_ok; s.mo.loc_rel = CbV3{s.em.loc_rel_m[0], s.em.loc_rel_m[1], s.em.loc_rel_m[2]};
            }
            if (s.ea_t != target)
            {   // PROBE enemy_aim: once per target, the enemy AI's own aim numbers (calibration of our gate / range)
                s.ea_t = target;
                double ea[4] = {0, 0, 0, 0};
                if (ms_enemy_aim(target, ea))
                    log_line(STR("PROBE enemy_aim tgt=") + std::to_wstring(target) + STR(" align=") + std::to_wstring(ea[0]) + STR(" req_align=") + std::to_wstring(ea[1]) + STR(" attack_m=") + std::to_wstring(ea[2]) + STR(" release_m=") + std::to_wstring(ea[3]));
            }
            }
        }
        if (s.ovhave && dt > 0.01) s.ovel = df_vel_smooth(s.ovel, CbV3{(ae[0] - s.ovp[0]) / dt, (ae[1] - s.ovp[1]) / dt, (ae[2] - s.ovp[2]) / dt});
        std::copy(ae, ae + 3, s.ovp); s.ovhave = true;
        s.bal = ft_bal(sid); s.shot_period_s = df_shot_period_s(s.bal.tbs_s);
        s.cannons = s.bal.cannons > 0 ? s.bal.cannons : 1;   // real gun count (ms_ship_guns n); 1 = old value when unknown
        double lead_s = 0.0;
        bool lead_beyond = false;
        bool vover = false;
        vover = cb_len(s.vel) > DF_LEAD_VMAX_MPS;   // speed over DF_LEAD_VMAX_MPS: lead flagged unreliable (probe only, aim stays at the lead point)
        const bool fast = df_fast(cb_len(s.vel), s.dodge, static_cast<double>(g_cfg.esc_fast_v_mps));   // fast class: fast band, fast reach, spray gate (aim stays at the lead point)
        s.hr_fast = fast;
        const bool unrel = vover || s.dodge;
        const double trad_use = trad > 0.0 ? trad : static_cast<double>(g_cfg.esc_target_radius_m);   // station radius when known, else the cfg value
        const double reach_n = df_reach_learned(s.bal.range_m, trad_use, static_cast<double>(g_cfg.esc_bullet_radius_m));   // learned reach = bullet range (speed x lifetime) + fire-gate radius; 700 when not learned
        const double reach = df_reach_for(fast, static_cast<double>(g_cfg.esc_fast_reach_m), reach_n);
        if (ft_rl(s, STR("bal"), 5000))   // PROBE bullet_speed: learned bullet speed and reach (every 5 s)
            log_line(STR("PROBE bullet_speed ship=") + std::to_wstring(sid) + STR(" weapon=fire_group mps=") + std::to_wstring(s.bal.mps) + STR(" src=") + (s.bal.src == DFB_LEARNED ? STR("learned") : s.bal.src == DFB_LAST_GOOD ? STR("last_good") : STR("ini")) +
                     STR(" tps=") + std::to_wstring(s.bal.tps) + STR(" lifetime_s=") + std::to_wstring(s.bal.life_s) + STR(" range_m=") + std::to_wstring(static_cast<int>(s.bal.range_m)) + STR(" reach_m=") + std::to_wstring(static_cast<int>(reach_n)));
        const DfPred pred = enemy_predict(rel, s.vm_v, s.vm_have, s.v_cached, s.v_cached_have, s.mo.have ? &s.mo : nullptr, g_cfg.esc_lead_t_max_s);   // pass 16: motion-model velocity (measured when it disagrees / no data), lead cap = esc_lead_t_max_s (default 1.5 = full flight time) also while turning
        s.pred = pred;
        const CbV3 lrel_a = g_cfg.esc_lead_on != 0 ? df_aim_point_turn(rel, pred.v, s.ovel, s.bal.mps, false, pred.cap_s, DF_LEAD_VMAX_MPS, fast, CbV3{fe.fw[0], fe.fw[1], fe.fw[2]}, (fe.flags & FF_ACTOR_FRAME) != 0, s.turn_cap_dps, static_cast<double>(g_cfg.esc_fire_gate_deg), &s.turn_s, &lead_s, s.bal.life_s, &lead_beyond) : rel;   // aim / orbit at the lead point (the only aim point; raw only when bullet speed <= 0 or the target is at 0 m)
        const CbV3 lrel = lrel_a;   // never throw away the lead: a parked target has lead = raw already
        const double gate = g_cfg.esc_fire_gate_deg;
        // UNVERIFIED in game: heading/angle sign of fe.fw vs rel
        const double ang = (fe.flags & FF_ACTOR_FRAME) ? cb_angle_deg(CbV3{fe.fw[0], fe.fw[1], fe.fw[2]}, lrel) : 180.0;
        const double dist = cb_len(rel);
        const double ang_raw = (fe.flags & FF_ACTOR_FRAME) ? cb_angle_deg(CbV3{fe.fw[0], fe.fw[1], fe.fw[2]}, rel) : 180.0;
        const CbV3 lsw = (fe.flags & FF_ACTOR_FRAME) ? df_sweep_aim(rel, lrel, ang, gate, static_cast<double>(g_cfg.esc_lead_sweep_pct)) : lrel;   // Q3 lead sweep: the face goal overshoots the true lead while the nose is far off; the fire decision and every gate angle keep lrel
        const DfBand bd = tstat ? (s.st_hold ? DfBand{std::max(0.0, dist - 50.0), dist + 50.0} : df_station_band(trad, s.bal.range_m > 0.0 ? s.bal.range_m : DF_REACH_M)) : fast ? df_band_pick(tbig, true, 0, 0, 0, 0, static_cast<double>(g_cfg.esc_fight_range_fast_lo_m), static_cast<double>(g_cfg.esc_fight_range_fast_hi_m)) : df_dodge_band(df_range_band(tbig, static_cast<double>(g_cfg.esc_fight_range_lo_m), static_cast<double>(g_cfg.esc_fight_range_hi_m), static_cast<double>(g_cfg.esc_fight_range_small_lo_m), static_cast<double>(g_cfg.esc_fight_range_small_hi_m)), s.dodge, tbig);
        s.stf_hold = df_strafe_hold(g_cfg.esc_strafe_aim_hold != 0, ang, s.dodge ? g_cfg.esc_dodge_gate_deg : gate);
        if (fe.flags & FF_ACTOR_FRAME)
        {   // measured nose rotation (deg/s, EMA): "turning" for the idle guard is what the nose really does, not that a face job exists
            const double nf[3] = {fe.fw[0], fe.fw[1], fe.fw[2]};
            if (s.rot_have && dt > 0.01) s.rot_dps = 0.5 * s.rot_dps + 0.5 * cb_angle_deg(CbV3{s.rot_fw[0], s.rot_fw[1], s.rot_fw[2]}, CbV3{nf[0], nf[1], nf[2]}) / dt;
            std::copy(nf, nf + 3, s.rot_fw); s.rot_have = true;
        }
        else { s.rot_have = false; s.rot_dps = 0.0; }
        df_turn_est_push(s.turn_est, s.rot_dps, ang);   // Q2: sample the nose rotation while it turns hard (kept across targets)
        s.turn_cap_dps = df_turn_est_rate(s.turn_est, DF_TURN_RATE_INIT_DPS);
        const bool turning = df_turning(s.rot_dps);
        const bool wv = df_weave_active(g_cfg.esc_dodge_when_hit != 0, s.since_hit_s, static_cast<double>(g_cfg.esc_weave_after_hit_s));   // weave only after a hull / shield drop of this ship or its group (user design: dodge only when hit)
        if ((wv ? 1 : 0) != s.pw_on) { s.pw_on = wv ? 1 : 0; log_line(STR("PROBE fight weave ship=") + std::to_wstring(sid) + STR(" on=") + std::to_wstring(s.pw_on) + STR(" since_hit_s=") + std::to_wstring(static_cast<int>(std::min(s.since_hit_s, 9999.0)))); }
        {   // idle guard (from last tick's commands): nothing fired, no throttle, no strafe, nose not turning (measured) -> move
            DfIdleAct ia = (target >= 0 && rung == RUNG_FIGHT && !s.fm_out) ? df_idle_guard(s.firing, s.thr, s.sr, s.su, turning, dist, bd.lo, bd.hi, wv) : DFI_NONE;
            s.ig_thr = ia == DFI_FORWARD ? 1 : ia == DFI_REVERSE ? -1 : 0;
            s.stf_force = ia == DFI_WEAVE;
            if (ia == DFI_FACE && ft_rl(s, STR("idle_face"), 1000)) { if (s.facing && mv_active(sid)) mv_cancel(sid); s.facing = false; s.thr_t = 1e9; }   // nothing to do, no recent hit: re-aim (the face job restarts in esc_fight_move) instead of weaving
            if (ia != DFI_NONE && ft_rl(s, STR("idle_guard"), 1000))
                log_line(STR("PROBE fight idle_guard ship=") + std::to_wstring(sid) + STR(" why=") + (ia == DFI_WEAVE || ia == DFI_FACE ? (ang > gate ? STR("ang") : STR("state")) : STR("range")) + STR(" act=") + (ia == DFI_FORWARD ? STR("forward") : ia == DFI_REVERSE ? STR("reverse") : ia == DFI_FACE ? STR("face") : STR("weave")) + STR(" d=") + std::to_wstring(static_cast<int>(dist)));
        }
        bool fz_bl = false;   // frozen escalation asks for a blacklist
        {   // frozen-fight watchdogs (the world is not paused here): ang_stuck = face job running, nose not turning, lead angle not improving; no_motion = nothing fired / thrown / strafed
            auto face_restart = [&]() { if (s.facing && mv_active(sid)) mv_cancel(sid); s.facing = false; s.thr_t = 1e9; };
            const bool fm = target >= 0 && rung == RUNG_FIGHT && !s.fm_out;
            if (s.fz_n > 0) s.fz_t += dt;
            auto frozen = [&](const wchar_t* why)
            {   // escalation per target: restart the face job -> blacklist (3rd within 20 s). The lead is never dropped
                if (s.fz_n > 0 && s.fz_t > 20.0) s.fz_n = 0;
                if (s.fz_n == 0) s.fz_t = 0.0;
                ++s.fz_n;
                const DfFrozenAct fa = df_frozen_escalate(s.fz_n, s.fz_t);
                log_line(STR("PROBE fight frozen ship=") + std::to_wstring(sid) + STR(" why=") + why + STR(" ang=") + std::to_wstring(static_cast<int>(ang)) + STR(" action=") + (fa == DFZ_BLACKLIST ? STR("blacklist") : STR("restart")));
                face_restart();
                if (fa == DFZ_BLACKLIST) fz_bl = true;
                s.as_t = 0.0; s.as_best = 1e9; s.nm_s = 0.0; s.as2_t = 0.0; s.as2_best = 1e9;
            };
            {   // P2: a moving lead is not a frozen fight. Lead direction moved > 5 deg since the window start, lead held (beyond) or nose turning (>= 5 deg/s): restart the watch windows, no trigger counted
                const CbV3 ldir = cb_unit(lrel);
                if (!s.fz_dir_have || lead_beyond || s.rot_dps >= DF_TURN_DPS || df_lead_moved(s.fz_dir, ldir))
                { s.fz_dir = ldir; s.fz_dir_have = true; s.as_t = 0.0; s.as_best = 1e9; s.nm_s = 0.0; s.as2_t = 0.0; s.as2_best = 1e9; }
            }
            if (df_stuck_update(s.as_best, s.as_t, ang, fm && s.facing && ang > gate && !turning, dt)) frozen(STR("ang_stuck"));
            else if (df_nomotion_update(s.nm_s, fm && !s.firing && s.thr == 0 && s.sr == 0 && s.su == 0, dt)) frozen(STR("no_motion"));
            else if (df_stuck_update(s.as2_best, s.as2_t, ang_raw, fm && !s.firing && ang_raw > gate, dt, 2.0, 3.0)) frozen(STR("ang_noimprove"));   // fire blocked and the angle to the target not improving for 3 s, even while rotating
        }
        {   // leash around the slot: Stay 600 m, Break escort_fight_leash_m; past it the follow takes over (hysteresis 100 m); past leash + 300 m no fire either
            const double leash = leash_m;
            if (dslot0 > leash) s.fm_out = true; else if (dslot0 <= leash - 100.0) s.fm_out = false;
            if (dslot0 > leash + FIGHT_LEASH_DROP_M) s.fm_out = true;
            s.pn_drop = dslot0 > leash + FIGHT_LEASH_DROP_M;
        }
        {   // line of fire: a rock on the segment shooter->target blocks fire. Blocked: the ship flies to the next approach angle (los_angle_point), fires once clear.
            // Fail-open if the registry has no rows. Angle list and timers reset on clear and on target change; blacklist only after fight_los_timeout_s with all angles tried.
            if (target != s.los_tgt) { s.los_tgt = target; s.los_blk = false; s.los_blk_s = 0.0; s.los_att = 0; s.los_mask = 0; s.los_att_s = 0.0; }
            const double B[3] = {ae[0] + rel.x, ae[1] + rel.y, ae[2] + rel.z};
            const double Rw[3] = {1, 0, 0}, Uw[3] = {0, 0, 1};   // fallback axes when the ship frame is unknown
            const double* Rp = (fe.flags & FF_ACTOR_FRAME) ? fe.R : Rw;
            const double* Up = (fe.flags & FF_ACTOR_FRAME) ? fe.U : Uw;
            const double clr = static_cast<double>(g_cfg.esc_bullet_radius_m) + 10.0;
            if (g_cfg.fight_los_hold == 0 || target < 0 || fe.sys <= 0) { s.los_blk = false; s.los_blk_s = 0.0; s.los_att = 0; s.los_mask = 0; s.los_att_s = 0.0; }
            else if (pnow - s.los_ms >= 250)
            {
                s.los_ms = pnow;
                double dm = 0.0, c[3] = {0, 0, 0}, rr = 0.0;
                const int bid = seg_blocker(fe.sys, ae, B, 0, clr, false, dm, c, rr, true, sid);
                if (bid == 0) { s.los_blk = false; s.los_att = 0; s.los_mask = 0; s.los_att_s = 0.0; }
                else
                {
                    if (!s.los_blk)
                    {
                        s.los_att = 0; s.los_mask = 1u; s.los_att_s = 0.0;
                        if (ft_rl(s, STR("los_hold"), 10000)) log_line(STR("LOS hold ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" rock=") + std::to_wstring(bid) + STR(" d=") + std::to_wstring(static_cast<int>(dist)));
                    }
                    s.los_blk = true;
                    df_los_pt(s.los_pt, true, ae, B, s.los_att, Rp, Up);
                    double dp = 0.0, cp[3] = {0, 0, 0}, rp = 0.0;
                    if (seg_blocker(fe.sys, ae, s.los_pt, 0, clr, false, dp, cp, rp, true, sid) != 0) { s.los_att = (s.los_att + 1) % 5; s.los_mask |= 1u << s.los_att; s.los_att_s = 0.0; df_los_pt(s.los_pt, true, ae, B, s.los_att, Rp, Up); }   // approach point itself blocked: next angle, new point
                    if (ft_rl(s, STR("los"), 1000)) log_line(STR("PROBE fire_los ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" rock=") + std::to_wstring(bid) + STR(" d=") + std::to_wstring(static_cast<int>(dist)) + STR(" attempt=") + std::to_wstring(s.los_att) + STR(" tried=") + std::to_wstring(static_cast<int>(s.los_mask)));
                }
            }
            if (s.los_blk)
            {
                s.los_att_s += dt;
                // approach point kept from block start / slot advance: not recomputed per tick (it would follow the ship)
                const double gx = s.los_pt[0] - ae[0], gy = s.los_pt[1] - ae[1], gz = s.los_pt[2] - ae[2];
                const double ap = (fe.flags & FF_ACTOR_FRAME) ? cb_angle_deg(CbV3{fe.fw[0], fe.fw[1], fe.fw[2]}, CbV3{gx, gy, gz}) : 0.0;   // nose off the approach point
                const bool stk = df_los_stuck(s.los_stk_s, cb_len(s.ovel), ap, dt);   // not moving and not turning to it: give up this angle
                if (s.los_att_s >= 10.0 || std::sqrt(gx * gx + gy * gy + gz * gz) < LOS_ARRIVE_M || stk)   // per-angle time cap, arrived and still blocked, or stuck: next angle
                { s.los_att = (s.los_att + 1) % 5; s.los_mask |= 1u << s.los_att; s.los_att_s = 0.0; df_los_pt(s.los_pt, true, ae, B, s.los_att, Rp, Up); }
                s.los_blk_s += dt;
            }
            else { s.los_blk_s = 0.0; s.los_att_s = 0.0; s.los_stk_s = 0.0; s.los_pt[0] = s.los_pt[1] = s.los_pt[2] = 0.0; }
            if (s.los_blk && g_cfg.fight_los_timeout_s > 0 && s.los_blk_s > static_cast<double>(g_cfg.fight_los_timeout_s) && s.los_mask == 0x1Fu)
            { fz_bl = true; s.los_blk_s = 0.0; }   // every angle tried and still blocked: enemy probably inside a rock -> blacklist (frozen path)
        }
        // give-up: no hull progress / too long on one target
        int gu = 0;
        if (target >= 0) gu = df_prog_update(s.prog, target, s.firing, thull, dt, tstat ? 1e9 : DF_MAX_ENGAGE_S); else s.prog = DfProg{};
        if (fz_bl && target >= 0 && gu == 0) gu = 3;   // frozen escalation: blacklist
        if (tstat && target >= 0 && gu == 0 && rung >= RUNG_EVADE) gu = 4;   // give-up reason 4: a station pushes the ladder to EVADE / RETREAT -> blacklist it DF_STATION_BLACKLIST_S (all roles share this path)
        if (gu != 0)
        {
            if (gu == 3) df_black_add_s(s.black, target, now_s, DF_FROZEN_BLACKLIST_S); else if (gu == 4) df_black_add_s(s.black, target, now_s, DF_STATION_BLACKLIST_S); else df_black_add(s.black, target, now_s);
            ft_hr_close(sid, s, target, STR("giveup"));
            log_line(STR("PROBE fight giveup ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" why=") + (gu == 1 ? STR("noprogress") : gu == 3 ? STR("frozen") : gu == 4 ? STR("station_hot") : STR("timeout")) + STR(" hull=") + std::to_wstring(thull));
            log_line(STR("PROBE fight target_switch ship=") + std::to_wstring(sid) + STR(" old=") + std::to_wstring(target) + STR(" new=-1 why=blacklist"));
            if (s.tg_gone_on) log_line(STR("PROBE fight target_gone ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" why=timeout"));
            s.prog = DfProg{};
            target = -1;
        }
        else if (target >= 0 && s.phull != INT_MIN && thull < s.phull && s.firing)
        {
            if (prev_t == target) { const int dd = df_hull_drop(true, s.phull, thull); s.dmg_t += dd; s.dmg_g += dd; (s.hr_fast ? s.dmg_fast : s.dmg_slow) += dd; ++s.hr_hits_t; ++s.hr_hits_g; if (s.hr_fast) ++s.hr_hits_fast; else ++s.hr_hits_slow; }
            log_line(STR("PROBE fight hit? tgt=") + std::to_wstring(target) + STR(" d=") + std::to_wstring(static_cast<int>(dist)) + STR(" hull=") + std::to_wstring(s.phull) + STR("->") + std::to_wstring(thull));
        }
        s.phull = target >= 0 ? thull : INT_MIN;
        if (target >= 0 && df_nohit_due(s.prog))
        {
            s.prog.nohit = true;
            log_line(STR("PROBE fight nohit ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" d=") + std::to_wstring(static_cast<int>(dist)) + STR(" ang=") + std::to_wstring(static_cast<int>(ang)) + STR(" hull=") + std::to_wstring(thull));
        }
        const bool tok = target >= 0;   // RULE: movement never suppresses fire; the ladder rung decides movement, not the guns: a living target in the gate and in reach is fired at in EVERY rung (leash / recall / evade / retreat too)
        const double fg = df_fire_gate_dist(dist, fast, (fast || s.dodge) ? g_cfg.esc_dodge_gate_deg : gate, g_cfg.esc_spray_gate_deg, df_eff_radius(trad_use,static_cast<double>(g_cfg.esc_bullet_radius_m)));   // distance-scaled gate (radius = target + bullet 2 m) (target radius, spray when close / fast)
        const bool headon = df_headon(rel, pred.v);   // the enemy flies straight at us: the lead point is on the line of sight, hold the window
        const bool gate_yes = df_fire_decide2(tok, s.firing, ang, ang_raw, dist, fg, (lead_beyond && s.bal.life_s > 0.0) ? 0.0 : reach, fast);
        // friendly-fire hold: the guns stay off while a friendly ship is in the line of fire (a separate safety rule; movement never suppresses fire). Fail-open without a pose / nose / other data.
        DfFfRes ff;
        bool ffb = false;
        if (gate_yes && g_cfg.esc_friendly_hold != 0 && (fe.flags & FF_ACTOR_FRAME) && fe.sys > 0)
        {
            ff_refresh(pnow);
            const double rng = s.bal.range_m > 0.0 ? s.bal.range_m : 700.0;
            ff = df_friendly_block(CbV3{fe.fw[0], fe.fw[1], fe.fw[2]}, s.bal.mps, std::min(rng, dist + FF_BEYOND_M), ff_list(sid, fe, ae, pnow), static_cast<double>(g_cfg.esc_bullet_radius_m), FF_MARGIN_M, s.ff_held);
            ffb = ff.block;
        }
        s.ff_held = ffb;
        const bool want = gate_yes && !ffb && !s.los_blk;   // the lead error alone opens / holds the fire (no raw-angle fallback)
        if (ffb && ft_rl(s, STR("ff"), 1000))
            log_line(STR("PROBE fire_friendly ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" blocker=") + std::to_wstring(ff.id) + STR(" d=") + std::to_wstring(static_cast<int>(ff.d)) +
                     STR(" miss_m=") + std::to_wstring(static_cast<int>(ff.miss)) + STR(" lim_m=") + std::to_wstring(static_cast<int>(ff.lim)) + STR(" firing=") + std::to_wstring(s.firing ? 1 : 0));
        bool ffail = false;
        if (want != s.firing)
        {
            if (ms_ship_fire(sid, want))
            {
                if (want && (s.prog.tgt != target || !s.prog.fired))
                    log_line(STR("PROBE fight first_fire ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" d=") + std::to_wstring(static_cast<int>(dist)) + STR(" ang=") + std::to_wstring(static_cast<int>(ang)));
                s.firing = want;
            }
            else ffail = true;
        }
        if (gate_yes && ffail)
        {   // PROBE fire_suppressed: the gate passed but the guns are not on: the real reason (ffail = ms_ship_fire refused)
            ++s.fb_supp;
            const wchar_t* sw = STR("nogun");
            if (ft_rl(s, std::wstring(STR("supp:")) + sw, 1000))
                log_line(STR("PROBE fire_suppressed ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" why=") + sw + STR(" ang=") + std::to_wstring(static_cast<int>(ang)) + STR(" d=") + std::to_wstring(static_cast<int>(dist)));
        }
        s.df = static_cast<DfState>(dfstate); s.df_t = target;
        s.oor_s = (target >= 0 && dist > reach_n) ? s.oor_s + dt : 0.0;   // for the sticky pick (range switch)
        // movement: face job + Throttle band + strafe weave while a target lives inside the leash; else all of it off (the follow takes over)
        const bool fmove = df_fmove(target, rung == RUNG_FIGHT, s.fm_out);   // target -1 = never fight movement (the follow runs)
        s.stf_ok = fmove && !df_strafe_paused(dist, reach) && wv; s.stf_ang = ang; s.stf_d = dist; s.f_reach = reach; s.f_fast = fast;
        s.stf_dir = (fast && target >= 0 && (fe.flags & FF_ACTOR_FRAME)) ? df_strafe_against(rel, s.vel, CbV3{fe.R[0], fe.R[1], fe.R[2]}, CbV3{fe.U[0], fe.U[1], fe.U[2]}).r : 0;
        const CbV3 lmove = s.los_blk ? CbV3{s.los_pt[0] - ae[0], s.los_pt[1] - ae[1], s.los_pt[2] - ae[2]} : lsw;   // blocked: fly to the approach point
        if (fmove) esc_fight_move(sid, s, fe, lmove, ang, ang_raw, dist, dt, bd); else esc_fight_move_off(sid, s);
        if (target >= 0) { s.fr_tgt += dt; if (s.firing) { s.fr_fire += dt; s.hr_fs_t += dt; s.hr_fs_g += dt; (fast ? s.hr_fs_fast : s.hr_fs_slow) += dt; s.hr_acc += dt; } s.fr_acc += dt; }
        if (s.hr_acc >= 5.0) { s.hr_acc = 0.0; ft_hr_log(sid, s, target, STR("beat")); }
        if (s.fr_acc >= 5.0)
        {   // PROBE fire_ratio: share of the target-alive time with the guns on (since the fight began)
            s.fr_acc = 0.0;
            log_line(STR("PROBE fire_ratio ship=") + std::to_wstring(sid) + STR(" fired_s=") + std::to_wstring(static_cast<int>(s.fr_fire)) + STR(" tgt_s=") + std::to_wstring(static_cast<int>(s.fr_tgt)) +
                     STR(" ratio=") + std::to_wstring(s.fr_tgt > 0.0 ? static_cast<int>(100.0 * s.fr_fire / s.fr_tgt) : 0));
        }
        if (target >= 0)
        {   // PROBE shot (one sample per 0.5 s while firing) + PROBE tv (target kinematics, 4 Hz)
            if (s.firing) { s.shot_acc += dt; if (s.shot_acc >= 0.5) { s.shot_acc = 0.0;
                log_line(STR("PROBE shot ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" t_ms=") + std::to_wstring(pnow) + STR(" d=") + std::to_wstring(static_cast<int>(dist)) + STR(" raw=") + std::to_wstring(static_cast<int>(ang_raw)) +
                         STR(" lead_err=") + std::to_wstring(static_cast<int>(ang)) + STR(" vt=") + std::to_wstring(static_cast<int>(cb_len(s.vel))) + STR(" fast=") + std::to_wstring(fast ? 1 : 0) + STR(" own_v=") + std::to_wstring(static_cast<int>(cb_len(s.ovel))) + STR(" lead_s=") + std::to_wstring(lead_s)); } }
            else s.shot_acc = 0.0;
            s.tv_acc += dt;
            if (s.tv_acc >= 0.2)
            {
                const double tdt = s.tv_acc; s.tv_acc = 0.0;
                const double tdps = s.tv_have ? df_turn_dps(s.tv_v, s.vel, tdt) : 0.0;
                s.tv_v = s.vel; s.tv_have = true;
                log_line(STR("PROBE tv ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" pos=") + std::to_wstring(static_cast<int>(rel.x)) + STR(",") + std::to_wstring(static_cast<int>(rel.y)) + STR(",") + std::to_wstring(static_cast<int>(rel.z)) +
                         STR(" v=") + std::to_wstring(static_cast<int>(s.vel.x)) + STR(",") + std::to_wstring(static_cast<int>(s.vel.y)) + STR(",") + std::to_wstring(static_cast<int>(s.vel.z)) + STR(" |v|=") + std::to_wstring(static_cast<int>(cb_len(s.vel))) +
                         STR(" turn_dps=") + std::to_wstring(static_cast<int>(tdps)) + STR(" acc=") + std::to_wstring(static_cast<int>(s.acc_ema)) +
                         STR(" v_cached=") + std::to_wstring(static_cast<int>(cb_len(s.v_cached))) + STR(" v_meas=") + std::to_wstring(static_cast<int>(s.vm_have ? cb_len(s.vm_v) : -1.0)) + STR(" agree=") + std::to_wstring(s.v_agree ? 1 : 0) +
                         STR(" model_v=") + std::to_wstring(static_cast<int>(pred.v.x)) + STR(",") + std::to_wstring(static_cast<int>(pred.v.y)) + STR(",") + std::to_wstring(static_cast<int>(pred.v.z)) + STR("|") + std::to_wstring(static_cast<int>(cb_len(pred.v))) + STR(" src=") + (pred.src == DFPS_MODEL ? STR("model") : pred.src == DFPS_MEAS ? STR("meas") : pred.src == DFPS_CACHED ? STR("cached") : STR("zero")) +
                         STR(" straight=") + std::to_wstring(pred.straight ? 1 : 0) + STR(" headon=") + std::to_wstring(headon ? 1 : 0) + STR(" task=") + std::to_wstring(s.mo.have ? s.mo.task : -1) + STR(" fat=") + std::to_wstring(static_cast<int>(s.mo.fatigue)) + STR("/") + std::to_wstring(static_cast<int>(s.mo.fatigue_frames)) +
                         STR(" flyaway=") + std::to_wstring(static_cast<int>(s.mo.flyaway)) + STR(" avoid=") + std::to_wstring(static_cast<int>(s.mo.avoid)) + STR(" avoid_dist=") + std::to_wstring(static_cast<int>(s.em.avoid_dist_m)) + STR(" avoid_speed=") + std::to_wstring(static_cast<int>(s.em.avoid_speed_mps)));
            }
        }
        if (target >= 0 && (fe.flags & FF_ACTOR_FRAME))
        {   // PROBE aim: every 0.5 s: nose vs target, measured nose rotation, move restart / in-place update rates, why the guns are quiet
            const CbV3 nfw{fe.fw[0], fe.fw[1], fe.fw[2]};
            {   // signed aim error nose vs lead (yaw + = nose right of the lead, pit + = above): PROBE aimerr while firing (4 per s) + 5 s running bias (constant offset shows up)
                const DfAimErr se = df_aim_err(nfw, CbV3{fe.R[0], fe.R[1], fe.R[2]}, CbV3{fe.U[0], fe.U[1], fe.U[2]}, lrel);
                if (s.lag_have && s.lag_tgt == target)
                {   // Q1 lag probe: lead point motion since the last tick (bearing: + = right / up), in this tick's axes; along < 0 = nose behind the lead (lag), > 0 = ahead (overshoot)
                    const DfAimErr sp = df_aim_err(nfw, CbV3{fe.R[0], fe.R[1], fe.R[2]}, CbV3{fe.U[0], fe.U[1], fe.U[2]}, s.lag_lead);
                    const double mdy = sp.yaw - se.yaw, mdp = sp.pit - se.pit;
                    if (s.firing && std::hypot(mdy, mdp) > 1e-6)
                    {
                        double al = 0.0, ac = 0.0;
                        df_err_along(se.yaw, se.pit, mdy, mdp, &al, &ac);
                        ++s.lag_n; s.lag_sum += al; if (al < 0.0) ++s.lag_neg;
                        if (ft_rl(s, STR("aimlag"), 250))   // 4 per s while firing
                            log_line(STR("PROBE aimlag ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" along=") + std::to_wstring(al) + STR(" across=") + std::to_wstring(ac) +
                                     STR(" los_dps=") + std::to_wstring(df_ang_rate_dps(s.lag_rel, rel, dt)) + STR(" d=") + std::to_wstring(static_cast<int>(dist)));
                    }
                }
                s.lag_lead = lrel; s.lag_rel = rel; s.lag_have = true; s.lag_tgt = target;
                if (s.bias_t != target) { s.bias_t = target; s.bias_have = false; }
                s.bias_yaw = df_bias_ema(s.bias_yaw, se.yaw, dt, !s.bias_have); s.bias_pit = df_bias_ema(s.bias_pit, se.pit, dt, !s.bias_have); s.bias_have = true;
                s.ae_acc += dt;
                if (s.firing && s.ae_acc >= 0.25) { s.ae_acc = 0.0; log_line(STR("PROBE aimerr ship=") + std::to_wstring(sid) + STR(" tgt=") + std::to_wstring(target) + STR(" d=") + std::to_wstring(static_cast<int>(dist)) + STR(" yaw_deg=") + std::to_wstring(se.yaw) + STR(" pit_deg=") + std::to_wstring(se.pit) + STR(" fire=1")); }
            }
            s.aim_acc += dt;
            if (!s.aim_have) { s.aim_fw[0] = nfw.x; s.aim_fw[1] = nfw.y; s.aim_fw[2] = nfw.z; s.aim_have = true; s.aim_acc = 0.0; s.aim_rel[0] = rel.x; s.aim_rel[1] = rel.y; s.aim_rel[2] = rel.z; s.aim_rel_have = true; }
            else if (s.aim_acc >= 0.5)
            {
                const double rot = cb_angle_deg(CbV3{s.aim_fw[0], s.aim_fw[1], s.aim_fw[2]}, nfw) / s.aim_acc;
                const double arate = s.aim_rel_have ? df_ang_rate_dps(CbV3{s.aim_rel[0], s.aim_rel[1], s.aim_rel[2]}, rel, s.aim_acc) : 0.0;   // target angular rate seen from the escort
                const bool outp = df_outpaced(arate, g_cfg.esc_turn_rate_pct * 0.2);
                auto cnt = [&](std::vector<ULONGLONG>& v) { v.erase(std::remove_if(v.begin(), v.end(), [&](ULONGLONG t) { return pnow - t > 1000; }), v.end()); return static_cast<int>(v.size()); };
                log_line(STR("PROBE aim ship=") + std::to_wstring(sid) + STR(" ang=") + std::to_wstring(static_cast<int>(ang_raw)) + STR(" lead_err_deg=") + std::to_wstring(static_cast<int>(ang)) +
                         STR(" lead_s=") + std::to_wstring(lead_s) + STR(" vt=") + std::to_wstring(static_cast<int>(cb_len(s.vel))) + STR(" vsrc=") + (s.vsrc == 2 ? STR("zero") : s.vsrc == 1 ? STR("meas") : STR("msc")) + STR(" d=") + std::to_wstring(static_cast<int>(dist)) +
                         STR(" dodge=") + std::to_wstring(s.dodge ? 1 : 0) + STR(" ang_raw=") + std::to_wstring(static_cast<int>(ang_raw)) + STR(" unreliable=") + std::to_wstring(unrel ? 1 : 0) + STR(" rot_dps=") + std::to_wstring(static_cast<int>(rot)) + STR(" own_v=") + std::to_wstring(static_cast<int>(cb_len(s.ovel))) + STR(" fast=") + std::to_wstring(fast ? 1 : 0) +
                         STR(" restarts_per_s=") + std::to_wstring(cnt(s.rs_t)) + STR(" updates_per_s=") + std::to_wstring(cnt(s.up_t)) +
                         STR(" ang_rate_target_dps=") + std::to_wstring(static_cast<int>(arate)) + STR(" turn_dps=") + std::to_wstring(static_cast<int>(rot)) + STR(" outpaced=") + std::to_wstring(outp ? 1 : 0) + STR(" bias_yaw=") + std::to_wstring(s.bias_yaw) + STR(" bias_pit=") + std::to_wstring(s.bias_pit) + STR(" life_s=") + std::to_wstring(s.bal.life_s) + STR(" beyond=") + std::to_wstring(lead_beyond ? 1 : 0) + STR(" turn_s=") + std::to_wstring(s.turn_s) + STR(" turn_rate=") + std::to_wstring(static_cast<int>(s.turn_cap_dps)));
                const std::string fwhy = df_fire_why(target, true, gu != 0, std::min(ang, ang_raw / (fast ? 1.0 : 1.5)), dist, reach, ffail, fg);
                log_line(STR("PROBE fire_why ship=") + std::to_wstring(sid) + STR(" ang=") + std::to_wstring(static_cast<int>(ang)) + STR(" d=") + std::to_wstring(static_cast<int>(dist)) +
                         STR(" reach=") + std::to_wstring(static_cast<int>(reach)) + STR(" rung=") + std::to_wstring(static_cast<int>(rung)) +
                         STR(" blocked=") + widen(fwhy.c_str()));
                if (fwhy == "ang") ++s.fb_ang; else if (fwhy == "range") { ++s.fb_range; if (dist > reach_n) ++s.fb_far; else ++s.fb_reach; } else if (fwhy == "none") ++s.fb_none; else ++s.fb_other;
                s.fb_acc += s.aim_acc;
                if (s.fb_acc >= 5.0)
                {   // PROBE fire_block: why the guns were quiet over the last 5 s (samples every 0.5 s)
                    log_line(STR("PROBE fire_block ship=") + std::to_wstring(sid) + STR(" ang=") + std::to_wstring(s.fb_ang) + STR(" range=") + std::to_wstring(s.fb_range) + STR(" reach=") + std::to_wstring(s.fb_reach) + STR(" far=") + std::to_wstring(s.fb_far) + STR(" none=") + std::to_wstring(s.fb_none) + STR(" other=") + std::to_wstring(s.fb_other) + STR(" fire_suppressed=") + std::to_wstring(s.fb_supp) + STR(" total=") + std::to_wstring(s.fb_ang + s.fb_range + s.fb_none + s.fb_other));
                    s.fb_ang = s.fb_range = s.fb_none = s.fb_other = s.fb_reach = s.fb_far = s.fb_supp = 0; s.fb_acc = 0.0;
                }
                s.aim_rel[0] = rel.x; s.aim_rel[1] = rel.y; s.aim_rel[2] = rel.z; s.aim_rel_have = true;
                s.aim_fw[0] = nfw.x; s.aim_fw[1] = nfw.y; s.aim_fw[2] = nfw.z; s.aim_acc = 0.0;
            }
        }
        else s.aim_have = false;
        {   // PROBE fight: on change of st/tgt/fire/sr/su/thr/face/pick + 2 s beat while a target exists
            const int st = dfstate, fi = s.firing ? 1 : 0, pk = kept ? 1 : 0, fc = s.facing ? 1 : 0;
            if (st != s.pf_st || target != s.pf_t || fi != s.pf_fire || s.sr != s.pf_sr || s.su != s.pf_su || s.thr != s.pf_thr || fc != s.pf_face || (s.stf_hold ? 1 : 0) != s.pf_sh || pk != s.ppick || (target >= 0 && pnow - s.pf_tk >= 2000))
            {
                s.pf_st = st; s.pf_t = target; s.pf_fire = fi; s.pf_tk = pnow; s.pf_sr = s.sr; s.pf_su = s.su; s.pf_thr = s.thr; s.pf_face = fc; s.ppick = pk; s.pf_sh = s.stf_hold ? 1 : 0;
                log_line(STR("PROBE fight ship=") + std::to_wstring(sid) + STR(" st=") + std::to_wstring(st) + STR(" tgt=") + std::to_wstring(target) +
                         STR(" d=") + std::to_wstring(static_cast<int>(dist)) + STR(" ang=") + std::to_wstring(static_cast<int>(ang)) + STR(" fire=") + std::to_wstring(fi) +
                         STR(" sr=") + std::to_wstring(s.sr) + STR(" su=") + std::to_wstring(s.su) + STR(" thr=") + std::to_wstring(s.thr) + STR(" face=") + std::to_wstring(fc) +
                         STR(" pick=") + (kept ? STR("keep") : STR("nearest")) + STR(" sh=") + std::to_wstring(s.stf_hold ? 1 : 0) + STR(" big=") + std::to_wstring(tbig ? 1 : 0) + STR(" so=") + std::to_wstring(static_cast<int>(bd.lo)) + STR("-") + std::to_wstring(static_cast<int>(bd.hi)) +
                         STR(" msc=") + std::to_wstring(static_cast<int>(ms_weapon_range(sid))) + STR(" dslot=") + std::to_wstring(static_cast<int>(dslot0)) +
                         STR(" ig=") + std::to_wstring(s.firing ? 1 : 0) + STR("/") + std::to_wstring(s.thr) + STR("/") + std::to_wstring(s.sr) + STR("/") + std::to_wstring(s.su) + STR("/") + std::to_wstring(turning ? 1 : 0));
            }
        }
        s.pz_fmove = fmove;
        return {target, fmove};
    }
}
