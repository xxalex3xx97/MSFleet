// FILE: mods/MSFleet/mb_fleetlogic.hpp
// WHAT: pure helpers for Mine-role mining ships: id list parse/encode (one id per line), capability mask (laser | tractor<<1),
//       fleet row text "id|name|caps|block|extra|owner", and the capable test (mining block OR extra marker).
// WHY separate: no UE / Windows calls, so tests/test_logic.cpp runs it alone. The game side only feeds it values.
// DEPENDS ON: std headers only.
// USED BY: tests/test_logic.cpp (checks); game-side fleet code (later steps).
// GAME FACTS: none.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include "mb_state.hpp"

// WHAT: does fleet_assign_tick consider a ship for the pool? Mine role (extra) and no ore tag typed by the user in its name. A leftover INI items= key no longer excludes it.
inline bool fl_mine_considered(bool extra, bool user_tag) { return extra && !user_tag; }

// WHAT: true when the ship's only ore tag is exact (no amount) and is the ore Fleet last pool-assigned to it (pool_ore = ore index from PoolAssign.txt, -1 = no pool row). `tags` = ship_tags_parse(name).
// WHY: FleetTags.txt can be lost; the pool store still knows what Fleet wrote. A tag that differs from the pool ore, an amount tag or several tags stay the user's.
inline bool fl_tag_pool_match(const std::vector<std::pair<int, int>>& tags, int pool_ore) { return tags.size() == 1 && pool_ore >= 0 && tags[0].first == pool_ore && tags[0].second == 0; }

// WHAT: chunk hold reasons (bit mask per ship, mb_chunkhold.hpp g_ch_why). MINE = mining AI, ATK = attacker AI, TRAVEL = real warp (dest cube, then own chunk).
constexpr unsigned CHR_MINE = 1, CHR_ATK = 2, CHR_TRAVEL = 4;
inline unsigned fl_hold_set(unsigned m, unsigned bit) { return m | bit; }
inline unsigned fl_hold_drop(unsigned m, unsigned bit) { return m & ~bit; }
inline bool fl_hold_last(unsigned m_after) { return m_after == 0; }
// WHAT: own-chunk-only flag of a hold update. Kept only when no reason other than bit is in mask (mask already has bit set): a full cube covers the own chunk, so another reason's full cube is never downgraded.
inline bool fl_hold_own_only(bool own_only, unsigned mask, unsigned bit) { return own_only && fl_hold_drop(mask, bit) == 0; }
// WHAT: true = keep the ship's standing 27-chunk cube instead of re-centring it. The ship's own chunk is within 1 of the cube centre (the cube already covers it).
// WHY: a ship hovering on a chunk corner flips its own chunk every tick; each re-centre restarts the 4 s settle, so a sweep/pick never ran (5809 sets in 25 min, 2026-11-26).
//      Never with a target chunk (has_tgt) or a one-chunk hold (own_only): those must match exactly.
inline bool fl_hold_keep_cube(long long cheb, bool old_one, bool new_one, bool has_tgt) { return !has_tgt && !old_one && !new_one && cheb <= 1; }

// WHAT: attacker chunk hold size. Own chunk only by default; the 27-chunk cube only near a chunk edge or with a target in another chunk (hysteresis, no flapping).
constexpr double ATK_CUBE_IN_M = 800.0;       // enter the cube when an edge is closer than this (weapon reach 700 + 100)
constexpr double ATK_CUBE_OUT_M = 950.0;      // leave it only when every edge is farther than this
constexpr unsigned long long ATK_CUBE_DWELL_MS = 5000;   // at most one radius change per this long
// WHAT: true when the ship, moved by +-m_m on any axis, lands in another chunk than its own (chunk = 134217728 raw = 2048 m; loc raw 0..134217728 within the chunk).
// WHY: same carry as net_offset_pos (mb_logic.hpp), copied so this header stays std-only. ch is the ship's chunk (the carry is relative to it).
inline bool fl_edge_near(const int64_t /*ch*/[3], const double loc[3], double m_m, double raw_per_m)
{
    const double chunk_raw = 134217728.0, d = m_m * raw_per_m;
    for (int i = 0; i < 3; ++i)
        if (std::floor((loc[i] + d) / chunk_raw) != 0.0 || std::floor((loc[i] - d) / chunk_raw) != 0.0) return true;
    return false;
}
// WHAT: cube (true) or own chunk (false) this tick. Within dwell_ms of the last change the old answer stands; then enter on near_in / cross-chunk target, leave only when near_out and no cross-chunk target are gone.
inline bool fl_want_cube(bool was_cube, bool near_in, bool near_out, bool tgt_cross_chunk, unsigned long long since_change_ms, unsigned long long dwell_ms)
{
    if (since_change_ms < dwell_ms) return was_cube;
    return tgt_cross_chunk || (was_cube ? near_out : near_in);
}
// WHAT: hold only the target's chunk (hunting): enter when the target is farther than engage + IN, stay while it is at least engage + OUT away (hysteresis).
constexpr double ATK_TGT_HOLD_IN_M = 3000.0;
constexpr double ATK_TGT_HOLD_OUT_M = 2000.0;
inline bool fl_hold_on_target(bool was, bool have_tgt, double d_tgt_m, double engage_m)
{
    if (!have_tgt) return false;
    return was ? d_tgt_m >= engage_m + ATK_TGT_HOLD_OUT_M : d_tgt_m > engage_m + ATK_TGT_HOLD_IN_M;
}
// WHAT: may a sector scan count? Needs a record, the own chunk settled, and (when the cube is wanted) a cube record settled too. Own-only record + want_cube = not ready.
inline bool fl_scan_ready(bool have_rec, bool rec_one, bool want_cube, unsigned long long age_own_ms, unsigned long long age_cube_ms, unsigned long long settle_ms)
{
    if (!have_rec || age_own_ms < settle_ms) return false;
    return !want_cube || (!rec_one && age_cube_ms >= settle_ms);
}
// WHAT: settle timer after a grow/shrink: the own chunk stays loaded, so the old timer stands when the centre chunk is unchanged, else now.
inline unsigned long long fl_keep_settle(bool same_centre, unsigned long long old_set_ms, unsigned long long now_ms) { return same_centre ? old_set_ms : now_ms; }

// WHAT: ids from text, one per line. Spaces and \r trimmed; blank, non-numeric and non-positive lines skipped; duplicates collapse.
inline std::set<int> fl_parse_ids(const std::string& txt)
{
    std::set<int> out;
    std::istringstream in(txt);
    std::string line;
    while (std::getline(in, line))
    {
        size_t a = line.find_first_not_of(" \t\r\n");
        if (a == std::string::npos) continue;
        size_t b = line.find_last_not_of(" \t\r\n");
        line = line.substr(a, b - a + 1);
        bool digits = true;
        for (char c : line) if (c < '0' || c > '9') { digits = false; break; }
        if (!digits || line.size() > 9) continue;
        int v = std::stoi(line);
        if (v > 0) out.insert(v);
    }
    return out;
}

// WHAT: "<id>\n" per id, ascending.
inline std::string fl_encode_ids(const std::set<int>& s)
{
    std::string r;
    for (int id : s) r += std::to_string(id) + "\n";
    return r;
}

// WHAT: capability mask: bit0 laser, bit1 tractor.
inline int fl_caps(bool laser, bool tractor) { return (laser ? 1 : 0) | (tractor ? 2 : 0); }

// WHAT: true when the mask has the laser (bit0). Mining needs only the laser; the tractor is not checked.
inline bool fl_laser_ok(int m) { return (m & 1) != 0; }

// WHAT: MSCore mining caps to the presence read for MSCore_presence_step: -1 unknown, 1 MiningLaser present, 0 readable without a laser.
inline int pres_read_of_caps(int c) { return c < 0 ? -1 : ((c & 3) ? 1 : 0); }

// WHAT: true when the mining caps read is known and the ship has a tractor but no MiningLaser (cleaner only: never in the ore pool or a mining start).
inline bool clean_only_caps(int c) { return c >= 0 && (c & 2) != 0 && (c & 1) == 0; }

// WHAT: MSCore mining caps to the Fleet caps mask (bit0 laser, bit1 tractor); -1 unknown becomes 0. The bits equal MSCore's mask.
inline int fl_caps_of_mscore(int c) { return c < 0 ? 0 : (c & 3); }

// WHAT: role availability. Fleet role bits: Mine 1, Haul 2, Escort 4, Defend 8, Attack 16. c = MSCore_ship_caps: <0 unknown -> Mine/Haul/Escort only (Attack/Defend fail closed, weapons unknown).
// Mine needs caps bit1 (laser), Defend/Attack need bit4 (weapon), Haul and Escort always.
// Clean 32 needs the item scooper (c&2, the ship tractor); unknown caps (c<0) never get Clean.
constexpr int FL_R_MINE = 1, FL_R_HAUL = 2, FL_R_ESCORT = 4, FL_R_DEFEND = 8, FL_R_ATTACK = 16, FL_R_CLEAN = 32, FL_R_ALL = 63;
inline int fl_role_mask(int c)
{
    if (c < 0) return FL_R_MINE | FL_R_HAUL | FL_R_ESCORT;
    return FL_R_HAUL | FL_R_ESCORT | ((c & 1) ? FL_R_MINE : 0) | ((c & 4) ? (FL_R_DEFEND | FL_R_ATTACK) : 0) | ((c & 2) ? FL_R_CLEAN : 0);
}
// WHAT: ship ids that are no-go spheres for an escort path check: every escort ship plus the escort target (>0). The asker itself is skipped at check time.
inline std::set<int> fl_esc_blk_ids(const std::set<int>& esc, int target)
{
    std::set<int> r(esc);
    if (target > 0) r.insert(target);
    return r;
}
inline bool fl_role_ok(int mask, int role_bit) { return (mask & role_bit) != 0; }
// WHAT: warp allowed = setting allows and the ship is not confirmed drive-less. has_warp 1 yes, 0 no, -1 unknown -> allowed; only confirmed 0 or move.allow_warp=false blocks.
inline bool fl_warp_allowed(int has_warp, bool ss_allow) { return ss_allow && has_warp != 0; }

