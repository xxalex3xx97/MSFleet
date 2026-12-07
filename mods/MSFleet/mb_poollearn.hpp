// FILE: mods/MSFleet/mb_poollearn.hpp
// WHAT: learned ore-rate store for the fleet pool: per (ship, ore, dock) items/min running means, per-ship cap from full-cargo trips,
//       estimates, and text save/load (one line per stat).
// WHY separate: no UE / Windows calls, so tests/test_poollearn.cpp runs it alone. The game side feeds trip results and saves the text.
// DEPENDS ON: mb_pool.hpp (pl_learn, pl_rate, pl_estimate, pl_split, pl_all_digits); std headers only.
// USED BY: tests/test_poollearn.cpp; game-side fleet pool code (later steps).
// GAME FACTS: none.
#pragma once
#include "mb_state.hpp"
#include <algorithm>
#include <cstdlib>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "mb_pool.hpp"

static const size_t PL_WINDOW = 10;   // samples kept per (ship, ore, dock)
struct PlStat { double rate = 0; int n = 0; double cap = 0; std::vector<double> w; std::vector<double> ts; };   // rate = mean(w), n = w.size(), w newest last; ts = trip secs newest last (memory only, not persisted: ponytail)
struct PlKey { int sid = 0; std::string ore; int dock = 0; bool operator<(const PlKey& o) const { return std::tie(sid, ore, dock) < std::tie(o.sid, o.ore, o.dock); } };

// WHAT: one finished trip. items<=0 or secs<=0 ignored. Sample rate pushed into the last-10 window, rate = window mean. full_cargo raises the ship cap to the max seen.
inline void pl_record(std::map<PlKey,PlStat>& m, std::map<int,double>& cap, int sid, const std::string& ore, int dock, double items, double secs, bool full_cargo)
{
    if (items <= 0 || secs <= 0) return;
    PlStat& s = m[PlKey{sid, ore, dock}];
    s.w.push_back(pl_rate(items, secs));
    if (s.w.size() > PL_WINDOW) s.w.erase(s.w.begin());
    s.ts.push_back(secs); if (s.ts.size() > PL_WINDOW) s.ts.erase(s.ts.begin());
    double sum = 0; for (double x : s.w) sum += x;
    s.rate = sum / s.w.size();
    s.n = static_cast<int>(s.w.size());
    if (full_cargo && items > cap[sid]) cap[sid] = items;
    for (auto& kv : m) if (kv.first.sid == sid) kv.second.cap = cap[sid];
}

// WHAT: mean rate over the ship's stats with n>0, else 0.
inline double pl_ship_avg(const std::map<PlKey,PlStat>& m, int sid)
{
    double sum = 0;
    int k = 0;
    for (const auto& kv : m) if (kv.first.sid == sid && kv.second.n > 0) { sum += kv.second.rate; ++k; }
    return k ? sum / k : 0.0;
}

// WHAT: max cap over the ship's stats, else 0.
inline double pl_ship_cap(const std::map<PlKey,PlStat>& m, int sid)
{
    double c = 0;
    for (const auto& kv : m) if (kv.first.sid == sid) c = (std::max)(c, kv.second.cap);
    return c;
}

// WHAT: key rate (n>0) else ship avg else cap/10. cap = ship cap, or fallback_cap when the ship has none.
inline double pl_ship_estimate(const std::map<PlKey,PlStat>& m, int sid, const std::string& ore, int dock, double fallback_cap)
{
    double key_rate = 0;
    auto it = m.find(PlKey{sid, ore, dock});
    if (it != m.end() && it->second.n > 0) key_rate = it->second.rate;
    const double cap = pl_ship_cap(m, sid);
    return pl_estimate(key_rate, pl_ship_avg(m, sid), cap > 0 ? cap : fallback_cap);
}

// WHAT: PoolReal.txt text, one line per active row: ore|dock|sum_rate|nships|learned. nships = ships assigned to the row,
//       learned = total real samples (PlStat.n) those ships have on exactly this (ore,dock). sum_rate may include estimates (ship avg), so learned can be 0.
inline std::string pl_real_text(const std::vector<PlRow>& live, const std::vector<double>& sum, const std::map<int,std::pair<int,int>>& assign,
                                const std::map<PlKey,PlStat>& stats, const char* const* keys, int n_ore)
{
    std::string rt;
    for (size_t r = 0; r < live.size(); ++r) {
        if (!pl_active(live[r])) continue;
        const int oi = pl_ore_index(live[r].ore, keys, n_ore);
        int n = 0, learned = 0;
        for (const auto& kv : assign) {
            if (kv.second.first != oi || kv.second.second != live[r].dock) continue;
            ++n;
            const auto st = stats.find(PlKey{kv.first, live[r].ore, live[r].dock});
            if (st != stats.end()) learned += st->second.n;
        }
        rt += live[r].ore + "|" + std::to_string(live[r].dock) + "|" + std::to_string(static_cast<int>((r < sum.size() ? sum[r] : 0.0) + 0.5)) + "|" + std::to_string(n) + "|" + std::to_string(learned) + "\n";
    }
    return rt;
}

