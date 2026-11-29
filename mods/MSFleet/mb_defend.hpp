// FILE: mods/MSFleet/mb_defend.hpp
// WHAT: pure defend block (escort state: in slot, engage threat near followed ship, return). No UE types, no game names.
// DEPENDS ON: mb_combat.hpp. USED BY: nothing yet (tests/test_defend.cpp).
#pragma once
#include <algorithm>
#include <climits>
#include <cmath>
#include <map>
#include <vector>
#include "mb_combat.hpp"

constexpr double DF_ENGAGE_M = 15000.0;  // engage radius around the followed ship
constexpr double DF_GIVEUP_M = 25000.0;  // give-up radius
constexpr double DF_SLOT_TOL_M = 60.0;   // "back in slot" distance
constexpr double DF_NOPROGRESS_S = 15.0; // firing this long without the enemy hull dropping = give up
constexpr double DF_MAX_ENGAGE_S = 60.0; // firing this long on one target = give up
constexpr double DF_BLACKLIST_S = 180.0; // a given-up target is ignored this long
constexpr double DF_STATION_BLACKLIST_S = 600.0;   // a station that pushes the ladder to EVADE / RETREAT is ignored this long (give-up reason 4)
constexpr double DF_HYST_MIN_M = 25.0;   // keep current target unless another is closer by more than max(this, pct of current d)
constexpr double DF_HYST_PCT = 0.15;   // (unused since the sticky target rule; kept for the constants table)
constexpr double DF_REACH_M = 700.0;    // max cannon reach (observed): fire allowed up to here
constexpr double DF_STICKY_M = 800.0;      // default INI esc_target_sticky_m: the current target stays while its d_self <= this
constexpr double DF_STICKY_OOR_S = 5.0;    // current target beyond DF_REACH_M this long -> may switch to one inside reach (why=range)

enum DfState { DF_INSLOT, DF_ENGAGE, DF_RETURN };
enum DfStance { DF_STAY, DF_BREAK };
struct DfThreat { int id; double d_followed; double d_self; CbV3 rel{}; int hull = 1; bool mobile = true; bool big = false; double ang_deg = 0; bool tgt_cap = false; bool station = false; double radius = 0.0; };   // ang_deg = angle nose-to-target (deg), filled by the caller, 0 = unknown/ignore; tgt_cap = the enemy own target is the escorted ship (captain); station = enemy station row (mobile stays true), radius = station radius m, 0 = unknown
//   // hull <= 0 = dead/dying, not attackable; mobile false (e.g. station) = not engaged   // metres from followed ship, from this escort, rel from this escort
struct DfIn { bool enabled; int caps; DfStance stance; DfState state; int cur_target; double self_to_slot_m; double weapon_range_m; double engage_m, giveup_m; std::vector<DfThreat> th; double sticky_m = 800.0; double cur_oor_s = 0.0; double reach_m = DF_REACH_M; };   // sticky_m = INI esc_target_sticky_m, cur_oor_s = seconds the current target was beyond reach
struct DfOut { DfState state; int target; bool hold_slot; bool kept = false; const char* why = "none"; };   // kept: current target kept (sticky); why: reason the target changed (dead|range|leash|blacklist|none)
inline bool df_armed(int caps) { return caps >= 0 && (caps & 4) != 0; }

// WHAT: closest threat within limit_m (measured from self if use_self, else from followed ship); -1 if none.
//       filter_engage: only threats with d_followed <= engage_m are candidates.
inline int df_pick(const DfIn& in, double limit_m, bool use_self, bool filter_engage)
{
    std::vector<CbCand> c;
    for (const DfThreat& t : in.th)
    {
        if (filter_engage && t.d_followed > in.engage_m) continue;
        c.push_back({t.id, use_self ? t.d_self : t.d_followed, 0, false});
    }
    return cb_pick(CB_CLOSEST, c, limit_m);
}

constexpr int DF_MAX_ROWS = 32;   // rows read per MSCore call
struct DfRow { int id; double d; CbV3 rel; int hull = 1; bool big = false; };   // one MSCore enemy row (d, rel = metres relative to the asked ship)

// WHAT: threats = rows near the followed ship. d_self/rel from the same id in self_rows (asked about the escort). A followed row missing in self_rows is dropped.
inline std::vector<DfThreat> df_merge(const std::vector<DfRow>& followed, const std::vector<DfRow>& self_rows)
{
    std::vector<DfThreat> o;
    for (const DfRow& f : followed)
        for (const DfRow& s : self_rows)
            if (s.id == f.id) { o.push_back({f.id, f.d, s.d, s.rel, s.hull, true, s.big}); break; }   // hull + big from the escort own row
    return o;
}

// WHAT: STICKY pick. The current target stays while valid: alive (hull > 0), mobile, not blacklisted, d_followed <= max_followed_m (the leash around the followed ship) and d_self <= sticky_m.
//       No distance-margin switching. Only exception: cur beyond reach_m (DF_REACH_M) for more than DF_STICKY_OOR_S (cur_oor_s) while another valid threat is inside reach -> that one (why=range).
//       cur invalid: nearest valid by d_self (ties: lowest id). why_out = why the current target was lost (dead|blacklist|leash|range), "none" when cur was kept / there was none. -1 none.
inline int df_pick_nearest(const std::vector<DfThreat>& th, int cur, const std::vector<int>& black, double max_followed_m, bool* kept = nullptr, double sticky_m = DF_STICKY_M, double cur_oor_s = 0.0, const char** why_out = nullptr, double reach_m = DF_REACH_M)
{
    if (kept) *kept = false;
    if (why_out) *why_out = "none";
    const DfThreat* best = nullptr; const DfThreat* reach = nullptr; const DfThreat* cu = nullptr; const char* cw = "dead";
    auto closer = [](const DfThreat* a, const DfThreat* b) { return !b || a->d_self < b->d_self || (a->d_self == b->d_self && a->id < b->id); };
    for (const DfThreat& t : th)
    {
        const bool bl = std::find(black.begin(), black.end(), t.id) != black.end();
        if (t.id == cur) cw = (t.hull <= 0 || !t.mobile) ? "dead" : bl ? "blacklist" : t.d_followed > max_followed_m ? "leash" : "range";
        if (t.hull <= 0 || !t.mobile || t.d_followed > max_followed_m || bl) continue;
        if (t.id == cur && t.d_self <= sticky_m) cu = &t;
        if (closer(&t, best)) best = &t;
        if (t.d_self <= reach_m && closer(&t, reach)) reach = &t;
    }
    if (cu)
    {
        if (cur_oor_s > DF_STICKY_OOR_S && cu->d_self > reach_m && reach && reach != cu) { if (why_out) *why_out = "range"; return reach->id; }
        if (kept) *kept = true;
        return cur;
    }
    if (why_out && cur >= 0) *why_out = cw;
    if (best && !cu)
    {   // front-first: among valid threats within 20% of the nearest, the one nearest the nose (ang_deg > 0 = known; 0 = ignore)
        const DfThreat* fr = nullptr;
        for (const DfThreat& t : th)
        {
            if (t.hull <= 0 || !t.mobile || t.d_followed > max_followed_m || std::find(black.begin(), black.end(), t.id) != black.end()) continue;
            if (t.ang_deg > 0.0 && t.d_self <= best->d_self * 1.2 && (!fr || t.ang_deg < fr->ang_deg)) fr = &t;
        }
        if (fr) best = fr;
    }
    return best ? best->id : -1;
}
// WHAT: spread the escorts over the enemies: drop the threats that `taken` (targets of the ships ahead of this one in the group) already fight.
//       No other threat left (a lone enemy) = the list unchanged, so everyone still focuses a single target. A ship's own sticky target stays only while it is not in `taken`.
inline std::vector<DfThreat> df_spread(const std::vector<DfThreat>& th, const std::vector<int>& taken)
{
    if (taken.empty()) return th;
    std::vector<DfThreat> o;
    for (const DfThreat& t : th) if (std::find(taken.begin(), taken.end(), t.id) == taken.end()) o.push_back(t);
    return o.empty() ? th : o;
}
// WHAT: split of attackers on one station job: n = rows.size(); k = n >= 1 ? max(1, n/2) : 0 attackers stay on the station (keepers; a lone attacker keeps it). Stable: kept = prev (in prev order) that are still rows;
//       more than k -> the k nearest to the station (d, id); fewer -> add the nearest non-kept (d, id). Distance changes alone never swap keepers.
struct DfStRow { int id; double d; };   // one attacker and its distance to the job station
inline std::vector<int> df_split_keepers(const std::vector<DfStRow>& rows, const std::vector<int>& prev)
{
    const size_t n = rows.size();
    const size_t k = n >= 1 ? std::max<size_t>(1, n / 2) : 0;
    auto dist_of = [&](int id) { for (const DfStRow& r : rows) if (r.id == id) return r.d; return 1e18; };
    auto before = [&](int a, int b) { const double da = dist_of(a), db = dist_of(b); return da != db ? da < db : a < b; };
    std::vector<int> kept;
    for (int id : prev)
    {
        bool in_rows = false;
        for (const DfStRow& r : rows) if (r.id == id) in_rows = true;
        if (in_rows && std::find(kept.begin(), kept.end(), id) == kept.end()) kept.push_back(id);
    }
    if (kept.size() > k) { std::sort(kept.begin(), kept.end(), before); kept.resize(k); }
    if (kept.size() < k)
    {
        std::vector<int> rest;
        for (const DfStRow& r : rows) if (std::find(kept.begin(), kept.end(), r.id) == kept.end()) rest.push_back(r.id);
        std::sort(rest.begin(), rest.end(), before);
        for (int id : rest) { if (kept.size() >= k) break; kept.push_back(id); }
    }
    return kept;
}