// WHAT: true on the scan where the laser gate drops a ship that was accepted last scan.
inline bool laser_dropped(bool listed, bool accepted) { return listed && !accepted; }

// WHAT: percent 0..100 of cur/max, rounded; -1 when max<=0, cur<0 or NaN.
inline int fl_pct(double cur, double max)
{
    if (std::isnan(cur) || std::isnan(max) || max <= 0 || cur < 0) return -1;
    const double p = std::floor(100.0 * cur / max + 0.5);
    return p > 100 ? 100 : static_cast<int>(p);
}

inline int fl_pct_col(int v) { return v < 0 ? -1 : (v > 100 ? 100 : v); }

// WHAT: ore display label by ore index (same order as ORE_KEY in mb_logic.hpp: titanium, nickel, cobalt, iridium, waterice, silica, graphite, lonsdaleite, strangematter); out of range -> "".
inline std::string fl_ore_label(int ore)
{
    static const char* const L[9] = {"Titanium", "Nickel", "Cobalt", "Iridium", "Water ice", "Silica", "Graphite", "Lonsdaleite", "Strange Matter Crystal"};
    return ore >= 0 && ore < 9 ? L[ore] : "";
}

// WHAT: assign column "<ore label>:<dock id>:<dock name>"; "-" when ore invalid or dock <= 0. '|', ':', \r, \n in the dock name become ' '; empty name -> the dock id.
inline std::string fl_assign(int ore, int dock, std::string dock_name)
{
    const std::string o = fl_ore_label(ore);
    if (o.empty() || dock <= 0) return "-";
    for (char& c : dock_name) if (c == '|' || c == ':' || c == '\r' || c == '\n') c = ' ';
    if (dock_name.empty()) dock_name = std::to_string(dock);
    return o + ":" + std::to_string(dock) + ":" + dock_name;
}

// WHAT: one fleet row: id|name|caps|block|extra|owner|hull%|shield%|cargo%|assign. '|', \r, \n in name and owner become ' '; empty owner becomes "-"; pct <0 -> -1, >100 -> 100; empty assign becomes "-".
inline std::string fl_row(int id, std::string name, int caps, bool block, bool extra, std::string owner, int hull, int shield, int cargo, std::string assign)
{
    if (assign.empty()) assign = "-";
    for (char& c : name) if (c == '|' || c == '\r' || c == '\n') c = ' ';
    for (char& c : owner) if (c == '|' || c == '\r' || c == '\n') c = ' ';
    if (owner.empty()) owner = "-";
    return std::to_string(id) + "|" + name + "|" + std::to_string(caps) + "|" + (block ? "1" : "0") + "|" + (extra ? "1" : "0") + "|" + owner + "|" + std::to_string(fl_pct_col(hull)) + "|" + std::to_string(fl_pct_col(shield)) + "|" + std::to_string(fl_pct_col(cargo)) + "|" + assign + "\n";
}

// WHAT: FleetShips.txt row inputs of one ship (everything but the assign column), cached so a plan change can rewrite the file without a scan.
struct FlRowIn { int id = 0; std::string name; int caps = 0; bool extra = false; std::string owner; int hull = -1, shield = -1, cargo = -1; };
// WHAT: all rows as FleetShips text; assign_of(id) gives the assign column (fresh g_fleet_assign + dock names).
template <class F> inline std::string fl_rows_text(const std::vector<FlRowIn>& rows, F assign_of)
{
    std::string t;
    for (const FlRowIn& r : rows) t += fl_row(r.id, r.name, r.caps, false, r.extra, r.owner, r.hull, r.shield, r.cargo, assign_of(r.id));
    return t;
}

// WHAT: pool learning trip snapshot taken at undock: time + the ore/dock the ship was assigned THEN (ore -1 = none). A re-plan mid-trip must not refile the sample.
struct FlTrip { double t0 = 0; int ore = -1; int dock = 0; bool counted = false; /* sample already recorded (later chain legs must not count again) */ };
inline FlTrip fl_trip_snap(double now, const std::map<int, std::pair<int, int>>& assign, int sid, int n_ore)
{
    FlTrip t; t.t0 = now;
    const auto a = assign.find(sid);
    if (a != assign.end() && a->second.first >= 0 && a->second.first < n_ore && a->second.second > 0) { t.ore = a->second.first; t.dock = a->second.second; }
    return t;
}
// WHAT: item id to count for an assigned ore (the assigned ore's own item, not the INI resource); nullptr when none.
inline const char* fl_learn_item(int ore, const char* const* items, int n_ore) { return ore >= 0 && ore < n_ore ? items[ore] : nullptr; }
// WHAT: why a finished trip is not counted ("" = count it). have = assigned item in cargo at trip start, after = now (-1 unknown).
inline const char* fl_learn_skip(int ore, int64_t have, int64_t after)
{
    if (ore < 0) return "no-assign";
    if (have < 0 || after < 0 || after > have) return "neg";
    if (have - after <= 0) return "items<=0";
    return "";
}
// WHAT: learn decision for one dock leg of a trip. "" = count now; "done"/"later" = silent (already counted / this leg unloaded another ore, assigned still aboard);
//       else a skip reason. final = no more chain legs follow. have = assigned item at trip start, after = now.
inline const char* fl_learn_leg(int ore, bool counted, int64_t have, int64_t after, bool final)
{
    if (counted) return "done";
    const char* w = fl_learn_skip(ore, have, after);
    if (!*w) return w;
    if (ore >= 0 && !final && std::string(w) == "items<=0") return "later";
    return w;
}
// WHAT: rate limit for skip log lines: true (and remembers now) when key was not logged in the last secs.
inline bool fl_skip_log_ok(std::map<std::string, double>& last, const std::string& key, double now, double secs = 30.0)
{
    const auto it = last.find(key);
    if (it != last.end() && now - it->second < secs) return false;
    last[key] = now;
    return true;
}

// WHAT: ShipDist.txt metres, quantised so the file only rewrites on real change: <1 km -> 10 m, <10 km -> 100 m, else 1 km. m < 0 -> -1 (unknown); other system -> -2 (caller).
inline long fl_dist_q(double m)
{
    if (!(m >= 0.0)) return -1;
    const long step = m < 1000.0 ? 10 : (m < 10000.0 ? 100 : 1000);
    return (static_cast<long>(m) + step / 2) / step * step;
}

// WHAT: power use % = consumption / production; -1 when production <= 0 or a value is NaN.
inline int fl_power_pct(double prod, double cons)
{
    if (std::isnan(prod) || std::isnan(cons) || prod <= 0) return -1;
    return fl_pct(cons, prod);
}

// WHAT: speed in m/s from two actor locations in uu (cm, same as mine_sample: dist / dt / 100) dt seconds apart; -1 when dt <= 0, dt > 5 or a value is NaN.
inline int fl_speed(double x0, double y0, double z0, double x1, double y1, double z1, double dt)
{
    if (std::isnan(dt) || dt <= 0 || dt > 5) return -1;
    const double d = std::sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0) + (z1 - z0) * (z1 - z0));
    if (std::isnan(d)) return -1;
    return static_cast<int>(std::lround(d / dt / 100.0));
}

// WHAT: head line of FleetShipDetail.txt: id|speed|energy%|hull|hullmax|shield|shieldmax|used|cap|lowpower|invsize. Negative values -> -1, energy clamped 0..100.
inline std::string fl_detail_head(int id, int speed, int energy, int hull, int hullmax, int shield, int shieldmax, int used, int cap, bool lowpower, int invsize)
{
    auto n = [](int v) { return std::to_string(v < 0 ? -1 : v); };
    return std::to_string(id) + "|" + n(speed) + "|" + std::to_string(fl_pct_col(energy)) + "|" + n(hull) + "|" + n(hullmax) + "|" + n(shield) + "|" + n(shieldmax) + "|" + n(used) + "|" + n(cap) + "|" + (lowpower ? "1" : "0") + "|" + n(invsize) + "\n";
}

// WHAT: one item line name|amount|key. '|', \r, \n in name and key become ' '; empty key -> "-"; amount < 0 -> 0.
inline std::string fl_detail_item(std::string name, long long amount, std::string key)
{
    for (char& c : name) if (c == '|' || c == '\r' || c == '\n') c = ' ';
    for (char& c : key) if (c == '|' || c == '\r' || c == '\n') c = ' ';
    if (key.empty()) key = "-";
    return name + "|" + std::to_string(amount < 0 ? 0 : amount) + "|" + key + "\n";
}

// WHAT: a ship may mine when it has the mining block or the extra marker.
inline bool fl_is_capable(bool block, bool extra) { return block || extra; }

