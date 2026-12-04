// FILE: mods/MSFleet/mb_attack.hpp
// WHAT: pure attack/hunt block: target pick (tiers, big-enemy gate, hysteresis, avoid), approach/fight/retreat/return state machine, FleetAttack.txt + FleetDefend.txt parsers.
// WHY: shared rules, no game names, no UE types. Std headers only.
// DEPENDS ON: mb_combat.hpp, mb_attacked.hpp. USED BY: nothing yet (tests/test_attack.cpp).
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include "mb_combat.hpp"
#include "mb_attacked.hpp"

constexpr double ATK_HYST_MIN_M = 25.0;   // keep current target unless another is closer by more than max(this, pct of current d)
constexpr double ATK_HYST_PCT = 0.15;
constexpr double ATK_HOME_M = 150.0;      // "back at the anchor" distance

struct AtkRow { int id; double d_self, d_anchor; double hull, max_hull; bool alive; bool big; bool protect; bool in_area; double ang_deg = 0; bool station = false; double radius = 0.0; bool st_zone = false /*station inside 2 x fire reach (set by caller, ATK_ST_ZONE_X)*/; int64_t ch[3] = {0, 0, 0}; int sys = 0 /*absolute chunk + system of the enemy (filled by the caller, 0 = unknown)*/; };   // ang_deg = angle nose-to-target (deg), filled by the caller, 0 = ignore; station = enemy station row (tier 3), radius = station radius m (0 unknown)
struct AtkCfg { int mode /*0 hunt,1 hold*/; double radius_m; bool big_on; int big_ratio_pct; double avoid_m; int pick /*0 closest,1 farthest,2 attacker(=closest),3 lowhull,4 highhull*/; double sticky_m = 1e9; double dwell_s = 0.0; double near_m = 1e9; bool keeper = false; bool station_hold = false /*Fix 2b: coop 0: a tier-1 protect target never preempts a current station*/; bool station_first = false /*attackers: an eligible station is tier 1 (ships tier 2 only while none), a current station is never preempted by a ship*/; };   // sticky_m: current target lost beyond this d_self (no limit by default: the area/leash decide); dwell_s: seconds on the current target; near_m: a ship farther than this (d_self) is tier 4 when an eligible station exists (default 1e9 = never); keeper: ignore ship rows while an eligible station row exists
struct AtkPick { int id = -1; int tier = 0; bool avoid = false; int avoid_id = -1; bool kept = false; const char* why = "none"; int cur_tier = 0; bool st_any = false; };   // cur_tier/st_any: debug fields for the ATK pick log   // why: dead|blacklist|leash|range|preempt|keeper|none (reason the current target was left)
constexpr double ATK_PREEMPT_DWELL_S = 4.0;   // a tier-1 (protect) target may preempt a tier-2 current target after this long on it
constexpr double ATK_ST_ZONE_X = 2.0;        // station zone: centre distance <= 2 x fire reach (df_station_band hi)
constexpr double ATK_ST_ZONE_HYST = 1.25;    // current station keeps the zone up to 1.25 x
inline bool atk_st_zone(double d_m, double reach_hi, bool cur) { return reach_hi > 0.0 && d_m <= reach_hi * ATK_ST_ZONE_X * (cur ? ATK_ST_ZONE_HYST : 1.0); }
struct AtkShip { double hull; bool armed; };
// WHAT: index of the nearest (d_self) eligible known enemy row (alive, hull>0, in area, not blacklisted; stations count), -1 if none.
inline int atk_nearest_known(const std::vector<AtkRow>& rows, const std::set<int>& blacklist)
{
    int bi = -1;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const AtkRow& t = rows[i];
        if (!t.alive || t.hull <= 0 || !t.in_area || blacklist.count(t.id)) continue;
        if (bi < 0 || t.d_self < rows[bi].d_self) bi = static_cast<int>(i);
    }
    return bi;
}

// WHAT: sum of current hull of armed ships.
inline double atk_strength(const std::vector<AtkShip>& ships)
{
    double s = 0;
    for (const AtkShip& a : ships) if (a.armed && a.hull > 0) s += a.hull;
    return s;
}
// WHAT: strength S may engage a big enemy: S*100 >= enemy_max_hull * ratio_pct.
inline bool atk_big_ok(double S, double enemy_max_hull, int ratio_pct) { return S * 100.0 >= enemy_max_hull * ratio_pct; }

