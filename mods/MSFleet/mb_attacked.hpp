// FILE: mods/MSFleet/mb_attacked.hpp
// WHAT: pure "was I attacked" decay timer, escort threat ladder (calm/fight/evade/retreat) and mining-resume gate.
// WHY: shared rules, no game names; INI hookup comes later. Std headers only.
// DEPENDS ON: nothing.
#pragma once

#include <cmath>

#include "mb_combat.hpp"

constexpr double ATT_DECAY_S = 10.0;
constexpr double ESC_THREAT_M = 3000.0;
constexpr double ESC_GIVEUP_M = 4500.0;
constexpr int ESC_EVADE_HULL_PCT = 50;
constexpr int ESC_RETREAT_HULL_PCT = 30;
constexpr int ESC_RESUME_HULL_PCT = 80;
constexpr int ESC_RESUME_SHIELD_PCT = 50;
constexpr int ESC_EVADE_SHIELD_PCT = 25;
constexpr int ESC_RETREAT_NOSHIELD_HULL_PCT = 60;
constexpr double ESC_RESUME_CALM_S = 30.0;
constexpr double ESC_EVADE_FLEE_M = ESC_THREAT_M + 500.0;   // escort evade: goal this far from the threat (past the threat ring)
constexpr double ESC_STILL_S = 3.0;
constexpr double MINE_RESUME_CALM_S = 120.0;
constexpr int ESC_RUNG_HYST_PCT = 5;
constexpr double ESC_EVADE_LEASH_M = 700.0;   // evade goal stays within this of the captain
constexpr double ESC_EVADE_CALM_S = 4.0;      // no threat near for this long: EVADE -> CALM at once
constexpr double ESC_RUNG_DWELL_S = 3.0;      // a rung is held this long before a less severe one
constexpr int ESC_EVADE_SHIELD_HULL_PCT = 70; // shield-only EVADE needs hull below this

constexpr double ATT_NEVER_S = 1e9; // initial age: never attacked

inline double att_next(double age_s, double dt, bool sign) { return sign ? 0.0 : age_s + dt; }
inline bool att_attacked(double age_s) { return age_s < ATT_DECAY_S; }

// negative prev = unknown, ignored.
inline bool att_sign(double prev_hull, double cur_hull, double prev_shield, double cur_shield, int hostile_n)
{
    return (prev_hull >= 0 && cur_hull < prev_hull) || (prev_shield >= 0 && cur_shield < prev_shield) || hostile_n > 0;
}

enum EscRung { RUNG_CALM = 0, RUNG_FIGHT, RUNG_EVADE, RUNG_RETREAT };

// shield % from a reading. max <= 0 = no shields (-1). cur < 0 = unknown: keep `last` (last good %, -1 none). Updates `last`.
inline double esc_shield_pct(int cur, int max, double& last)
{
    if (max <= 0) { last = -1.0; return -1.0; }
    if (cur < 0) return last;
    last = 100.0 * cur / max;
    return last;
}

// shield_pct < 0 or !shield_max_known = shields unknown / none: only the hull rules apply.
// knobs: evade_hull / evade_shield / retreat_hull / retreat_noshield_hull (INI esc_evade_hull_pct etc), evade_shield_hull (shield-only EVADE needs hull below it).
// threat_near / threat_calm_s: EVADE only while a threat is near (or was within ESC_EVADE_CALM_S); without one EVADE -> CALM at once, shield/hull never gate it.
// rung_age_s: time in prev; a less severe rung waits ESC_RUNG_DWELL_S (escalation is immediate).
inline EscRung esc_ladder_core(double hull_pct, bool attacked, double calm_s, EscRung prev, double shield_pct, bool shield_max_known,
                               int evade_hull, int evade_shield, int retreat_hull, int retreat_noshield_hull, bool threat_near, double threat_calm_s, int evade_shield_hull)
{
    const double h = hull_pct < 0 ? 100.0 : hull_pct; // unknown -> healthy
    const bool sh = shield_max_known && shield_pct >= 0;
    const bool hold = threat_near || threat_calm_s < ESC_EVADE_CALM_S;
    const bool retreat_now = h < retreat_hull || (sh && shield_pct <= 0 && h < retreat_noshield_hull);
    const bool evade_now = (h < evade_hull || (sh && shield_pct < evade_shield && h < evade_shield_hull)) && hold;
    if (retreat_now) return RUNG_RETREAT;
    // leaving a rung needs +hysteresis on the hull; shield rules hold the rung while their condition lasts
    if (prev == RUNG_RETREAT && h < retreat_hull + ESC_RUNG_HYST_PCT) return RUNG_RETREAT;
    if (prev == RUNG_RETREAT && sh && shield_pct <= 0 && h < retreat_noshield_hull + ESC_RUNG_HYST_PCT) return RUNG_RETREAT;
    if (evade_now) return RUNG_EVADE;
    if (prev == RUNG_EVADE && !hold) return RUNG_CALM;
    if (prev == RUNG_RETREAT || prev == RUNG_EVADE) {
        const double sh_h = evade_shield_hull + ESC_RUNG_HYST_PCT < 100 ? evade_shield_hull + ESC_RUNG_HYST_PCT : 100.0;
        if (h < evade_hull + ESC_RUNG_HYST_PCT) return RUNG_EVADE;
        if (sh && shield_pct < evade_shield + ESC_RUNG_HYST_PCT && h < sh_h) return RUNG_EVADE;
        if (h >= ESC_RESUME_HULL_PCT && (!sh || shield_pct >= ESC_RESUME_SHIELD_PCT) && calm_s >= ESC_RESUME_CALM_S) return RUNG_CALM;
        return attacked ? RUNG_FIGHT : RUNG_EVADE;
    }
    return attacked ? RUNG_FIGHT : RUNG_CALM;
}