// WHAT: dock-per-ore assignment for Mine-role Fleet miners. slots = ordered (ore, dock) pairs; ships = ordered ids needing a slot;
//       current = ship id -> (ore, dock), updated in place. Entries of ships not in `ships` or whose slot is gone are erased; a ship without
//       one takes the slot with the fewest ships (ties: first slot). No slots = no assignment.
inline void fleet_assign(const std::vector<std::pair<int, int>>& slots, const std::vector<int>& ships, std::map<int, std::pair<int, int>>& current)
{
    std::vector<int> cnt(slots.size(), 0);
    for (auto it = current.begin(); it != current.end();)
    {
        bool keep = std::find(ships.begin(), ships.end(), it->first) != ships.end();
        size_t k = 0;
        if (keep) { for (; k < slots.size(); ++k) if (slots[k] == it->second) break; keep = k < slots.size(); }
        if (keep) { ++cnt[k]; ++it; } else it = current.erase(it);
    }
    if (slots.empty()) return;
    for (int s : ships)
    {
        if (current.count(s)) continue;
        size_t b = 0;
        for (size_t k = 1; k < slots.size(); ++k) if (cnt[k] < cnt[b]) b = k;
        ++cnt[b]; current[s] = slots[b];
    }
}

// WHAT: lookup that never inserts: value of key k, or d when absent. Used by net hooks so a non-mining ship id never creates a MineSt in g_mine.
template <class M> inline typename M::mapped_type fl_get_or(const M& m, int k, const typename M::mapped_type& d)
{ const auto it = m.find(k); return it == m.end() ? d : it->second; }

// ---- ONE implementation per action (Mining window == Fleet window) ---------------------------------------------------------------
// MINING WINDOW (MiningUnitUI wbp_loader.lua, sendSeq: every command to every target ship, 400 ms apart; MiningCmd.txt = one line "seq|ship|cmd"):
//   Start loop      mine_start                       per ship, no stop      | Hold/Stop loop  mine_stop             per ship, no stop
//   Emergency stop  stop_all_ships (all, if cap) / stop_all per ship        | Warp to sector  warp_belt             ONE ship, no stop, no fan-out
//   Dock (single)   stop_all, dock_to:<id> (picker) | Dock (All) stop_all, dock_auto
//   Undock          stop_all, undock                 | Refuel        stop_all, dock_refuel
//   Unload          stop_all, dock_mining            | Park          stop_all, park
//   Collect ore     stop_all, collect_ore
// FLEET/ENGINE: each action above is ONE command; fl_action_plan gives its ordered steps, run_action (mb_testcmd.hpp) executes them:
//   stop_all (act_stop) FIRST for every action the Mining UI precedes with stop_all, then the action (act_* functions). A second stop_all from
//   the Mining UI right after is idempotent. mining vs non-mining: dock_mining/refuel/auto = trip (mining) or job (non-mining, no MineSt);
//   dock_to/park need a mining ship (stop, then refuse). mine_start/mine_stop/collect_ore/warp_belt refuse non-mining ships inside the act.
enum FlStep { FS_STOP_ALL = 1, FS_MINE_START, FS_MINE_STOP, FS_DOCK_TO, FS_PARK, FS_DOCK_TRIP, FS_DOCK_JOB, FS_UNDOCK, FS_COLLECT, FS_WARP_BELT, FS_WARP_TO, FS_REFUSE, FS_CLEAN, FS_RECALL };
inline std::vector<int> fl_action_plan(const std::string& a, bool is_mine)
{
    if (a == "stop_all") return { FS_STOP_ALL };
    if (a == "mine_start") return { FS_MINE_START };
    if (a == "mine_stop") return { FS_MINE_STOP };
    if (a == "warp_belt") return { FS_WARP_BELT };
    if (a == "collect_ore") return { FS_STOP_ALL, FS_COLLECT };
    if (a == "clean_on") return { FS_STOP_ALL, FS_CLEAN };
    if (a == "undock") return { FS_STOP_ALL, FS_UNDOCK };
    if (a == "recall") return { FS_STOP_ALL, FS_RECALL };   // drop everything, undock, warp to the player's sector, best-effort dock (act_recall)
    if (a == "dock_mining" || a == "dock_refuel" || a == "dock_auto") return { FS_STOP_ALL, is_mine ? FS_DOCK_TRIP : FS_DOCK_JOB };
    // park: any ship (mining = trip to a parking dock, other = dock job, see act_park). dock_to: mining ship = trip, other ship = plain dock job at the picked dock
    if (a.rfind("dock_to:", 0) == 0) return { FS_STOP_ALL, FS_DOCK_TO };
    if (a == "park") return { FS_STOP_ALL, FS_PARK };
    if (a.rfind("warp_to:", 0) == 0) return { FS_STOP_ALL, FS_WARP_TO };
    return {};
}

// WHAT: index of the nearest dock: smallest distance >= 0 (-1 = unknown, skipped), first wins ties; -1 when none is known.
inline int fl_nearest_dock_index(const std::vector<double>& d) { int b = -1; for (size_t i = 0; i < d.size(); ++i) if (d[i] >= 0.0 && (b < 0 || d[i] < d[b])) b = static_cast<int>(i); return b; }

// WHAT: the dock for a Dock (dock_auto) with nothing to unload: nearest of all (distances aligned), first of all when no distance is known, 0 when no dock.
inline int fl_nearest_cfg_dock(const std::vector<int>& all, const std::vector<double>& dd) { if (all.empty()) return 0; const int b = fl_nearest_dock_index(dd); return all[b < 0 ? 0 : static_cast<size_t>(b)]; }

// WHAT: true when a Dock (dock_auto) finds nothing to unload: it docks at the nearest configured dock instead of refusing. Other commands keep the refusal.
inline bool fl_dock_auto_empty_retry(const std::string& cmd0, bool nothing_to_unload) { return cmd0 == "dock_auto" && nothing_to_unload; }

// WHAT: unmanaged (non-mining) dock holder with others queued: release (undock once) only when it is not a mining ship and has no running job.
inline bool fl_unmanaged_release(bool is_mine, bool job_running, bool holding) { return !is_mine && !job_running && holding; }

// WHAT: retreat dock retry gate. Adds dt to t. Docked or a dock job running: t = 0, false. Else true (t = 0) once t reaches period_s.
// WHY: a refuel that finds the dock busy ends with no job; the retreat re-sends it every dock_retry_seconds (mb_attackrun.hpp, mb_escort.hpp).
inline bool fl_retreat_retry_due(double& t, double dt, double period_s, bool job_running, bool docked)
{
    if (docked || job_running) { t = 0.0; return false; }
    t += dt;
    if (t < period_s) return false;
    t = 0.0;
    return true;
}

// WHAT: retreat dock send log gate. The first send always logs; a re-send logs only when its result text changed from the last one.
// WHY: a refused refuel ("no dock configured", "waiting dock") is re-sent every dock_retry_seconds; logging each identical retry is spam.
inline bool fl_retreat_log_due(bool again, const std::wstring& prev, const std::wstring& now) { return !again || prev != now; }

// WHAT: docked attacker hold refuel gate: dock_refuel is sent while not settled at a refuel dock, on a RETREAT rung or while hull < flee (any rung; flee 0 = no flee rule).
// WHY: an IDLE-rung attacker started below flee and docked at a non-refuel dock was held with no send, so the repair never reached a refuel dock.
inline bool fl_hold_needs_refuel(bool rung_is_retreat, bool settled, double flee, double hp) { return !settled && (rung_is_retreat || (flee > 0.0 && hp < flee)); }

// WHAT: claim the ShipControl ship in trip_begin only for mining ships that are not claimed yet.
inline bool fl_should_claim(bool is_mine, bool already_claimed) { return is_mine && !already_claimed; }

// WHAT: repair items needed for a ship: ceil((hull - health) / 10), 0 when health >= hull. Same rule as MSCore_ship_repair_need.
inline int fl_repair_need(int health, int hull) { return hull <= health ? 0 : (hull - health + 9) / 10; }

// WHAT: next step of repair-on-refuel: need <= 0 -> 2 done; since < 1 s -> 0 wait; tries < 3 -> 1 send; else 3 giveup.
inline int fl_repair_next(int need, int tries, double since) { return need <= 0 ? 2 : since < 1.0 ? 0 : tries < 3 ? 1 : 3; }

// WHAT: repair only when the flag is on, the dock is a refuel and MSCore has both exports.
inline bool fl_repair_wanted(bool flag, bool is_refuel, bool exports_ok) { return flag && is_refuel && exports_ok; }

// WHAT: what a ship does when refuelling is done (it never keeps the dock): 0 resume mining (plan assignment, not pool-idle), 1 park (no job, a parking dock exists), 2 undock only (no job, no parking dock).
enum { FL_RD_RESUME = 0, FL_RD_PARK = 1, FL_RD_UNDOCK = 2 };
inline int fl_refuel_done_next(bool hasAssign, bool poolIdle, bool parkDocks) { return hasAssign && !poolIdle ? FL_RD_RESUME : parkDocks ? FL_RD_PARK : FL_RD_UNDOCK; }

// WHAT: park_try bails out for a button trip (m.btn) or a flee, except the refuel-done park (forcePark) which ignores the button flag only.
inline bool fl_park_blocked(bool btn, bool flee, bool forcePark) { return flee || (btn && !forcePark); }

// WHAT: idle ship still docked at an ore (unload) dock, no parking dock to go to: undock and float. Button trips, errors and flee are left alone.
inline bool fl_float_off_dock(bool btn, bool err, bool flee, int docked_at, const std::vector<int>& park) { return docked_at > 0 && !btn && !err && !flee && std::find(park.begin(), park.end(), docked_at) == park.end(); }

// WHAT: an idle role ship docked at a non-parking dock must leave. Busy job, running repair/refuel, or at a parking dock = stay.
inline bool fl_must_leave_dock(bool idle, bool busy, bool repairing, int docked_at, const std::vector<int>& park)
{ return idle && !busy && !repairing && docked_at > 0 && std::find(park.begin(), park.end(), docked_at) == park.end(); }

