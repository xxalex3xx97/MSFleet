// FILE: tests/test_pool.cpp
// WHAT: unit checks for the pure pool logic in mb_pool.hpp (caps, wanted and max rates, row parse/encode, estimates, rotation, plan).
// WHY: these decide which ship works which row; the checks keep those rules fixed. No game needed.
// RUN: tests\run.ps1 (step test_pool). Or by hand: cl /nologo /EHsc /std:c++17 /I mods\MSFleet tests\test_pool.cpp
// DEPENDS ON: mods/MSFleet/mb_pool.hpp (std headers only).
// NOTE: CHECK counts failures and keeps going; the summary line prints the pass and fail counts.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "mb_pool.hpp"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static PlRow row(int kind, int ports, int belt, int rate = 0, int autom = 0)
{
    PlRow r;
    r.kind = kind; r.ports = ports; r.belt = belt; r.rate = rate; r.autom = autom; r.dock = 1;
    return r;
}

static void t_max()
{
    CHECK(pl_max(row(1, 0, 180), 0) == 1440);
    CHECK(pl_max(row(2, 0, 60), 0) == 120);
    CHECK(pl_max(row(0, 6, 120), 1) == 720);
    CHECK(pl_max(row(0, 9, 180), -1) == 360);
    CHECK(pl_max(row(1, 0, 99), 0) == 1440);
}

static void t_wanted()
{
    CHECK(pl_wanted(row(1, 0, 180, 2000), 0) == 1440);
    CHECK(pl_wanted(row(1, 0, 180, 500, 1), 0) == 0);
    CHECK(pl_wanted(row(1, 0, 180, 0), 0) == 0);
}

static void t_parse()
{
    std::vector<PlRow> v = pl_parse("nickel:12:800:0:1:8:180;cobalt:15:0:1:0:6:120;bad;x:0:1:1:1:1:60");
    CHECK(v.size() == 2);
    CHECK(pl_encode(v) == "nickel:12:800:0:1:8:180;cobalt:15:0:1:0:6:120");
    CHECK(pl_parse("").size() == 0);
}

static void t_numbers()
{
    CHECK(pl_estimate(5, 9, 100) == 5);
    CHECK(pl_estimate(0, 9, 100) == 9);
    CHECK(pl_estimate(0, 0, 100) == 10);
    CHECK(pl_estimate(0, 0, 0) == 0);
    CHECK(pl_rate(300, 600) == 30);
    CHECK(pl_learn(0, 0, 10) == 10);
    CHECK(std::fabs(pl_learn(3, 10, 20) - 12.5) < 1e-9);
    CHECK(std::fabs(pl_learn(4, 10, 20) - 12.5) < 1e-9);
    CHECK(std::fabs(pl_learn(10, 100, 0) - 75) < 1e-9);
}

static void t_rotate()
{
    CHECK(pl_rotate(3, 0, 0) == 0);
    CHECK(pl_rotate(3, 2, 1) == 0);
    CHECK(pl_rotate(3, 1, 1) == 2);
    CHECK(pl_rotate(0, 1, 1) == -1);
    CHECK(pl_rotate(3, 0, 1) == 1);
    CHECK(pl_rotate(3, 0, 2) == 2);
    static const char* K[9] = {"titanium","nickel","cobalt","iridium","waterice","silica","graphite","lonsdaleite","strangematter"};
    CHECK(pl_ore_index("cobalt", K, 9) == 2);
    CHECK(pl_ore_index("x", K, 9) == -1);
}

