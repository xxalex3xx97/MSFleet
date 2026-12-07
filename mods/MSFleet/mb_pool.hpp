// FILE: mods/MSFleet/mb_pool.hpp
// WHAT: pure pool logic for Fleet mining: row parse/encode (ore:dock:rate:autom:kind:ports:belt), port and belt caps, max and wanted rates,
//       learned-rate helpers, rotation index, and pl_plan (which ship works which row).
// WHY separate: no UE / Windows calls, so tests/test_pool.cpp runs it alone. The game side only feeds it values.
// DEPENDS ON: std headers only.
// USED BY: tests/test_pool.cpp (checks); game-side fleet pool code (later steps).
// GAME FACTS: none.
#pragma once
#include "mb_state.hpp"
#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

struct PlRow { std::string ore; int dock = 0, rate = 0, autom = 0, kind = 0, ports = 0, belt = 180; };
struct PlShip { int sid = 0; std::vector<double> y; int trips = 0, prev = -1; bool pin = false; std::vector<bool> ok; bool jolly = false; };   // ok[r] = ship may serve row r (empty = all rows; per-ship allowed ores); y[r] = items/min on row r, y.size()==rows.size(); trips = learned trips (rotation); prev = row idx of the last plan, -1 none; pin = player pin (never stolen or released); jolly = wildcard: kept like pin, stolen only as last resort (its y still counts)
struct PlOut { std::map<int,int> row; std::vector<double> sum; std::vector<int> active, unserved; bool rotation = false; std::map<int,const char*> why; };   // why: sid -> move reason (only moved ships)  // row: sid -> row idx, -1 idle

// WHAT: kind after fallback: 1 or 2 kept, otherwise from the detected value (1 = kind 1, else kind 2).
inline int pl_kind_eff(int kind, int detected) { return (kind == 1 || kind == 2) ? kind : (detected == 1 ? 1 : 2); }
inline int pl_port_cap(int kind_eff) { return kind_eff == 1 ? 8 : 2; }
inline int pl_ports_eff(const PlRow& r, int detected) { const int cap = pl_port_cap(pl_kind_eff(r.kind, detected)); return r.ports > 0 ? (std::min)(r.ports, cap) : cap; }
inline int pl_belt_eff(int belt) { return (belt == 60 || belt == 120 || belt == 180) ? belt : 180; }
inline int pl_max(const PlRow& r, int detected) { return pl_ports_eff(r, detected) * pl_belt_eff(r.belt); }
constexpr int PL_MAX_SHIPS_PER_ROW = 2;   // Auto rows take at most 2 ships; surplus goes to another Auto row of the same ore, idle only when all have 2
// WHAT: default row of an ore dock with no stored pool row: rate 0, Auto on, kind auto-detect, ports 0 (kind default), belt 180. Lua twin: mine_cfg.lua M.POOL_DEFAULT (tests keep them equal).
inline PlRow pl_default_row(const std::string& ore, int dock) { PlRow r; r.ore = ore; r.dock = dock; r.rate = 0; r.autom = 1; r.kind = 0; r.ports = 0; r.belt = 180; return r; }
inline bool pl_active(const PlRow& r) { return r.autom != 0 || r.rate > 0; }
inline int pl_wanted(const PlRow& r, int detected) { return r.autom ? 0 : (r.rate > 0 ? (std::min)(r.rate, pl_max(r, detected)) : 0); }

// WHAT: split on one char, keeping empty fields.
inline std::vector<std::string> pl_split(const std::string& s, char sep)
{
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) { out.push_back(cur); cur.clear(); }
        else cur += c;
    }
    out.push_back(cur);
    return out;
}

inline bool pl_all_digits(const std::string& s)
{
    if (s.empty()) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    return true;
}