// WHAT: pick a target. Excluded: dead, hull<=0, outside the area, blacklisted, big when not engageable (stations skip the big gate), ships while cfg.keeper and an eligible station exists.
//       Tiers: 1 protect, 2 station, 2 ship (only when no eligible station exists), 3 near ship (d_self <= cfg.near_m, while an eligible station exists), 4 far ship (d_self > cfg.near_m, while an eligible station exists). Best tier first, then by cfg.pick.
//       STICKY: the current target is kept (kept=true) while eligible and d_self <= cfg.sticky_m, never swapped for a nearer one of the same tier. A better tier preempts the current target:
//       a current STATION is preempted at once (except a tier-1 protect while cfg.station_hold: coop 0), any other current target after cfg.dwell_s >= ATK_PREEMPT_DWELL_S (why=preempt). A new ship never steals a valid station target (stations outrank ships).
//       avoid: the nearest non-engageable big enemy (alive, hull>0) with d_self < avoid_m (never a station).
//       why_out: candidates as `id:d:hull:tier:skip(reason)` joined by space.
inline AtkPick atk_pick(const std::vector<AtkRow>& rows, const AtkCfg& cfg, double strength, int cur_target, const std::set<int>& blacklist, std::string* why_out = nullptr)
{
    AtkPick r;
    const AtkRow* best = nullptr; const AtkRow* cu = nullptr; int best_tier = 0, cu_tier = 0; const char* cw = "dead";
    double avoid_d = 0;
    std::vector<std::pair<const AtkRow*, int>> okv;   // eligible rows with their tier (front-first refinement)
    std::ostringstream w;
    bool st_any = false;   // an eligible station row exists
    for (const AtkRow& t : rows) if (t.station && t.alive && t.hull > 0 && t.in_area && !blacklist.count(t.id)) st_any = true;
    bool z_any = false;   // a station inside the zone exists (station_first)
    for (const AtkRow& t : rows) if (t.station && t.st_zone && t.alive && t.hull > 0 && t.in_area && !blacklist.count(t.id)) z_any = true;
    r.st_any = cfg.station_first ? z_any : st_any;
    auto better = [&](const AtkRow& a, const AtkRow& b) {   // a strictly before b
        double ka = a.d_self, kb = b.d_self;
        if (cfg.pick == 1) { ka = -ka; kb = -kb; }
        else if (cfg.pick == 3) { ka = a.hull; kb = b.hull; }
        else if (cfg.pick == 4) { ka = -a.hull; kb = -b.hull; }
        return ka != kb ? ka < kb : a.id < b.id;
    };
    for (const AtkRow& t : rows)
    {
        const int tier = cfg.station_first ? (t.station ? (t.st_zone ? 1 : 4) : t.protect ? 2 : (t.d_self <= cfg.near_m) ? 3 : 4) : t.protect ? 1 : t.station ? 2 : !st_any ? 2 : (t.d_self > cfg.near_m) ? 4 : 3;
        const char* skip = nullptr;
        const bool big_no = t.big && !t.station && (!cfg.big_on || !atk_big_ok(strength, t.max_hull, cfg.big_ratio_pct));
        if (!t.alive) skip = "dead";
        else if (t.hull <= 0) skip = "hull0";
        else if (big_no) skip = "big";
        else if (!t.in_area) skip = "area";
        else if (blacklist.count(t.id)) skip = "black";
        else if (cfg.keeper && (cfg.station_first ? z_any : st_any) && !t.station) skip = "keeper";
        if (t.alive && t.hull > 0 && big_no && t.d_self < cfg.avoid_m && (r.avoid_id < 0 || t.d_self < avoid_d || (t.d_self == avoid_d && t.id < r.avoid_id)))
        { r.avoid = true; r.avoid_id = t.id; avoid_d = t.d_self; }
        if (t.id == cur_target) cw = !t.alive || t.hull <= 0 ? "dead" : skip && !strcmp(skip, "black") ? "blacklist" : skip && !strcmp(skip, "area") ? "leash" : skip && !strcmp(skip, "keeper") ? "keeper" : "none";
        if (why_out) { w << (w.tellp() > 0 ? " " : "") << t.id << ':' << t.d_self << ':' << t.hull << ':' << tier << ':' << (skip ? skip : "ok"); }
        if (skip) continue;
        okv.push_back({&t, tier});
        if (t.id == cur_target) { if (t.d_self <= cfg.sticky_m) { cu = &t; cu_tier = tier; } else cw = "range"; }
        if (!best || tier < best_tier || (tier == best_tier && better(t, *best))) { best = &t; best_tier = tier; }
    }
    if (best && (cfg.pick == 0 || cfg.pick == 2))
    {   // front-first: same tier, within 20% of the nearest, the one nearest the nose (ang_deg 0 = unknown, ignored)
        const AtkRow* fr = nullptr;
        for (const auto& pr : okv)
        {
            const AtkRow* t = pr.first;
            if (t->ang_deg > 0.0 && pr.second == best_tier && t->d_self <= best->d_self * 1.2 && (!fr || t->ang_deg < fr->ang_deg)) fr = t;
        }
        if (fr) best = fr;
    }
    if (why_out) *why_out = w.str();
    r.cur_tier = cu ? cu_tier : 0;
    if (!best) { if (cur_target >= 0) r.why = cw; return r; }
    r.id = best->id; r.tier = best_tier;
    if (cu && cu != best)
    {
        const bool st_lock = cu->station && (cfg.station_first ? cu_tier == 1 : cfg.station_hold);
        if (cu_tier > best_tier && !st_lock && (cu->station || (cfg.station_first && best_tier == 1) || cfg.dwell_s >= ATK_PREEMPT_DWELL_S)) r.why = "preempt";
        else { r.id = cu->id; r.tier = cu_tier; r.kept = true; }
    }
    else if (!cu && cur_target >= 0) r.why = cw;
    return r;
}

// ---- state machine ----
enum AtkState { AS_IDLE, AS_APPROACH, AS_FIGHT, AS_RETREAT, AS_RETURN };
struct AtkIn { AtkState st; int target; double d_target; double d_anchor; bool has_anchor; double leash_m; double engage_m = 1500.0; double warp_min_m = 6000.0; EscRung rung; bool avoid; int idle_mode /*0 hold,1 dock,2 follow,3 center*/; double home_m = ATK_HOME_M; bool hunt = false /*mission GO/FIGHT: a lost target never sends the ship home*/; };
struct AtkOut { AtkState st; bool warp; bool drop_target; bool do_idle_action; };