static int count_on(const PlOut& o, int r);
static void t_plan()
{
    // no active rows: all idle, nothing active
    {
        std::vector<PlRow> rows = { row(1, 0, 180) };
        std::vector<PlShip> ships = { PlShip{1, {0.0}}, PlShip{2, {0.0}} };
        PlOut o = pl_plan(rows, {1}, ships);
        CHECK(o.row[1] == -1 && o.row[2] == -1);
        CHECK(o.active.empty());
    }
    // e1: nickel fixed 800, cobalt fixed 200, titanium auto; six ships
    {
        std::vector<PlRow> rows = { row(1, 8, 180, 800), row(1, 8, 180, 200), row(1, 8, 180, 0, 1) };
        std::vector<double> y = { 1000, 500, 300, 200, 100, 60 };
        std::vector<PlShip> ships;
        for (int i = 0; i < 6; ++i) ships.push_back(PlShip{i + 1, std::vector<double>(3, y[i])});
        PlOut o = pl_plan(rows, {1, 1, 1}, ships);
        CHECK(o.row[1] == 0);
        CHECK(o.row[2] == 1);
        CHECK(o.row[3] == 2 && o.row[4] == 2 && o.row[5] == -1 && o.row[6] == -1);   // cap 2 per Auto row; surplus idle (only one Auto row)
        CHECK(!o.rotation);
        CHECK(std::fabs(o.sum[0] - 1000) < 1e-9);
        CHECK(std::fabs(o.sum[1] - 500) < 1e-9);
    }
    // cap: 6 ships, 3 Auto rows same ore -> 2/2/2, none idle
    {
        std::vector<PlRow> rows = { row(1, 8, 180, 0, 1), row(1, 8, 180, 0, 1), row(1, 8, 180, 0, 1) };
        std::vector<PlShip> ships;
        for (int i = 0; i < 6; ++i) ships.push_back(PlShip{i + 1, std::vector<double>(3, 100)});
        PlOut o = pl_plan(rows, {1, 1, 1}, ships);
        CHECK(count_on(o, 0) == 2 && count_on(o, 1) == 2 && count_on(o, 2) == 2);
        CHECK(count_on(o, -1) == 0);
    }
    // cap: 4 sticky ships on Auto row 0, row 1 empty -> 2/2
    {
        std::vector<PlRow> rows = { row(1, 8, 180, 0, 1), row(1, 8, 180, 0, 1) };
        std::vector<PlShip> ships;
        for (int i = 0; i < 4; ++i) ships.push_back(PlShip{i + 1, std::vector<double>(2, 100), 0, 0});
        PlOut o = pl_plan(rows, {1, 1}, ships);
        CHECK(count_on(o, 0) == 2 && count_on(o, 1) == 2);
    }
    // rotation: 1 ship, 3 active rows
    {
        std::vector<PlRow> rows = { row(2, 0, 180, 100), row(2, 0, 180, 100), row(2, 0, 180, 100) };
        std::vector<PlShip> ships = { PlShip{1, {100, 100, 100}} };
        PlOut o = pl_plan(rows, {2, 2, 2}, ships);
        CHECK(o.unserved.size() == 2);
        CHECK(o.active.size() == 3);
        CHECK(o.row[1] == o.active[0]);
    }
    // idle: 2 fixed rows, 5 ships, extra ships stay idle
    {
        std::vector<PlRow> rows = { row(2, 0, 180, 100), row(2, 0, 180, 100) };
        std::vector<PlShip> ships;
        for (int i = 0; i < 5; ++i) ships.push_back(PlShip{i + 1, {100, 100}});
        PlOut o = pl_plan(rows, {2, 2}, ships);
        CHECK(o.row[1] == 0);
        CHECK(o.row[2] == 1);
        CHECK(o.row[3] == -1 && o.row[4] == -1 && o.row[5] == -1);
    }
    // clamp: fixed rate 5000 capped to 120 (2 ports x 60 belt); 4 ships
    {
        std::vector<PlRow> rows = { row(2, 0, 60, 5000) };
        std::vector<PlShip> ships;
        for (int i = 0; i < 4; ++i) ships.push_back(PlShip{i + 1, {100}});
        PlOut o = pl_plan(rows, {2}, ships);
        int assigned = 0, idle = 0;
        for (int i = 1; i <= 4; ++i) { if (o.row[i] == 0) ++assigned; else if (o.row[i] == -1) ++idle; }
        CHECK(assigned == 2);
        CHECK(idle == 2);
    }
}