inline EscRung esc_ladder(double hull_pct, bool attacked, double calm_s, EscRung prev, double shield_pct = -1.0, bool shield_max_known = false,
                          int evade_hull = ESC_EVADE_HULL_PCT, int evade_shield = ESC_EVADE_SHIELD_PCT, int retreat_hull = ESC_RETREAT_HULL_PCT, int retreat_noshield_hull = ESC_RETREAT_NOSHIELD_HULL_PCT,
                          bool threat_near = true, double threat_calm_s = 0.0, double rung_age_s = 1e9, int evade_shield_hull = 100)
{
    const EscRung r = esc_ladder_core(hull_pct, attacked, calm_s, prev, shield_pct, shield_max_known, evade_hull, evade_shield, retreat_hull, retreat_noshield_hull, threat_near, threat_calm_s, evade_shield_hull);
    return (r < prev && rung_age_s < ESC_RUNG_DWELL_S) ? prev : r;
}

inline bool mine_resume_ok(double hull_pct, double calm_age_s, bool repaired, double calm_need_s = MINE_RESUME_CALM_S)
{
    return hull_pct >= ESC_RESUME_HULL_PCT && calm_age_s >= calm_need_s && repaired;
}

// why a fled miner still waits: 0 = may resume, 1 = hull (unknown or below the resume %), 2 = not calm long enough.
inline int mine_wait_why(double hull_pct, double calm_age_s, bool repaired, double calm_need_s = MINE_RESUME_CALM_S)
{
    if (!(hull_pct >= ESC_RESUME_HULL_PCT && repaired)) return 1;
    return calm_age_s >= calm_need_s ? 0 : 2;
}

// An escort may detach to fight only when fighting is on, it is not defend/far, and a group member is attacked.
inline bool esc_fight_allowed(bool enabled, bool defend, bool far_real, bool attacked) { return enabled && !defend && !far_real && attacked; }

// WHAT: evade goal offset (m) from the escort, straight away from the threat: keep_m from the threat, and never less than 600 m from the escort.
// Old goal sat on the escort for a threat near keep (or on the slot for a far one): a 30 m step inside the 20 m stop -> ship never moved. Zero rel -> +x.
// capt_rel + leash_m >= 0: the goal is clamped within leash_m of the captain. A goal shorter than band_m -> step of band_m*1.5 away from the threat.
inline CbV3 esc_evade_goal(CbV3 rel_threat, double keep_m, double band_m, CbV3 capt_rel = CbV3{}, double leash_m = -1.0)
{
    const double rl = cb_len(rel_threat);
    const double away = std::max(keep_m - rl, 600.0);
    CbV3 o = rl < 1e-9 ? CbV3{away, 0.0, 0.0} : cb_mul(cb_unit(rel_threat), -away);
    if (leash_m >= 0)
    {
        const CbV3 c = cb_sub(o, capt_rel);
        const double l = cb_len(c);
        if (l > leash_m) o = cb_add(capt_rel, cb_mul(c, leash_m / l));
    }
    if (cb_len(o) < band_m) o = rl < 1e-9 ? CbV3{band_m * 1.5, 0.0, 0.0} : cb_mul(cb_unit(rel_threat), -band_m * 1.5);
    return o;
}