// WHAT: station an escort / defender may shoot from where it is: station rows with hull > 0 and d_followed <= zone_m. A NEW candidate needs (d_self - radius) <= reach_m; the CURRENT one (cur) is kept while (d_self - radius) <= reach_m * 1.15 (kept = true).
//       Else the nearest candidate by d_self (ties: lowest id). -1 none. radius 0 = unknown = centre distance.
inline int df_pick_station_reach(const std::vector<DfThreat>& rows, int cur, double reach_m, double zone_m, bool* kept = nullptr)
{
    if (kept) *kept = false;
    const DfThreat* best = nullptr;
    for (const DfThreat& t : rows)
    {
        if (!t.station || t.hull <= 0 || t.d_followed > zone_m) continue;
        const double d = t.d_self - std::max(t.radius, 0.0);
        if (t.id == cur) { if (d <= reach_m * 1.15) { if (kept) *kept = true; return cur; } continue; }
        if (d <= reach_m && (!best || t.d_self < best->d_self || (t.d_self == best->d_self && t.id < best->id))) best = &t;
    }
    return best ? best->id : -1;
}
// WHAT: finish rule: the station is nearly dead = ships stop ignoring it. pct <= 0 = off. True when hull > 0, max_hull > 0 and hull * 100 <= max_hull * pct.
inline bool df_station_finish(int hull, int max_hull, int pct)
{
    return pct > 0 && max_hull > 0 && hull > 0 && static_cast<long long>(hull) * 100 <= static_cast<long long>(max_hull) * pct;
}
// WHAT: ids of enemies that shoot the captain (tgt_cap), alive (hull>0), mobile, d_followed <= zone_m. Order: d_followed asc, ties lowest id.
inline std::vector<int> df_captain_list(const std::vector<DfThreat>& th, double zone_m)
{
    std::vector<const DfThreat*> v;
    for (const DfThreat& t : th) if (t.tgt_cap && t.hull > 0 && t.mobile && t.d_followed <= zone_m) v.push_back(&t);
    std::sort(v.begin(), v.end(), [](const DfThreat* a, const DfThreat* b) { return a->d_followed < b->d_followed || (a->d_followed == b->d_followed && a->id < b->id); });
    std::vector<int> o; for (const DfThreat* t : v) o.push_back(t->id);
    return o;
}
// WHAT: captain shooters as threat rows (same filter as df_captain_list), blacklist NOT applied. Order d_followed asc, ties lowest id.
inline std::vector<DfThreat> df_cap_only(const std::vector<DfThreat>& th, double zone_m)
{
    std::vector<DfThreat> v;
    for (const DfThreat& t : th) if (t.tgt_cap && t.hull > 0 && t.mobile && t.d_followed <= zone_m) v.push_back(t);
    std::sort(v.begin(), v.end(), [](const DfThreat& a, const DfThreat& b) { return a.d_followed < b.d_followed || (a.d_followed == b.d_followed && a.id < b.id); });
    return v;
}
// WHAT: captain-first pick. List empty -> -1 (caller keeps the old logic). cur in the list -> cur (sticky inside the list, *kept=true). Else (cur outside the list = PREEMPT, no sticky hold) -> list.front(). Caller passes th already blacklist-filtered.
inline int df_pick_captain(const std::vector<DfThreat>& th, int cur, double zone_m, bool* kept = nullptr)
{
    if (kept) *kept = false;
    const std::vector<int> l = df_captain_list(th, zone_m);
    if (l.empty()) return -1;
    if (std::find(l.begin(), l.end(), cur) != l.end()) { if (kept) *kept = true; return cur; }
    return l.front();
}

constexpr double DF_AIM_DEG = 5.0;      // fire only with the nose this close to the target
constexpr double DF_FIRE_TOL_M = 25.0;  // fire while d <= stand-off + this
constexpr double DF_BACK_TOL_M = 50.0;  // back off when d < stand-off - this
constexpr double DF_NOHIT_S = 8.0;      // aimed fire this long with no hull drop = log nohit
constexpr double DF_ORBIT_TOL_M = 20.0; // approach until d <= R + this, then orbit
constexpr double DF_FLIP_MIN_S = 4.0, DF_FLIP_SPAN_S = 3.0;   // orbit direction flips every 4..7 s
// WHAT: orbit state per escort. ang = bearing (rad) of the goal around the target in the horizontal (x,y) plane; flip_t = seconds to the next direction flip.
struct DfOrbit { bool on = false; double ang = 0; int dir = 1; double flip_t = 0; unsigned ctr = 0; };
// WHAT: deterministic flip time 4..7 s from (sid, ctr), no rand().
inline double df_flip_s(int sid, unsigned ctr) { unsigned h = static_cast<unsigned>(sid) * 2654435761u + ctr * 40503u + 12345u; h ^= h >> 13; h *= 2246822519u; h ^= h >> 16; return DF_FLIP_MIN_S + (h % 3001u) / 1000.0; }
inline CbV3 df_standoff_off(CbV3 rel, double so_m);
// WHAT: next goal as an offset from the escort. rel = target position relative to the escort. Approach (d > R + tol): the point R from the target on the line to it.
//       Orbit: goal = target + R*(cos a, sin a, 0) (circle in the horizontal plane through the target); a starts at the escort's current bearing, moves dir*dps*dt, dir flips on the timer. Never the target itself (R > 0).
inline CbV3 df_orbit_goal(CbV3 rel, double R, double dps, double dt, int sid, DfOrbit& st, bool* orbiting = nullptr)
{
    const double d = cb_len(rel);
    if (d > R + DF_ORBIT_TOL_M || d < 1e-9) { st.on = false; if (orbiting) *orbiting = false; return df_standoff_off(rel, R); }
    if (!st.on) { st.on = true; st.ang = std::atan2(-rel.y, -rel.x); st.flip_t = df_flip_s(sid, st.ctr); }
    st.ang += st.dir * dps * dt * 3.14159265358979323846 / 180.0;
    st.flip_t -= dt;
    if (st.flip_t <= 0.0) { st.dir = -st.dir; ++st.ctr; st.flip_t = df_flip_s(sid, st.ctr); }
    if (orbiting) *orbiting = true;
    return CbV3{rel.x + R * std::cos(st.ang), rel.y + R * std::sin(st.ang), rel.z};
}
// WHAT: offset from the escort to the point so_m from the enemy on the line enemy->escort (both directions). Zero when rel is zero.
inline CbV3 df_standoff_off(CbV3 rel, double so_m)
{
    const double l = cb_len(rel);
    if (l < 1e-9) return CbV3{};
    return cb_sub(rel, cb_mul(cb_unit(rel), so_m));
}
// WHAT: fire gate: a target, nose within DF_AIM_DEG, d within reach_m (DF_REACH_M default).
inline bool df_fire_ok(int target, double angle_deg, double d_m, double reach_m = DF_REACH_M) { return target >= 0 && angle_deg <= DF_AIM_DEG && d_m <= reach_m; }

// WHAT: per-target progress while fighting. engaged/since count only seconds with fire on.
struct DfProg { int tgt = -1; int best = INT_MAX; double since = 0, engaged = 0; int last_hull = INT_MIN; bool fired = false, nohit = false; };
inline bool df_nohit_due(const DfProg& p) { return p.fired && !p.nohit && p.since >= DF_NOHIT_S; }   // caller logs once and sets nohit
// WHAT: advance by dt. Returns 0 keep going, 1 = no hull progress for DF_NOPROGRESS_S, 2 = engaged more than max_engage_s. Target change resets. max_engage_s: station targets pass 1e9 (no engaged-time cap; the 15 s no-progress rule stays).
inline int df_prog_update(DfProg& p, int tgt, bool firing, int hull, double dt, double max_engage_s = DF_MAX_ENGAGE_S)
{
    if (tgt < 0) { p = DfProg{}; return 0; }
    if (tgt != p.tgt) { p = DfProg{}; p.tgt = tgt; p.best = hull; }
    if (hull < p.best) { p.best = hull; p.since = 0; }
    if (firing) { p.since += dt; p.engaged += dt; p.fired = true; }
    if (firing && p.since >= DF_NOPROGRESS_S) return 1;
    if (firing && p.engaged > max_engage_s) return 2;
    return 0;
}
// WHAT: blacklist id -> expiry time (s). add / prune expired / drop blacklisted threats.
inline void df_black_add(std::map<int, double>& b, int id, double now_s) { b[id] = now_s + DF_BLACKLIST_S; }
inline void df_black_prune(std::map<int, double>& b, double now_s) { for (auto i = b.begin(); i != b.end();) i = (i->second <= now_s) ? b.erase(i) : std::next(i); }
inline std::vector<DfThreat> df_black_filter(const std::vector<DfThreat>& th, const std::map<int, double>& b, double now_s)
{
    std::vector<DfThreat> o;
    for (const DfThreat& t : th) { auto i = b.find(t.id); if (i == b.end() || i->second <= now_s) o.push_back(t); }
    return o;
}

// ---- escort DEFEND ZONE (INI esc_defend_zone_m, default 3000): HARD leash around the ESCORTED ship ----
// Unified semantics (replaces ESC_THREAT_M as engage radius and ESC_GIVEUP_M as give-up radius of the escort; both were around the followed ship too):
//   * a target is eligible only if its distance to the ESCORTED ship (d_followed) <= zone; nearest-first ordering still uses the escort's own distance (d_self);
//   * a current target with d_followed > zone is dropped (why=leash) and blacklisted esc_zone_blacklist_s; the sticky rule never keeps it;
//   * escort farther than zone from the escorted ship: break off (blacklist current target, no targets, fire/strafe/throttle/face job off, follow flies back to the slot);
//     re-enter only when back within 0.9*zone (hysteresis);
//   * the fight leash around the slot (movement): Stay = min(FIGHT_LEASH_STAY_M, zone), Break = zone.
//   * Break target choice: escort_fight_leash_m (INI, 100-5000) measured from the CAPTAIN (tgt_leash in mb_escort.hpp), not the zone.
//   The Defender with anchor keeps its own giveup leash. ESC_THREAT_M stays the threat-ladder radius only.
constexpr double DF_ZONE_HYST = 0.9;   // re-enter the fight when the escort is back within this fraction of the zone
inline bool df_zone_ok(const DfThreat& t, double zone_m) { return t.d_followed <= zone_m; }
inline std::vector<DfThreat> df_zone_filter(const std::vector<DfThreat>& th, double zone_m)
{
    std::vector<DfThreat> o;
    for (const DfThreat& t : th) if (df_zone_ok(t, zone_m)) o.push_back(t);
    return o;
}
// WHAT: true when the current target is known (in th) and now beyond the zone of the escorted ship.
inline bool df_zone_cur_out(const std::vector<DfThreat>& th, int cur, double zone_m)
{
    if (cur < 0) return false;
    for (const DfThreat& t : th) if (t.id == cur) return !df_zone_ok(t, zone_m);
    return false;
}
// WHAT: escort-out-of-zone state with hysteresis: out when d_ef > zone, stays out until d_ef <= DF_ZONE_HYST * zone.
inline bool df_zone_out(bool prev_out, double d_escort_followed_m, double zone_m)
{
    if (d_escort_followed_m > zone_m) return true;
    if (prev_out && d_escort_followed_m > DF_ZONE_HYST * zone_m) return true;
    return false;
}
// WHAT: fight leash around the slot: Stay = min(stay_m, zone), Break = zone.
inline double df_zone_leash(DfStance st, double stay_m, double zone_m) { return st == DF_STAY ? std::min(stay_m, zone_m) : zone_m; }
inline void df_black_add_s(std::map<int, double>& b, int id, double now_s, double dur_s) { b[id] = now_s + dur_s; }

// ---- HARD RECALL (INI esc_recall_mult_x10, default 20 = 2.0 x zone; optional per-group FleetEscort.txt field): escort only ----
// Escort farther than mult * zone from the escorted ship: drop the attack/pursuit and fly straight back (follow). Wins over every fight state.
// Hysteresis: once recalled stay recalled until the escort is back within 1.0 x zone of the escorted ship.
inline bool df_recall(double d_followed_m, double zone_m, double mult, bool recalled)
{
    if (d_followed_m > mult * zone_m) return true;
    return recalled && d_followed_m > zone_m;
}

