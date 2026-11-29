// FILE: tests/test_emergency.cpp
// WHAT: unit checks for mb_emergency.hpp (SOS queue: raise, FIFO assign, clear step, timeout, release, status text).
// RUN: tests\run.ps1 (step test_emergency). DEPENDS ON: mods/MSFleet/mb_emergency.hpp (std headers only).
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "mb_emergency.hpp"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void t_raise()
{
    EmState s;
    bool is_new = false;
    const int a = em_raise(s, 11, 100, 555, 1.0, is_new);
    CHECK(is_new);
    const int b = em_raise(s, 12, 100, 556, 2.0, is_new);
    CHECK(!is_new);
    CHECK(a == b);
    CHECK(s.open.size() == 1);
    CHECK(s.open[0].rocks.size() == 2);
    CHECK(s.open[0].caller == 11);
    const int c = em_raise(s, 13, 200, 557, 3.0, is_new);
    CHECK(is_new);
    CHECK(c != a);
    CHECK(s.open.size() == 2);
    CHECK(s.open[0].sector == 100 && s.open[1].sector == 200);
}

static void t_assign()
{
    EmState s;
    bool is_new = false;
    em_raise(s, 1, 100, 1, 1.0, is_new);
    em_raise(s, 2, 200, 2, 2.0, is_new);
    // groups: grp 5 (ships 8,9) and grp 3 (ship 7); the oldest event gets the lowest group
    std::vector<std::pair<int, std::vector<int>>> groups = {{5, {8, 9}}, {3, {7}}};
    const std::vector<int> got = em_assign(s, groups, 10.0);
    CHECK(got.size() == 2);
    CHECK(s.open[0].grp == 3);
    CHECK(s.open[1].grp == 5);
    CHECK(s.open[1].ships.count(8) == 1 && s.open[1].ships.count(9) == 1);
    CHECK(s.open[0].t_assign == 10.0);
    // a busy group (3) is never offered again; a new event gets only the free group 9
    bool is_new2 = false;
    em_raise(s, 3, 300, 3, 11.0, is_new2);
    std::vector<std::pair<int, std::vector<int>>> again = {{3, {7}}, {9, {20}}};
    const std::vector<int> got2 = em_assign(s, again, 12.0);
    CHECK(got2.size() == 1);
    CHECK(s.open[2].grp == 9);
    CHECK(s.open[0].grp == 3);
}

static void t_no_group()
{
    EmState s;
    bool is_new = false;
    em_raise(s, 1, 100, 1, 1.0, is_new);
    const std::vector<int> got = em_assign(s, {}, 2.0);
    CHECK(got.empty());
    CHECK(s.open[0].grp == 0);
    CHECK(em_text(s) == "Emergency: 1 open, waiting");
}

static void t_clear_step()
{
    EmEvent e;
    CHECK(!em_clear_step(e, true, 0, 5.0, 15.0));
    CHECK(!em_clear_step(e, true, 0, 5.0, 15.0));
    CHECK(em_clear_step(e, true, 0, 5.0, 15.0));
    // an enemy in the scan resets the quiet time
    EmEvent f;
    CHECK(!em_clear_step(f, true, 0, 5.0, 15.0));
    CHECK(!em_clear_step(f, true, 1, 5.0, 15.0));
    CHECK(f.quiet_t == 0.0);
    CHECK(!em_clear_step(f, true, 0, 5.0, 15.0));
    CHECK(!em_clear_step(f, true, 0, 5.0, 15.0));
    // a stale scan (not fresh) also resets
    CHECK(!em_clear_step(f, false, 0, 5.0, 15.0));
    CHECK(f.quiet_t == 0.0);
}

static void t_timeout_release_close()
{
    EmState s;
    bool is_new = false;
    const int id = em_raise(s, 1, 100, 1, 1.0, is_new);
    CHECK(!em_timed_out(s.open[0], 1e9, 600.0));   // queued event never times out
    std::vector<std::pair<int, std::vector<int>>> groups = {{4, {40, 41}}};
    em_assign(s, groups, 100.0);
    CHECK(!em_timed_out(s.open[0], 699.9, 600.0));
    CHECK(em_timed_out(s.open[0], 700.0, 600.0));
    em_release(s, id);
    CHECK(s.open.size() == 1);
    CHECK(s.open[0].grp == 0);
    CHECK(s.open[0].ships.empty());
    CHECK(!em_timed_out(s.open[0], 1e9, 600.0));
    em_close(s, id);
    CHECK(s.open.empty());
}

static void t_text()
{
    EmState s;
    CHECK(em_text(s).empty());
    bool is_new = false;
    em_raise(s, 1, 100, 1, 1.0, is_new);
    em_raise(s, 2, 200, 2, 2.0, is_new);
    std::vector<std::pair<int, std::vector<int>>> groups = {{4, {40}}};
    em_assign(s, groups, 3.0);
    CHECK(em_text(s) == "Emergency: 2 open, group 4 responding");
}

int main()
{
    t_raise();
    t_assign();
    t_no_group();
    t_clear_step();
    t_timeout_release_close();
    t_text();
    std::printf("test_emergency: %d pass, %d fail\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