// WHAT: one step. RETREAT while rung==RUNG_RETREAT, then RETURN. Target: leash exceeded (needs anchor, leash_m > 0) -> drop + RETURN; else d > engage_m APPROACH (warp when > warp_min_m) else FIGHT.
//       No target: APPROACH/FIGHT -> RETURN when idle needs a place (dock/follow/center) or a leash-bound hold anchor, else IDLE. RETURN -> IDLE within in.home_m (default ATK_HOME_M) of the anchor (do_idle_action once, dock idle only). avoid passes through (glue).
inline AtkOut atk_step(const AtkIn& in)
{
    AtkOut o{in.st, false, false, false};
    if (in.rung == RUNG_RETREAT) { o.st = AS_RETREAT; return o; }
    if (in.st == AS_RETREAT) { o.st = AS_RETURN; return o; }
    if (in.target >= 0)
    {
        if (in.has_anchor && in.leash_m > 0 && in.d_anchor > in.leash_m) { o.st = AS_RETURN; o.drop_target = true; return o; }
        if (in.d_target > in.engage_m) { o.st = AS_APPROACH; o.warp = in.d_target > in.warp_min_m; }
        else o.st = AS_FIGHT;
        return o;
    }
    if (in.hunt) { o.st = AS_IDLE; return o; }
    const bool place = in.idle_mode >= 1 || (in.has_anchor && in.leash_m > 0);
    if (in.st == AS_APPROACH || in.st == AS_FIGHT) { o.st = place ? AS_RETURN : AS_IDLE; return o; }
    if (in.st == AS_RETURN)
    {
        if (!place) { o.st = AS_IDLE; return o; }
        if (in.d_anchor <= in.home_m) { o.st = AS_IDLE; o.do_idle_action = in.idle_mode == 1; }
        return o;
    }
    o.st = AS_IDLE;
    return o;
}

// ---- mission (sector run: go to the sector, fight its stations and ships, then return / defend / stay) ----
enum AtkMissionSt { AM_GO, AM_FIGHT, AM_RETURN, AM_DONE };
struct AtkMissionIn { AtkMissionSt st; bool in_sector; int left; bool scan_ok; bool at_home; bool stay; bool docked; bool want_dock; };

// WHAT: one mission step. GO -> FIGHT once in the sector. FIGHT -> DONE (stay) or RETURN once the scan is good, we are in the sector and nothing is left (a failed scan keeps FIGHT). RETURN -> DONE at home (and docked when want_dock = return to dock). DONE is sticky.
inline AtkMissionSt atk_mission_step(const AtkMissionIn& i)
{
    if (i.st == AM_DONE) return AM_DONE;
    if (i.st == AM_GO) return i.in_sector ? AM_FIGHT : AM_GO;
    if (i.st == AM_FIGHT) { if (i.scan_ok && i.in_sector && i.left == 0) return i.stay ? AM_DONE : AM_RETURN; return AM_FIGHT; }
    return (i.want_dock ? i.docked : i.at_home) ? AM_DONE : AM_RETURN;
}

// WHAT: a docked ship in a return-to-dock mission RETURN skips the ready check (it would undock the ship the return just parked); the mission step ends it DONE.
inline bool atk_ready_skip(bool docked, bool mis, bool want_dock, AtkMissionSt ms) { return docked && mis && want_dock && ms == AM_RETURN; }

inline bool atk_mission_hunting(bool mis, AtkMissionSt ms) { return mis && (ms == AM_GO || ms == AM_FIGHT); }
// WHAT: why a target id is not pickable (logging only).
inline const char* atk_lost_why(const std::vector<AtkRow>& rows, int id, const std::set<int>& bl)
{
    for (const AtkRow& a : rows)
        if (a.id == id) return (!a.alive || a.hull <= 0.0) ? "dead" : !a.in_area ? "area" : bl.count(id) ? "black" : "pick";
    return "no_row";
}

constexpr uint64_t ATK_CLEAR_GRACE_MS = 10000;   // an empty sector must stay empty this long (hold ready, in sector) before it counts as clear

// WHAT: clear-grace clock. Returns true once the sector scan has been continuously empty for grace_ms with the chunk hold ready and the ship in the sector. since = 0 means not running.
inline bool atk_clear_grace(uint64_t& since, bool hold_ok, bool in_sector, int left, uint64_t now, uint64_t grace_ms)
{
    if (!hold_ok || !in_sector || left != 0) { since = 0; return false; }
    if (since == 0) since = now;
    return now - since >= grace_ms;
}

// WHAT: which sector-clear rule applies: the completed sweep (enabled, chunk holds possible, no ring truncated) or the 10 s grace fallback.
enum AtkClearRule { ACR_GRACE, ACR_SWEEP };
inline AtkClearRule atk_clear_rule(bool sweep_enabled, bool sweep_usable, bool partial) { return sweep_enabled && sweep_usable && !partial ? ACR_SWEEP : ACR_GRACE; }

// ---- water-drop sweep (pure): rings of 3-chunk cubes around the sweep centre chunk C, ring k = shell at Chebyshev distance k ----
constexpr size_t SWEEP_SLOTS = 128;
inline bool sweep_ring_partial(size_t n) { return n > SWEEP_SLOTS; }