// WHAT: a leave attempt is due (first one, or retry after retry_s). Bounded retry, no spam.
inline bool fl_leave_due(double since_last_s, double retry_s) { return since_last_s < 0.0 || since_last_s >= retry_s; }

// WHAT: one dock row (json): id, name, obj, class, display, sid, sname, kind (string values). stationId <= 0 means unknown: written as -1 with an empty name. '|', CR, LF in the station name become spaces.
// WHY kind: kind is the dock kind (1 industrial, 0 normal, anything else written as -1). The stale column is added by the writer.
inline RowObj fl_dock_row(int id, const std::string& name, const std::string& obj, const std::string& cls, const std::string& display, int station_id, std::string station_name, int kind = -1)
{
    if (station_id <= 0) { station_id = -1; station_name.clear(); }
    for (char& c : station_name) if (c == '|' || c == '\r' || c == '\n') c = ' ';
    return RowObj{ {"id", rv_str(std::to_string(id))}, {"name", rv_str(name)}, {"obj", rv_str(obj)}, {"class", rv_str(cls)}, {"display", rv_str(display)},
                   {"sid", rv_str(std::to_string(station_id))}, {"sname", rv_str(station_name)}, {"kind", rv_str(std::to_string((kind == 0 || kind == 1) ? kind : -1))} };
}

// WHAT: true when the station walk may run now: not busy (no mine_start/trip_begin this tick) and at least 60 s since the last walk (last 0 = never walked).
// WHY: the walk is a full object scan; once a minute is enough for station names, and a walk in a trip tick could stall that trip. Otherwise the cached map is reused.
inline bool fl_station_walk_due(unsigned long long now_ms, unsigned long long last_ms, bool busy)
{
    if (busy) return false;
    return last_ms == 0 || now_ms - last_ms >= 60000ULL;
}

// WHAT: true when one dock may be written to docks.txt: it has a class (object not torn down) and its reads did not fault. Unreachable-but-readable docks stay listed (unchanged behaviour).
inline bool fl_dock_row_ok(bool has_class, bool read_faulted, bool alive = true, int listed = -1) { return has_class && !read_faulted && alive && listed != 0; }   // alive=false: removed dock lingering until GC; listed=0 (MSCore dock_listed): parent station loaded and lacks it = removed. -1/1 = keep

// WHAT: true when a faulted dock scan keeps the previous docks.txt content (the dock walk itself faulted: the list is unreliable).
inline bool fl_dock_scan_keep_prev(bool walk_faulted) { return walk_faulted; }

// WHAT: true when a dock not seen in this scan is really gone: its station is loaded (in the station walk). Otherwise it is kept as stale.
// WHY: an unloaded station takes its docks out of the dock walk too, so only a dock whose station is visible and still lacks it is removed.
inline bool fl_dock_gone(bool station_loaded, bool seen) { return station_loaded && !seen; }

// WHAT: ids of the docks Fleet knows = keys of the dock memory (live + stale rows). Consumers drop dock ids not in this set.
template <class M> inline std::set<int> fl_dock_known(const M& rows) { std::set<int> o; for (const auto& kv : rows) o.insert(kv.first); return o; }

// WHAT: true when the known-dock set may filter lists: once true stays true; becomes true after a good scan that saw docks, or a second consecutive empty scan (first empty scan = world still loading, keep everything).
inline bool fl_dock_known_valid(bool prev_valid, bool seen_any, int consecutive_empties) { return prev_valid || seen_any || consecutive_empties >= 2; }

// WHAT: player flag of a station from MSCore's pad field: bit1 = flag valid, bit0 = station class is the player station. Flag not valid -> -1 (unknown).
inline int fl_station_player(int flags) { return (flags & 2) ? (flags & 1) : -1; }

// WHAT: one stations.json row: id, name, live_dock_count, stale (0/1), player (-1/0/1), as text (the Lua reader takes them as the legacy columns). '|', CR, LF in the name become spaces.
inline RowObj fl_station_row(int id, std::string name, int docks, bool stale, int player)
{
    for (char& c : name) if (c == '|' || c == '\r' || c == '\n') c = ' ';
    return RowObj{ {"id", rv_str(std::to_string(id))}, {"name", rv_str(name)}, {"docks", rv_str(std::to_string(docks))}, {"stale", rv_str(stale ? "1" : "0")}, {"player", rv_str(std::to_string(player))} };
}

// WHAT: true exactly once per session for a dock-walk fault: logs when a fault happened and was not logged yet; sets logged.
inline bool fl_dock_fault_log_once(bool& logged, bool fault)
{
    if (!fault || logged) return false;
    logged = true;
    return true;
}

// ---- Escort (E1): keep-distance groups from FleetEscort.txt ----
constexpr double ESC_STOP_M = 20.0;    // escort stops this far short of the keep distance point
constexpr double ESC_MAX_M = 3000.0;   // target farther than this: no escort move (ESC_FAR)
constexpr double ESC_FILE_S = 1.0;     // FleetEscort.txt re-read period
constexpr double ESC_CAPT_S = 1.0;     // captain (piloted ship) re-read period

struct EscGroup
{
    std::string target;
    int dist = 300;
    std::string form;
    std::vector<int> ids;
    std::string stance = "stay";  // 5th FleetEscort field: stay | break (anything else = stay)
    double recall = 0.0;          // 6th FleetEscort field (optional): hard recall multiplier of the defend zone, 1.2-5.0; 0 / missing / bad = use the INI esc_recall_mult_x10
    int flee = 30;                // 7th FleetEscort field (optional): flee below this hull %, 0 = never flee, 0-100; missing / bad = 30
    int lite = 2;                 // 8th FleetEscort field (optional): lite flee km (unarmed escorted ship flies this far away when attacked), 0 = off, 0-10; missing / bad = 2
};

// WHAT: true when a hull/shield/target flee may start. pct < 0 (ship not in a group) = true; 0 = never; else hull below pct (hp < 0 = unreadable -> true).
inline bool fl_esc_flee_ok(int pct, int hp) { return pct < 0 ? true : (pct == 0 ? false : (hp < 0 || hp < pct)); }

// WHAT: lite flee gate parts. unarmed = caps readable and no weapon bit (caps < 0 unknown = not unarmed, fails closed).
inline bool fl_lite_unarmed(int caps) { return caps >= 0 && (caps & 4) == 0; }
// WHAT: lite flee starts when km > 0, ship unarmed, a trigger hit, and the cooldown is over.
inline bool fl_lite_due(int km, bool unarmed, bool hit, bool cooled) { return km > 0 && unarmed && hit && cooled; }
// WHAT: unit vector from enemy to ship (fly away from the enemy). enemy unknown (have false) or zero length = rnd (a random unit vector given by the caller); rnd zero = +X.
inline void fl_lite_dir(const double ship[3], const double enemy[3], bool have, const double rnd[3], double out[3])
{
    double v[3] = {ship[0] - enemy[0], ship[1] - enemy[1], ship[2] - enemy[2]};
    double len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!have || len < 1e-6) { v[0] = rnd[0]; v[1] = rnd[1]; v[2] = rnd[2]; len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
    if (len < 1e-6) { out[0] = 1.0; out[1] = 0.0; out[2] = 0.0; return; }
    out[0] = v[0] / len; out[1] = v[1] / len; out[2] = v[2] / len;
}
// WHAT: trim spaces, tabs and CR at both ends.
inline std::string fl_esc_trim(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return "";
    const size_t b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}

// WHAT: true when s is 1-9 ASCII digits.
inline bool fl_esc_is_int(const std::string& s)
{
    if (s.empty() || s.size() > 9) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    return true;
}

// WHAT: parse FleetEscort.txt. Line `target|dist|form|id,id[|stance[|recall[|flee[|lite]]]]]` (recall = optional multiplier of the defend zone for the hard recall, see EscGroup): empty form = "diamond"; bad dist/target = line ignored;
//       ids must be positive ints, an id already in an earlier group is dropped. A bare-number line is a legacy id merged into groups[0].
// WHY: the group file is re-read every ESC_FILE_S; one bad line must not kill the others.
inline std::vector<EscGroup> fl_esc_parse(const std::string& text)
{
    std::vector<EscGroup> groups;
    std::set<int> seen;
    std::stringstream ss(text);
    std::string raw;
    while (std::getline(ss, raw, '\n'))
    {
        const std::string line = fl_esc_trim(raw);
        if (line.empty()) continue;
        if (line.find('|') == std::string::npos)
        {
            if (!fl_esc_is_int(line)) continue;
            const int id = std::stoi(line);
            if (id <= 0 || seen.count(id)) continue;
            if (groups.empty())
            {
                EscGroup c;
                c.target = "captain";
                c.dist = 300;
                c.form = "diamond";
                groups.push_back(c);
            }
            groups[0].ids.push_back(id);
            seen.insert(id);
            continue;
        }
        std::vector<std::string> f;
        std::stringstream ls(line);
        std::string part;
        while (std::getline(ls, part, '|')) f.push_back(fl_esc_trim(part));
        if (f.size() < 2 || f[0].empty() || !fl_esc_is_int(f[1])) continue;
        EscGroup g;
        g.target = f[0];
        g.dist = std::stoi(f[1]);
        g.form = (f.size() > 2 && !f[2].empty()) ? f[2] : "diamond";
        if (f.size() > 3)
        {
            std::stringstream is(f[3]);
            std::string tok;
            while (std::getline(is, tok, ','))
            {
                tok = fl_esc_trim(tok);
                if (!fl_esc_is_int(tok)) continue;
                const int id = std::stoi(tok);
                if (id <= 0 || seen.count(id)) continue;
                seen.insert(id);
                g.ids.push_back(id);
            }
        }
        if (f.size() > 4 && (f[4] == "stay" || f[4] == "break")) g.stance = f[4];
        if (f.size() > 5 && !f[5].empty())
        {   // recall multiplier: a plain decimal number; out of range is clamped to 1.2-5.0, anything else = 0 (INI)
            char* e = nullptr;
            const double v = std::strtod(f[5].c_str(), &e);
            if (e && *e == '\0' && std::isfinite(v) && v > 0.0) g.recall = v < 1.2 ? 1.2 : (v > 5.0 ? 5.0 : v);
        }
        if (f.size() > 6 && fl_esc_is_int(f[6])) { const int v = std::stoi(f[6]); g.flee = v > 100 ? 100 : v; }
        if (f.size() > 7 && fl_esc_is_int(f[7])) { const int v = std::stoi(f[7]); g.lite = v > 10 ? 10 : v; }
        groups.push_back(g);
    }
    return groups;
}