// WHAT: rows from text. Rows with <7 fields, empty ore, dock<=0 or non-digit numbers are skipped. kind outside 0..2 becomes 0.
inline std::vector<PlRow> pl_parse(const std::string& s)
{
    std::vector<PlRow> out;
    for (const std::string& line : pl_split(s, ';')) {
        const std::vector<std::string> f = pl_split(line, ':');
        if (f.size() < 7 || f[0].empty()) continue;
        if (!pl_all_digits(f[1]) || !pl_all_digits(f[2]) || !pl_all_digits(f[3]) || !pl_all_digits(f[4]) || !pl_all_digits(f[5]) || !pl_all_digits(f[6])) continue;
        PlRow r;
        r.ore = f[0];
        r.dock = std::atoi(f[1].c_str());
        if (r.dock <= 0) continue;
        r.rate = std::atoi(f[2].c_str());
        r.autom = std::atoi(f[3].c_str()) != 0 ? 1 : 0;
        const int k = std::atoi(f[4].c_str());
        r.kind = (k >= 0 && k <= 2) ? k : 0;
        r.ports = std::atoi(f[5].c_str());
        r.belt = std::atoi(f[6].c_str());
        out.push_back(r);
    }
    return out;
}

// WHAT: inverse of pl_parse, ';' separated, no trailing ';'.
inline std::string pl_encode(const std::vector<PlRow>& v)
{
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        const PlRow& r = v[i];
        if (i) out += ';';
        out += r.ore + ":" + std::to_string(r.dock) + ":" + std::to_string(r.rate) + ":" + std::to_string(r.autom) + ":"
             + std::to_string(r.kind) + ":" + std::to_string(r.ports) + ":" + std::to_string(r.belt);
    }
    return out;
}

inline double pl_estimate(double key_rate, double ship_avg, double cap) { return key_rate > 0 ? key_rate : ship_avg > 0 ? ship_avg : cap > 0 ? cap / 10.0 : 0.0; }
inline double pl_rate(double items, double seconds) { return seconds > 0 ? items / (seconds / 60.0) : 0.0; }
inline double pl_learn(int n, double old_rate, double sample) { return n < 4 ? (old_rate * n + sample) / (n + 1) : 0.75 * old_rate + 0.25 * sample; }
inline int pl_ore_index(const std::string& ore, const char* const* keys, int n) { for (int i = 0; i < n; ++i) if (ore == keys[i]) return i; return -1; }
inline int pl_rotate(int n_active, int ordinal, int trips) { return n_active > 0 ? ((ordinal + trips) % n_active) : -1; }