// WHAT: cube centres (offsets from C) that cover shell k of the sector box lo..hi (offsets from C). Empty = nothing in that ring. Capped at SWEEP_SLOTS.
inline std::vector<std::array<int, 3>> sweep_ring_cubes(int k, const int64_t lo[3], const int64_t hi[3])
{
    std::vector<int> cs[3]; int s[3], e[3];
    for (int a = 0; a < 3; ++a) {
        s[a] = (int)std::max<int64_t>(-k, lo[a]); e[a] = (int)std::min<int64_t>(k, hi[a]);
        if (s[a] > e[a]) return {};
        if (e[a] - s[a] + 1 <= 2) cs[a].push_back(s[a]);
        else for (int c = s[a] + 1; ; c += 3) {
            const int cc = std::min(c, e[a] - 1);
            if (cs[a].empty() || cs[a].back() != cc) cs[a].push_back(cc);
            if (c >= e[a] - 1) break;
        }
    }
    auto touches = [&](int a, int c) { const int l = std::max(c - 1, s[a]), h = std::min(c + 1, e[a]); return (k >= l && k <= h) || (-k >= l && -k <= h); };
    std::vector<std::array<int, 3>> out;
    for (int x : cs[0]) for (int y : cs[1]) for (int z : cs[2]) {
        if (!(touches(0, x) || touches(1, y) || touches(2, z))) continue;
        if (out.size() >= SWEEP_SLOTS) return out;
        out.push_back({x, y, z});
    }
    return out;
}

// WHAT: largest ring that still touches the sector box.
inline int sweep_kmax(const int64_t lo[3], const int64_t hi[3])
{
    int64_t m = 0;
    for (int a = 0; a < 3; ++a) m = std::max({m, -lo[a], hi[a]});
    return (int)m;
}

enum SweepPh { SW_WAIT, SW_SETTLE, SW_PAUSED };
enum SweepAct { SA_NONE, SA_PLACE, SA_FOUND, SA_COMPLETE, SA_RELEASE_ALL };
struct SweepSt { SweepPh ph = SW_WAIT; bool done_once = false; bool swept_clear = false; bool partial = false; int k = 0; uint64_t t_ms = 0; };
struct SweepIn { bool active; bool hold_ready; int seen; bool fighting; bool tgt_covered; int kmax; uint64_t now; };
struct SweepOut { SweepAct act; int ring; };
constexpr uint64_t SWEEP_SETTLE_MS = 4000, SWEEP_IDLE_MS = 5000;

// WHAT: one tick of the sweep. PLACE ring = hold that ring now; FOUND = enemies seen, ring stays held; COMPLETE = whole box seen empty; RELEASE_ALL = drop every ring.
inline SweepOut sweep_step(SweepSt& s, const SweepIn& i)
{
    if (!i.active) {
        if (s.ph != SW_WAIT || s.k != 0) return {SA_RELEASE_ALL, 0};
        s.ph = SW_WAIT; s.k = 0; s.swept_clear = false; s.done_once = false; s.partial = false;
        return {SA_NONE, 0};
    }
    if (i.seen > 0) s.swept_clear = false;
    if (s.ph == SW_WAIT) {
        if (i.hold_ready && !i.fighting && (!s.done_once || i.now - s.t_ms >= SWEEP_IDLE_MS)) {
            s.k = 1; s.ph = SW_SETTLE; s.t_ms = i.now; s.swept_clear = false;
            if (i.kmax < 1) { s.done_once = true; s.swept_clear = !s.partial; s.t_ms = i.now; s.ph = SW_WAIT; s.k = 0; return {SA_COMPLETE, 0}; }
            return {SA_PLACE, 1};
        }
        return {SA_NONE, 0};
    }
    if (s.ph == SW_SETTLE) {
        if (i.seen > 0) { s.ph = SW_PAUSED; s.done_once = true; return {SA_FOUND, s.k}; }
        if (i.now - s.t_ms < SWEEP_SETTLE_MS) return {SA_NONE, 0};
        if (s.k >= i.kmax) { s.ph = SW_WAIT; s.done_once = true; s.swept_clear = !s.partial; s.t_ms = i.now; s.k = 0; return {SA_COMPLETE, 0}; }
        s.k++; s.t_ms = i.now; return {SA_PLACE, s.k};
    }
    if (!i.fighting || i.tgt_covered) { s.ph = SW_WAIT; s.k = 0; s.t_ms = i.now; s.done_once = true; return {SA_RELEASE_ALL, 0}; }
    return {SA_NONE, 0};
}

// WHAT: MSCore owner id of one sweep cube (half = ring parity, slot < SWEEP_SLOTS); never collides with CH_OWNER_BASE + ship id.
constexpr int SWEEP_OWNER_BASE = 1100000000;
inline int sweep_owner(int sid, int half, int slot) { return SWEEP_OWNER_BASE + sid * 256 + half * 128 + slot; }

// WHAT: the return to dock has waited on busy docks (wait_s = continuous seconds of 'waiting dock', < 0 = not waiting) for limit_s: park instead.
inline bool atk_dock_wait_expired(double wait_s, double limit_s) { return wait_s >= 0.0 && wait_s >= limit_s; }

// WHAT: status text of a mission (UI). FIGHT: stations first ("Station i of m under attack"), then "Ships: n left".
inline std::string atk_mission_text(AtkMissionSt st, int sector, int stations_left, int stations_total, int ships_left)
{
    const std::string sec = std::to_string(sector);
    if (st == AM_GO) return "Flying to sector " + sec;
    if (st == AM_FIGHT && stations_left > 0) return "Station " + std::to_string(stations_total - stations_left + 1) + " of " + std::to_string(stations_total) + " under attack";
    if (st == AM_FIGHT && ships_left > 0) return "Ships: " + std::to_string(ships_left) + " left";
    if (st == AM_FIGHT) return "Fighting in sector " + sec;   // nothing counted yet, scan not confirmed
    if (st == AM_RETURN) return "Sector clear, returning";
    return "Done";
}