// helpers: ships with equal rate y on every row; feed the plan back as prev (one round per call)
static std::vector<PlShip> mk(int n, int nrows, double y)
{
    std::vector<PlShip> v;
    for (int i = 0; i < n; ++i) { PlShip s; s.sid = i + 1; s.y.assign(nrows, y); v.push_back(s); }
    return v;
}
static int count_on(const PlOut& o, int r) { int n = 0; for (const auto& kv : o.row) if (kv.second == r) ++n; return n; }
static void feed(std::vector<PlShip>& v, const PlOut& o) { for (PlShip& s : v) s.prev = o.row.at(s.sid); }

// per-ship allowed rows (PlShip::ok): only allowed rows are served; none allowed -> idle; no hang
static void t_allow()
{
    std::vector<PlRow> rows = { row(1, 0, 180, 0, 1), row(1, 0, 180, 0, 1) };
    std::vector<int> det(2, 1);
    {
        std::vector<PlShip> ships(3);
        for (int i = 0; i < 3; ++i) { ships[i].sid = 10 + i; ships[i].y.assign(2, 100); }
        ships[0].ok = {false, true}; ships[1].ok = {true, false}; ships[2].ok = {false, false};
        const PlOut o = pl_plan(rows, det, ships, true);
        CHECK(o.row.at(10) == 1 && o.row.at(11) == 0 && o.row.at(12) == -1);
        // prev row now disallowed: dropped, ship moves to its allowed row
        ships[0].prev = 0; ships[1].prev = 1;
        const PlOut p = pl_plan(rows, det, ships, true);
        CHECK(p.row.at(10) == 1 && p.row.at(11) == 0 && p.row.at(12) == -1);
    }
    {   // everyone disallowed everywhere: returns, all idle
        std::vector<PlShip> ships(2);
        for (int i = 0; i < 2; ++i) { ships[i].sid = 20 + i; ships[i].y.assign(2, 100); ships[i].ok = {false, false}; }
        const PlOut o = pl_plan(rows, det, ships, true);
        CHECK(o.row.at(20) == -1 && o.row.at(21) == -1);
    }
    {   // empty ok = all rows (default behaviour)
        std::vector<PlShip> ships(1);
        ships[0].sid = 30; ships[0].y.assign(2, 100);
        CHECK(pl_plan(rows, det, ships, true).row.at(30) >= 0);
    }
}