// WHAT: length of a 3-vector.
inline double fl_esc_len3(const double v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }

// WHAT: offset from the target for escort slot idx of n. Formations are planar in the target's fw/R plane (a = forward, b = right) and turn with it.
//       form: diamond|circle|arrow|line|column|box. fw or R unreadable (len <= 0.5), or form free/unknown -> Free: unit radial * dist_m
//       (radial zero -> -fw; both zero -> (1,0,0)).
inline void fl_esc_slot(const std::string& form, int idx, int n, const double fw[3], const double R[3], const double radial[3], double dist_m, double off[3])
{
    const double lf = fl_esc_len3(fw), lr = fl_esc_len3(R);
    bool have = lf > 0.5 && lr > 0.5;
    if (idx < 0) idx = 0;
    if (n < 1) n = 1;
    const double d = dist_m;
    const int q = idx % 4, ring = idx / 4 + 1;
    const double side = (idx % 2 == 0) ? 1.0 : -1.0;
    const double row = static_cast<double>(idx / 2 + 1);
    const double k = 0.7071067811865476;
    double a = 0.0, b = 0.0;
    if (!have) {}
    else if (form == "diamond") { const double ax[4] = {0, 0, 1, -1}, bx[4] = {1, -1, 0, 0}; a = ax[q] * d * ring; b = bx[q] * d * ring; }
    else if (form == "circle") { const double th = 2.0 * 3.14159265358979323846 * idx / n; b = d * std::cos(th); a = d * std::sin(th); }
    else if (form == "arrow") { a = -row * d * 0.8660254037844386; b = side * row * d * 0.5; }
    else if (form == "line") { b = side * row * d; }
    else if (form == "column") { a = -static_cast<double>(idx + 1) * d; }
    else if (form == "box") { const double sa[4] = {-1, -1, 1, 1}, sb[4] = {1, -1, 1, -1}; a = sa[q] * ring * d * k; b = sb[q] * ring * d * k; }
    else have = false;
    if (have) { for (int i = 0; i < 3; ++i) off[i] = fw[i] / lf * a + R[i] / lr * b; return; }
    double u[3] = {radial[0], radial[1], radial[2]};
    if (fl_esc_len3(u) < 1e-9) for (int i = 0; i < 3; ++i) u[i] = -fw[i];
    if (fl_esc_len3(u) < 1e-9) { u[0] = 1.0; u[1] = 0.0; u[2] = 0.0; }
    const double len = fl_esc_len3(u);
    for (int i = 0; i < 3; ++i) off[i] = u[i] / len * dist_m;
}

enum EscAct { ESC_HOLD, ESC_START, ESC_RETARGET, ESC_WAIT, ESC_FAR };

// WHAT: what an escort does this tick. d_m = distance to target. No move job: start when outside dist +- band, else hold.
//       Move job running: wait for gap_s since the last restart; then retarget if the target moved more than 2*band, else wait.
inline EscAct fl_esc_decide(double d_m, double dist_m, double band_m, double shift_m, bool job, double since_s, double gap_s, double max_m)
{
    if (d_m > max_m) return ESC_FAR;
    if (!job) return std::fabs(d_m - dist_m) > band_m ? ESC_START : ESC_HOLD;
    if (since_s < gap_s) return ESC_WAIT;
    return shift_m > 2.0 * band_m ? ESC_RETARGET : ESC_WAIT;
}

// WHAT: did the captain move or turn since the last sample? MOVE wins over ROTATE. NONE when either pose is not ok.
enum EscChange { ECH_NONE, ECH_MOVE, ECH_ROTATE };
struct EscPose { double p[3]; double fw[3]; bool ok; };
inline EscChange esc_captain_changed(const EscPose& prev, const EscPose& cur, double eps_m = 2.0, double eps_deg = 1.5)
{
    if (!prev.ok || !cur.ok) return ECH_NONE;
    double d[3] = {cur.p[0] - prev.p[0], cur.p[1] - prev.p[1], cur.p[2] - prev.p[2]};
    if (fl_esc_len3(d) > eps_m) return ECH_MOVE;
    const double la = fl_esc_len3(prev.fw), lb = fl_esc_len3(cur.fw);
    if (la < 1e-9 || lb < 1e-9) return ECH_NONE;
    double dot = (prev.fw[0] * cur.fw[0] + prev.fw[1] * cur.fw[1] + prev.fw[2] * cur.fw[2]) / (la * lb);
    dot = std::max(-1.0, std::min(1.0, dot));
    return std::acos(dot) * 180.0 / 3.14159265358979323846 > eps_deg ? ECH_ROTATE : ECH_NONE;
}

// WHAT: smoothed captain velocity (same units per second as the inputs). dt outside 0.1-3 s (first sample, pause, teleport) -> zero.
inline void esc_captain_vel(const double prev_abs[3], const double cur_abs[3], double dt, const double smoothed_prev[3], double alpha, double out[3])
{
    for (int i = 0; i < 3; ++i)
        out[i] = (dt < 0.1 || dt > 3.0) ? 0.0 : alpha * ((cur_abs[i] - prev_abs[i]) / dt) + (1.0 - alpha) * smoothed_prev[i];
}

// WHAT: captain speed along the line escort -> goal in cm/s (signed, clamped +-40000). vel m/s, escort/goal absolute m, same axes. Escort on the goal (< 1 mm) -> 0.
inline int ff_cms_from(const double vel[3], const double esc_abs[3], const double goal_abs[3])
{
    double u[3] = {goal_abs[0] - esc_abs[0], goal_abs[1] - esc_abs[1], goal_abs[2] - esc_abs[2]};
    const double n = fl_esc_len3(u);
    if (n < 1e-3) return 0;
    const double c = (vel[0] * u[0] + vel[1] * u[1] + vel[2] * u[2]) / n * 100.0;
    return static_cast<int>(c > 40000.0 ? 40000.0 : c < -40000.0 ? -40000.0 : c);
}

// WHAT: slot offset pushed ahead along the captain velocity: off + vel*lookahead_s, the push clamped to max_lead_m.
inline void esc_lead_pt(const double off[3], const double vel[3], double lookahead_s, double max_lead_m, double out[3])
{
    double l[3] = {vel[0] * lookahead_s, vel[1] * lookahead_s, vel[2] * lookahead_s};
    const double n = fl_esc_len3(l);
    const double k = (n > max_lead_m && n > 1e-9) ? max_lead_m / n : 1.0;
    for (int i = 0; i < 3; ++i) out[i] = off[i] + l[i] * k;
}

// WHAT: reactive escort decision. trig = captain moved/turned this tick. No job: start when the slot is further than max(band/2, 15) m, or (trig) further than 5 m.
//       Job running: wait out gap_s, then retarget when the slot shifted more than max(band/4, 10) m, or (trig) more than 5 m.
inline EscAct fl_esc_react(double d_slot_m, double band_m, double shift_m, bool job, double since_s, double gap_s, EscChange trig)
{
    if (!job)
    {
        if (d_slot_m > std::max(band_m / 2.0, 15.0)) return ESC_START;
        return (trig != ECH_NONE && d_slot_m > 5.0) ? ESC_START : ESC_HOLD;
    }
    if (since_s < gap_s) return ESC_WAIT;
    return (shift_m > std::max(band_m / 4.0, 10.0) || (trig != ECH_NONE && shift_m > 5.0)) ? ESC_RETARGET : ESC_WAIT;
}