// WHAT: assign ships to active rows, STICKY. A ship with a valid prev row (still active) never moves except: (a) a rate row below wanted takes ONE ship
//       per step from a free ship, else from the Auto row with most ships (keeps >=1); (b) a rate row above wanted releases ONE (only if the rest
//       still reaches wanted); (c) its row went inactive (prev invalid); (d) an active row has 0 ships and a donor row has >1.
//       Rate rows are served first; when ships < active rows the leftover rows stay unserved (out.unserved), nobody rotates.
//       New/unassigned/released ships fill rate rows below wanted first, then the Auto row with the lowest ships/MAX, else idle (-1).
//       out.why[sid] = growth|release|inactive|donor|new for every ship placed differently than prev.
inline PlOut pl_plan(const std::vector<PlRow>& rows, const std::vector<int>& detected, const std::vector<PlShip>& ships, bool step = true)
{
    PlOut out;
    out.sum.assign(rows.size(), 0.0);
    for (const PlShip& s : ships) out.row[s.sid] = -1;

    auto det = [&](int r) { return r < static_cast<int>(detected.size()) ? detected[r] : 0; };
    const int R = static_cast<int>(rows.size()), N = static_cast<int>(ships.size());

    std::vector<int> fixed, autos;
    for (int r = 0; r < R; ++r) {
        if (!pl_active(rows[r])) continue;
        if (rows[r].autom == 0) fixed.push_back(r); else autos.push_back(r);
    }
    if (fixed.empty() && autos.empty()) return out;
    std::stable_sort(fixed.begin(), fixed.end(), [&](int a, int b) { return pl_wanted(rows[a], det(a)) > pl_wanted(rows[b], det(b)); });
    out.active = fixed;
    out.active.insert(out.active.end(), autos.begin(), autos.end());

    std::vector<int> asg(N, -1), cnt(R, 0);
    std::vector<bool> released(N, false);
    auto isact = [&](int r) { return r >= 0 && r < R && pl_active(rows[r]); };
    auto okr = [&](int i, int r) { return ships[i].ok.empty() || (r >= 0 && r < static_cast<int>(ships[i].ok.size()) && ships[i].ok[r]); };
    std::vector<int> pool;
    for (int i = 0; i < N; ++i) { if (isact(ships[i].prev) && okr(i, ships[i].prev)) { asg[i] = ships[i].prev; ++cnt[ships[i].prev]; } else pool.push_back(i); }
    auto sumof = [&](int r) { double s = 0; for (int i = 0; i < N; ++i) if (asg[i] == r) s += ships[i].y[r]; return s; };
    for (int a : autos) {   // cap: release surplus (lowest y first, never pin/jolly) back to the pool
        while (cnt[a] > PL_MAX_SHIPS_PER_ROW) {
            int lo = -1;
            for (int i = 0; i < N; ++i) if (asg[i] == a && !ships[i].pin && !ships[i].jolly && (lo < 0 || ships[i].y[a] < ships[lo].y[a])) lo = i;
            if (lo < 0) break;
            asg[lo] = -1; --cnt[a]; released[lo] = true; pool.push_back(lo);
        }
    }
    auto takepool = [&](int r) {
        int best = -1;   // best ship of the pool that may serve row r (highest y)
        for (size_t j = 0; j < pool.size(); ++j) if (okr(pool[j], r) && (best < 0 || ships[pool[j]].y[r] > ships[pool[best]].y[r])) best = static_cast<int>(j);
        if (best < 0) return false;
        const int i = pool[best];
        asg[i] = r; ++cnt[r]; pool.erase(pool.begin() + best);
        if (ships[i].prev != r) out.why[ships[i].sid] = released[i] ? "release" : ships[i].prev < 0 ? "new" : "inactive";
        return true;
    };
    // move a ship from the Auto row with most ships (>1) to r; fixed rows (>1) only when allow_fixed; min1: may also empty an Auto row (rate row with no ship)
    auto steal = [&](int r, bool allow_fixed, const char* why, bool min1 = false) {
        int d = -1;
        const int lim = min1 ? 0 : 1;
        for (int a : autos) if (cnt[a] > lim && (d < 0 || cnt[a] > cnt[d])) d = a;
        if (d < 0 && allow_fixed) for (int f : fixed) if (cnt[f] > 1 && (d < 0 || cnt[f] > cnt[d])) d = f;
        if (d < 0 || d == r) return false;
        int bi = -1;
        for (int i = 0; i < N; ++i) if (asg[i] == d && !ships[i].pin && !ships[i].jolly && okr(i, r) && (bi < 0 || ships[i].y[r] > ships[bi].y[r])) bi = i;
        if (bi < 0) for (int i = 0; i < N; ++i) if (asg[i] == d && !ships[i].pin && okr(i, r) && (bi < 0 || ships[i].y[r] > ships[bi].y[r])) bi = i;   // jolly last resort
        if (bi < 0) return false;
        asg[bi] = r; --cnt[d]; ++cnt[r];
        out.why[ships[bi].sid] = why;
        return true;
    };
    for (int r : fixed) if (cnt[r] == 0 && !takepool(r) && !steal(r, true, "donor")) steal(r, false, "donor", true);
    for (int r : autos) if (cnt[r] == 0 && !takepool(r)) steal(r, true, "donor");
    if (step) {
        for (int r : fixed) {   // shrink first: one ship per round
            const double w = pl_wanted(rows[r], det(r));
            if (cnt[r] < 2 || sumof(r) <= w) continue;
            int lo = -1;
            for (int i = 0; i < N; ++i) if (asg[i] == r && !ships[i].pin && !ships[i].jolly && (lo < 0 || ships[i].y[r] < ships[lo].y[r])) lo = i;
            if (lo >= 0 && sumof(r) - ships[lo].y[r] >= w) { asg[lo] = -1; --cnt[r]; released[lo] = true; pool.push_back(lo); }
        }
        for (int r : fixed) {   // grow: one ship per round
            const double w = pl_wanted(rows[r], det(r));
            if (sumof(r) < w && !takepool(r)) steal(r, false, "growth");
        }
    }
    std::vector<bool> dead(R, false);   // Auto rows no pooled ship may serve (all disallowed)
    while (!pool.empty()) {
        int pick = -1;
        double best = 0;
        for (int a : autos) {
            if (dead[a]) continue;
            if (cnt[a] >= PL_MAX_SHIPS_PER_ROW) continue;
            if (sumof(a) >= pl_max(rows[a], det(a))) continue;
            const double fill = static_cast<double>(cnt[a]) / (std::max)(1, pl_max(rows[a], det(a)));
            if (pick < 0 || fill < best) { pick = a; best = fill; }
        }
        if (pick < 0) break;
        if (!takepool(pick)) dead[pick] = true;
    }
    for (int r : out.active) if (cnt[r] == 0) out.unserved.push_back(r);
    for (int i = 0; i < N; ++i) {
        out.row[ships[i].sid] = asg[i];
        if (asg[i] >= 0) out.sum[asg[i]] += ships[i].y[asg[i]];
    }
    return out;
}