static void t_plan_priority()
{
    // (a) 8 miners, row0 waterice 960 (rate), 5 Auto rows: every row >=1, row0 +1 per round until estimate >= 960 (y=300 -> 4 ships)
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 960) };
        for (int i = 0; i < 5; ++i) rows.push_back(row(1, 0, 180, 0, 1));
        std::vector<PlShip> ships = mk(9, 6, 300);
        std::vector<int> det(6, 1);
        PlOut o = pl_plan(rows, det, ships, true);
        for (int r = 0; r < 6; ++r) CHECK(count_on(o, r) >= 1);
        CHECK(count_on(o, 0) == 2);          // round 1: 1 + one extra
        feed(ships, o);
        o = pl_plan(rows, det, ships, false);  // no step: unchanged
        CHECK(count_on(o, 0) == 2);
        feed(ships, o);
        o = pl_plan(rows, det, ships, true); CHECK(count_on(o, 0) == 3); feed(ships, o);
        o = pl_plan(rows, det, ships, true); CHECK(count_on(o, 0) == 4); feed(ships, o);   // 1200 >= 960
        o = pl_plan(rows, det, ships, true); CHECK(count_on(o, 0) == 4);
        for (int r = 0; r < 6; ++r) CHECK(count_on(o, r) >= 1);
        CHECK(o.sum[0] >= 960);
    }
    // MAX cap: rate 5000 -> wanted 1440 (kind 1), y=1 never reaches it: grows one per round while donors exist, never starves autos
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 5000), row(1, 0, 180, 0, 1), row(1, 0, 180, 0, 1) };
        std::vector<PlShip> ships = mk(6, 3, 1);
        std::vector<int> det(3, 1);
        PlOut o = pl_plan(rows, det, ships, true);
        int prev0 = count_on(o, 0);
        for (int k = 0; k < 10; ++k) {
            feed(ships, o);
            o = pl_plan(rows, det, ships, true);
            CHECK(count_on(o, 0) <= prev0 + 1);   // one per round
            prev0 = count_on(o, 0);
            CHECK(count_on(o, 1) >= 1 && count_on(o, 2) >= 1);   // (d) no starvation
        }
        CHECK(count_on(o, 0) == 4);
    }
    // (b) 3 miners, 6 active docks (1 rate + 5 Auto): rate dock served first, ships stay, 3 docks unserved
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 960) };
        for (int i = 0; i < 5; ++i) rows.push_back(row(1, 0, 180, 0, 1));
        std::vector<PlShip> ships = mk(3, 6, 100);
        std::vector<int> det(6, 1);
        PlOut o = pl_plan(rows, det, ships, true);
        CHECK(o.row[1] == 0 && o.row[2] >= 1 && o.row[3] >= 1 && o.unserved.size() == 3);
        feed(ships, o);
        ships[1].trips = 1; ships[2].trips = 1;
        PlOut o2 = pl_plan(rows, det, ships, true);
        CHECK(o2.row[1] == 0 && o2.row[2] == o.row[2] && o2.row[3] == o.row[3] && o2.why.empty());   // sticky: no rotation
    }
    // (b2) 2 miners, 2 rate docks + 3 Auto: both miners on the rate docks, unserved = the 3 Auto docks
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 960), row(1, 0, 180, 500), row(1, 0, 180, 0, 1), row(1, 0, 180, 0, 1), row(1, 0, 180, 0, 1) };
        PlOut o = pl_plan(rows, std::vector<int>(5, 1), mk(2, 5, 100), true);
        CHECK(o.row[1] == 0 && o.row[2] == 1 && o.unserved.size() == 3);
    }
    // (c) overshoot releases one per round, never below 1, never undershoots: row0 rate 500, 4 ships y=300 on it, 2 Auto rows
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 500), row(1, 0, 180, 0, 1), row(1, 0, 180, 0, 1) };
        std::vector<PlShip> ships = mk(6, 3, 300);
        std::vector<int> det(3, 1);
        for (int i = 0; i < 4; ++i) ships[i].prev = 0;
        ships[4].prev = 1; ships[5].prev = 2;
        PlOut o = pl_plan(rows, det, ships, true);
        CHECK(count_on(o, 0) == 3);   // 1200 -> 900 >= 500
        feed(ships, o);
        o = pl_plan(rows, det, ships, true); CHECK(count_on(o, 0) == 2); feed(ships, o);   // 600 >= 500
        o = pl_plan(rows, det, ships, true); CHECK(count_on(o, 0) == 2);                   // 300 < 500: stop (no ping-pong)
        CHECK(count_on(o, 1) >= 1 && count_on(o, 2) >= 1 && count_on(o, 1) + count_on(o, 2) == 4);
    }
    // (e) Auto off + rate 0 gets none; 2 miners on 2 active rows each get one
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 0, 0), row(1, 0, 180, 300), row(1, 0, 180, 0, 1) };
        PlOut o = pl_plan(rows, std::vector<int>(3, 1), mk(5, 3, 100), true);
        CHECK(count_on(o, 0) == 0 && count_on(o, 1) >= 1 && count_on(o, 2) >= 1);
        CHECK(std::find(o.active.begin(), o.active.end(), 0) == o.active.end());
    }
    // stability: assigned ships stay when nothing changes
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 0, 1), row(1, 0, 180, 0, 1) };
        std::vector<PlShip> ships = mk(4, 2, 100);
        ships[0].prev = 1; ships[1].prev = 1; ships[2].prev = 0; ships[3].prev = 1;
        PlOut o = pl_plan(rows, std::vector<int>(2, 1), ships, true);
        CHECK(o.row[1] == 0 && o.row[2] == 1 && o.row[3] == 0 && o.row[4] == 1);   // cap: row1 had 3, lowest-index ship moves to row0
    }
}

