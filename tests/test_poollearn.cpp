// FILE: tests/test_poollearn.cpp
// WHAT: unit checks for the learned-rate store in mb_poollearn.hpp (running means, ship cap, estimates, text save/load).
// WHY: these numbers pick the pool rows the fleet works; the checks keep the learning rules fixed. No game needed.
// RUN: tests\run.ps1 (step test_poollearn). Or by hand: cl /nologo /EHsc /std:c++17 /I mods\MSFleet tests\test_poollearn.cpp
// DEPENDS ON: mods/MSFleet/mb_poollearn.hpp (and mb_pool.hpp).
// NOTE: CHECK counts failures and keeps going; the summary line prints the pass and fail counts.
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#include "mb_poollearn.hpp"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void t_trips()
{
    std::map<PlKey, PlStat> m;
    std::map<int, double> cap;
    const PlKey k{1, "nickel", 12};
    pl_record(m, cap, 1, "nickel", 12, 300, 600, false);
    CHECK(std::fabs(m[k].rate - 30) < 1e-9 && m[k].n == 1);
    pl_record(m, cap, 1, "nickel", 12, 600, 600, false);
    CHECK(std::fabs(m[k].rate - 45) < 1e-9 && m[k].n == 2);
    pl_record(m, cap, 1, "nickel", 12, 900, 600, false);
    CHECK(std::fabs(m[k].rate - 60) < 1e-9 && m[k].n == 3);
}

static void t_fifth()
{
    std::map<PlKey, PlStat> m;
    std::map<int, double> cap;
    const PlKey k{1, "nickel", 12};
    pl_record(m, cap, 1, "nickel", 12, 300, 600, false);   // 30
    pl_record(m, cap, 1, "nickel", 12, 600, 600, false);   // 60
    pl_record(m, cap, 1, "nickel", 12, 900, 600, false);   // 90
    pl_record(m, cap, 1, "nickel", 12, 1200, 600, false);  // 120, mean 75, n 4
    const double before = m[k].rate;
    CHECK(std::fabs(before - 75) < 1e-9 && m[k].n == 4);
    pl_record(m, cap, 1, "nickel", 12, 1000, 600, false);  // sample 100
    CHECK(m[k].n == 5);
    CHECK(std::fabs(m[k].rate - 80) < 1e-9);   // plain mean of 30,60,90,120,100
}

static void t_window()
{
    std::map<PlKey, PlStat> m;
    std::map<int, double> cap;
    const PlKey k{1, "nickel", 12};
    for (int i = 1; i <= 10; ++i) pl_record(m, cap, 1, "nickel", 12, 600.0 * i, 600, false);   // rates 60..600
    CHECK(m[k].n == 10 && std::fabs(m[k].rate - 330) < 1e-9);
    pl_record(m, cap, 1, "nickel", 12, 6600, 600, false);   // 11th: 660, drops 60
    CHECK(m[k].n == 10 && m[k].w.size() == 10 && std::fabs(m[k].w.front() - 120) < 1e-9 && std::fabs(m[k].w.back() - 660) < 1e-9);
    CHECK(std::fabs(m[k].rate - 390) < 1e-9);
    std::map<PlKey, PlStat> m2;
    pl_stats_parse(pl_stats_encode(m), m2);
    CHECK(m2[k].w.size() == 10 && std::fabs(m2[k].rate - 390) < 1e-9);
}

static void t_migrate()
{
    std::map<PlKey, PlStat> m;
    pl_stats_parse("49963|titanium|78932|231.98|5|0\n7|nickel|12|60.00|3|1000\n", m);
    const PlStat& a = m[PlKey{49963, "titanium", 78932}];
    CHECK(m.size() == 2 && a.n == 1 && a.w.size() == 1 && std::fabs(a.rate - 231.98) < 1e-9);
    CHECK(std::fabs(m[PlKey{7, "nickel", 12}].cap - 1000) < 1e-9);
    CHECK(pl_stats_encode(m).find("49963|titanium|78932|231.98|1|231.98|0\n") != std::string::npos);   // rewritten new format
    std::map<PlKey, PlStat> m2;
    pl_stats_parse(pl_stats_encode(m), m2);
    const PlKey tk{49963, "titanium", 78932};
    CHECK(m2.size() == 2 && m2[tk].n == 1);
}

static void t_ships_text()
{
    std::map<PlKey, PlStat> m;
    std::map<int, double> cap;
    pl_record(m, cap, 1, "nickel", 12, 300, 600, false);   // 30
    pl_record(m, cap, 1, "nickel", 12, 900, 600, false);   // 90
    pl_record(m, cap, 2, "iron", 5, 600, 600, false);      // 60
    CHECK(pl_ships_text(m) == "1|nickel|12|60.00|2|90.00|600\n2|iron|5|60.00|1|60.00|600\n");
    // learned = samples of assigned ships on the row; estimate falls back to ship avg when no window for the key
    std::vector<PlRow> live{pl_default_row("nickel", 12), pl_default_row("iron", 5)};
    const char* keys[] = {"nickel", "iron"};
    std::map<int, std::pair<int,int>> as{{1, {0, 12}}, {2, {0, 12}}};
    CHECK(pl_real_text(live, {100, 50}, as, m, keys, 2) == "nickel|12|100|2|2\niron|5|50|0|0\n");
    CHECK(std::fabs(pl_ship_estimate(m, 1, "nickel", 99, 0) - 60) < 1e-9);
}

