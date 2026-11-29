// FILE: tests/test_unloadpass.cpp
// WHAT: unit checks for fl_unload_next (mb_fleetlogic.hpp): unload pass over every dock the ship has items for.
// RUN: tests\run.ps1 (step test_unloadpass).
#include <cstdio>
#include <functional>
#include "mb_fleetlogic.hpp"

static int g_pass = 0, g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

typedef std::map<int, long long> Cg;
typedef std::map<int, std::vector<int>> Dk;
static std::set<int> g_busy;
static bool busy(int d) { return g_busy.count(d) != 0; }
static double nodist(int) { return -1; }

static void t_free()
{
    g_busy.clear();
    Cg c{{0, 5}, {1, 5}, {2, 5}}; Dk d{{0, {10}}, {1, {11}}, {2, {12}}};
    std::set<int> done; std::vector<int> sk;
    for (int i = 0; i < 3; ++i)
    {
        const FlUnloadStep s = fl_unload_next(c, d, busy, done, sk, nodist);
        CHECK(s.k == FlUnloadStep::NEXT && s.ore == i && s.dock == 10 + i);
        done.insert(s.ore);
    }
    CHECK(fl_unload_next(c, d, busy, done, sk, nodist).k == FlUnloadStep::FINISHED);
}
static void t_nearest()
{
    g_busy.clear();
    Cg c{{0, 5}, {1, 5}}; Dk d{{0, {10}}, {1, {11}}};
    std::set<int> done; std::vector<int> sk;
    const FlUnloadStep s = fl_unload_next(c, d, busy, done, sk, [](int dk) { return dk == 11 ? 100.0 : 900.0; });
    CHECK(s.ore == 1 && s.dock == 11);
}
static void t_skip_revisit()
{
    g_busy = {11};
    Cg c{{0, 5}, {1, 5}, {2, 5}}; Dk d{{0, {10}}, {1, {11}}, {2, {12}}};
    std::set<int> done; std::vector<int> sk;
    FlUnloadStep s = fl_unload_next(c, d, busy, done, sk, nodist);
    CHECK(s.ore == 0); done.insert(0);
    s = fl_unload_next(c, d, busy, done, sk, nodist);
    CHECK(s.ore == 2 && sk.size() == 1 && sk[0] == 1); done.insert(2);
    s = fl_unload_next(c, d, busy, done, sk, nodist);
    CHECK(s.k == FlUnloadStep::WAIT);   // still busy
    g_busy.clear();                      // frees mid-pass
    s = fl_unload_next(c, d, busy, done, sk, nodist);
    CHECK(s.k == FlUnloadStep::NEXT && s.ore == 1 && s.dock == 11 && sk.empty()); done.insert(1);
    CHECK(fl_unload_next(c, d, busy, done, sk, nodist).k == FlUnloadStep::FINISHED);
}
static void t_allbusy_nodock()
{
    g_busy = {10, 11};
    Cg c{{0, 5}, {1, 5}, {2, 5}}; Dk d{{0, {10}}, {1, {11}}};   // ore 2 has no dock: stays aboard
    std::set<int> done; std::vector<int> sk;
    CHECK(fl_unload_next(c, d, busy, done, sk, nodist).k == FlUnloadStep::WAIT);
    g_busy.clear();
    FlUnloadStep s = fl_unload_next(c, d, busy, done, sk, nodist);
    CHECK(s.k == FlUnloadStep::NEXT && s.ore == 0); done.insert(0);
    s = fl_unload_next(c, d, busy, done, sk, nodist); CHECK(s.ore == 1); done.insert(1);
    CHECK(fl_unload_next(c, d, busy, done, sk, nodist).k == FlUnloadStep::FINISHED);   // ore 2 left aboard
}
static void t_order()
{
    auto dist = [](int d) { return d == 10 ? 900.0 : d == 11 ? 100.0 : d == 12 ? 500.0 : -1.0; };
    CHECK((fl_nearest_first({10, 11, 12}, dist) == std::vector<int>{11, 12, 10}));
    // busy nearest skipped -> next nearest (first free in the nearest-first list, as net_pick does)
    g_busy = {11};
    std::vector<int> o = fl_nearest_first({10, 11, 12}, dist);
    int pick = 0; for (int d : o) if (!busy(d)) { pick = d; break; }
    CHECK(pick == 12);
    // unknown distance keeps list order (after known ones)
    CHECK((fl_nearest_first({13, 10, 14, 11}, dist) == std::vector<int>{11, 10, 13, 14}));
    CHECK((fl_nearest_first({20, 21, 22}, nodist) == std::vector<int>{20, 21, 22}));
    g_busy.clear();
}
static void t_assigned_first()
{
    g_busy.clear();
    Cg c{{0, 5}, {1, 5}, {2, 5}}; Dk d{{0, {10}}, {1, {11}}, {2, {12}}};
    auto dist = [](int dk) { return dk == 10 ? 900.0 : dk == 11 ? 100.0 : 500.0; };   // assigned ore 0 is the farthest
    std::set<int> done; std::vector<int> sk;
    FlUnloadStep s = fl_unload_next(c, d, busy, done, sk, dist, 0);
    CHECK(s.ore == 0 && s.dock == 10); done.insert(0);
    s = fl_unload_next(c, d, busy, done, sk, dist, 0); CHECK(s.ore == 1); done.insert(1);   // then the rest nearest first
    s = fl_unload_next(c, d, busy, done, sk, dist, 0); CHECK(s.ore == 2);
    // pick order (unload_pick)
    CHECK((fl_assigned_first({11, 12, 10}, {10}, dist) == std::vector<int>{10, 11, 12}));
    CHECK((fl_assigned_first({11, 12, 10, 13}, {13, 10}, dist) == std::vector<int>{13, 10, 11, 12}));
    // assigned dock busy: others first, assigned last
    g_busy = {10};
    done.clear(); sk.clear();
    s = fl_unload_next(c, d, busy, done, sk, dist, 0); CHECK(s.ore == 1); done.insert(1);
    s = fl_unload_next(c, d, busy, done, sk, dist, 0); CHECK(s.ore == 2); done.insert(2);
    s = fl_unload_next(c, d, busy, done, sk, dist, 0); CHECK(s.k == FlUnloadStep::WAIT);
    g_busy.clear();
    s = fl_unload_next(c, d, busy, done, sk, dist, 0); CHECK(s.k == FlUnloadStep::NEXT && s.ore == 0 && s.dock == 10);
    g_busy.clear();
}
// learning legs: trip with 3 legs (other, assigned, other); have = assigned amount at undock
static void t_learn_legs()
{
    // assigned unloaded at leg 2: counted there once; leg 1 (other ore) and 3 silent
    CHECK(std::string(fl_learn_leg(1, false, 10, 10, false)) == "later");
    CHECK(std::string(fl_learn_leg(1, false, 10, 0, false)).empty());
    CHECK(std::string(fl_learn_leg(1, true, 10, 0, true)) == "done");
    // assigned unloaded first: leg 2/3 silent via counted
    CHECK(std::string(fl_learn_leg(1, true, 10, 0, false)) == "done");
    // aborts / real non-counts
    CHECK(std::string(fl_learn_leg(1, false, 10, 10, true)) == "items<=0");   // assigned never unloaded
    CHECK(std::string(fl_learn_leg(-1, false, 10, 0, true)) == "no-assign");
    CHECK(std::string(fl_learn_leg(1, false, -1, 0, false)) == "neg");
    CHECK(std::string(fl_learn_leg(1, false, 10, 12, false)) == "neg");
    // count once simulation
    FlTrip t; int counted = 0; const int64_t after[3] = {10, 0, 0};
    for (int i = 0; i < 3; ++i) { const std::string w = fl_learn_leg(1, t.counted, 10, after[i], i == 2); if (w.empty()) { ++counted; t.counted = true; } else CHECK(w == "later" || w == "done"); }
    CHECK(counted == 1);
}
int main()
{
    t_assigned_first(); t_learn_legs();
    t_free(); t_nearest(); t_skip_revisit(); t_allbusy_nodock(); t_order();
    std::printf("test_unloadpass: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