// ---- TARGET GONE (stolen kill / removed target): the fight must end at once, nothing may depend on the dead target ----
enum DfGone { DFG_NONE, DFG_DEAD, DFG_ABSENT, DFG_HULL0, DFG_INVALID };
// WHAT: why the target id is no longer attackable, DFG_NONE while it still is. Row present: non-finite numbers = INVALID, hull <= 0 = HULL0, not mobile = DEAD.
//       Row absent from th: ABSENT once it has been absent more than absent_max_s (absent_s = seconds absent so far). id < 0 = nothing to lose.
inline DfGone df_target_gone(const std::vector<DfThreat>& th, int id, double absent_s, double absent_max_s = 0.5)
{
    if (id < 0) return DFG_NONE;
    for (const DfThreat& t : th)
        if (t.id == id)
        {
            if (!std::isfinite(t.d_self) || !std::isfinite(t.d_followed) || !std::isfinite(t.rel.x) || !std::isfinite(t.rel.y) || !std::isfinite(t.rel.z)) return DFG_INVALID;
            if (t.hull <= 0) return DFG_HULL0;
            if (!t.mobile) return DFG_DEAD;
            return DFG_NONE;
        }
    return absent_s > absent_max_s ? DFG_ABSENT : DFG_NONE;
}
inline const char* df_gone_why(DfGone g) { return g == DFG_DEAD ? "dead" : g == DFG_ABSENT ? "absent" : g == DFG_HULL0 ? "hull0" : g == DFG_INVALID ? "invalid" : "none"; }
// WHAT: seconds the target id has been absent from the rows (reset when present).
inline double df_absent_update(bool present, double absent_s, double dt) { return present ? 0.0 : absent_s + dt; }
// WHAT: fight movement owns the ship only with a live target (target id >= 0), the FIGHT rung and inside the leash. Never with target -1.
inline bool df_fmove(int target, bool rung_fight, bool fm_out) { return target >= 0 && rung_fight && !fm_out; }

// WHAT: offset from the escort to the stand-off point on the line to the enemy (enemy rel minus unit(rel) * stand_m). Inside stand_m or rel zero: zero vector.
inline CbV3 df_approach_off(CbV3 rel, double stand_m)
{
    const double l = cb_len(rel);
    if (l <= stand_m || l < 1e-9) return CbV3{};
    return cb_sub(rel, cb_mul(cb_unit(rel), stand_m));
}

// WHAT: weapon range: the manual INI value when > 0, else the MSCore value when > 0, else 0 (unknown).
inline double df_range_m(double manual_m, double msc_m) { return manual_m > 0 ? manual_m : (msc_m > 0 ? msc_m : 0.0); }

// WHAT: fire only with a target and cb_fire_ok(angle, dist, range).
inline bool df_fire_wanted(int target, double angle_deg, double dist_m, double range_m) { return target >= 0 && cb_fire_ok(angle_deg, dist_m, range_m); }

inline DfOut df_step(const DfIn& in)
{
    if (!in.enabled || !df_armed(in.caps)) return {DF_INSLOT, -1, true};
    const bool back = in.self_to_slot_m <= DF_SLOT_TOL_M;
    if (in.stance == DF_STAY)
    {
        if (in.state != DF_INSLOT)
        {
            if (back) return {DF_INSLOT, -1, true};
            return {DF_RETURN, -1, false};
        }
        { bool k = false; const int ct = df_pick_captain(in.th, in.cur_target, in.engage_m, &k); if (ct >= 0) return {DF_INSLOT, ct, true, k, "captain_attacker"}; }
        if (in.weapon_range_m > 0 && in.cur_target >= 0)
            for (const DfThreat& c : in.th)   // sticky: keep the current target while valid (alive, mobile, near the followed ship, d_self <= sticky_m)
                if (c.id == in.cur_target && c.hull > 0 && c.mobile && c.d_followed <= in.engage_m && c.d_self <= in.sticky_m) return {DF_INSLOT, c.id, true, true};
        const int t = in.weapon_range_m <= 0 ? -1 : df_pick(in, in.weapon_range_m, true, true);
        return {DF_INSLOT, t, true};
    }
    { bool k = false; const int ct = df_pick_captain(in.th, in.cur_target, in.engage_m, &k); if (ct >= 0) return {DF_ENGAGE, ct, false, k, "captain_attacker"}; }
    if (in.state == DF_ENGAGE)
    {
        bool kept = false; const char* why = "none";
        const int t = df_pick_nearest(in.th, in.cur_target, {}, in.giveup_m, &kept, in.sticky_m, in.cur_oor_s, &why, in.reach_m);
        if (t >= 0) return {DF_ENGAGE, t, false, kept, why};
        return {DF_RETURN, -1, false, false, why};
    }
    const int t = df_pick_nearest(in.th, -1, {}, in.engage_m, nullptr, DF_STICKY_M, 0.0, nullptr, in.reach_m);
    if (t >= 0) return {DF_ENGAGE, t, false};
    if (in.state == DF_RETURN && !back) return {DF_RETURN, -1, false};
    return {DF_INSLOT, -1, true};
}

// ---- attack-run cycle (no face-point API: the nose follows the goal points) ----
// ORBIT: tangent leg at radius R. IN: goal holds distance R on the line to the target (nose on target). ORBIT->IN after DF_RUN_ORBIT_S when the nose is within DF_RUN_IN_ANG_DEG of the target (any distance); IN->ORBIT after DF_RUN_IN_S, or after the nose stayed within DF_AIM_DEG for DF_AIM_HOLD_S (and DF_RUN_MIN_DWELL_S in the phase).
constexpr double DF_RUN_ORBIT_S = 3.0;      // min orbit leg before an IN leg
constexpr double DF_RUN_IN_S = 4.0;         // max IN leg
constexpr double DF_RUN_MIN_DWELL_S = 2.0;  // min time in any phase (hysteresis)
constexpr double DF_RUN_IN_ANG_DEG = 60.0;  // ORBIT->IN only with the nose this close to the target
constexpr double DF_AIM_HOLD_S = 1.5;       // nose within DF_AIM_DEG this long ends the IN leg
constexpr double DF_RUN_MIN_OFF_M = 25.0;   // goal offset never shorter than this
constexpr double DF_RUN_LEAD_S = 1.0;       // orbit goal is this many seconds of dps ahead of the escort bearing
constexpr double DF_BULLET_MPS = 148.0;     // fallback bullet speed (6.667 m/frame x 22.4 tps); live value = learned (df_ballistics), INI esc_bullet_mps when it cannot be learned
constexpr double DF_TPS_FALLBACK = 22.4;    // sim ticks per wall second until the rate is measured (MSCore_sim_rate)
constexpr double DF_TPS_FRESH_S = 20.0;     // a measured rate older than this is stale (last good rate used)
constexpr double DF_TPS_MIN = 5.0, DF_TPS_MAX = 90.0;   // a measured rate outside this is rejected
constexpr double DF_LEAD_MAX_S = 2.0;
constexpr double DF_LEAD_T_MAX_S = 0.0;     // lead flight-time cap in s, 0 = no cap (optional manual; default INI esc_lead_t_max_s = 0)
constexpr double DF_LEAD_VMAX_MPS = 100.0;  // target speed above this = unreliable velocity (was an INI key, retired)
constexpr int DF_BULLET_DMG = 2;           // game fact: one cannon bullet does 2 damage (hit estimate in the PROBE fight lines; was an INI key, retired)
constexpr double DF_LEAD_SANE_MAX_S = 6.0;  // flight time sanity max when the bullet lifetime is unknown (life_s = 0): an unknown lifetime never gives a longer lead
constexpr double DF_VEL_ALPHA = 0.4;
enum DfPhase { DFP_ORBIT, DFP_IN };
struct DfRun { DfPhase phase = DFP_ORBIT; int dir = 1; double t_phase = 0, flip_t = 0, aim_t = 0; unsigned ctr = 0; bool init = false; };
// WHAT: guarantee a non-zero goal offset (never the escort's own position): fallback when |off| < 1 m.
inline CbV3 df_nonzero(CbV3 off, double R) { return cb_len(off) < 1.0 ? CbV3{R > 1.0 ? R : 1.0, 0, 0} : off; }
// WHAT: fire wanted in the attack run: nose within DF_AIM_DEG and d <= reach_m, whatever the phase (in_leg unused, kept for the call shape).
inline bool df_fire_wanted_run(bool in_leg, double ang_deg, double d_m, double reach_m = 700.0) { (void)in_leg; return ang_deg <= DF_AIM_DEG && d_m <= reach_m; }
// WHAT: next goal OFFSET from the escort (never zero, >= DF_RUN_MIN_OFF_M except the degenerate rel=0 case). rel = target pos minus escort pos (m); ang_deg = nose-to-target angle (0 = unknown/aimed). Advances st by dt. *in_leg = IN leg.
inline CbV3 df_run_goal(CbV3 rel, double R, double dps, double dt, int sid, DfRun& st, bool* in_leg = nullptr, double ang_deg = 0.0)
{
    if (R < 1.0) R = 1.0;
    if (dps < 1.0) dps = 1.0;
    if (!st.init) { st = DfRun{}; st.init = true; st.flip_t = df_flip_s(sid, 0); }
    st.t_phase += dt;
    st.flip_t -= dt;
    if (st.flip_t <= 0.0) { st.dir = -st.dir; ++st.ctr; st.flip_t = df_flip_s(sid, st.ctr); }
    const double d = cb_len(rel);
    if (d < 1e-9) { st.phase = DFP_ORBIT; st.t_phase = 0; st.aim_t = 0; if (in_leg) *in_leg = false; return CbV3{R, 0, 0}; }
    if (st.phase == DFP_IN)
    {
        st.aim_t = ang_deg <= DF_AIM_DEG ? st.aim_t + dt : 0.0;
        if (st.t_phase >= DF_RUN_IN_S || (st.aim_t >= DF_AIM_HOLD_S && st.t_phase >= DF_RUN_MIN_DWELL_S)) { st.phase = DFP_ORBIT; st.t_phase = 0; st.aim_t = 0; }
    }
    else if (st.t_phase >= DF_RUN_ORBIT_S && ang_deg <= DF_RUN_IN_ANG_DEG) { st.phase = DFP_IN; st.t_phase = 0; st.aim_t = 0; }
    if (in_leg) *in_leg = st.phase == DFP_IN;
    if (st.phase == DFP_IN)
    {
        const CbV3 off = cb_sub(rel, cb_mul(cb_unit(rel), R));
        if (cb_len(off) >= DF_RUN_MIN_OFF_M) return off;
        CbV3 t{-rel.y, rel.x, 0};
        t = cb_len(t) < 1e-9 ? CbV3{1, 0, 0} : cb_unit(t);
        return cb_mul(t, st.dir * DF_RUN_MIN_OFF_M);
    }
    const double a = std::atan2(-rel.y, -rel.x) + st.dir * dps * DF_RUN_LEAD_S * 3.14159265358979323846 / 180.0;
    return df_nonzero(CbV3{rel.x + R * std::cos(a), rel.y + R * std::sin(a), rel.z}, R);
}