// WHAT: ore dock pick mode. Queue keeps the current row; Rotation, Least supplied and Manual pick the next row of the ship's ore (pl_next_row).
enum PlDockMode { PM_QUEUE = 1, PM_ROT = 2, PM_LEAST = 3, PM_MANUAL = 4 };
// WHAT: row index the ship should use next. Eligible = same ore as the ship's current row, Auto (autom==1), allowed for the ship (s.ok).
//       Returns s.prev when mode is Queue or unknown, prev invalid, current row not Auto (rate rows never rotate), or fewer than 2 eligible rows.
//       Rotation: first eligible row after cursor (wrap), never the current row; cursor = pick.
//       Least supplied: min supply = sum of y of OTHER ships on the row, ties fewest ships, then rotation order after cursor; cursor = pick.
//       Manual: first eligible row (index order) whose dock is in manual_docks; none -> s.prev. cursor unchanged.
inline int pl_next_row(int mode, const std::vector<PlRow>& rows, const std::vector<PlShip>& ships, const PlShip& s, int& cursor, const std::vector<int>& manual_docks)
{
    const int R = static_cast<int>(rows.size());
    const int prev = s.prev;
    if (mode != PM_ROT && mode != PM_LEAST && mode != PM_MANUAL) return prev;
    if (prev < 0 || prev >= R || rows[prev].autom != 1) return prev;
    std::vector<int> el;
    for (int r = 0; r < R; ++r) {
        const bool allowed = s.ok.empty() || (r < static_cast<int>(s.ok.size()) && s.ok[r]);
        int n = 0;
        for (const PlShip& o : ships) if (o.sid != s.sid && o.prev == r) ++n;
        if (rows[r].ore == rows[prev].ore && rows[r].autom == 1 && allowed && (r == prev || n < PL_MAX_SHIPS_PER_ROW)) el.push_back(r);
    }
    if (el.size() < 2) return prev;
    if (mode == PM_MANUAL) {
        for (int r : el) if (std::find(manual_docks.begin(), manual_docks.end(), rows[r].dock) != manual_docks.end()) return r;
        return prev;
    }
    auto rank = [&](int r) { return ((r - cursor - 1) % R + R) % R; };   // 0 = next row after cursor
    if (mode == PM_ROT) {
        int pick = -1;
        for (int r : el) if (r != prev && (pick < 0 || rank(r) < rank(pick))) pick = r;
        cursor = pick;
        return pick;
    }
    int pick = -1, best_n = 0;
    double best_sup = 0;
    for (int r : el) {
        double sup = 0;
        int n = 0;
        for (const PlShip& o : ships) {
            if (o.sid == s.sid || o.prev != r) continue;
            sup += r < static_cast<int>(o.y.size()) ? o.y[r] : 0.0;
            ++n;
        }
        if (pick < 0 || sup < best_sup || (sup == best_sup && (n < best_n || (n == best_n && rank(r) < rank(pick))))) {
            pick = r; best_sup = sup; best_n = n;
        }
    }
    cursor = pick;
    return pick;
}