// WHAT: ship ready for its job? RDY_READY go; REFUEL_START / UNDOCK_START send the dock job now; REFUELLING / UNDOCKING a job of ours runs or waits at the dock; WAIT blocked (retry timer, other job, piloted).
// kind: 0 none, 1 refuel sent, 2 undock sent. busy = a dock job runs or the mining loop drives the ship.
enum ReadyAct { RDY_READY = 0, RDY_REFUEL_START, RDY_REFUELLING, RDY_UNDOCK_START, RDY_UNDOCKING, RDY_WAIT };
constexpr double RDY_RETRY_S = 10.0;   // wait before a refused/ended refuel or undock is sent again
constexpr double RDY_STALL_S = 60.0;          // docked refuel with no fuel change for this long (or wait_seconds + 30) = stalled
constexpr double ESC_WARP_STAGGER_S = 1.0;    // min seconds between two follow-warp starts of the escort group
// WHAT: seconds the fuel total did not change (0 when it changed).
inline double fl_stall_next(double stall, bool changed, double dt) { return changed ? 0.0 : stall + dt; }
// WHAT: undock leg stalled: ship still (moved < 1 m, speed < 0.5 m/s) for 10 s and fewer than 2 retries done.
inline bool fl_undock_stall(double elapsed_s, double moved_m, double speed, int retries) { return elapsed_s >= 10.0 && moved_m < 1.0 && speed < 0.5 && retries < 2; }
// WHAT: refuel stalled: no fuel change for max(RDY_STALL_S, wait_s + 30) seconds.
inline bool fl_refuel_stalled(double stall, int wait_s, int stall_s = 60) { const double lim = wait_s + 30.0; const double base = stall_s > 0 ? stall_s : RDY_STALL_S; return stall >= (lim > base ? lim : base); }
// WHAT: refuel of a docked ship is done: nothing enabled is short of its amount (any_short false), or it stalled (fl_refuel_stalled).
// WHY: same completion rule as the mining hold (st_hold: have < amount); the stall keeps a dry dock from holding the ship forever.
inline bool fl_refuel_done(bool any_short, double stall_s, int wait_s, int stall_max_s) { return !any_short || fl_refuel_stalled(stall_s, wait_s, stall_max_s); }
// WHAT: stagger timer after dt seconds (never below 0).
inline double fl_stagger_next(double left, double dt) { return left > dt ? left - dt : 0.0; }
inline int fl_ready_next(bool docked, bool busy, bool fuel_low, int kind, bool retry_due)
{
    if (busy) return kind == 1 ? RDY_REFUELLING : (kind == 2 ? RDY_UNDOCKING : (docked ? RDY_WAIT : RDY_READY));
    if (!docked) return (kind == 1 && fuel_low) ? (retry_due ? RDY_REFUEL_START : RDY_WAIT) : RDY_READY;
    if (fuel_low) return kind == 1 ? RDY_REFUELLING : (retry_due ? RDY_REFUEL_START : RDY_WAIT);
    return retry_due ? RDY_UNDOCK_START : RDY_WAIT;   // docked, fuel ok: leave the dock
}

// E3: escort follows a target that is in another system or sector (pure, no UE)
// WHAT: the bubble-detour early return of an escort ship has held too long (> 15 s): cancel the move and restart the follow.
inline bool fl_detour_timeout(double elapsed_s) { return elapsed_s > 15.0; }
// WHAT: a bubble detour that does not move: older than 2 s and slower than 3 m/s. WHY: a held throttle (fight reset) leaves the waypoint job stalled for the whole 15 s.
inline bool fl_detour_stalled(double elapsed_s, double speed_mps) { return elapsed_s > 2.0 && speed_mps < 3.0; }
// WHAT: the escort step may hold a ship in a bubble detour: never while it fights, never when stalled or timed out.
inline bool fl_detour_hold(bool fighting, double elapsed_s, double speed_mps) { return !fighting && !fl_detour_timeout(elapsed_s) && !fl_detour_stalled(elapsed_s, speed_mps); }
// WHAT: escort follow uses the miners' simple warp rule: other system, other sector, or a flight longer than warp_trip_km (0 = never by distance).
inline bool fl_far_real(bool other_sys, bool other_sec, double d_m, int trip_km) { return other_sys || other_sec || (trip_km > 0 && d_m > trip_km * 1000.0); }
enum FolAct { FOL_NONE, FOL_OFF, FOL_WAIT_COOL, FOL_WAIT_BUSY, FOL_NO_FUEL, FOL_WARP };
inline FolAct fl_follow_decide(bool far_real, bool follow_on, double cool_s, bool warp_busy, bool fuel_ok)
{
    if (!far_real) return FOL_NONE;
    if (!follow_on) return FOL_OFF;
    if (cool_s > 0.0) return FOL_WAIT_COOL;
    if (warp_busy) return FOL_WAIT_BUSY;
    if (!fuel_ok) return FOL_NO_FUEL;
    return FOL_WARP;
}

// ---- E3 Fleet actions (pure) ----------------------------------------------------------------------------------------------------
// WHAT: what an action pauses and must restore: 2 escort (its pause), 1 mining loop, 0 none.
inline int fl_resume_kind(bool escort, bool mine_run) { return escort ? 2 : (mine_run ? 1 : 0); }

// WHAT: what the load-time auto start does for one ship: 0 nothing, 1 mine_cmd(start), 2 clean_on, 3 role runs on load (log only).
inline int fl_autostart_kind(bool role_assigned, bool clean_listed, bool clean_only, bool piloted)
{
    if (piloted) return 0;
    if (role_assigned) return 3;
    if (clean_listed) return 2;
    if (clean_only) return 0;
    return 1;
}

// WHAT: role name of a ship for the auto start log: haul wins, then escort, attack, defend; "" when no role.
inline std::string fl_autostart_role_name(bool esc, bool atk, bool def, bool haul) { return haul ? "haul" : esc ? "escort" : atk ? "attack" : def ? "defend" : ""; }

// WHAT: auto start result is "not yet": retry on the next tick (the ship or its self-test is not ready).
inline bool fl_autostart_retry(const std::string& r)
{
    return r.find("COMPAT self-test pending") != std::string::npos || r.find("registering ship") != std::string::npos || r.find("ship not found") != std::string::npos
        || r.find("no dock configured") != std::string::npos || r.find("need a second configured dock") != std::string::npos || r.find("no ore lists this dock") != std::string::npos
        || r.find("ShipControl not installed") != std::string::npos || r.find("ship claim exception") != std::string::npos;
}
// WHAT: docks are read: a walk after world-ready saw a real dock, or 45 s passed since world-ready.
inline bool fl_docks_ready(int walks_since_ready, int seen_docks, double secs_ready)
{
    return (walks_since_ready >= 1 && seen_docks > 0) || secs_ready >= 45.0;
}
// WHAT: class of a transient mining halt text (0 = not transient = no auto-retry). Exact texts the code produces (mb_mining.hpp, mb_dockjob.hpp). No bare "timeout" / "too slow".
//   1 not ready, 2 no parking dock / no rock, 3 internal fault, 4 dock job (timeout, order, stuck, undock first), 5 waited for a dock, 6 warp, 7 approach / rock lost.
inline int fl_halt_class(const std::string& t)
{
    struct K { const char* s; int c; };
    static const K k[] = {
        {"no dock configured", 1}, {"need a second configured dock", 1}, {"no ore lists this dock", 1}, {"ship not found", 1}, {"registering ship", 1},
        {"no free parking dock", 2}, {"no rock in range", 2},
        {"internal fault ", 3},
        {"dock timeout (", 4}, {"undock timeout (", 4}, {"order build timeout", 4}, {"dock trip too slow (", 4}, {"order not created", 4}, {"OrderIDs unreadable", 4}, {"seems stuck (docked?)", 4}, {"undock first", 4},
        {"waited 15 min for a dock", 5},
        {"warp failed: ", 6},
        {"approach failed ", 7}, {"rock lost ", 7} };
    for (const K& e : k) if (t.find(e.s) != std::string::npos) return e.c;
    if (t.find("warp to sector ") != std::string::npos && t.find(" timed out") != std::string::npos) return 6;
    return 0;
}
inline bool fl_halt_transient(const std::string& t) { return fl_halt_class(t) != 0; }
// WHAT: a new halt incident: a transient class that differs from the last one seen (resets the retry timer and budget).
inline bool fl_hr_new_incident(int prev_cls, int cls) { return cls > 0 && cls != prev_cls; }
// WHAT: seconds to wait before auto-retry number n (0-based) of a transient halt; -1 = stop (5 tries).
inline double fl_halt_retry_delay(int n)
{
    static const double d[] = {15.0, 30.0, 60.0, 120.0, 120.0};
    return (n >= 0 && n < 5) ? d[n] : -1.0;
}
// WHAT: autostart done-set is cleared only for a new load: the first ready, or a ready after the world was really lost (world_ok false). A warp/sector wait (world_wait only) keeps it.
inline bool fl_as_new_load(bool first, bool lost_during_outage) { return first || lost_during_outage; }
// WHAT: a haul step that failed: tries before it is skipped. Busy/not-ready dock gets 12, anything else 3.
inline int fl_haul_fail_limit(const std::string& why)
{
    return (why.find("waiting dock") != std::string::npos || fl_halt_transient(why)) ? 12 : 3;
}
// WHAT: FleetTags.txt read failed (file mid-rewrite): keep old tags for the first miss, drop after 2 in a row.
inline bool fl_keep_after_miss(int misses) { return misses < 2; }
inline double fl_as_lost_step(double acc, bool world_ok, double dt) { return world_ok ? 0.0 : acc + dt; }   // seconds world_ok has been false in a row
inline bool fl_as_lost(double acc) { return acc >= 5.0; }   // a 1-tick registry failure is not a lost world
inline double fl_role_fault_delay(int n) { return n == 1 ? 15.0 : n == 2 ? 60.0 : -1.0; }   // n = 1-based fault count, -1 = pause
inline bool fl_keep_stations(bool fresh_empty, bool have_prev, int empties) { return fresh_empty && have_prev && empties < 2; }   // empties = consecutive empty walks incl. this one
// WHAT: dock walk every 2 s (not 20 s): only auto start on, world ready, docks not read yet, and within 45 s of the load.
inline bool fl_dock_fast(int auto_start_on_load, bool world_rdy, bool docks_ok, double secs_ready) { return auto_start_on_load != 0 && world_rdy && !docks_ok && secs_ready < 45.0; }