// ---- target lead ----
// WHAT: flight time to the target, d / bullet_mps, clamped 0..DF_LEAD_MAX_S. bullet <= 0 -> 0.
inline double df_lead(double d_m, double bullet_mps) { if (bullet_mps <= 0 || d_m <= 0) return 0.0; const double t = d_m / bullet_mps; return t > DF_LEAD_MAX_S ? DF_LEAD_MAX_S : t; }
// WHAT: lead point relative to the escort = target_rel + target_vel * df_lead(|target_rel|).
inline CbV3 df_lead_pt(CbV3 target_rel, CbV3 target_vel_mps, double bullet_mps = DF_BULLET_MPS) { return cb_add(target_rel, cb_mul(target_vel_mps, df_lead(cb_len(target_rel), bullet_mps))); }
// WHAT: EMA of target velocity samples.
inline CbV3 df_vel_smooth(CbV3 prev, CbV3 sample, double alpha = DF_VEL_ALPHA) { return cb_add(cb_mul(prev, 1.0 - alpha), cb_mul(sample, alpha)); }
// WHAT: slot offset advanced by the captain's velocity * lookahead_s.
inline CbV3 df_captain_lead(CbV3 slot_off, CbV3 captain_vel_mps, double lookahead_s) { return cb_add(slot_off, cb_mul(captain_vel_mps, lookahead_s)); }


// ---- fight aim (lead point, fire gate, hit counters, range band by target size) ----
constexpr double ESC_SHOT_PERIOD_S = 5.0 / DF_TPS_FALLBACK;   // fallback shot period: TimeBetweenShots 5 frames at the fallback 22.4 tps (live: df_shot_period_s)
constexpr double DF_FIRE_GATE_DEG = 4.0;           // default INI esc_fire_gate_deg (was 2.5: too tight for a ship that is weaving)
struct DfBand { double lo, hi; };
constexpr double DF_SLOW_TARGET_MPS = 8.0;         // a target slower than this is also fired at on the raw angle
constexpr double DF_DODGE_GATE_DEG = 5.0, DF_DODGE_ACCEL_MPS2 = 15.0, DF_DODGE_HI_M = 250.0;   // defaults INI esc_dodge_gate_deg / esc_dodge_accel_mps2; closer band edge for a dodging small target
// WHAT: lead solve, closed form (cb_aim): the bullet (speed bullet_mps) meets the target at the smallest t >= 0 with |rel + vr*t| = bullet_mps*t, vr = v_target (v_target - v_own when inherit).
//       cap_s > 0: flight time capped to cap_s (manual). life_s > 0: bullet lifetime; UNCAPPED flight time over it -> beyond, ok = false, aim = rel + vr * life_s (farthest reachable point on the path). The cap only limits the aim look-ahead, reach is physics.
//       No solution (target outruns the bullet): t = min(|rel| / bullet, life_s or DF_LEAD_SANE_MAX_S), aim = rel + vr * t, ok = false, beyond = true (held lead, never raw). life_s = 0: a found solution is bounded to DF_LEAD_SANE_MAX_S. bullet <= 0 or zero rel: aim = rel, t = 0, ok = true.
struct DfLead { CbV3 aim; double t = 0.0; bool ok = true; bool beyond = false; };
inline DfLead lead_solve(CbV3 rel, CbV3 v_target, CbV3 v_own, double bullet_mps, bool inherit, double cap_s, double life_s)
{
    DfLead o; o.aim = rel;
    if (bullet_mps <= 0.0 || cb_len(rel) < 1e-9) return o;
    const CbV3 vr = inherit ? cb_sub(v_target, v_own) : v_target;
    const CbAim a = cb_aim(CbV3{}, CbV3{}, rel, vr, bullet_mps);
    if (!a.ok)
    {   // no intercept: hold the lead at the farthest point a bullet can reach on the predicted path (direct flight time, lifetime-capped)
        const double d_t = cb_len(rel) / bullet_mps;
        o.t = life_s > 0.0 ? std::min(d_t, life_s) : std::min(d_t, DF_LEAD_SANE_MAX_S);
        o.aim = cb_add(rel, cb_mul(vr, o.t)); o.ok = false; o.beyond = true; return o;
    }
    o.t = a.t;
    if (cap_s > 0.0 && o.t > cap_s) o.t = cap_s;
    if (life_s > 0.0 && a.t > life_s + 1e-9)
    {   // reached only after the bullet dies: hold at the farthest reachable point (beyond forces fire reach 0)
        o.t = life_s; o.aim = cb_add(rel, cb_mul(vr, o.t)); o.ok = false; o.beyond = true; return o;
    }
    if (life_s <= 0.0 && o.t > DF_LEAD_SANE_MAX_S) o.t = DF_LEAD_SANE_MAX_S;   // lifetime unknown: sanity bound
    o.aim = cb_add(rel, cb_mul(vr, o.t));
    return o;
}
// WHAT: aim point relative to the escort = lead_solve without a lifetime check. t_max <= 0 = no cap. *t_out = flight time used.
inline CbV3 lead_point(CbV3 rel, CbV3 v_target, CbV3 v_own, double bullet_mps, bool inherit, double t_max = DF_LEAD_T_MAX_S, double* t_out = nullptr)
{
    const DfLead l = lead_solve(rel, v_target, v_own, bullet_mps, inherit, t_max, 0.0);
    if (t_out) *t_out = l.t;
    return l.aim;
}
// WHAT: fire gate of the fight core: angle (nose to the LEAD point) within gate_deg and d within reach_m.
inline bool df_fire_gate(double lead_ang_deg, double d_m, double gate_deg = DF_FIRE_GATE_DEG, double reach_m = 700.0) { return lead_ang_deg <= gate_deg && d_m <= reach_m; }
// WHAT: FIRE decision. Depends ONLY on aim, range, target alive: never on throttle / strafe / phase / face job. (target_ok = target exists, rung FIGHT, not given up.)
//       Open (lead reliable): lead_err <= gate OR raw angle <= 1.5*gate. A dodging target uses dodge_gate_deg as gate.
//       unreliable (target |v| over DF_LEAD_VMAX_MPS or a dodging/accelerating target): the lead point is not trusted, only the RAW angle counts (raw <= 1.5*gate).
//       Hysteresis: once firing, keep firing while lead_err < 2*gate or raw < 2*gate (raw only when unreliable). v_target_mps is kept for the call shape (unused).
inline bool df_fire_decide(bool target_ok, bool firing, double lead_err_deg, double raw_ang_deg, double v_target_mps, bool dodge, double d_m, double gate_deg, double dodge_gate_deg, double reach_m = 700.0, bool unreliable = false)
{
    (void)v_target_mps;
    if (!target_ok || d_m > reach_m) return false;
    const double g = dodge ? dodge_gate_deg : gate_deg;
    if (raw_ang_deg <= 1.5 * g || (!unreliable && lead_err_deg <= g)) return true;
    return firing && (raw_ang_deg < 2.0 * g || (!unreliable && lead_err_deg < 2.0 * g));
}
// WHAT: velocity used for the lead: scaled down to vmax_mps when faster (never dropped). *unreliable = the raw speed was over vmax.
inline CbV3 df_lead_vel(CbV3 v, double vmax_mps, bool* unreliable = nullptr)
{
    const double s = cb_len(v);
    if (unreliable) *unreliable = s > vmax_mps;
    return (s > vmax_mps && s > 1e-9) ? cb_mul(v, vmax_mps / s) : v;
}
// ---- fast-target class (pass 12 log analysis: the straight-line lead is wrong on a dasher, aim at the current position) ----
constexpr double DF_FAST_V_MPS = 100.0, DF_FAST_REACH_M = 300.0, DF_FAST_LO_M = 250.0, DF_FAST_HI_M = 350.0;   // defaults INI esc_fast_v_mps / esc_fast_reach_m / esc_fight_range_fast_lo_m / _hi_m
// WHAT: fast target = |v| above fast_v_mps or dodging.
inline bool df_fast(double vmag_mps, bool dodge, double fast_v_mps = DF_FAST_V_MPS) { return dodge || vmag_mps > fast_v_mps; }
// WHAT: aim point relative to the escort = lead_point (flight time clamped to t_max). Pass 16: NO raw-aim policy for fast targets / |v| > vmax / beyond the cap (a dasher aimed at its raw position can never be hit); fast and vmax_mps are kept for the call shape only (unused). The velocity comes from enemy_predict. *t_out = flight time used. Raw only for bullet <= 0 or rel = 0.
inline CbV3 df_aim_point(CbV3 rel, CbV3 v_target, CbV3 v_own, double bullet_mps, bool inherit, double t_max, double vmax_mps, bool fast, double* t_out = nullptr, double life_s = 0.0, bool* beyond = nullptr)
{
    if (t_out) *t_out = 0.0;
    if (beyond) *beyond = false;
    (void)fast; (void)vmax_mps;
    if (bullet_mps <= 0.0 || cb_len(rel) < 1e-9) return rel;
    const DfLead l = lead_solve(rel, v_target, v_own, bullet_mps, inherit, t_max, life_s);
    if (t_out) *t_out = l.t;
    if (beyond) *beyond = l.beyond;
    return l.aim;
}
// ---- S7 nose turn time: the shot leaves only after the nose has turned onto the aim point (turn time = angle beyond the gate / turn rate) ----
constexpr double DF_TURN_RATE_INIT_DPS = 35.0;   // start turn capacity (measured 2026-11-23: avg 29, max 45 deg/s in turns >= 20 deg)
constexpr double DF_TURN_RATE_MIN_DPS = 15.0, DF_TURN_RATE_MAX_DPS = 200.0;   // learned capacity clamp
// WHAT: seconds for the nose to turn angle_deg down to gate_deg at rate_dps (rate floor 1 deg/s). Inside the gate = 0.
inline double df_turn_time(double angle_deg, double rate_dps, double gate_deg) { return std::max(0.0, angle_deg - gate_deg) / std::max(rate_dps, 1.0); }
struct DfTurnLead { CbV3 aim; double t_flight = 0; double t_turn = 0; bool ok = true; bool beyond = false; };
// WHAT: lead that includes the nose turn. The shot leaves t_turn s after the nose starts turning, so both ships move during the turn: rel_f = rel + (v_target - v_own) * tt, lead_solve on rel_f (flight starts at fire time), tt = turn time from fw to that aim. Damped fixed point, at most 10 iterations (5 left the fixed point 0.03 s off), stops when tt is stable within 1e-3.
//       !fw_ok or rate_dps <= 0 -> plain lead_solve (t_turn 0). First iteration not ok -> that result (held aim, not raw). Later not ok -> last ok result.
inline DfTurnLead lead_solve_turn(CbV3 rel, CbV3 v_target, CbV3 v_own, double bullet_mps, bool inherit, double cap_s, double life_s, CbV3 fw, bool fw_ok, double rate_dps, double gate_deg)
{
    DfTurnLead o;
    if (!fw_ok || rate_dps <= 0.0) { const DfLead L = lead_solve(rel, v_target, v_own, bullet_mps, inherit, cap_s, life_s); o.aim = L.aim; o.t_flight = L.t; o.ok = L.ok; o.beyond = L.beyond; return o; }
    const CbV3 dv = cb_sub(v_target, v_own);
    double tt = 0.0;
    bool have = false;
    for (int i = 0; i < 10; ++i)
    {
        const CbV3 rel_f = cb_add(rel, cb_mul(dv, tt));
        const DfLead L = lead_solve(rel_f, v_target, v_own, bullet_mps, inherit, cap_s, life_s);
        if (!L.ok) { if (!have) { o.aim = L.aim; o.t_flight = L.t; o.ok = false; o.beyond = L.beyond; o.t_turn = 0.0; return o; } break; }
        have = true;
        o.aim = L.aim; o.t_flight = L.t; o.ok = true; o.beyond = false; o.t_turn = tt;
        const double tn = df_turn_time(cb_angle_deg(fw, L.aim), rate_dps, gate_deg);
        if (std::fabs(tn - tt) < 1e-3) break;
        tt = (i == 0) ? tn : 0.5 * tt + 0.5 * tn;
    }
    return o;
}
// WHAT: df_aim_point with the nose turn time (lead_solve_turn). Same args as df_aim_point, plus fw/fw_ok (nose now), rate_dps (learned turn capacity), gate_deg (fire gate), *t_turn_out = turn time the aim includes. df_aim_point itself is unchanged.
inline CbV3 df_aim_point_turn(CbV3 rel, CbV3 v_target, CbV3 v_own, double bullet_mps, bool inherit, double t_max, double vmax_mps, bool fast, CbV3 fw, bool fw_ok, double rate_dps, double gate_deg, double* t_turn_out, double* t_out = nullptr, double life_s = 0.0, bool* beyond = nullptr)
{
    if (t_out) *t_out = 0.0;
    if (beyond) *beyond = false;
    if (t_turn_out) *t_turn_out = 0.0;
    (void)fast; (void)vmax_mps;
    if (bullet_mps <= 0.0 || cb_len(rel) < 1e-9) return rel;
    const DfTurnLead l = lead_solve_turn(rel, v_target, v_own, bullet_mps, inherit, t_max, life_s, fw, fw_ok, rate_dps, gate_deg);
    if (t_out) *t_out = l.t_flight;
    if (t_turn_out) *t_turn_out = l.t_turn;
    if (beyond) *beyond = l.beyond;
    return l.aim;
}
// WHAT: windowed nose turn-rate estimate. Ring of measured nose rotation (deg/s) taken while turning hard (ang > 20 deg, rot > 5 deg/s), newest last, at most DF_TURN_EST_MAX samples.
constexpr size_t DF_TURN_EST_MAX = 24, DF_TURN_EST_MIN_N = 5;
struct DfTurnEst { std::vector<double> ring; };
inline void df_turn_est_push(DfTurnEst& e, double rot_dps, double ang_deg)
{
    if (!(ang_deg > 20.0 && rot_dps > 5.0)) return;
    e.ring.push_back(rot_dps);
    if (e.ring.size() > DF_TURN_EST_MAX) e.ring.erase(e.ring.begin());
}
// WHAT: turn capacity (deg/s): fewer than 5 samples -> init_dps; else the 75th percentile of the ring, capped at 1.3 x the median (one spike cannot stick), clamped to [DF_TURN_RATE_MIN_DPS, DF_TURN_RATE_MAX_DPS].
inline double df_turn_est_rate(const DfTurnEst& e, double init_dps)
{
    if (e.ring.size() < DF_TURN_EST_MIN_N) return init_dps;
    std::vector<double> v = e.ring;
    std::sort(v.begin(), v.end());
    const size_t n = v.size();
    const double p75 = v[static_cast<size_t>(0.75 * static_cast<double>(n - 1))];
    const double med = (n % 2) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
    const double c = std::min(p75, 1.3 * med);
    return std::min(DF_TURN_RATE_MAX_DPS, std::max(DF_TURN_RATE_MIN_DPS, c));
}
// WHAT: range band: fast target = fast band, else by size (like df_range_band).
inline DfBand df_band_pick(bool big, bool fast, double lo, double hi, double slo, double shi, double flo, double fhi) { return fast ? DfBand{flo, fhi} : (big ? DfBand{lo, hi} : DfBand{slo, shi}); }
// WHAT: fire reach: fast target = min(fast_reach_m, reach_m), else reach_m (reach_m = learned reach, default DF_REACH_M).
inline double df_reach_for(bool fast, double fast_reach_m = DF_FAST_REACH_M, double reach_m = DF_REACH_M) { return fast ? std::min(fast_reach_m, reach_m) : reach_m; }
// WHAT: FIRE decision vs a fast target: RAW angle only. Start raw <= gate_deg (no widening); hysteresis: keep while firing and raw < 2*gate. d > reach -> false.
inline bool df_fire_decide_fast(bool target_ok, bool firing, double raw_ang_deg, double d_m, double gate_deg, double reach_m)
{
    if (!target_ok || d_m > reach_m) return false;
    return raw_ang_deg <= gate_deg || (firing && raw_ang_deg < 2.0 * gate_deg);
}
// WHAT: velocity turn rate (deg/s) between two samples dt apart (0 when dt <= 0.01 or either is ~zero).
inline double df_turn_dps(CbV3 v0, CbV3 v1, double dt) { return (dt > 0.01 && cb_len(v0) > 1e-6 && cb_len(v1) > 1e-6) ? cb_angle_deg(v0, v1) / dt : 0.0; }