// WHAT: jolly ship (wildcard) row at its dock turn, across all ores. Candidates: active rows s.ok allows, not its current dock.
//       sup(r) = sum of y of the OTHER ships with prev r (own y excluded). Pass 1: rate row (autom 0) with the largest shortfall (wanted - sup > 0).
//       Pass 2 (no shortfall): Auto row with the lowest sup (ties fewest ships, then lowest index), only if sup is strictly below the current row's sup.
//       Sole miner on its ore -> only rows of that ore (never leave an ore with 0 miners). Returns s.prev when no improvement or prev invalid.
inline int pl_jolly_row(const std::vector<PlRow>& rows, const std::vector<int>& detected, const std::vector<PlShip>& ships, const PlShip& s)
{
    const int R = static_cast<int>(rows.size());
    const int cur = s.prev;
    if (cur < 0 || cur >= R || !pl_active(rows[cur])) return s.prev;
    auto det = [&](int r) { return r < static_cast<int>(detected.size()) ? detected[r] : 0; };
    auto allowed = [&](int r) { return s.ok.empty() || (r < static_cast<int>(s.ok.size()) && s.ok[r]); };
    auto sup = [&](int r, int& n) {
        double t = 0;
        n = 0;
        for (const PlShip& o : ships) if (o.sid != s.sid && o.prev == r) { t += r < static_cast<int>(o.y.size()) ? o.y[r] : 0.0; ++n; }
        return t;
    };
    bool sole = true;
    for (const PlShip& o : ships) if (o.sid != s.sid && o.prev >= 0 && o.prev < R && rows[o.prev].ore == rows[cur].ore) { sole = false; break; }
    auto cand = [&](int r) {
        if (r == cur || !pl_active(rows[r]) || !allowed(r)) return false;
        if (rows[r].ore == rows[cur].ore && rows[r].dock == rows[cur].dock) return false;
        return !sole || rows[r].ore == rows[cur].ore;
    };
    int pick = -1, n = 0;
    double best = 0;
    for (int r = 0; r < R; ++r) {
        if (!cand(r) || rows[r].autom != 0 || rows[r].rate <= 0) continue;
        const double shortfall = pl_wanted(rows[r], det(r)) - sup(r, n);
        if (shortfall > 0 && (pick < 0 || shortfall > best)) { pick = r; best = shortfall; }
    }
    if (pick >= 0) return pick;
    int cur_n = 0;
    const double cur_sup = sup(cur, cur_n);
    int best_n = 0;
    double best_sup = 0;
    for (int r = 0; r < R; ++r) {
        if (!cand(r) || rows[r].autom != 1) continue;
        const double u = sup(r, n);
        if (n >= PL_MAX_SHIPS_PER_ROW) continue;
        if (pick < 0 || u < best_sup || (u == best_sup && n < best_n)) { pick = r; best_sup = u; best_n = n; }
    }
    return (pick >= 0 && best_sup < cur_sup) ? pick : s.prev;
}