// WHAT: true when the pause of an action is undone after it ends: something was paused (kind > 0). park stays parked and mine_start is the loop itself, so neither resumes.
inline bool fl_act_resume_wanted(const std::string& act, int kind) { return kind > 0 && act != "park" && act != "mine_start" && act != "recall"; }

// WHAT: mining heat-retry budget resets after 120 s of continuous mining.
inline bool fl_hr_budget_reset(double secs_in_mine) { return secs_in_mine >= 120.0; }
inline bool fl_hr_total_ok(int tot) { return tot < 15; }   // WHAT: total auto-retries since the ship last mined 120 s in a row; 3 incidents' worth, stops class-alternating retry loops
// WHAT: a mining fault keeps the run flag (auto-retry) while fewer than 3 faults.
inline bool fl_fault_keeps_run(int n) { return n < 3; }

// WHAT: action finished: at least 1.5 s since it started and the ship is not busy (dock job, net wait, real warp, warp wait).
inline bool fl_act_done(bool busy, double t) { return t >= 1.5 && !busy; }

// WHAT: the action really started: "waiting" or "ok...". "waiting dock" = the refuel dock is busy, the ship only queues (not started).
inline bool fl_act_started(const std::string& res) { return res == "waiting" || res.rfind("ok", 0) == 0; }

// WHAT: log label of an action. mine_start on a role ship (2 escort, 3 attack, 4 defend) is a resume of that role, not a mining start.
inline std::string fl_act_label(const std::string& act, int role_kind)
{
    if (act != "mine_start" || role_kind < 2) return act;
    return role_kind == 2 ? "resume escort" : role_kind == 3 ? "resume attack" : "resume defend";
}

// WHAT: ship busy for action act. mine_start leaves the mining loop on on purpose, so the loop (holder) never counts for it; every other action ends with the loop off.
inline bool fl_act_busy(const std::string& act, bool job, bool holder, bool warp_real, bool wr_wait, bool warp_wait)
{
    return job || (act != "mine_start" && holder) || warp_real || wr_wait || warp_wait;
}

// WHAT: refuel hold verdict for a docked ship: RH_FULL done, RH_STALL fuel not rising, RH_LIMIT dock time limit hit (0 = none), RH_HOLD keep waiting.
enum RefuelHold { RH_HOLD = 0, RH_FULL, RH_STALL, RH_LIMIT };
inline int fl_refuel_hold(bool any_short, double stall_s, double hold_s, int wait_s, int stall_max_s, int hold_limit_s)
{
    if (!any_short) return RH_FULL;
    if (fl_refuel_stalled(stall_s, wait_s, stall_max_s)) return RH_STALL;
    if (hold_limit_s > 0 && hold_s >= hold_limit_s) return RH_LIMIT;
    return RH_HOLD;
}

// WHAT: log text normalised for mlog_once: any "holding d=..." note becomes "holding" (distance changes would flood the log).
inline std::string fl_log_norm(const std::string& note) { return note.rfind("holding d=", 0) == 0 ? "holding" : note; }

// WHAT: retry decision for a command refused with "registering ship": retry for up to max_s seconds after the first try.
inline bool fl_cmd_pending(const std::string& raw, double age_s, double max_s = 30.0) { return raw.find("registering ship") != std::string::npos && age_s < max_s; }

// WHAT: user text for a refused action from its raw result. "" = no message (ok, waiting, empty). Known engine texts map to fixed sentences;
//       anything else: "error: " stripped, first letter capital, trailing period.
inline std::string fl_reason_text(const std::string& raw, const std::string& act)
{
    if (raw.rfind("ok", 0) == 0 || raw == "waiting") return "";
    if (raw == "waiting dock") return act == "dock_refuel" ? "Refuel dock busy, ship queued" : "Dock busy, ship queued";
    const std::string s = raw.rfind("error: ", 0) == 0 ? raw.substr(7) : raw;
    auto has = [&s](const char* k) { return s.find(k) != std::string::npos; };
    if (has("you are piloting this ship")) return "You are piloting this ship. Leave the pilot seat first.";
    if (has("no free parking dock")) return "No free parking dock. Free one or add parking docks in General > Docks.";
    if (has("no parking dock")) return "No parking dock configured. Add one in General > Docks.";
    if (has("need a second configured dock to leave")) return "Undock needs a second configured dock. Add one in General > Docks.";
    if (has("no dock configured") || has("no ore lists this dock")) return "No dock configured for this cargo. Add a Misc dock in General > Docks.";
    if (has("no fuel enabled")) return "No fuel type is enabled. Turn one on in General > Fuel.";
    if (has("dock job already running for this ship")) return "The ship is busy with another dock job.";
    if (has("ship not found")) return "Ship not found.";
    if (has("registering ship")) return "Registering ship...";
    if (has("ship is not a mining ship")) return "This ship cannot mine.";
    if (has("no sector (pin a sector on the map first)")) return "No sector selected. Pin one on the map or pick one in the list.";
    if (s.rfind("sector ", 0) == 0 && s.size() >= 9 && s.compare(s.size() - 9, 9, "not found") == 0) return "That sector was not found.";
    if (s.rfind("COMPAT warp disabled", 0) == 0) return "Warp is disabled in this game version.";
    if (has("sector data unreadable")) return "Sector data is unreadable. Try again in a few seconds.";
    if (s.empty()) return "";
    std::string t = s;
    if (t[0] >= 'a' && t[0] <= 'z') t[0] = static_cast<char>(t[0] - 32);
    return t + ".";
}

// WHAT: esc_fire probe line body: weapons (class, bFiring) grouped by class in first-seen order, "Cls x5=0" (all off), "=1" (all on), "x5=2/5" (mixed), single "Cls=0". Also the change signature.
inline std::string fl_fire_compact(const std::vector<std::pair<std::string, bool>>& w)
{
    std::vector<std::string> order;
    std::map<std::string, std::pair<int, int>> g;   // class -> (count, firing)
    for (const auto& p : w)
    {
        if (!g.count(p.first)) order.push_back(p.first);
        auto& c = g[p.first];
        ++c.first;
        if (p.second) ++c.second;
    }
    std::string out;
    for (const auto& k : order)
    {
        const auto& c = g[k];
        if (!out.empty()) out += " ";
        out += k;
        if (c.first > 1) out += " x" + std::to_string(c.first);
        out += "=";
        out += c.second == 0 ? "0" : c.second == c.first ? "1" : std::to_string(c.second) + "/" + std::to_string(c.first);
    }
    return out;
}

// WHAT: log esc_fire when the signature changed or the last log is >= beat_ms old (last_ms 0 = never logged).
inline bool fl_fire_due(const std::string& last_sig, const std::string& sig, unsigned long long last_ms, unsigned long long now_ms, unsigned long long beat_ms = 60000)
{
    return last_ms == 0 || sig != last_sig || now_ms - last_ms >= beat_ms;
}

// WHAT: candidate docks nearest first (stable). dist < 0 = unknown: kept after the known ones in list order.
template <class Dist>
inline std::vector<int> fl_nearest_first(std::vector<int> ds, Dist dist)
{
    std::vector<std::pair<double, int>> k;
    for (int d : ds) { const double x = dist(d); k.push_back({x >= 0 ? x : 1e18, d}); }
    std::stable_sort(k.begin(), k.end(), [](const std::pair<double, int>& a, const std::pair<double, int>& b) { return a.first < b.first; });
    for (size_t i = 0; i < k.size(); ++i) ds[i] = k[i].second;
    return ds;
}

// WHAT: unload dock order: docks of the assigned ore first (nearest first), then the rest nearest first.
template <class Dist>
inline std::vector<int> fl_assigned_first(const std::vector<int>& cands, const std::vector<int>& assigned_docks, Dist dist)
{
    std::vector<int> a, o;
    for (int d : cands) (std::find(assigned_docks.begin(), assigned_docks.end(), d) != assigned_docks.end() ? a : o).push_back(d);
    a = fl_nearest_first(a, dist); o = fl_nearest_first(o, dist);
    a.insert(a.end(), o.begin(), o.end());
    return a;
}
// WHAT: unload pass step. One ore at a time: first pass visits every carried ore that has a dock, nearest dock first (dist < 0 / null = list order),
//       skipping busy docks (the ore goes to the skipped queue); then the queue is revisited in order. Ores with no dock list stay aboard (not pending).
//       first >= 0 = the assigned ore: visited before every other ore (even when another dock is nearer); if busy it is skipped and comes back last.
//       NEXT = go to (ore, dock). WAIT = only busy docks left (caller retries after its retry delay). FINISHED = nothing pending.
//       skipped is in/out (ore indices, FIFO). done = ores already unloaded this pass. State lives with the caller; the helper is pure.
struct FlUnloadStep { enum K { NEXT, WAIT, FINISHED } k = FINISHED; int ore = -1; int dock = 0; };
template <class Busy, class Dist>
inline FlUnloadStep fl_unload_next(const std::map<int, long long>& carried, const std::map<int, std::vector<int>>& docks, Busy busy,
                                   const std::set<int>& done, std::vector<int>& skipped, Dist dist, int first = -1)
{
    FlUnloadStep r;
    std::vector<int> pend;
    for (const auto& c : carried)
    {
        const auto d = docks.find(c.first);
        if (c.second > 0 && d != docks.end() && !d->second.empty() && !done.count(c.first)) pend.push_back(c.first);
    }
    if (pend.empty()) { skipped.clear(); return r; }
    skipped.erase(std::remove_if(skipped.begin(), skipped.end(), [&](int o) { return std::find(pend.begin(), pend.end(), o) == pend.end(); }), skipped.end());
    // free dock of ore o, nearest first; 0 = none free
    auto free_dock = [&](int o) {
        std::vector<int> ds = docks.at(o);
        std::stable_sort(ds.begin(), ds.end(), [&](int a, int b) { const double x = dist(a), y = dist(b); return x >= 0 && y >= 0 && x < y; });
        for (int d : ds) if (!busy(d)) return d;
        return 0;
    };
    std::vector<int> fresh;
    for (int o : pend) if (std::find(skipped.begin(), skipped.end(), o) == skipped.end()) fresh.push_back(o);
    auto near_of = [&](int o) { double m = -1; for (int d : docks.at(o)) { const double x = dist(d); if (x >= 0 && (m < 0 || x < m)) m = x; } return m; };
    std::stable_sort(fresh.begin(), fresh.end(), [&](int a, int b) { const double x = near_of(a), y = near_of(b); return x >= 0 && y >= 0 && x < y; });
    std::stable_partition(fresh.begin(), fresh.end(), [&](int o) { return o == first; });
    for (int o : fresh)
    {
        const int d = free_dock(o);
        if (d) { r.k = FlUnloadStep::NEXT; r.ore = o; r.dock = d; return r; }
        skipped.push_back(o);
    }
    for (int o : skipped)
    {
        const int d = free_dock(o);
        if (d) { r.k = FlUnloadStep::NEXT; r.ore = o; r.dock = d; skipped.erase(std::find(skipped.begin(), skipped.end(), o)); return r; }
    }
    r.k = FlUnloadStep::WAIT;
    return r;
}