// WHAT: the world is paused/frozen when the escort pose, the target rel and the target velocity stay identical (< 0.01 m, < 0.01 m/s) for DF_PAUSE_TICKS consecutive fight ticks. n counts the identical ticks (the caller keeps it; any change resets it).
constexpr int DF_PAUSE_TICKS = 3;
inline bool df_paused_update(const double prev_pose[3], const double cur_pose[3], CbV3 prev_rel, CbV3 rel, int& n, CbV3 prev_v = CbV3{}, CbV3 v = CbV3{}, double prev_ds = 0.0, double ds = 0.0)
{
    const double dp = std::sqrt((prev_pose[0] - cur_pose[0]) * (prev_pose[0] - cur_pose[0]) + (prev_pose[1] - cur_pose[1]) * (prev_pose[1] - cur_pose[1]) + (prev_pose[2] - cur_pose[2]) * (prev_pose[2] - cur_pose[2]));
    if (dp < 0.01 && cb_len(cb_sub(prev_rel, rel)) < 0.01 && cb_len(cb_sub(prev_v, v)) < 0.01 && std::fabs(prev_ds - ds) < 0.05) ++n; else n = 0;   // ds = escort distance to its slot: the escorted ship moving means the world is not paused
    return n >= DF_PAUSE_TICKS;
}
// WHAT: pause cap (Fix 1b): acc_s = time the world has been held paused (dt while paused, reset when not). true = over cap_s: caller releases the pause and suppresses re-detection.
constexpr double DF_PAUSE_CAP_S = 3.0, DF_PAUSE_SUPPRESS_S = 10.0;
inline bool df_pause_cap_update(double& acc_s, bool paused, double dt, double cap_s = DF_PAUSE_CAP_S) { if (!paused) { acc_s = 0.0; return false; } acc_s += dt; return acc_s > cap_s; }
// WHAT: may a tick with identical samples count as a world pause? No while a LOS hold runs (1a), while the ship is out of reach and should fly in (1d), while it commands throttle/strafe (1d), or during the post-cap suppression (1b).
inline bool df_pause_may_count(bool los_blk, double d_m, double reach_m, bool cmd_moving, bool suppressed) { return !los_blk && !cmd_moving && !suppressed && d_m <= reach_m; }
// WHAT: measured nose rotation counts as turning above this (deg/s).
constexpr double DF_TURN_DPS = 5.0;
inline bool df_turning(double rot_dps) { return rot_dps > DF_TURN_DPS; }
// WHAT: frozen-fight watchdog 1 (ang_stuck): while `active` (face job running, ang above the gate, nose not turning, world not paused) the lead angle must drop >= need_deg within DF_ANG_STUCK_S; true = restart the face job. best/t = caller state.
constexpr double DF_ANG_STUCK_S = 1.5, DF_NOMOTION_S = 2.0;
inline bool df_stuck_update(double& best_deg, double& t_s, double ang_deg, bool active, double dt, double need_deg = 2.0, double limit_s = DF_ANG_STUCK_S)
{
    if (!active) { best_deg = 1e9; t_s = 0.0; return false; }
    if (ang_deg < best_deg - need_deg) { best_deg = ang_deg; t_s = 0.0; return false; }
    t_s += dt;
    return t_s > limit_s;
}
// WHAT: frozen-fight watchdog 2 (no_motion): idle (nothing fired, no throttle/strafe) for more than DF_NOMOTION_S.
inline bool df_nomotion_update(double& t_s, bool idle, double dt) { if (!idle) { t_s = 0.0; return false; } t_s += dt; return t_s > DF_NOMOTION_S; }
// WHAT: target acceleration estimate (m/s^2) EMA from successive velocity samples; dodge = above the threshold.
inline double df_acc_update(CbV3 v_prev, CbV3 v_new, double dt, double acc_ema, double alpha = 0.3) { return dt > 0.01 ? acc_ema * (1.0 - alpha) + alpha * cb_len(cb_sub(v_new, v_prev)) / dt : acc_ema; }
inline bool df_dodge(double acc_mps2, double thr_mps2) { return acc_mps2 > thr_mps2; }
// WHAT: band for a dodging SMALL target: high edge pulled in to DF_DODGE_HI_M, low edge kept >= 50 below it (and >= 50 m).
inline DfBand df_dodge_band(DfBand b, bool dodge, bool big) { if (!dodge || big || b.hi <= DF_DODGE_HI_M) return b; b.hi = DF_DODGE_HI_M; if (b.lo > b.hi - 50.0) b.lo = std::max(50.0, b.hi - 50.0); return b; }
// WHAT: idle guard ("if you do not shoot, you move"): nothing fired, no throttle, no strafe, nose not turning -> a fallback action.
enum DfIdleAct { DFI_NONE, DFI_FORWARD, DFI_REVERSE, DFI_WEAVE, DFI_FACE };   // DFI_FACE = nothing to do and weaving is not allowed (no recent hit): restart the face job / re-aim
inline DfIdleAct df_idle_guard(bool fire, int thr, int sr, int su, bool turning, double d_m, double lo_m, double hi_m, bool weave_ok = true)
{
    if (fire || thr != 0 || sr != 0 || su != 0 || turning) return DFI_NONE;
    if (d_m > hi_m) return DFI_FORWARD;
    if (d_m < lo_m) return DFI_REVERSE;
    return weave_ok ? DFI_WEAVE : DFI_FACE;
}
// WHAT: end-of-tick sweep: reset the fight only when it was active and unseen for more than grace_s of consecutive ticks (a one-tick skip never resets). Updates unseen_s.
inline bool df_sweep_reset(bool seen, bool active, double& unseen_s, double dt, double grace_s = 0.6)
{
    if (seen) { unseen_s = 0.0; return false; }
    unseen_s += dt;
    return active && unseen_s > grace_s;
}
// WHAT: strafe phase hold: do not start a new strafe phase while the lead error is above 2*gate (hold_on = INI esc_strafe_aim_hold).
inline bool df_strafe_hold(bool hold_on, double lead_err_deg, double gate_deg) { return hold_on && lead_err_deg > 2.0 * gate_deg; }
// WHAT: shots estimated from fire-on seconds; hit ratio in % (0 when no shots).
inline double df_shots(double fired_s, double period_s = ESC_SHOT_PERIOD_S) { return fired_s / period_s; }
inline double df_hit_pct(double fired_s, int hits) { const double sh = df_shots(fired_s); return sh >= 1.0 ? 100.0 * hits / sh : 0.0; }
// pass 15: damage-based hit estimate. Hull drop of the target between ticks (positive only, final drop to 0 included by the caller), bullet damage 2, 12 shots/s per cannon.
inline int df_hull_drop(bool have_prev, int prev_hull, int hull) { return (have_prev && hull < prev_hull) ? prev_hull - hull : 0; }
inline double df_est_hits(double dmg, int per_hit) { return per_hit > 0 ? dmg / per_hit : 0.0; }
inline double df_est_shots(double fired_s, int cannons, double period_s = ESC_SHOT_PERIOD_S) { return df_shots(fired_s, period_s) * std::max(cannons, 1); }
// WHAT: shot period from the learned TimeBetweenShots (frames / tps); 0 = unknown -> ESC_SHOT_PERIOD_S.
inline double df_shot_period_s(double tbs_s) { return tbs_s > 0 ? tbs_s : ESC_SHOT_PERIOD_S; }
// WHAT: bullet ladder. Sim rate: a measured tps in [DF_TPS_MIN, DF_TPS_MAX] is used (fresh when age_s <= DF_TPS_FRESH_S) and kept as the last good rate; else the last good rate; else none (eff = 0).
//       learn_on + gun: range_m = spf x life_frames (tick independent, set even when eff = 0). With eff > 0: mps = spf x eff, life_s = life_frames / eff, tbs_s = tbs_frames / eff (0 when unknown), src = LEARNED (fresh) or LAST_GOOD.
//       Otherwise the INI rung: mps = ini_mps, life_s = 0 (no bound), tbs_s = 0, src = INI.
enum DfSpeedSrc { DFB_LEARNED = 0, DFB_LAST_GOOD = 1, DFB_INI = 2 };
struct DfBalState { double tps_good = 0.0; };
struct DfBallistics { double mps = 0, life_s = 0, range_m = 0, tbs_s = 0, tps = 0; int src = DFB_INI; int cannons = 0; };   // cannons = ms_ship_guns n (0 = unknown; set by the glue)
inline DfBallistics df_ballistics(bool have_tps, double tps, double age_s, bool have_gun, double spf, double life_frames, double tbs_frames, double ini_mps, bool learn_on, DfBalState& st)
{
    DfBallistics o;
    double eff = 0.0;
    bool fresh = false;
    if (have_tps && tps >= DF_TPS_MIN && tps <= DF_TPS_MAX) { st.tps_good = tps; eff = tps; fresh = age_s <= DF_TPS_FRESH_S; }
    else if (st.tps_good > 0.0) eff = st.tps_good;
    o.tps = eff;
    o.mps = ini_mps;
    if (learn_on && have_gun && spf > 0.0 && life_frames > 0.0)
    {
        o.range_m = spf * life_frames;
        if (eff > 0.0)
        {
            o.mps = spf * eff; o.life_s = life_frames / eff; o.tbs_s = tbs_frames > 0.0 ? tbs_frames / eff : 0.0;
            o.src = (have_tps && fresh) ? DFB_LEARNED : DFB_LAST_GOOD;
            return o;
        }
    }
    o.src = DFB_INI;
    return o;
}
inline double df_acc_pct(double est_hits, double est_shots) { return est_shots >= 1.0 ? 100.0 * est_hits / est_shots : 0.0; }
inline double df_eff_radius(double target_m, double bullet_m) { return target_m + bullet_m; }   // fire-gate radius: target + bullet
// WHAT: learned fire reach = range (speed x lifetime) + fire-gate radius; no learned range (<= 0) -> DF_REACH_M.
inline double df_reach_learned(double range_m, double target_r_m, double bullet_r_m) { return range_m > 0 ? range_m + df_eff_radius(target_r_m, bullet_r_m) : DF_REACH_M; }
inline bool df_strafe_paused(double d_m, double reach_m) { return d_m > reach_m; }          // no lateral weave while closing to fire reach
// WHAT: range band by target size: big = INI esc_fight_range_lo_m/hi_m, small = esc_fight_range_small_lo_m/hi_m.
inline DfBand df_range_band(bool big, double lo, double hi, double slo, double shi) { return big ? DfBand{lo, hi} : DfBand{slo, shi}; }
// WHAT: fire band against an enemy STATION: hi = R + 0.8 * range_m, lo = hi - 100. R = station radius (0 = unknown, never guessed).
inline DfBand df_station_band(double R, double range_m) { const double hi = std::max(R, 0.0) + 0.8 * range_m; return DfBand{hi - 100.0, hi}; }