// WHAT: the 'left' counts a mission text shows for a sector: the shared scan of that sector (g: sector -> {tick, stl, shl}, written by any ship of the group)
//       when it is at most max_age_ms old, else the ship's own count. now_ms / tick = GetTickCount64 values. Display only, the mission FSM keeps the ship's own scan.
inline std::pair<int, int> atk_secleft_show(const std::map<int, std::tuple<uint64_t, int, int>>& g, int sector, uint64_t now_ms, uint64_t max_age_ms, int own_stl, int own_shl)
{
    const auto it = g.find(sector);
    if (it == g.end()) return {own_stl, own_shl};
    const uint64_t t = std::get<0>(it->second);
    if (now_ms < t || now_ms - t > max_age_ms) return {own_stl, own_shl};
    return {std::get<1>(it->second), std::get<2>(it->second)};
}

// ---- parsers ----
struct AtkAttackLine { int id = 0; std::string search = "whole"; int sector = -1; double km = 30; int pick = 0; int flee = 30; int idle = 0; bool big = true; bool mission = false; int after = 0 /*0 return,1 defend,2 stay*/; bool warp = false; bool coop = false; bool emer = false; int grp = 0; };
struct AtkDefendLine { int id = 0; int anchor_kind = 0 /*0 none,1 ship,2 dock,3 sector,4 station*/; int anchor_id = -1; double radius_km = 15, giveup_km = 25; int flee = 30; int pick = 0; bool ret = true; int loiter = 0 /*0 hold,1 circle,2 drift*/; double lkm = 0; int grp = 0; };

inline std::string atk_trim(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}
inline bool atk_is_int(const std::string& s)
{
    if (s.empty() || s.size() > 9) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    return true;
}
inline std::vector<std::string> atk_split(const std::string& line)
{
    std::vector<std::string> f; std::string cur;
    for (char c : line) { if (c == '|') { f.push_back(atk_trim(cur)); cur.clear(); } else cur += c; }
    f.push_back(atk_trim(cur));
    return f;
}
// numeric field: bad/empty -> def; otherwise clamped.
inline double atk_num(const std::vector<std::string>& f, size_t i, double def, double lo, double hi)
{
    if (i >= f.size() || f[i].empty()) return def;
    char* e = nullptr;
    const double v = std::strtod(f[i].c_str(), &e);
    if (e == f[i].c_str() || *e != 0 || !(v == v)) return def;
    return std::min(hi, std::max(lo, v));
}
inline int atk_pick_enum(const std::vector<std::string>& f, size_t i)
{
    if (i >= f.size()) return 0;
    const std::string& s = f[i];
    return s == "farthest" ? 1 : s == "attacker" ? 2 : s == "lowhull" ? 3 : s == "highhull" ? 4 : 0;
}

// An attacker must belong to a responder group (grp > 0) before it may run.
inline bool atk_has_group(int grp) { return grp > 0; }

// WHAT: FleetAttack.txt `id|search|searchKm|pick|flee|idle|big|mission|after|warp|coop|emer|grp`. coop 0/1 (0 = Independent). emer 0/1 (0 = not an SOS responder); grp = responder group id (lowest ship id of the group, 0 = none). search whole|center|adjacent|current|hold|<sector int> (unknown -> whole; int -> search="sector", sector=n; current = adjacent); km 1..1000 (30); flee 0..100 (30); idle hold|dock|follow|center (hold); big 0/1 (1); mission 0/1 (0); after defend|stay (else return = 0); warp 0/1 (0).
//       `#` comments / blank skipped, CRLF ok, bad id (not a positive int) -> line skipped, duplicate id -> last wins. Returns true when at least one line parsed.
inline bool atk_parse_attack(const std::string& text, std::vector<AtkAttackLine>& out)
{
    out.clear();
    std::stringstream ss(text); std::string raw;
    while (std::getline(ss, raw, '\n'))
    {
        const std::string line = atk_trim(raw);
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> f = atk_split(line);
        if (!atk_is_int(f[0]) || std::stoi(f[0]) <= 0) continue;
        AtkAttackLine a; a.id = std::stoi(f[0]);
        if (f.size() > 1 && !f[1].empty())
        {
            if (f[1] == "current") a.search = "adjacent"; else
            if (f[1] == "center" || f[1] == "adjacent" || f[1] == "hold" || f[1] == "whole") a.search = f[1];
            else if (atk_is_int(f[1])) { a.search = "sector"; a.sector = std::stoi(f[1]); }
        }
        a.km = atk_num(f, 2, 30, 1, 1000);
        a.pick = atk_pick_enum(f, 3);
        a.flee = static_cast<int>(atk_num(f, 4, 30, 0, 100));
        if (f.size() > 5) a.idle = f[5] == "dock" ? 1 : f[5] == "follow" ? 2 : f[5] == "center" ? 3 : 0;
        a.big = atk_num(f, 6, 1, 0, 1) >= 0.5;
        a.mission = atk_num(f, 7, 0, 0, 1) >= 0.5;
        a.after = f.size() > 8 ? (f[8] == "defend" ? 1 : f[8] == "stay" ? 2 : 0) : 0;
        a.warp = atk_num(f, 9, 0, 0, 1) >= 0.5;
        a.coop = atk_num(f, 10, 0, 0, 1) >= 0.5;   // 1 = Help: an idle attacker joins a teammate's fight (protect list); 0 = Independent
        a.emer = atk_num(f, 11, 0, 0, 1) >= 0.5;
        a.grp = static_cast<int>(atk_num(f, 12, 0, 0, 999999999));
        bool rep = false;
        for (AtkAttackLine& o : out) if (o.id == a.id) { o = a; rep = true; break; }
        if (!rep) out.push_back(a);
    }
    return !out.empty();
}