static void t_sticky()
{
    // 12 ships, 7 docks (2 rate below target, 5 Auto): after the first placement nothing moves for 20 rounds (nothing changed, targets unreachable stays "growth" -> only +1 per round until no donor)
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 100) };
        for (int i = 0; i < 6; ++i) rows.push_back(row(1, 0, 180, 0, 1));
        std::vector<PlShip> ships = mk(12, 7, 100);
        std::vector<int> det(7, 1);
        PlOut o = pl_plan(rows, det, ships, true);   // placement
        feed(ships, o);
        int moves = 0;
        for (int round = 0; round < 20; ++round) {
            o = pl_plan(rows, det, ships, round % 2 == 0);
            for (const PlShip& s : ships) if (o.row.at(s.sid) != s.prev) ++moves;
            CHECK(o.why.empty());
            feed(ships, o);
        }
        CHECK(moves == 0);
    }
    // rate dock growth is still +1 per step: wants 300, ships y=100
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 300), row(1, 0, 180, 0, 1), row(1, 0, 180, 0, 1) };
        std::vector<PlShip> ships = mk(6, 3, 100);
        std::vector<int> det(3, 1);
        for (int i = 0; i < 6; ++i) ships[i].prev = i < 1 ? 0 : (i < 4 ? 1 : 2);
        PlOut o = pl_plan(rows, det, ships, true);
        CHECK(count_on(o, 0) == 2 && o.why.size() == 1 && o.why.begin()->second == std::string("release"));   // cap releases one from row1 (was growth)
        feed(ships, o);
        o = pl_plan(rows, det, ships, false);   // no step: nothing moves
        CHECK(o.why.empty() && count_on(o, 0) == 2);
        o = pl_plan(rows, det, ships, true);
        CHECK(count_on(o, 0) == 3);
    }
    // disabled dock releases its ships; they go to other docks (reason inactive)
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 0, 1), row(1, 0, 180, 0, 1) };
        std::vector<PlShip> ships = mk(4, 2, 100);
        for (int i = 0; i < 4; ++i) ships[i].prev = i < 2 ? 0 : 1;
        rows[1].autom = 0; rows[1].rate = 0;   // row 1 inactive
        PlOut o = pl_plan(rows, {1, 1}, ships, true);
        CHECK(o.row[1] == 0 && o.row[2] == 0 && o.row[3] == -1 && o.row[4] == -1);   // cap: row0 full, no other Auto row -> idle
        CHECK(o.why.empty());
    }
    // persistence round trip
    {
        std::map<int, std::pair<std::string, int>> m{ {5, {"nickel", 12}}, {7, {"iron", 99}} }, m2;
        const std::string t = pl_assign_encode(m);
        CHECK(t == "5|nickel|12\n7|iron|99\n");
        pl_assign_parse(t + "bad\n1||2\nx|a|1\n", m2);
        CHECK(m2 == m);
    }
}

static void t_pins()
{
    // pinned ship on the Auto row is not taken by a rate row below wanted: the other ship goes
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 500), row(1, 0, 180, 0, 1) };
        std::vector<PlShip> ships = mk(2, 2, 100);
        for (PlShip& s : ships) s.prev = 1;
        ships[0].pin = true;
        PlOut o = pl_plan(rows, std::vector<int>(2, 1), ships, true);
        CHECK(o.row[1] == 1 && o.row[2] == 0);
    }
    // both ships pinned: nobody is taken, the rate row stays unserved
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 500), row(1, 0, 180, 0, 1) };
        std::vector<PlShip> ships = mk(2, 2, 100);
        for (PlShip& s : ships) { s.prev = 1; s.pin = true; }
        PlOut o = pl_plan(rows, std::vector<int>(2, 1), ships, true);
        CHECK(o.row[1] == 1 && o.row[2] == 1);
        CHECK(o.unserved.size() == 1);
    }
    // pinned ship is not released by shrink: the lowest unpinned ship goes instead (ship 1 is lowest but pinned)
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 100), row(1, 0, 180, 0, 1) };
        std::vector<PlShip> ships = mk(3, 2, 100);
        ships[0].y[0] = 50;
        for (PlShip& s : ships) s.prev = 0;
        ships[0].pin = true;
        PlOut o = pl_plan(rows, std::vector<int>(2, 1), ships, true);
        CHECK(o.row[1] == 0 && o.row[2] == 1 && o.row[3] == 0);
    }
}