// ---- leash, replan gap, captain change ----
constexpr double DF_LEASH_M = 1200.0;
// WHAT: clamp a goal (offset from the captain) to a sphere of leash_m around the captain.
inline CbV3 df_leash_goal(CbV3 goal_off_from_captain, double leash_m)
{
    const double l = cb_len(goal_off_from_captain);
    return (leash_m >= 0 && l > leash_m) ? cb_mul(goal_off_from_captain, leash_m / l) : goal_off_from_captain;
}
// WHAT: replan gap in s: base, or 0.25 (never above base) when the captain moves > 5 m/s or in a fight.
inline double esc_gap_s(double captain_speed_mps, bool fighting, double base_gap_s = 1.0)
{
    const double fast = 0.25;
    return ((captain_speed_mps > 5.0 || fighting) && fast < base_gap_s) ? fast : base_gap_s;
}
enum CaptainChg { CAP_NONE, CAP_MOVE, CAP_ROTATE };
// WHAT: MOVE if position moved > eps_m (wins over ROTATE), ROTATE if forward turned > eps_deg (a zero forward never counts), else NONE.
inline CaptainChg captain_changed(CbV3 prev_pos_m, CbV3 cur_pos_m, CbV3 prev_fw, CbV3 cur_fw, double eps_m = 2.0, double eps_deg = 2.0)
{
    if (cb_len(cb_sub(cur_pos_m, prev_pos_m)) > eps_m) return CAP_MOVE;
    if (cb_len(prev_fw) > 1e-9 && cb_len(cur_fw) > 1e-9 && cb_angle_deg(prev_fw, cur_fw) > eps_deg) return CAP_ROTATE;
    return CAP_NONE;
}

// WHAT: first reason the gun stays quiet (for logs); "none" = firing allowed.
inline const char* df_fire_why(int target, bool rung_fight, bool gave_up, double ang_deg, double d_m, double reach_m, bool fire_refused, double gate_deg = DF_AIM_DEG)
{
    if (!rung_fight) return "rung";
    if (gave_up) return "giveup";
    if (target < 0) return "notarget";
    if (d_m > reach_m) return "range";
    if (ang_deg > gate_deg) return "ang";
    if (fire_refused) return "firefail";
    return "none";
}