// WHAT: FleetDefend.txt `id|anchor|Rkm|giveupKm|flee|pick|return|loiter|loiterKm|grp`. anchor `ship:<id>`|`dock:<id>`|`sector:<id>`|`station:<id>`|`none` (bad -> none); R 15, giveup 25 (1..1000); flee 0..100 (30); pick as attack; return 0/1 (1); loiter hold|circle|drift (hold); loiterKm 0..100 (0 = auto). Same line rules as atk_parse_attack.
inline bool atk_parse_defend(const std::string& text, std::vector<AtkDefendLine>& out)
{
    out.clear();
    std::stringstream ss(text); std::string raw;
    while (std::getline(ss, raw, '\n'))
    {
        const std::string line = atk_trim(raw);
        if (line.empty() || line[0] == '#') continue;
        const std::vector<std::string> f = atk_split(line);
        if (!atk_is_int(f[0]) || std::stoi(f[0]) <= 0) continue;
        AtkDefendLine d; d.id = std::stoi(f[0]);
        if (f.size() > 1)
        {
            const size_t c = f[1].find(':');
            if (c != std::string::npos && atk_is_int(f[1].substr(c + 1)))
            {
                const std::string k = f[1].substr(0, c);
                if (k == "ship") d.anchor_kind = 1; else if (k == "dock") d.anchor_kind = 2; else if (k == "sector") d.anchor_kind = 3; else if (k == "station") d.anchor_kind = 4;
                if (d.anchor_kind) d.anchor_id = std::stoi(f[1].substr(c + 1));
            }
        }
        d.radius_km = atk_num(f, 2, 15, 1, 1000);
        d.giveup_km = atk_num(f, 3, 25, 1, 1000);
        d.flee = static_cast<int>(atk_num(f, 4, 30, 0, 100));
        d.pick = atk_pick_enum(f, 5);
        d.ret = atk_num(f, 6, 1, 0, 1) >= 0.5;
        d.loiter = f.size() > 7 ? (f[7] == "circle" ? 1 : f[7] == "drift" ? 2 : 0) : 0;
        d.lkm = atk_num(f, 8, 0, 0, 100);
        d.grp = static_cast<int>(atk_num(f, 9, 0, 0, 999999999));
        bool rep = false;
        for (AtkDefendLine& o : out) if (o.id == d.id) { o = d; rep = true; break; }
        if (!rep) out.push_back(d);
    }
    return !out.empty();
}

// ---- glue helpers (pure, used by mb_attackrun.hpp) ----
constexpr double ATK_BIG_HULL = 1500.0;   // max hull seen at or above this counts as big while MSCore sends no BIG flag

// WHAT: MsEnemy.pad bits: 0 alive, 2 big, 4 station (Fleet-set), 8-15 CurrentTask byte.
inline bool atk_pad_alive(int pad, int hull) { return (pad & 1) != 0 && hull > 0; }
inline bool atk_pad_big(int pad, double max_hull_seen) { return (pad & 4) != 0 || max_hull_seen >= ATK_BIG_HULL; }
inline int atk_pad_task(int pad) { return (pad >> 8) & 0xFF; }
inline bool atk_pad_station(int pad) { return (pad & 16) != 0; }   // pad bit4 = enemy station row (set by Fleet's dr_stations, see mb_deadrows.hpp)

// WHAT: survivability thresholds from the UI flee value F (percent). F == 0 = fight till the end (all off).
//       F > 0: retreat F, evade max(cfg_evade, F + 10), noshield max(F, cfg_noshield); shield evade stays on.
struct AtkThr { int evade, evade_shield, retreat, noshield; };
inline AtkThr atk_thr(int flee, int cfg_evade, int cfg_evade_shield, int cfg_noshield)
{
    if (flee <= 0) return AtkThr{0, 0, 0, 0};
    return AtkThr{std::max(cfg_evade, flee + 10), cfg_evade_shield, flee, std::max(flee, cfg_noshield)};
}

// WHAT: offset from the ship to the point stop_m short of a target at rel (ship->target). Inside stop_m: zero offset.
inline CbV3 atk_stop_off(CbV3 rel, double stop_m)
{
    const double l = cb_len(rel);
    if (l <= stop_m || l < 1e-9) return CbV3{};
    return cb_mul(rel, (l - stop_m) / l);
}

// WHAT: enemy inside the search area of an attack line. whole: always. sector: enemy sector == want_sec. adjacent: enemy sector == self sector (v1 = whole current sector).
//       center / hold: d_anchor <= km*1000. Unknown sector (<= 0) = false (fail closed). Never reads a "moved" bit.
inline bool atk_area_ok(const std::string& search, double km, double d_anchor, int enemy_sec, int self_sec, int want_sec)
{
    if (search == "whole") return true;
    if (search == "sector") return enemy_sec > 0 && enemy_sec == want_sec;
    if (search == "adjacent") return enemy_sec > 0 && enemy_sec == self_sec;
    return d_anchor <= km * 1000.0;
}

