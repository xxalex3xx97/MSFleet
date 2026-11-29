// FILE: mods/MSFleet/mb_emergency.hpp
// WHAT: emergency response (SOS) queue. Pure logic plus the shared state g_em (mining raises, attack answers).
// WHY: one small module keeps the queue rules testable; mb_mining.hpp and mb_attackrun.hpp only call these helpers.
// RULE: std headers only (tests/test_emergency.cpp builds it alone).
#pragma once

#include <algorithm>
#include <set>
#include <string>
#include <utility>
#include <vector>

// WHAT: one open emergency (one hazard sector). grp 0 = unassigned; otherwise the responder group id (lowest ship id of the group).
struct EmEvent
{
    int id = 0;
    int sector = 0;
    int caller = 0;
    std::set<int> rocks;          // hazard rocks of this sector raised by this emergency
    double t_raise = 0.0;         // s
    int grp = 0;
    double t_assign = 0.0;        // s, set at assignment (sos_timeout_s counts from here)
    double quiet_t = 0.0;         // s of continuous quiet sector scan (clear)
    std::set<int> ships;          // responder ship ids of grp
};

// WHAT: the queue. open keeps FIFO order (oldest first).
struct EmState
{
    std::vector<EmEvent> open;
    int next_id = 1;
};

inline EmState g_em;

// WHAT: raise an SOS for (sector, rock). An open event for the same sector gets the rock added (is_new = false).
// Returns the event id.
inline int em_raise(EmState& s, int caller, int sector, int rock, double now, bool& is_new)
{
    for (auto& e : s.open)
    {
        if (e.sector != sector) continue;
        e.rocks.insert(rock);
        is_new = false;
        return e.id;
    }
    EmEvent e;
    e.id = s.next_id++;
    e.sector = sector;
    e.caller = caller;
    e.rocks.insert(rock);
    e.t_raise = now;
    s.open.push_back(e);
    is_new = true;
    return e.id;
}

// WHAT: gives free responder groups to unassigned events, oldest event first, lowest group id first. One group per event.
// free_groups: (grp id, ship ids). A group that already holds an open event is never given out.
// Sets ev.grp, ev.ships, ev.t_assign, ev.quiet_t = 0. Returns the ids of the events assigned now.
inline std::vector<int> em_assign(EmState& s, const std::vector<std::pair<int, std::vector<int>>>& free_groups, double now)
{
    std::vector<std::pair<int, std::vector<int>>> groups = free_groups;
    std::stable_sort(groups.begin(), groups.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<int> out;
    size_t gi = 0;
    for (auto& e : s.open)
    {
        if (gi >= groups.size()) break;
        if (e.grp != 0) continue;
        while (gi < groups.size())
        {
            const int g = groups[gi].first;
            bool held = false;
            for (const auto& o : s.open) if (o.grp == g) { held = true; break; }
            if (!held) break;
            ++gi;
        }
        if (gi >= groups.size()) break;
        e.grp = groups[gi].first;
        e.ships = std::set<int>(groups[gi].second.begin(), groups[gi].second.end());
        e.t_assign = now;
        e.quiet_t = 0.0;
        out.push_back(e.id);
        ++gi;
    }
    return out;
}

// WHAT: one clear step. scan_fresh and left == 0 (no enemy in the sector scan) adds dt to quiet_t; anything else resets it.
// Returns true when quiet_t reaches quiet_s.
inline bool em_clear_step(EmEvent& e, bool scan_fresh, int left, double dt, double quiet_s)
{
    if (scan_fresh && left == 0) e.quiet_t += dt;
    else e.quiet_t = 0.0;
    return e.quiet_t >= quiet_s;
}

// WHAT: true when an assigned event has run longer than timeout_s. An unassigned (queued) event never times out.
inline bool em_timed_out(const EmEvent& e, double now, double timeout_s)
{
    return e.grp != 0 && now - e.t_assign >= timeout_s;
}

// WHAT: the event goes back to unassigned (group released, quiet counter reset). Keeps the event in the queue.
inline void em_release(EmState& s, int ev_id)
{
    for (auto& e : s.open)
    {
        if (e.id != ev_id) continue;
        e.grp = 0;
        e.ships.clear();
        e.quiet_t = 0.0;
        return;
    }
}

// WHAT: removes the event from the queue (cleared or given up).
inline void em_close(EmState& s, int ev_id)
{
    s.open.erase(std::remove_if(s.open.begin(), s.open.end(), [ev_id](const EmEvent& e) { return e.id == ev_id; }), s.open.end());
}

// WHAT: one line for the Attackers tab. Empty when no emergency is open.
inline std::string em_text(const EmState& s)
{
    if (s.open.empty()) return "";
    const std::string n = std::to_string(s.open.size());
    for (const auto& e : s.open)
        if (e.grp != 0) return "Emergency: " + n + " open, group " + std::to_string(e.grp) + " responding";
    return "Emergency: " + n + " open, waiting";
}