// ---- dodge strafe plan (escort fight): timed phases of right/left/up/down thrust that weave around the aim line ----
// WHAT: DfStrafe = plan state; df_strafe_step advances it by dt and returns the current (right, up) in -1..1 (sign 0 = no thrust on that axis).
//       Phases last 1.5-3 s (deterministic from sid + ctr, no rand()); right/left 2:1 over up/down; never the same pair twice in a row;
//       the lateral sign flips within two phases at the latest and when the running lateral (or vertical) drift passes 1 s of thrust (<~130 m at 32 m/s), so it weaves and never drifts away.
constexpr double DF_STF_MIN_S = 1.75, DF_STF_SPAN_S = 1.0, DF_STF_JIT_S = 0.25;   // phase = 1.75 + 0..1.0 +- 0.25 = 1.5..3.0 s
struct DfStrafe { double t_phase = 0, t_flip = 0, dur = 0, dr = 0, du = 0; int right = 0, up = 0, lat = 0; unsigned ctr = 0; bool init = false; };
inline void df_strafe_step(DfStrafe& st, double dt, int sid, int& right, int& up)
{
    if (st.init) { st.t_phase += dt; st.t_flip += dt; st.dr += st.right * dt; st.du += st.up * dt; }
    if (!st.init || st.t_phase >= st.dur)
    {
        static const int P[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
        static const int W[8] = {2, 2, 1, 1, 1, 1, 1, 1};
        unsigned h = static_cast<unsigned>(sid) * 2654435761u + (st.ctr++) * 40503u + 0x9E3779B9u;
        h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
        st.dur = DF_STF_MIN_S + DF_STF_SPAN_S * static_cast<double>(h % 1000u) / 1000.0 + DF_STF_JIT_S * (static_cast<double>((h >> 20) % 1001u) / 500.0 - 1.0);   // 1.5..3.0 s, deterministic
        int rq = 0, uq = 0;   // required lateral / vertical sign (0 = free)
        if (st.dr > 1.0) rq = -1; else if (st.dr < -1.0) rq = 1;
        if (st.lat != 0 && st.t_flip >= 2.0) rq = -st.lat;
        if (st.du > 1.0) uq = -1; else if (st.du < -1.0) uq = 1;
        int tot = 0; bool ok[8];
        for (int pass = 0; pass < 2; ++pass)
        {
            tot = 0;
            for (int i = 0; i < 8; ++i)
            {
                ok[i] = !(st.init && P[i][0] == st.right && P[i][1] == st.up) && (pass || ((rq == 0 || P[i][0] == rq) && (uq == 0 || P[i][1] == uq)));
                if (ok[i]) tot += W[i];
            }
            if (tot > 0) break;
        }
        int r = static_cast<int>((h >> 10) % static_cast<unsigned>(tot)), pick = 0;
        for (int i = 0; i < 8; ++i) if (ok[i]) { if (r < W[i]) { pick = i; break; } r -= W[i]; }
        st.right = P[pick][0]; st.up = P[pick][1];
        if (st.right != 0) { if (st.lat != 0 && st.right != st.lat) st.t_flip = 0; st.lat = st.right; }
        st.t_phase = 0; st.init = true;
    }
    right = st.right; up = st.up;
}

// ---- fight movement: the escort always faces the target; position is held with Throttle (forward / 0 / reverse) + the strafe weave ----
constexpr double FIGHT_FACE_START_DEG = 3.0, FIGHT_FACE_STOP_DEG = 1.5;   // face job: restart above START, keep while above STOP (START/STOP only apply when esc_fight_face_quick=0)
constexpr double FIGHT_RANGE_LO_M = 250.0, FIGHT_RANGE_HI_M = 450.0;      // default range band (INI esc_fight_range_lo_m / hi_m)
constexpr int FIGHT_THR_CAP = 10, FIGHT_THR_REV_CAP = 5;                  // forward / reverse Throttle step cap
constexpr double FIGHT_THR_FWD_ANG_DEG = 20.0;                            // forward thrust only with the nose this close to the target
constexpr double FIGHT_THR_GAP_S = 0.1;                                   // Throttle changes at most this often
constexpr double FIGHT_LEASH_STAY_M = 600.0;                              // Stay stance leash around the slot (Break uses escort_fight_leash_m)
constexpr double FIGHT_LEASH_DROP_M = 300.0;                              // beyond leash + this the fight is dropped (plain follow)
// WHAT: Throttle step to hold the band [lo, hi]: d > hi forward ceil(cap*(d-hi)/100) in 1..cap; d < lo reverse -ceil(5*(lo-d)/100) in -5..-1; inside 0.
inline int df_range_thr(double d_m, double lo_m, double hi_m, int cap)
{
    if (cap < 1) cap = 1;
    if (d_m > hi_m) return std::clamp(static_cast<int>(std::ceil(cap * (d_m - hi_m) / 100.0)), 1, cap);
    if (d_m < lo_m) return -std::clamp(static_cast<int>(std::ceil(FIGHT_THR_REV_CAP * (lo_m - d_m) / 100.0)), 1, FIGHT_THR_REV_CAP);
    return 0;
}
// WHAT: Throttle actually wanted: forward needs the nose within FIGHT_THR_FWD_ANG_DEG of the target (else 0, turn first); reverse any time.
inline int df_fight_thr(double d_m, double ang_deg, double lo_m, double hi_m, int cap)
{
    const int t = df_range_thr(d_m, lo_m, hi_m, cap);
    return (t > 0 && ang_deg > FIGHT_THR_FWD_ANG_DEG) ? 0 : t;
}

// ---- pass 14: approach at any angle, distance-scaled fire gate, anti-circle strafe, validated velocity, frozen escalation ----
constexpr int FIGHT_THR_REV_CAP2 = 2;           // reverse step cap (was 5)
constexpr double FIGHT_FAST_NOREV_M = 60.0;     // no reverse vs a fast target at or beyond this distance (let it pass)
// WHAT: Throttle wanted. Forward at ANY nose angle when d > 1.1*hi (turn while approaching); inside that margin the nose must be within FIGHT_THR_FWD_ANG_DEG.
//       d > 0.9*reach: at least 4 (never above cap). Reverse capped at -2 (-3 below min_m). Below min_m (esc_min_dist_m): reverse only.
constexpr int FIGHT_THR_REV_CAP_MIN = 3;        // reverse step cap when closer than the minimum distance
inline int df_fight_thr2(double d_m, double ang_deg, double lo_m, double hi_m, int cap, double reach_m, bool fast, double min_m = 0.0)
{
    // MIN DISTANCE (esc_min_dist_m, 0 = off, capped at the fire reach): closer than it = reverse (-1..-3, grows with the depth), never forward, whatever the nose angle or target class.
    const double mn = std::min(min_m, reach_m);
    if (mn > 0.0 && d_m < mn) return -std::clamp(static_cast<int>(std::ceil(FIGHT_THR_REV_CAP_MIN * (mn - d_m) / 50.0)), 1, FIGHT_THR_REV_CAP_MIN);
    int t = df_range_thr(d_m, lo_m, hi_m, cap);
    if (d_m > reach_m)
    {   // closing to fire reach: proportional to (d - reach), 4 just past it .. cap at reach + 100, nose not required
        const int c = std::min(std::max(cap, 1), 4 + static_cast<int>(std::ceil(6.0 * (d_m - reach_m) / 100.0)));
        return std::max(t, c);
    }
    if (t > 0)
    {
        if (d_m > reach_m * 0.9) t = std::max(t, std::min(4, std::max(cap, 1)));
        return (d_m > hi_m * 1.1 || ang_deg <= FIGHT_THR_FWD_ANG_DEG) ? t : 0;
    }
    if (t < 0) t = std::max(t, -FIGHT_THR_REV_CAP2);   // pass 16: the no-reverse-vs-fast exception is gone (reverse below the band / minimum applies to every target)
    (void)fast;
    return t;
}
// line-of-fire hold (mb_fight.hpp): approach point reached inside LOS_ARRIVE_M; stuck = speed ~0 and nose off the point for > LOS_STUCK_S.
constexpr double LOS_ARRIVE_M = 100.0, LOS_STUCK_V_MPS = 1.0, LOS_STUCK_ANG_DEG = 30.0, LOS_STUCK_S = 3.0;
// WHAT: Throttle while the line of fire is blocked: distance and nose angle to the approach point (not the target). 0 inside LOS_ARRIVE_M and while the nose is off the point by more than FIGHT_THR_FWD_ANG_DEG (turn first); else forward, growing with distance, cap.
inline int df_los_thr(double d_pt_m, double ang_pt_deg, int cap)
{
    if (d_pt_m < LOS_ARRIVE_M || ang_pt_deg > FIGHT_THR_FWD_ANG_DEG) return 0;
    return std::min(std::max(cap, 1), 1 + static_cast<int>(d_pt_m / 100.0));
}
// WHAT: stuck at the approach point: own speed below LOS_STUCK_V_MPS with the nose more than LOS_STUCK_ANG_DEG off it, held for more than LOS_STUCK_S. acc = seconds held (reset when the condition breaks or on true). True = advance to the next angle.
inline bool df_los_stuck(double& acc, double spd_mps, double ang_pt_deg, double dt)
{
    if (spd_mps < LOS_STUCK_V_MPS && ang_pt_deg > LOS_STUCK_ANG_DEG) acc += dt; else acc = 0.0;
    if (acc <= LOS_STUCK_S) return false;
    acc = 0.0;
    return true;
}
// WHAT: fire gate (deg) by distance: max(gate, atan(radius/d) capped at 12 deg); close (d < 200 m) or fast target: at least the spray gate.
inline double df_fire_gate_dist(double d_m, bool fast, double gate_deg, double spray_deg, double radius_m)
{
    double g = std::max(gate_deg, std::min(12.0, std::atan2(radius_m, std::max(d_m, 1.0)) * 180.0 / 3.14159265358979323846));
    if (d_m < 200.0 || fast) g = std::max(g, spray_deg);
    return g;
}
// RULE: movement never suppresses fire; the ladder rung decides movement, not the guns. This function (and df_fire_gate_dist) depends ONLY on aim, range and target alive: no throttle / strafe / rung / phase / face-job term.
// WHAT: FIRE decision (replaces df_fire_decide / _fast in the fight): opens on the LEAD error <= gate; keeps while firing and lead error < 1.3*gate (was 2x: 22% of firing samples sat above 8 deg). Never on the raw angle. d > reach -> false. raw_ang_deg and fast are kept for the call shape (unused).
inline bool df_fire_decide2(bool target_ok, bool firing, double lead_err_deg, double raw_ang_deg, double d_m, double gate_deg, double reach_m, bool fast)
{
    (void)raw_ang_deg; (void)fast;
    if (!target_ok || d_m > reach_m) return false;
    if (lead_err_deg <= gate_deg) return true;
    return firing && lead_err_deg < 1.3 * gate_deg;
}
// FRIENDLY-FIRE HOLD (ships only; stations later). Numbers: lateral safety, angular slack, hysteresis, beyond-target allowance, friendly radius floor.
constexpr double FF_MARGIN_M = 5.0;      // lateral safety (cannon offset, nose jitter)
constexpr double FF_ANG_DEG = 2.0;       // angular slack: extra miss margin = along * tan(2 deg)
constexpr double FF_HOLD_EXTRA_M = 4.0;  // hysteresis: once held, release needs +4 m clearance
constexpr double FF_BEYOND_M = 100.0;    // shots past the target still count this far
constexpr double FF_MIN_R_M = 12.0;      // floor of the friendly sphere radius
constexpr double FF_STATION_R_M = 150.0; // player station friendly radius (footprint unknown, generous), used by the station friendly-fire slice
struct DfFriend { int id = 0; CbV3 rel{}; CbV3 vel{}; double r = FF_MIN_R_M; };   // rel = position minus shooter (m), vel = world velocity (m/s), r = friendly radius (m)
struct DfFfRes { bool block = false; int id = -1; double miss = 1e9, lim = 0.0, d = 0.0; };
// WHAT: friendly-fire check. nose = shooter forward; the bullet flies from the shooter (origin) along nose at bullet_mps, NOT inheriting ship velocity; path_m = min(range, target_d + FF_BEYOND_M).
//       Friendly i at rel with world velocity vel. Closest approach in time (closed form), clamped to [0, path_m / bullet_mps]. Block when miss < lim = r + bullet_r + margin (+ hysteresis when held) + along * tan(FF_ANG_DEG).
//       Out: the friendly with the smallest (miss - lim); block = that one is inside its limit.
inline DfFfRes df_friendly_block(CbV3 nose, double bullet_mps, double path_m, const std::vector<DfFriend>& fr, double bullet_r, double margin, bool held)
{
    DfFfRes o;
    if (cb_len(nose) < 1e-9 || bullet_mps <= 0.0 || path_m <= 0.0) return o;
    const CbV3 u = cb_unit(nose);
    const double T = path_m / bullet_mps, tn = std::tan(FF_ANG_DEG * 3.14159265358979323846 / 180.0);
    double best = 1e18;
    for (const DfFriend& f : fr)
    {
        const CbV3 a = cb_sub(f.vel, cb_mul(u, bullet_mps));
        const double aa = cb_dot(a, a);
        double t = aa < 1e-9 ? 0.0 : -cb_dot(f.rel, a) / aa;
        t = std::min(std::max(t, 0.0), T);
        const double m = cb_len(cb_add(f.rel, cb_mul(a, t)));
        const double lim = f.r + bullet_r + margin + (held ? FF_HOLD_EXTRA_M : 0.0) + std::max(0.0, cb_dot(f.rel, u)) * tn;
        if (m - lim < best) { best = m - lim; o.block = m < lim; o.id = f.id; o.miss = m; o.lim = lim; o.d = cb_len(f.rel); }   // reports the closest candidate even when it does not block
    }
    return o;
}
// WHAT: lateral / vertical strafe sign AGAINST the target tangential velocity (component of v_target perpendicular to the line of sight, in the escort right/up axes). 0 = under 1 m/s.
struct DfSign2 { int r = 0, u = 0; };
inline DfSign2 df_strafe_against(CbV3 rel, CbV3 v_target, CbV3 right, CbV3 up)
{
    DfSign2 o;
    if (cb_len(rel) < 1e-9) return o;
    const CbV3 los = cb_unit(rel);
    const CbV3 tg = cb_sub(v_target, cb_mul(los, cb_dot(v_target, los)));
    const double tr = cb_dot(tg, right), tu = cb_dot(tg, up);
    o.r = tr > 1.0 ? -1 : tr < -1.0 ? 1 : 0;
    o.u = tu > 1.0 ? -1 : tu < -1.0 ? 1 : 0;
    return o;
}
// WHAT: validated target velocity. src 0 = MSCore cached (agrees with the measured one, or no measurement yet), 1 = measured, 2 = zero (measured speed < 3 m/s: parked / guarding; the cached value is stale).
//       agree = |cached - measured| <= max(10 m/s, 30% of the measured speed) AND <= 35% of the larger speed (cached or measured). Disagree = measured wins.
struct DfVelV { CbV3 v{}; int src = 0; bool agree = true; };
inline DfVelV df_vel_validate(CbV3 v_cached, bool have_cached, CbV3 v_meas, bool have_meas)
{
    DfVelV o;
    if (!have_meas) { o.v = have_cached ? v_cached : CbV3{}; return o; }
    const double sm = cb_len(v_meas), sc = have_cached ? cb_len(v_cached) : 0.0;
    const double dv = have_cached ? cb_len(cb_sub(v_cached, v_meas)) : 0.0;
    o.agree = have_cached && dv <= std::max(10.0, 0.3 * sm) && dv <= 0.35 * std::max(sc, sm);
    if (sm < 3.0) { o.src = 2; return o; }
    if (o.agree) { o.v = v_cached; return o; }
    o.v = v_meas; o.src = 1; return o;
}
// WHAT: probe helpers: angular rate of the target as seen from the escort (deg/s between two rel samples) and whether it exceeds the nose turn cap.
inline double df_ang_rate_dps(CbV3 rel0, CbV3 rel1, double dt) { return df_turn_dps(rel0, rel1, dt); }
inline bool df_outpaced(double rate_dps, double turn_cap_dps) { return rate_dps > turn_cap_dps; }
// WHAT: frozen-fight watchdog: the lead direction moved more than thr_deg (unit vectors). A moving lead is not a frozen fight: the caller restarts its watch window and counts no trigger.
inline bool df_lead_moved(CbV3 a, CbV3 b, double thr_deg = 5.0) { return cb_angle_deg(a, b) > thr_deg; }
// WHAT: soft blacklist of a frozen give-up (gu == 3), seconds (was min(20, esc_zone_blacklist_s)).
constexpr double DF_FROZEN_BLACKLIST_S = 8.0;
// WHAT: frozen-fight watchdog escalation per target. count = triggers so far (this one included), since_s = seconds since the first. 1st and 2nd restart the face job, 3rd within 20 s blacklist. Window over -> RESTART (the caller restarts the count at 1). The lead is never dropped (no lead-off step).
enum DfFrozenAct { DFZ_RESTART, DFZ_BLACKLIST };
inline DfFrozenAct df_frozen_escalate(int count, double since_s)
{
    if (count >= 3 && since_s <= 20.0) return DFZ_BLACKLIST;
    return DFZ_RESTART;
}

// ---- pass 16: enemy motion model (lead from the enemy AI state), head-on rule, signed aim error ----
// MSCore_enemy_motion gives the enemy AI state; the Dirk flies at AttackSpeed straight at its TargetLocation (task 4 = attack) until fatigue -> fly-away -> avoid, then it turns.
// The model direction is only trusted while the measured velocity agrees (angle < DF_MODEL_ANG_DEG, |v| >= DF_MODEL_VMIN_MPS); else the measured velocity is used.
constexpr double DF_MODEL_VMIN_MPS = 25.0, DF_MODEL_ANG_DEG = 35.0, DF_TURN_CAP_S = 1.5, DF_HEADON_DEG = 10.0;   // DF_TURN_CAP_S: no longer a limit (kept for the constants table)
struct DfMotion
{
    bool have = false; int task = -1;                       // task 4 = attack
    double attack_mps = 0.0;                                // AttackSpeed in m/s
    double fatigue = 0.0, fatigue_frames = 0.0;             // fatigue counter / limit (frames)
    double flyaway = 0.0, avoid = 0.0;                      // fly-away / avoid frames (> 0 = active)
    bool loc_ok = false; CbV3 loc_rel{};                    // the enemy own TargetLocation relative to the escort (same frame as rel), metres
};
enum DfPredSrc { DFPS_MODEL = 0, DFPS_MEAS = 1, DFPS_CACHED = 2, DFPS_ZERO = 3 };
struct DfPred { CbV3 v{}; bool straight = true; int src = DFPS_ZERO; double cap_s = DF_LEAD_T_MAX_S; };
// WHAT: the enemy is turning / accelerating (fatigue reached, fly-away or avoid active). Needs motion data.
inline bool df_motion_turning(const DfMotion& m) { return m.have && ((m.fatigue_frames > 0.0 && m.fatigue >= m.fatigue_frames) || m.flyaway > 0.0 || m.avoid > 0.0); }
// WHAT: predicted enemy velocity for the lead. rel = enemy position relative to the escort; v_meas = measured (position deltas); v_cached = MSCore CachedVelocity; mo = motion data or null.
//       Base = df_vel_validate (parked < 3 m/s measured -> zero). Model: task 4 and not turning and target location known: direction = unit(loc - rel); with a measurement >= 25 m/s agreeing within 35 deg the model direction is used
//       with speed = min(attack_speed, |v_meas|) when measured (else min(attack_speed, |v_cached|)); disagreeing = the enemy is turning, the measured velocity stays. No measurement: only with a cached speed. straight = false while the enemy is moving (>= 25 m/s)
//       and turning (fatigue / fly-away / avoid): the lead cap stays cap_s (no 1.5 s limit any more). Without motion data straight = true (measured-velocity model).
inline DfPred enemy_predict(CbV3 rel, CbV3 v_meas, bool have_meas, CbV3 v_cached, bool have_cached, const DfMotion* mo, double cap_s = DF_LEAD_T_MAX_S)
{
    DfPred o; o.cap_s = cap_s;
    const DfVelV vv = df_vel_validate(v_cached, have_cached, v_meas, have_meas);
    o.v = vv.v; o.src = vv.src == 2 ? DFPS_ZERO : vv.src == 1 ? DFPS_MEAS : DFPS_CACHED;
    if (!mo || !mo->have) return o;
    const double sm = have_meas ? cb_len(v_meas) : 0.0, sc = have_cached ? cb_len(v_cached) : 0.0;
    const bool turning = df_motion_turning(*mo);
    if (turning && std::max(sm, vv.src == 2 ? 0.0 : sc) >= DF_MODEL_VMIN_MPS) { o.straight = false; }
    if (mo->task == 4 && !turning && mo->loc_ok && mo->attack_mps > 0.0)
    {
        const CbV3 dv = cb_sub(mo->loc_rel, rel);
        if (cb_len(dv) > 1.0)
        {
            const CbV3 dir = cb_unit(dv);
            if (have_meas ? (sm >= DF_MODEL_VMIN_MPS && cb_angle_deg(v_meas, dir) < DF_MODEL_ANG_DEG) : sc >= DF_MODEL_VMIN_MPS)
            {
                o.v = cb_mul(dir, std::min(mo->attack_mps, have_meas ? sm : sc));   // measured speed wins; the model only gives the direction
                o.src = DFPS_MODEL;
            }
        }
    }
    return o;
}
// WHAT: head-on: the enemy flies straight at us (velocity within 10 deg of -rel, >= 25 m/s): the line of fire passes through it (the lead point lies on the line of sight).
inline bool df_headon(CbV3 rel, CbV3 v) { return cb_len(rel) > 1e-9 && cb_len(v) >= DF_MODEL_VMIN_MPS && cb_angle_deg(v, cb_mul(rel, -1.0)) < DF_HEADON_DEG; }
// WHAT: strafe weave activation (esc_dodge_when_hit / esc_weave_after_hit_s): weave only while the ship or its group lost hull / shield within the last window_s seconds; dodge_when_hit = false = always.
inline bool df_weave_active(bool dodge_when_hit, double since_last_hit_s, double window_s) { return !dodge_when_hit || since_last_hit_s < window_s; }
// WHAT: signed aim error of the nose vs the lead direction along the escort axes (deg): yaw > 0 = the nose points RIGHT of the lead, pit > 0 = the nose points ABOVE it (negative = the bullets pass left / below the target).
struct DfAimErr { double yaw = 0.0, pit = 0.0; };
inline DfAimErr df_aim_err(CbV3 fw, CbV3 right, CbV3 up, CbV3 lead)
{
    DfAimErr o; const double f = cb_dot(lead, fw);
    if (cb_len(lead) < 1e-9) return o;
    const double k = 180.0 / 3.14159265358979323846;
    o.yaw = -std::atan2(cb_dot(lead, right), f) * k; o.pit = -std::atan2(cb_dot(lead, up), f) * k;
    return o;
}
// WHAT: project the nose error E = (yaw_err, pit_err) (nose vs lead, df_aim_err sign) on the lead motion M = (dyaw, dpit) (lead bearing moved: + = right / up). along = E.M unit (< 0 = nose BEHIND the lead = lag, > 0 = AHEAD = overshoot); across = E.x*M.y - E.y*M.x. |M| < 1e-6 -> 0, 0.
inline void df_err_along(double yaw_err, double pit_err, double dyaw, double dpit, double* along, double* across)
{
    const double ml = std::sqrt(dyaw * dyaw + dpit * dpit);
    if (ml < 1e-6) { *along = 0.0; *across = 0.0; return; }
    const double my = dyaw / ml, mp = dpit / ml;
    *along = yaw_err * my + pit_err * mp;
    *across = yaw_err * mp - pit_err * my;
}
// WHAT: lead sweep (Q3): aim point past the true lead by k_pct % of (lead - rel) while the nose is far off: f = k/100 * clamp((nose_err - gate) / (4 gate), 0, 1). Nose within the gate -> f = 0 -> lead (no oscillation). Parked target (lead == rel) -> unchanged. gate <= 0 -> lead.
inline CbV3 df_sweep_aim(CbV3 rel, CbV3 lead, double nose_err_deg, double gate_deg, double k_pct)
{
    if (gate_deg <= 0.0) return lead;
    const double x = std::min(1.0, std::max(0.0, (nose_err_deg - gate_deg) / (4.0 * gate_deg)));
    return cb_add(lead, cb_mul(cb_sub(lead, rel), (k_pct / 100.0) * x));
}
// WHAT: running mean (EMA, time constant tau_s ~ the last 5 s) of a bias sample; first = true takes the sample as is.
inline double df_bias_ema(double mean, double x, double dt, bool first, double tau_s = 5.0) { if (first) return x; const double a = dt >= tau_s ? 1.0 : dt / tau_s; return mean + (x - mean) * a; }