// WHAT: chunk box test: ech inside the box of centre wch and half extents whe grown by margin chunks per axis (|diff| <= he + margin).
inline bool atk_box_margin_ok(const int64_t ech[3], const int64_t wch[3], const int64_t whe[3], int64_t margin = 1)
{
    for (int k = 0; k < 3; ++k) if (std::llabs(ech[k] - wch[k]) > whe[k] + margin) return false;
    return true;
}
// WHAT: mission sector area (search=sector + mission). Enemy in area when its sector == want, or the ship is inside want and the enemy is
//       near_box (inside want's box grown by 1 chunk, same system; caller computes it) or within ATK_MISSION_NEAR_M of the ship. want 0 = none.
constexpr double ATK_MISSION_NEAR_M = 5000.0;
inline bool atk_area_margin_ok(int esec, int want, bool self_in_want, double dist_m, bool near_box)
{
    if (want <= 0) return false;
    if (esec == want) return true;
    return self_in_want && (near_box || dist_m <= ATK_MISSION_NEAR_M);
}

// ---- idle modes (follow / center) ----
constexpr double ATK_FOLLOW_BACK_M = 600.0;   // follow: slot this far behind the captain
constexpr double ATK_DEAD_ZONE_M = 100.0;     // follow / center: hold inside this distance of the point

// WHAT: centroid of positions (m). Empty = zero vector (caller checks emptiness).
inline CbV3 atk_centroid(const std::vector<CbV3>& p)
{
    CbV3 c{};
    if (p.empty()) return c;
    for (const CbV3& v : p) { c.x += v.x; c.y += v.y; c.z += v.z; }
    return cb_mul(c, 1.0 / static_cast<double>(p.size()));
}
// WHAT: follow slot: back_m behind the captain along its forward axis fw; fw zero (unknown) = back_m out on the side of the ship (self) so it does not cross the captain.
inline CbV3 atk_follow_slot(CbV3 captain, CbV3 fw, CbV3 self, double back_m)
{
    CbV3 dir = cb_len(fw) > 1e-9 ? cb_mul(cb_unit(fw), -1.0) : cb_unit(cb_sub(self, captain));
    return cb_add(captain, cb_mul(dir, back_m));
}

// ---- loiter (defend around an anchor) + enemy stations (pure) ----
constexpr double ATK_CIRCLE_LEAD_DEG = 25.0;   // circle: ring point this far ahead of the ship
constexpr double ATK_LOITER_REACH_M = 150.0;   // loiter point counts as reached within this distance
constexpr double ATK_DRIFT_MAX_S = 40.0;       // drift: seconds before a new random point (caller)
constexpr double ST_CLUSTER_M = 3000.0;        // loose docks (no station) this close = one base
constexpr double ST_EXT_MIN_M = 500.0;         // minimum station extent used for sizing
constexpr int ST_CLUSTER_BASE = 900000000;     // loose-dock base id = ST_CLUSTER_BASE + first dock
struct StPt { int dock; int station; int sys; double x, y, z; };
struct StBase { int id = 0; std::string name; int sys = 0; double cx = 0, cy = 0, cz = 0, extent = 0; int ndocks = 0; int first_dock = 0; std::vector<int> docks; };

// WHAT: warp threshold inside a sector (m). 1e18 = never.
inline double atk_warp_thr_m(bool on, int trip_km) { return (on && trip_km > 0) ? trip_km * 1000.0 : 1e18; }

// WHAT: ring point (horizontal ring z=0, radius r around the anchor) lead_deg ahead of the ship. rel = ship minus anchor (m). Ship at the centre: angle 0.
inline CbV3 atk_circle_point(CbV3 rel, double r, double lead_deg)
{
    const double a = std::hypot(rel.x, rel.y) < 1e-9 ? 0.0 : std::atan2(rel.y, rel.x);
    const double t = a + lead_deg * 3.14159265358979323846 / 180.0;
    return CbV3{r * std::cos(t), r * std::sin(t), 0.0};
}
// WHAT: random point in a cube of half-size r (u1..u3 uniform 0..1 from the caller). Norm capped at 0.9 r.
inline CbV3 atk_drift_point(double r, double u1, double u2, double u3)
{
    const CbV3 v{(2 * u1 - 1) * r, (2 * u2 - 1) * r, (2 * u3 - 1) * r};
    const double l = cb_len(v);
    return l > r ? cb_mul(v, 0.9 * r / l) : v;
}
// WHAT: loiter radius (m): lkm>0 -> max(200, lkm km); station -> max(1000, 1.5 * max(extent, ST_EXT_MIN_M)); else 2000.
inline double atk_loiter_r_m(double lkm, bool station, double extent_m)
{
    if (lkm > 0) return std::max(200.0, lkm * 1000.0);
    if (station) return std::max(1000.0, 1.5 * std::max(extent_m, ST_EXT_MIN_M));
    return 2000.0;
}

// WHAT: search radius (m) around a station base: 2 x max(extent, ST_EXT_MIN_M).
inline double st_search_m(double extent_m) { return 2.0 * std::max(extent_m, ST_EXT_MIN_M); }