// WHAT: escort slot zone with hysteresis: inside the zone stay until d > out_m, outside enter only at d <= in_m.
inline bool esc_zone_step(double d_slot_m, bool in_zone, double in_m = 30.0, double out_m = 35.0) { return in_zone ? d_slot_m <= out_m : d_slot_m <= in_m; }

// WHAT: face-the-target hysteresis: start turning above start_deg, stop below stop_deg.
inline bool esc_face_need(double ang_deg, bool facing, double start_deg = 6.0, double stop_deg = 2.0) { return facing ? ang_deg > stop_deg : ang_deg > start_deg; }

struct EscVelSample { double t; double p[3]; };
// WHAT: smoothed velocity from a position history. Windowed difference (>= window_s old), low-pass alpha, spike/jump rejection.
// out may alias v_prev. A repeated t holds v_prev. A jump > jump_m clears the history (keeps the new sample) and gives 0.
inline void esc_vel_update(std::vector<EscVelSample>& h, double t_s, const double p[3], double v_prev[3], double out[3], double window_s = 0.3, double alpha = 0.4, double max_mps = 500.0, double jump_m = 1000.0)
{
    const double vp[3] = { v_prev[0], v_prev[1], v_prev[2] };
    auto hold = [&]() { for (int i = 0; i < 3; ++i) out[i] = vp[i]; };
    if (!h.empty() && t_s == h.back().t) { hold(); return; }
    bool jump = false;
    if (!h.empty()) {
        double s = 0; for (int i = 0; i < 3; ++i) { double d = p[i] - h.back().p[i]; s += d * d; }
        jump = std::sqrt(s) > jump_m;
    }
    if (jump) h.clear();
    EscVelSample ns; ns.t = t_s; for (int i = 0; i < 3; ++i) ns.p[i] = p[i];
    h.push_back(ns);
    h.erase(std::remove_if(h.begin(), h.end(), [&](const EscVelSample& s) { return t_s - s.t > window_s + 1.0; }), h.end());
    if (jump) { for (int i = 0; i < 3; ++i) out[i] = 0; return; }
    const EscVelSample* old = nullptr;
    for (size_t i = h.size(); i-- > 0;) if (t_s - h[i].t >= window_s - 1e-9) { old = &h[i]; break; }
    if (!old) { hold(); return; }
    double raw[3], s = 0;
    for (int i = 0; i < 3; ++i) { raw[i] = (p[i] - old->p[i]) / (t_s - old->t); s += raw[i] * raw[i]; }
    if (std::sqrt(s) > max_mps) { hold(); return; }
    for (int i = 0; i < 3; ++i) out[i] = alpha * raw[i] + (1 - alpha) * vp[i];
}

// WHAT: slot frame for escorts: forward = travel direction of the captain (hysteresis on speed), else last known, else nose once.
// out_fw is zeros when nothing is known (fl_esc_slot then uses its radial fallback). out_R is orthonormal to out_fw.
inline void esc_slot_frame(const double vel[3], const double capt_fw[3], const double capt_R[3], bool& moving, bool& have_last, double last_fw[3], double out_fw[3], double out_R[3], double on_mps = 2.0, double off_mps = 1.0)
{
    auto len = [](const double* a) { return std::sqrt(a[0]*a[0] + a[1]*a[1] + a[2]*a[2]); };
    const double sp = len(vel);
    if (sp < off_mps) moving = false; else if (sp > on_mps) moving = true;
    if (moving) { for (int i = 0; i < 3; ++i) last_fw[i] = vel[i] / sp; have_last = true; }
    else if (!have_last && len(capt_fw) > 0.5) { const double l = len(capt_fw); for (int i = 0; i < 3; ++i) last_fw[i] = capt_fw[i] / l; have_last = true; }
    for (int i = 0; i < 3; ++i) out_fw[i] = have_last ? last_fw[i] : 0.0;
    for (int i = 0; i < 3; ++i) out_R[i] = 0.0;
    if (!have_last) return;
    const double dp = capt_R[0]*out_fw[0] + capt_R[1]*out_fw[1] + capt_R[2]*out_fw[2];
    double r[3] = { capt_R[0] - dp*out_fw[0], capt_R[1] - dp*out_fw[1], capt_R[2] - dp*out_fw[2] };
    double l = len(r);
    if (l < 0.1) {
        int k = 0; double m = std::fabs(out_fw[0]);
        for (int i = 1; i < 3; ++i) if (std::fabs(out_fw[i]) < m) { m = std::fabs(out_fw[i]); k = i; }
        double ax[3] = { 0, 0, 0 }; ax[k] = 1;
        r[0] = out_fw[1]*ax[2] - out_fw[2]*ax[1]; r[1] = out_fw[2]*ax[0] - out_fw[0]*ax[2]; r[2] = out_fw[0]*ax[1] - out_fw[1]*ax[0];
        l = len(r);
    }
    for (int i = 0; i < 3; ++i) out_R[i] = r[i] / l;
}

// ---- strafe_test / turn_test pure parts (mb_devcmd.hpp) ----
// WHAT: velocity (m/s) between two absolute poses (m) dt seconds apart; zero when dt <= 0.
inline void fl_vel(const double p0[3], const double p1[3], double dt, double out[3])
{
    for (int i = 0; i < 3; ++i) out[i] = dt > 0.0 ? (p1[i] - p0[i]) / dt : 0.0;
}
// WHAT: component of v along axis a (a is a unit axis).
inline double fl_proj(const double v[3], const double a[3]) { return v[0]*a[0] + v[1]*a[1] + v[2]*a[2]; }
// WHAT: strafe test phase by seconds since the strafe call: 0 = strafing, 1 = zeroed and measuring v_after, 2 = done. Any t >= 3 (timeout) is done.
inline int fl_strafe_phase(double t_since)
{
    if (t_since >= 2.0) return 2;   // the job ends at 2 s; the 3 s cap in the tick is a second safety
    return t_since >= 1.0 ? 1 : 0;
}
// WHAT: parse "<axis> <sign> <seconds>" (spaces or colons, any may be missing). Defaults axis 0, sign 1, seconds 3.0; seconds clamped 0.5-8.
//       False = axis not 0/1 or sign outside -1..1 (message in err).
inline bool fl_strafe_args(std::string rest, int& axis, double& sign, double& secs, const char*& err)
{
    for (char& c : rest) if (c == ':') c = ' ';
    axis = 0; sign = 1.0; secs = 3.0; err = "";
    std::sscanf(rest.c_str(), "%d %lf %lf", &axis, &sign, &secs);
    if (secs < 0.5) secs = 0.5; if (secs > 8.0) secs = 8.0;
    if (axis < 0 || axis > 1) { err = "axis 0 (right/left) or 1 (up/down)"; return false; }
    if (sign < -1.0 || sign > 1.0) { err = "sign -1..1"; return false; }
    return true;
}
// WHAT: keep the peak absolute speed (signed value kept) and the time it was reached.
inline void fl_peak_track(double& peak, double& peak_t, double v, double t)
{
    if (std::fabs(v) > std::fabs(peak)) { peak = v; peak_t = t; }
}
// WHAT: parse "<deg> <pct>" for turn_test. Defaults 90 deg, 200 pct; deg clamped 1-179, pct 100-400.
inline void fl_turn_args(std::string rest, double& deg, int& pct)
{
    for (char& c : rest) if (c == ':') c = ' ';
    deg = 90.0; pct = 200;
    std::sscanf(rest.c_str(), "%lf %d", &deg, &pct);
    if (deg < 1.0) deg = 1.0; if (deg > 179.0) deg = 179.0;
    if (pct < 100) pct = 100; if (pct > 400) pct = 400;
}
// WHAT: rotation rate (deg/s) between two unit forward axes dt seconds apart; 0 when dt <= 0.
inline double fl_rot_dps(const double a[3], const double b[3], double dt)
{
    if (dt <= 0.0) return 0.0;
    double d = a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
    d = d > 1.0 ? 1.0 : (d < -1.0 ? -1.0 : d);
    return std::acos(d) * 57.29577951308232 / dt;
}
