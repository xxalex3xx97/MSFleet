// FILE: mods/MSFleet/mb_danger.hpp
// WHAT: pure sector danger block: level table (the ONE place for the thresholds), per-sector enemy estimate table update, per-role avoid rule, settings parser, age text.
// WHY: shared rules, no game names, no UE types. Std headers only.
// DEPENDS ON: nothing. USED BY: tests/test_danger.cpp (engine wiring comes in a later slice).
#pragma once
#include <algorithm>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <vector>

constexpr int DG_LOW_MIN = 1;    // 1..4 enemies = Low
constexpr int DG_MED_MIN = 5;    // 5..14 = Medium
constexpr int DG_HIGH_MIN = 15;  // 15+ = High

// WHAT: danger level of an enemy count: -1 unknown (n < 0), 0 None, 1 Low, 2 Medium, 3 High.
inline int dg_level(int n)
{
    if (n < 0) return -1;
    if (n < DG_LOW_MIN) return 0;
    if (n < DG_MED_MIN) return 1;
    if (n < DG_HIGH_MIN) return 2;
    return 3;
}
// WHAT: display name of a level: None / Low / Medium / High, anything else (incl. -1) "?".
inline const char* dg_name(int lvl)
{
    static const char* const names[] = {"None", "Low", "Medium", "High"};
    return lvl >= 0 && lvl <= 3 ? names[lvl] : "?";
}

// WHAT: one sector row of the shared table. count -1 = never scanned, t_ms = GetTickCount64 of the last update (0 = never), trunc = last update was from a truncated scan.
struct DgSec { int id; int count = -1; unsigned long long t_ms = 0; bool trunc = false; };

// WHAT: update the rows of one system's sectors from a scan. Each sector of sector_ids_of_system gets counts[id] (absent = 0), t_ms = now, trunc = truncated.
//       Truncated scan: a sector with no row keeps its old count (when it has one), and a listed count only raises the old one (max). Other ids untouched.
inline void dg_apply(std::map<int, DgSec>& m, const std::vector<int>& sector_ids_of_system, const std::map<int, int>& counts, bool truncated, unsigned long long now)
{
    for (int id : sector_ids_of_system)
    {
        const auto old = m.find(id);
        const bool has_old = old != m.end();
        const auto c = counts.find(id);
        int nw;
        if (c != counts.end()) nw = (truncated && has_old) ? std::max(old->second.count, c->second) : c->second;
        else nw = (truncated && has_old) ? old->second.count : 0;
        DgSec& s = m[id];
        s.id = id; s.count = nw; s.t_ms = now; s.trunc = truncated;
    }
}

// WHAT: settings. level = avoid at this danger level or higher (1 Low, 2 Medium, 3 High); one flag per role (miner, haul, clean, escort).
struct DgCfg { int level = 2; bool miner = true, haul = true, clean = true, escort = true; };

// WHAT: parse `key=value` lines (trim, '#' comments, CRLF ok). level clamp 1..3, bad -> 2. miner|haul|clean|escort 0/1, bad -> true. Unknown keys ignored, empty text = defaults.
inline DgCfg dg_parse(const std::string& text)
{
    DgCfg c;
    std::stringstream ss(text); std::string raw;
    auto trim = [](const std::string& s) {
        const size_t a = s.find_first_not_of(" \t\r");
        return a == std::string::npos ? std::string() : s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
    };
    while (std::getline(ss, raw, '\n'))
    {
        const std::string line = trim(raw);
        if (line.empty() || line[0] == '#') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        if (k == "level")
        {
            char* e = nullptr;
            const long n = std::strtol(v.c_str(), &e, 10);
            if (v.empty() || *e != 0) c.level = 2;
            else c.level = static_cast<int>(n < 1 ? 1 : n > 3 ? 3 : n);
        }
        else if (k == "miner" || k == "haul" || k == "clean" || k == "escort")
        {
            const bool f = !(v == "0");   // "1" or bad -> true
            if (k == "miner") c.miner = f; else if (k == "haul") c.haul = f; else if (k == "clean") c.clean = f; else c.escort = f;
        }
    }
    return c;
}

// WHAT: avoid this sector for a role? role 0 miner, 1 haul, 2 clean, 3 escort. Role flag off, unknown role or count < 0 (unknown) -> false; else level(count) >= c.level.
inline bool dg_avoid(const DgCfg& c, int role, int count)
{
    bool on;
    switch (role)
    {
    case 0: on = c.miner; break;
    case 1: on = c.haul; break;
    case 2: on = c.clean; break;
    case 3: on = c.escort; break;
    default: return false;
    }
    if (!on || count < 0) return false;
    return dg_level(count) >= c.level;
}

// WHAT: age text of an update time (ms): t == 0 -> "-"; <60 s "<n>s"; <1 h "<n>m"; else "<n>h".
inline std::string dg_age_text(unsigned long long now, unsigned long long t)
{
    if (t == 0) return "-";
    const unsigned long long s = now > t ? (now - t) / 1000 : 0;
    if (s < 60) return std::to_string(s) + "s";
    if (s < 3600) return std::to_string(s / 60) + "m";
    return std::to_string(s / 3600) + "h";
}