// WHAT: group enemy-station docks into bases. station>0: one base per (sys, station). station<=0: single-link per sys at ST_CLUSTER_M.
//       Per base: centroid, extent = max dock distance to centroid, first_dock = lowest dock id, id = station or ST_CLUSTER_BASE + first_dock,
//       name = names[station] or "", docks = all dock ids of the base (ascending). Sorted by id. ponytail: O(n^2) pair scan, fine for a few hundred docks.
inline std::vector<StBase> st_bases(const std::vector<StPt>& pts, const std::map<int, std::string>& names)
{
    const size_t n = pts.size();
    std::vector<size_t> par(n);
    for (size_t i = 0; i < n; ++i) par[i] = i;
    auto root = [&](size_t i) { while (par[i] != i) { par[i] = par[par[i]]; i = par[i]; } return i; };
    for (size_t i = 0; i < n; ++i)
        for (size_t j = i + 1; j < n; ++j)
        {
            const StPt& a = pts[i]; const StPt& b = pts[j];
            if (a.sys != b.sys) continue;
            if (a.station > 0 || b.station > 0) { if (a.station == b.station) par[root(i)] = root(j); continue; }
            if (std::hypot(std::hypot(a.x - b.x, a.y - b.y), a.z - b.z) <= ST_CLUSTER_M) par[root(i)] = root(j);
        }
    std::map<size_t, std::vector<size_t>> groups;
    for (size_t i = 0; i < n; ++i) groups[root(i)].push_back(i);
    std::vector<StBase> out;
    for (const auto& g : groups)
    {
        const std::vector<size_t>& m = g.second;
        const double k = static_cast<double>(m.size());
        StBase b; b.sys = pts[m[0]].sys; b.ndocks = static_cast<int>(m.size()); b.first_dock = pts[m[0]].dock;
        for (size_t i : m) { b.cx += pts[i].x; b.cy += pts[i].y; b.cz += pts[i].z; b.first_dock = std::min(b.first_dock, pts[i].dock); b.docks.push_back(pts[i].dock); }
        std::sort(b.docks.begin(), b.docks.end());
        b.cx /= k; b.cy /= k; b.cz /= k;
        for (size_t i : m)
        {
            const double dx = pts[i].x - b.cx, dy = pts[i].y - b.cy, dz = pts[i].z - b.cz;
            b.extent = std::max(b.extent, std::hypot(std::hypot(dx, dy), dz));
        }
        const int st = pts[m[0]].station;
        if (st > 0) { b.id = st; auto it = names.find(st); if (it != names.end()) b.name = it->second; }
        else b.id = ST_CLUSTER_BASE + b.first_dock;
        out.push_back(b);
    }
    std::sort(out.begin(), out.end(), [](const StBase& x, const StBase& y) { return x.id < y.id; });
    return out;
}

// ---- always-on mission log lines (ATK go|arrive|clear + ATK enemy): why a sector scan is empty ----
struct AtkArr { int rc = 0, tot = 0, sec = 0, sh = 0, st = 0, d_area = 0, d_dead = 0; double near_m = -1.0; };   // last mission scan counts (rows, in sector, kept ships/stations, dropped by area/dead)
struct AtkEn { int id = 0, esec = 0, hull = 0; int64_t ch[3] = {0, 0, 0}; double loc[3] = {0, 0, 0}, rel[3] = {0, 0, 0}, d_m = 0; };   // one enemy row (absolute chunk + local pos)
// hold: 0 none, 1 own, 2 cube
inline std::wstring atk_arr_line(const wchar_t* tag, int sid, int want, int self_sec, bool insec, size_t secs, int rc, int tot, int sec, int sh, int st, int d_area, int d_dead, double near_m, int left, bool hold_ready, int hold)
{
    static const wchar_t* const hn[] = {L"none", L"own", L"cube"};
    return std::wstring(L"ATK ") + tag + L" ship=" + std::to_wstring(sid) + L" want=" + std::to_wstring(want) + L" self_sec=" + std::to_wstring(self_sec) + L" insec=" + (insec ? L"1" : L"0") +
           L" secs=" + std::to_wstring(secs) + L" rc=" + std::to_wstring(rc) + L" rows=" + std::to_wstring(tot) + L" in_sector=" + std::to_wstring(sec) + L" ships=" + std::to_wstring(sh) + L" st=" + std::to_wstring(st) +
           L" drop_area=" + std::to_wstring(d_area) + L" drop_dead=" + std::to_wstring(d_dead) + L" near_m=" + std::to_wstring(near_m < 0.0 ? -1 : static_cast<int>(near_m)) + L" left=" + std::to_wstring(left) +
           L" hold_ready=" + (hold_ready ? L"1" : L"0") + L" hold=" + hn[hold < 0 || hold > 2 ? 0 : hold];
}
inline std::wstring atk_enemy_line(const wchar_t* tag, int sid, const AtkEn& e, unsigned long long tick)
{
    auto d1 = [](double v) { char b[32]; std::snprintf(b, sizeof b, "%.1f", v); return std::wstring(b, b + std::strlen(b)); };
    auto v3 = [&](const double* v) { return d1(v[0]) + L"," + d1(v[1]) + L"," + d1(v[2]); };
    return std::wstring(L"ATK enemy ship=") + std::to_wstring(sid) + L" tag=" + tag + L" id=" + std::to_wstring(e.id) + L" esec=" + std::to_wstring(e.esec) + L" ech=" + std::to_wstring(e.ch[0]) + L"," + std::to_wstring(e.ch[1]) + L"," + std::to_wstring(e.ch[2]) +
           L" loc=" + v3(e.loc) + L" rel_m=" + v3(e.rel) + L" d_m=" + std::to_wstring(static_cast<int>(e.d_m)) + L" hull=" + std::to_wstring(e.hull) + L" tick=" + std::to_wstring(tick);
}