// WHAT: one line per stat: sid|ore|dock|mean(2 dec)|n|s1,..,sN(2 dec, newest last)|cap(0 dec), each ended by '\n'.
inline std::string pl_stats_encode(const std::map<PlKey,PlStat>& m)
{
    std::ostringstream o;
    o.setf(std::ios::fixed);
    for (const auto& kv : m) {
        const PlKey& k = kv.first;
        const PlStat& s = kv.second;
        o << k.sid << '|' << k.ore << '|' << k.dock << '|' << std::setprecision(2) << s.rate << '|' << s.n << '|';
        for (size_t i = 0; i < s.w.size(); ++i) o << (i ? "," : "") << s.w[i];
        o << '|' << std::setprecision(0) << s.cap << '\n';
    }
    return o.str();
}

// WHAT: PoolStats rows {sid, ore, dock, w = "x,y,.." (2 dec, newest last, as the legacy text), cap (0 dec)}.
inline Rows pl_stats_rows(const std::map<PlKey,PlStat>& m)
{
    Rows rows;
    for (const auto& kv : m) {
        std::string w;
        for (size_t i = 0; i < kv.second.w.size(); ++i) w += (i ? "," : "") + state_fmt(kv.second.w[i], 2);
        rows.push_back(RowObj{ {"sid", rv_num(kv.first.sid)}, {"ore", rv_str(kv.first.ore)}, {"dock", rv_num(kv.first.dock)}, {"w", rv_str(w)}, {"cap", rv_num(state_round(kv.second.cap, 0))} });
    }
    return rows;
}
// WHAT: inverse of pl_stats_rows, same result as the legacy parse: rate = mean(w), n = w.size(), window trimmed to PL_WINDOW. Clears m; bad rows skipped.
inline void pl_stats_from_rows(const Rows& rows, std::map<PlKey,PlStat>& m)
{
    m.clear();
    for (const RowObj& r : rows) {
        double sid = 0, dock = 0, cap = 0;
        std::string ore, w;
        if (!rv_num_get(r, "sid", sid) || !rv_str_get(r, "ore", ore) || ore.empty() || !rv_num_get(r, "dock", dock) || !rv_str_get(r, "w", w) || !rv_num_get(r, "cap", cap)) continue;
        PlStat s;
        bool ok = true;
        for (const std::string& t : pl_split(w, ',')) {
            char* e = nullptr;
            const double x = std::strtod(t.c_str(), &e);
            if (t.empty() || *e != '\0') { ok = false; break; }
            s.w.push_back(x);
        }
        if (!ok || s.w.empty()) continue;
        if (s.w.size() > PL_WINDOW) s.w.erase(s.w.begin(), s.w.end() - PL_WINDOW);
        double sum = 0;
        for (double x : s.w) sum += x;
        s.rate = sum / s.w.size();
        s.n = static_cast<int>(s.w.size());
        s.cap = cap;
        m[PlKey{static_cast<int>(sid), ore, static_cast<int>(dock)}] = s;
    }
}

// WHAT: PoolShips.txt text, one row per window: sid|ore|dock|mean|n|last|avg_trip_secs (2 decimals; avg_trip_secs = mean of ts, 0 dec, 0 when none), for UI/debug.
inline std::string pl_ships_text(const std::map<PlKey,PlStat>& m)
{
    std::ostringstream o;
    o.setf(std::ios::fixed);
    o << std::setprecision(2);
    for (const auto& kv : m) {
        if (kv.second.w.empty()) continue;
        double ts_sum = 0;
        for (double x : kv.second.ts) ts_sum += x;
        const double ts_mean = kv.second.ts.empty() ? 0.0 : ts_sum / kv.second.ts.size();
        o << kv.first.sid << '|' << kv.first.ore << '|' << kv.first.dock << '|' << kv.second.rate << '|' << kv.second.n << '|' << kv.second.w.back()
          << '|' << std::setprecision(0) << ts_mean << std::setprecision(2) << '\n';
    }
    return o.str();
}

// WHAT: inverse of pl_stats_encode. Clears m first. Also reads the OLD 6-field format (sid|ore|dock|rate|n|cap): window [rate], n=1.
//       Other lines, empty ore or bad numbers are skipped.
inline void pl_stats_parse(const std::string& text, std::map<PlKey,PlStat>& m)
{
    m.clear();
    auto num = [](const std::string& t, double& out) { char* e = nullptr; out = std::strtod(t.c_str(), &e); return !t.empty() && *e == '\0'; };
    for (const std::string& raw : pl_split(text, '\n')) {
        std::string line = raw;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::vector<std::string> f = pl_split(line, '|');
        if ((f.size() != 6 && f.size() != 7) || f[1].empty()) continue;
        if (!pl_all_digits(f[0]) || !pl_all_digits(f[2]) || !pl_all_digits(f[4])) continue;
        PlStat s;
        bool ok = num(f[3], s.rate) && num(f.back(), s.cap);
        if (ok && f.size() == 6) s.w.push_back(s.rate);
        else if (ok) for (const std::string& t : pl_split(f[5], ',')) { double x; if (!num(t, x)) { ok = false; break; } s.w.push_back(x); }
        if (!ok || s.w.empty()) continue;
        if (s.w.size() > PL_WINDOW) s.w.erase(s.w.begin(), s.w.end() - PL_WINDOW);
        double sum = 0; for (double x : s.w) sum += x;
        s.rate = sum / s.w.size();
        s.n = static_cast<int>(s.w.size());
        m[PlKey{std::atoi(f[0].c_str()), f[1], std::atoi(f[2].c_str())}] = s;
    }
}