// WHAT: PoolAssign.txt text (sticky assignments survive a restart): one line `ship|ore|dock` per ship, '\n' ended.
inline std::string pl_assign_encode(const std::map<int,std::pair<std::string,int>>& m)
{
    std::string t;
    for (const auto& kv : m) t += std::to_string(kv.first) + "|" + kv.second.first + "|" + std::to_string(kv.second.second) + "\n";
    return t;
}
// WHAT: inverse of pl_assign_encode; clears m; malformed lines skipped.
inline void pl_assign_parse(const std::string& text, std::map<int,std::pair<std::string,int>>& m)
{
    m.clear();
    for (const std::string& raw : pl_split(text, '\n')) {
        std::string line = raw;
        if (!line.empty() && line.back() == '\n') line.pop_back();
        const std::vector<std::string> f = pl_split(line, '|');
        if (f.size() != 3 || f[1].empty() || !pl_all_digits(f[0]) || !pl_all_digits(f[2])) continue;
        m[std::atoi(f[0].c_str())] = { f[1], std::atoi(f[2].c_str()) };
    }
}

// WHAT: fleet pin of one ship: ore key; once = one-shot (the game deletes it when the ship's ore matches), else sticky.
struct PlPin { std::string ore; bool once = false; long seq = 0; };
// WHAT: FleetPoolPins.txt parse: `sid|orekey|once[|seq]` per line (once 0/1, missing = 0; seq = change counter, missing or not a number = 0).
//       Clears m; malformed lines skipped (non-digit sid, empty ore, field count not 2..4). Trailing '\r' stripped.
inline void pl_pins_parse(const std::string& text, std::map<int,PlPin>& m)
{
    m.clear();
    for (const std::string& raw : pl_split(text, '\n')) {
        std::string line = raw;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::vector<std::string> f = pl_split(line, '|');
        if (f.size() < 2 || f.size() > 4 || f[1].empty() || !pl_all_digits(f[0])) continue;
        const long seq = f.size() == 4 && pl_all_digits(f[3]) ? std::atol(f[3].c_str()) : 0;
        m[std::atoi(f[0].c_str())] = PlPin{ f[1], f.size() >= 3 && f[2] == "1", seq };
    }
}

// WHAT: rows of PoolAssign.json {ship, ore, dock}: the legacy text rows, same meaning.
inline Rows pl_assign_rows(const std::map<int,std::pair<std::string,int>>& m)
{
    Rows rows;
    for (const auto& kv : m) rows.push_back(RowObj{ {"ship", rv_num(kv.first)}, {"ore", rv_str(kv.second.first)}, {"dock", rv_num(kv.second.second)} });
    return rows;
}
// WHAT: inverse of pl_assign_rows; clears m; rows without all three fields skipped.
inline void pl_assign_from_rows(const Rows& rows, std::map<int,std::pair<std::string,int>>& m)
{
    m.clear();
    for (const RowObj& r : rows) {
        double ship = 0, dock = 0;
        std::string ore;
        if (!rv_num_get(r, "ship", ship) || !rv_str_get(r, "ore", ore) || ore.empty() || !rv_num_get(r, "dock", dock)) continue;
        m[static_cast<int>(ship)] = { ore, static_cast<int>(dock) };
    }
}
// WHAT: rows of FleetPoolPins.json {sid, ore, once, seq}.
inline Rows pl_pins_rows(const std::map<int,PlPin>& m)
{
    Rows rows;
    for (const auto& kv : m) rows.push_back(RowObj{ {"sid", rv_num(kv.first)}, {"ore", rv_str(kv.second.ore)}, {"once", rv_bool(kv.second.once)}, {"seq", rv_num(static_cast<double>(kv.second.seq))} });
    return rows;
}
// WHAT: inverse of pl_pins_rows; clears m; rows without sid/ore skipped; missing once/seq = false/0.
inline void pl_pins_from_rows(const Rows& rows, std::map<int,PlPin>& m)
{
    m.clear();
    for (const RowObj& r : rows) {
        double sid = 0, seq = 0;
        std::string ore;
        bool once = false;
        if (!rv_num_get(r, "sid", sid) || !rv_str_get(r, "ore", ore) || ore.empty()) continue;
        rv_num_get(r, "seq", seq);
        rv_bool_get(r, "once", once);
        m[static_cast<int>(sid)] = PlPin{ ore, once, static_cast<long>(seq) };
    }
}