static void t_pins_parse()
{
    std::map<int, PlPin> m;
    pl_pins_parse("12|nickel|1\r\n13|iron\nbad\n14||1\nx|iron|1\n", m);
    CHECK(m.size() == 2);
    CHECK(m.count(12) == 1 && m[12].ore == "nickel" && m[12].once);
    CHECK(m.count(13) == 1 && m[13].ore == "iron" && !m[13].once);
    pl_pins_parse("", m);
    CHECK(m.empty());
}

// pl_next_row: dock pick modes
static PlRow ore_row(const char* ore, int dock, int rate = 0, int autom = 1)
{
    PlRow r = pl_default_row(ore, dock);
    r.rate = rate; r.autom = autom;
    return r;
}
static PlShip ship_on(int sid, int prev, double y, size_t n)
{
    PlShip s; s.sid = sid; s.prev = prev; s.y.assign(n, y);
    return s;
}
static void t_dock_mode()
{
    // Rotation: 3 Auto ice docks + 1 nickel dock; cycles 1,2,0,1 (wrap), never the nickel row
    {
        std::vector<PlRow> rows = { ore_row("ice", 11), ore_row("ice", 12), ore_row("ice", 13), ore_row("nickel", 14) };
        std::vector<PlShip> ships = { ship_on(1, 0, 100, 4) };
        int cur = -1;
        const int want[4] = { 1, 2, 0, 1 };
        for (int k = 0; k < 4; ++k) {
            const int n = pl_next_row(PM_ROT, rows, ships, ships[0], cur, {});
            CHECK(n == want[k]);
            ships[0].prev = n;
        }
        CHECK(cur == 1);
    }
    // rate row never moves (any mode); cursor untouched
    {
        std::vector<PlRow> rows = { ore_row("ice", 11), ore_row("ice", 12, 300, 0), ore_row("ice", 13) };
        std::vector<PlShip> ships = { ship_on(1, 1, 100, 3) };
        int cur = 0;
        CHECK(pl_next_row(PM_ROT, rows, ships, ships[0], cur, {}) == 1);
        CHECK(pl_next_row(PM_LEAST, rows, ships, ships[0], cur, {}) == 1);
        CHECK(cur == 0);
    }
    // one eligible row only: keep prev
    {
        std::vector<PlRow> rows = { ore_row("ice", 11) };
        std::vector<PlShip> ships = { ship_on(1, 0, 100, 1) };
        int cur = -1;
        CHECK(pl_next_row(PM_ROT, rows, ships, ships[0], cur, {}) == 0);
    }
    // Least supplied: others on row0 300 (1 ship), row1 150 (1 ship), row2 150 (2 ships) -> tie 150, fewest ships -> row1
    {
        std::vector<PlRow> rows = { ore_row("ice", 11), ore_row("ice", 12), ore_row("ice", 13) };
        std::vector<PlShip> ships = { ship_on(1, 0, 100, 3), ship_on(2, 0, 300, 3), ship_on(3, 1, 150, 3), ship_on(4, 2, 50, 3), ship_on(5, 2, 100, 3) };
        int cur = -1;
        CHECK(pl_next_row(PM_LEAST, rows, ships, ships[0], cur, {}) == 1);
        CHECK(cur == 1);
    }
    // Least supplied: lowest sum wins: row0 300, row1 200, row2 100 (2 ships) -> row2
    {
        std::vector<PlRow> rows = { ore_row("ice", 11), ore_row("ice", 12), ore_row("ice", 13) };
        std::vector<PlShip> ships = { ship_on(1, 0, 100, 3), ship_on(2, 0, 300, 3), ship_on(3, 1, 200, 3), ship_on(4, 2, 50, 3), ship_on(5, 2, 50, 3) };
        int cur = -1;
        CHECK(pl_next_row(PM_LEAST, rows, ships, ships[0], cur, {}) == 1);   // row2 already has 2 (cap), row1 sup 200 < row0 300
    }
    // Least supplied: all empty -> rotation order after cursor 1 -> row2
    {
        std::vector<PlRow> rows = { ore_row("ice", 11), ore_row("ice", 12), ore_row("ice", 13) };
        std::vector<PlShip> ships = { ship_on(1, 0, 100, 3) };
        int cur = 1;
        CHECK(pl_next_row(PM_LEAST, rows, ships, ships[0], cur, {}) == 2);
        CHECK(cur == 2);
    }
    // Manual: row with dock 13 in manual docks; none / no match = Queue (keep prev)
    {
        std::vector<PlRow> rows = { ore_row("ice", 11), ore_row("ice", 12), ore_row("ice", 13) };
        std::vector<PlShip> ships = { ship_on(1, 0, 100, 3) };
        int cur = -1;
        CHECK(pl_next_row(PM_MANUAL, rows, ships, ships[0], cur, { 13 }) == 2);
        CHECK(pl_next_row(PM_MANUAL, rows, ships, ships[0], cur, {}) == 0);
        CHECK(pl_next_row(PM_MANUAL, rows, ships, ships[0], cur, { 99 }) == 0);
        CHECK(pl_next_row(PM_QUEUE, rows, ships, ships[0], cur, { 13 }) == 0);
    }
    // returned row sticks in pl_plan
    {
        std::vector<PlRow> rows = { ore_row("ice", 11), ore_row("ice", 12), ore_row("ice", 13) };
        std::vector<PlShip> ships = { ship_on(1, 0, 100, 3) };
        int cur = -1;
        ships[0].prev = pl_next_row(PM_ROT, rows, ships, ships[0], cur, {});
        const PlOut o = pl_plan(rows, std::vector<int>(3, 1), ships, true);
        CHECK(ships[0].prev == 1 && o.row.at(1) == 1);
    }
}