static void t_estimate()
{
    std::map<PlKey, PlStat> m;
    std::map<int, double> cap;
    pl_record(m, cap, 1, "nickel", 12, 300, 600, false);
    pl_record(m, cap, 1, "nickel", 12, 600, 600, false);
    pl_record(m, cap, 1, "nickel", 12, 900, 600, false);   // key rate 60
    pl_record(m, cap, 1, "nickel", 13, 1200, 600, false);  // rate 120, other dock
    CHECK(std::fabs(pl_ship_estimate(m, 1, "nickel", 12, 200) - 60) < 1e-9);
    CHECK(std::fabs(pl_ship_estimate(m, 1, "nickel", 99, 200) - 90) < 1e-9);  // ship avg (60+120)/2
    CHECK(std::fabs(pl_ship_avg(m, 1) - 90) < 1e-9);
    CHECK(std::fabs(pl_ship_estimate(m, 2, "nickel", 12, 200) - 20) < 1e-9);  // unknown ship: fallback cap 200 / 10
    CHECK(std::fabs(pl_ship_avg(m, 2)) < 1e-9);
}

static void t_cap()
{
    std::map<PlKey, PlStat> m;
    std::map<int, double> cap;
    pl_record(m, cap, 3, "nickel", 12, 300, 600, true);
    CHECK(std::fabs(pl_ship_cap(m, 3) - 300) < 1e-9);
    CHECK(std::fabs(cap[3] - 300) < 1e-9);
    pl_record(m, cap, 3, "nickel", 13, 200, 600, true);    // lower full load: cap stays
    CHECK(std::fabs(pl_ship_cap(m, 3) - 300) < 1e-9);
    pl_record(m, cap, 3, "nickel", 13, 400, 600, false);   // not full cargo: cap stays
    CHECK(std::fabs(pl_ship_cap(m, 3) - 300) < 1e-9);
    CHECK(std::fabs(m[PlKey{3, "nickel", 13}].cap - 300) < 1e-9);  // every stat of the ship gets the cap
}

static void t_ignore()
{
    std::map<PlKey, PlStat> m;
    std::map<int, double> cap;
    pl_record(m, cap, 1, "nickel", 12, 0, 600, true);
    pl_record(m, cap, 1, "nickel", 12, 300, 0, true);
    pl_record(m, cap, 1, "nickel", 12, -5, 600, true);
    pl_record(m, cap, 1, "nickel", 12, 300, -1, true);
    CHECK(m.empty());
    CHECK(cap.empty());
}

static void t_trip_secs()
{
    std::map<PlKey, PlStat> m;
    std::map<int, double> cap;
    pl_record(m, cap, 1, "nickel", 12, 300, 100, false);   // rate 180
    pl_record(m, cap, 1, "nickel", 12, 300, 200, false);   // rate 90
    CHECK(pl_ships_text(m) == "1|nickel|12|135.00|2|90.00|150\n");   // avg trip secs (100+200)/2
    std::map<PlKey, PlStat> p;
    pl_stats_parse(pl_stats_encode(m), p);   // parsed stats carry no trip secs
    CHECK(pl_ships_text(p) == "1|nickel|12|135.00|2|90.00|0\n");
}

static void t_text()
{
    std::map<PlKey, PlStat> m;
    std::map<int, double> cap;
    pl_record(m, cap, 1, "nickel", 12, 300, 600, false);
    pl_record(m, cap, 1, "nickel", 12, 600, 600, false);
    pl_record(m, cap, 1, "nickel", 12, 900, 600, false);   // rate 60, n 3
    pl_record(m, cap, 1, "nickel", 13, 1000, 600, true);   // rate 100, cap 1000 for ship 1
    const std::string s = pl_stats_encode(m);

    std::map<PlKey, PlStat> m2;
    pl_stats_parse(s, m2);
    CHECK(m2.size() == m.size());
    bool same = true;
    for (const auto& kv : m) {
        auto it = m2.find(kv.first);
        if (it == m2.end() || std::fabs(it->second.rate - kv.second.rate) > 1e-9 || it->second.n != kv.second.n || std::fabs(it->second.cap - kv.second.cap) > 1e-9)
            same = false;
    }
    CHECK(same);
    CHECK(pl_stats_encode(m2) == s);

    pl_stats_parse("1|nickel|12|60.00|3|1000\nbad line\n2||1|1.00|1|0\n", m2);  // only the first line is valid
    CHECK(m2.size() == 1);
}

int main()
{
    t_trips();
    t_fifth();
    t_window();
    t_migrate();
    t_ships_text();
    t_estimate();
    t_cap();
    t_ignore();
    t_text();
    t_trip_secs();
    std::printf("test_poollearn: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