// pin seq (4th field, instant ore switch): old 3-field line = seq 0, 4-field line = its seq, garbage seq = 0
static void t_pins_seq()
{
    std::map<int,PlPin> m;
    pl_pins_parse("5|ice|0\n", m);
    CHECK(m.count(5) == 1 && m[5].ore == "ice" && !m[5].once && m[5].seq == 0);
    pl_pins_parse("5|nickel|1|42\r\n", m);
    CHECK(m.count(5) == 1 && m[5].ore == "nickel" && m[5].once && m[5].seq == 42);
    pl_pins_parse("5|ice|0|x7\n", m);
    CHECK(m.count(5) == 1 && m[5].seq == 0);
    pl_pins_parse("5|ice|0|1|9\n", m);
    CHECK(m.count(5) == 0);
}

// jolly ship: kept by pl_plan like a pin, its y counts, steal takes it last; pl_jolly_row picks its dock at the dock turn
static void t_jolly()
{
    // steal: row0 rate 100 needs a ship; row1 Auto has jolly (y 500) + plain (y 100): the plain ship goes, jolly stays
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 100), row(1, 0, 180, 0, 1) };
        std::vector<PlShip> ships = mk(2, 2, 100);
        ships[0].y[1] = 500; ships[0].jolly = true;
        for (PlShip& s : ships) s.prev = 1;
        PlOut o = pl_plan(rows, std::vector<int>(2, 1), ships, true);
        CHECK(o.row[1] == 1 && o.row[2] == 0);
    }
    // steal: only jolly ships on the Auto row: last resort, one of them goes
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 100), row(1, 0, 180, 0, 1) };
        std::vector<PlShip> ships = mk(2, 2, 100);
        for (PlShip& s : ships) { s.prev = 1; s.jolly = true; }
        PlOut o = pl_plan(rows, std::vector<int>(2, 1), ships, true);
        CHECK(count_on(o, 0) == 1 && count_on(o, 1) == 1);
    }
    // release: rate row 300 with 2 ships (y 150 each, sum 300 = wanted): jolly kept, its y counted, no growth
    {
        std::vector<PlRow> rows = { row(1, 0, 180, 300), row(1, 0, 180, 0, 1) };
        std::vector<PlShip> ships = mk(3, 2, 150);
        ships[0].prev = 0; ships[0].jolly = true;
        ships[1].prev = 0;
        ships[2].prev = 1; ships[2].y[1] = 100;
        ships[2].y[0] = 100;
        PlOut o = pl_plan(rows, std::vector<int>(2, 1), ships, true);
        CHECK(o.row[1] == 0 && o.row[2] == 0 && o.row[3] == 1);
        CHECK(std::fabs(o.sum[0] - 300) < 1e-9);
        CHECK(o.why.empty());
    }
    // pl_jolly_row: rate shortfall first (nickel rate 200 empty) over an Auto row
    {
        std::vector<PlRow> rows = { ore_row("ice", 11), ore_row("nickel", 21, 200, 0), ore_row("ice", 12) };
        std::vector<PlShip> ships = { ship_on(1, 0, 100, 3), ship_on(2, 2, 50, 3) };
        ships[0].jolly = true;
        CHECK(pl_jolly_row(rows, std::vector<int>(3, 1), ships, ships[0]) == 1);
    }
    // pl_jolly_row: least supplied Auto row of another ore (ice 100 with plain ship; nickel 300; silica 50)
    {
        std::vector<PlRow> rows = { ore_row("ice", 11), ore_row("nickel", 21), ore_row("silica", 31) };
        std::vector<PlShip> ships = { ship_on(1, 0, 100, 3), ship_on(2, 0, 100, 3), ship_on(3, 1, 300, 3), ship_on(4, 2, 50, 3) };
        ships[0].jolly = true;
        CHECK(pl_jolly_row(rows, std::vector<int>(3, 1), ships, ships[0]) == 2);
    }
    // pl_jolly_row: no strict improvement -> stays (others 300 vs current 100)
    {
        std::vector<PlRow> rows = { ore_row("ice", 11), ore_row("nickel", 21), ore_row("silica", 31) };
        std::vector<PlShip> ships = { ship_on(1, 0, 100, 3), ship_on(2, 0, 100, 3), ship_on(3, 1, 300, 3), ship_on(4, 2, 300, 3) };
        ships[0].jolly = true;
        CHECK(pl_jolly_row(rows, std::vector<int>(3, 1), ships, ships[0]) == 0);
    }
    // pl_jolly_row: sole miner on ice -> never leaves for nickel (even though nickel is empty)
    {
        std::vector<PlRow> rows = { ore_row("ice", 11), ore_row("nickel", 21) };
        std::vector<PlShip> ships = { ship_on(1, 0, 100, 2), ship_on(2, 1, 300, 2) };
        ships[0].jolly = true;
        CHECK(pl_jolly_row(rows, std::vector<int>(2, 1), ships, ships[0]) == 0);
    }
    // pl_jolly_row: s.ok respected (nickel empty but not allowed -> silica 300 not better than 100 -> stays)
    {
        std::vector<PlRow> rows = { ore_row("ice", 11), ore_row("nickel", 21), ore_row("silica", 31) };
        std::vector<PlShip> ships = { ship_on(1, 0, 100, 3), ship_on(2, 0, 100, 3), ship_on(3, 2, 300, 3) };
        ships[0].jolly = true;
        CHECK(pl_jolly_row(rows, std::vector<int>(3, 1), ships, ships[0]) == 1);
        ships[0].ok = { true, false, true };
        CHECK(pl_jolly_row(rows, std::vector<int>(3, 1), ships, ships[0]) == 0);
    }
}

int main()
{
    t_jolly();
    t_max();
    t_wanted();
    t_parse();
    t_numbers();
    t_rotate();
    t_plan();
    t_dock_mode();
    t_plan_priority();
    t_allow();
    t_sticky();
    t_pins();
    t_pins_parse();
    t_pins_seq();
    std::printf("test_pool: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
