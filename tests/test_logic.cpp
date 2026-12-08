// FILE: tests/test_logic.cpp
// WHAT: unit checks for mb_logic.hpp (parsing, command line, belt, fuel, cargo, dock and hull rules) and mb_math.hpp (quaternion, vector, angle). No game needed.
// WHY: these functions decide what the mining loop does; the checks keep their rules fixed.
// RUN: tests\run.ps1 (builds with cl, runs, exit code 0 = all PASS). Or by hand: see run.ps1.
// DEPENDS ON: mods/MSFleet/mb_logic.hpp, mods/MSFleet/mb_math.hpp (mb_math needs <cmath>, included first).
// NOTE: CHECK counts failures and keeps going; the summary line prints the pass and fail counts.
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "mb_logic.hpp"
#include "mb_math.hpp"
#include "mb_registry_logic.hpp"
#include "mb_wd_logic.hpp"
#include "mb_fleetlogic.hpp"
#include "mb_pool.hpp"
#include "mb_poollearn.hpp"

namespace { std::string ss_group_of(int) { return ""; } std::string ss_role_of(int) { return ""; } }

static int g_pass = 0;
static int g_fail = 0;
static const char* g_cur = "";

#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL [%s] %s:%d: %s\n", g_cur, __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b, eps) CHECK(std::fabs((double)(a) - (double)(b)) <= (eps))

// reset the global config state the apply/eff tests touch
static void reset_globals()
{
    g_cfg = Config();
    g_ship_kv.clear();
    g_item_idx.clear();
    g_dock_tags.clear();
    g_ship_names.clear();
    g_fleet_assign.clear();
    g_ss = SsDoc();
}

// ---------- mb_math.hpp ----------

static void t_qmul_identity()
{
    const double id[4] = {1, 0, 0, 0};
    const double b[4] = {0.5, 0.5, 0.5, 0.5};
    double o[4];
    qmul(id, b, o);
    for (int i = 0; i < 4; ++i) CHECK(o[i] == b[i]);
    qmul(b, id, o);
    for (int i = 0; i < 4; ++i) CHECK(o[i] == b[i]);
}

static void t_qconj()
{
    const double a[4] = {1, 2, 3, 4};
    double o[4];
    qconj(a, o);
    CHECK(o[0] == 1 && o[1] == -2 && o[2] == -3 && o[3] == -4);
}

static void t_cross_dot_norm_dist()
{
    const double x[3] = {1, 0, 0}, y[3] = {0, 1, 0};
    double z[3];
    cross3(x, y, z);
    CHECK(z[0] == 0 && z[1] == 0 && z[2] == 1);
    const double p[3] = {1, 2, 3}, q[3] = {4, 5, 6};
    CHECK(dot3(p, q) == 32);
    const double v[3] = {3, 4, 0};
    CHECK(norm3(v) == 5);
    const double a[3] = {1, 1, 1}, b[3] = {4, 5, 1};
    CHECK(dist3(a, b) == 5);
}

static void t_quat_angle()
{
    const double id[4] = {1, 0, 0, 0};
    CHECK(quat_angle_deg(id, id) == 0.0);

    // 90 deg about Z
    const double s = std::sqrt(0.5);
    const double q90[4] = {s, 0, 0, s};
    NEAR(quat_angle_deg(id, q90), 90.0, 1e-6);

    // same rotation with w < 0 (q and -q): short way round, still 90 deg
    const double q90n[4] = {-s, 0, 0, -s};
    NEAR(quat_angle_deg(id, q90n), 90.0, 1e-6);

    // 180 deg about Z
    const double q180[4] = {0, 0, 0, 1};
    NEAR(quat_angle_deg(id, q180), 180.0, 1e-6);
}

static void t_rotvec_zero()
{
    const double id[4] = {1, 0, 0, 0};
    double rv[3];
    rotvec(id, rv);
    CHECK(rv[0] == 0 && rv[1] == 0 && rv[2] == 0);
    const double tiny[4] = {1, 1e-12, 0, 0};
    rotvec(tiny, rv);
    CHECK(rv[0] == 0 && rv[1] == 0 && rv[2] == 0);
}

// ---------- mb_logic.hpp: text and parsing ----------

static void t_trim()
{
    CHECK(trim("  a b \r\n") == "a b");
    CHECK(trim("   ") == "");
    CHECK(trim("") == "");
}

static void t_to_int()
{
    CHECK(to_int("12", 7) == 12);
    CHECK(to_int("x", 7) == 7);
    CHECK(to_int("", 7) == 7);
    CHECK(to_int("99999999999999", 7) == 7);  // out of range -> default
    CHECK(to_int("12abc", 7) == 12);          // ACTUAL: std::stoi reads the leading digits
}

static void t_parse_distance()
{
    CHECK(parse_distance("5km") == 5000.0);
    CHECK(parse_distance("2500m") == 2500.0);
    CHECK(parse_distance("10") == 10.0);
    CHECK(parse_distance(" 5 km ") == 5000.0);
    CHECK(parse_distance("5KM") == 5000.0);
    CHECK(parse_distance("1e3km") == 1000000.0);
    CHECK(parse_distance("0") == 0.0);
    CHECK(parse_distance("") == -1.0);
    CHECK(parse_distance("abc") == -1.0);
    CHECK(parse_distance("-5") == -1.0);
    CHECK(parse_distance("km") == -1.0);
    CHECK(parse_distance("5kmm") == -1.0);
    CHECK(parse_distance("5 x") == -1.0);

    // non-finite results are rejected (review finding 13)
    CHECK(parse_distance("inf") == -1.0);
    CHECK(parse_distance("infkm") == -1.0);
    CHECK(parse_distance("-inf") == -1.0);
    CHECK(parse_distance("nan") == -1.0);
    CHECK(parse_distance("nankm") == -1.0);
    CHECK(parse_distance("1e308km") == -1.0);   // overflows to inf after the km multiply
    // ACTUAL behaviour kept (not changed): hex is accepted through strtod
    CHECK(parse_distance("0x10") == 16.0);
    CHECK(parse_distance("0x10m") == 16.0);
}

static void t_parse_items()
{
    auto a = parse_items("ITEM_A:5,ITEM_B:0");
    CHECK(a.size() == 2);
    CHECK(a[0].first == "ITEM_A" && a[0].second == 5);
    CHECK(a[1].first == "ITEM_B" && a[1].second == 0);

    auto b = parse_items("ITEM_A");                 // no ':' -> amount 0
    CHECK(b.size() == 1 && b[0].first == "ITEM_A" && b[0].second == 0);

    auto c = parse_items("a:1,,b:2,");              // empty segments skipped, order kept
    CHECK(c.size() == 2 && c[0].first == "a" && c[1].first == "b" && c[1].second == 2);

    auto d = parse_items(" a : 3 , b:x ");          // spaces trimmed, bad amount -> 0
    CHECK(d.size() == 2 && d[0].first == "a" && d[0].second == 3 && d[1].first == "b" && d[1].second == 0);

    CHECK(parse_items("").empty());
    CHECK(parse_items(",,").empty());

    auto e = parse_items("a:1:2");                  // ACTUAL: split at the last ':' -> name "a:1", amount 2
    CHECK(e.size() == 1 && e[0].first == "a:1" && e[0].second == 2);
}

static void t_ok_res()
{
    CHECK(ok_res(L"ok"));
    CHECK(ok_res(L"ok: done"));
    CHECK(!ok_res(L"error: ship not found"));
    CHECK(!ok_res(L""));
    CHECK(!ok_res(L"Ok"));                          // case-sensitive
}

// ---------- mb_logic.hpp: config apply and eff_cfg ----------

static void t_apply_kv_empty_keeps_old()
{
    reset_globals();
    Config c;
    c.amount = 7;
    c.resource = "keep";
    std::map<std::string, std::string> kv = {{"amount", ""}, {"resource", ""}};
    apply_kv(c, kv, false);
    CHECK(c.amount == 7);
    CHECK(c.resource == "keep");
}

static void t_apply_kv_dock_per_ship()
{
    Config c;
    c.dock_name_filter = "Old Station";
    std::map<std::string, std::string> kv = {{"dock_id", "123"}};
    apply_kv(c, kv, true);                          // per_ship: inherited filter cleared so the id wins
    CHECK(c.dock_id == 123);
    CHECK(c.dock_name_filter.empty());

    Config g;
    g.dock_name_filter = "Old Station";
    apply_kv(g, kv, false);                         // global: filter kept
    CHECK(g.dock_id == 123);
    CHECK(g.dock_name_filter == "Old Station");

    Config n;
    std::map<std::string, std::string> kvn = {{"dock_id", "Station Alpha"}};
    apply_kv(n, kvn, false);                        // non-digit = name, not id
    CHECK(n.dock_id == 0);
    CHECK(n.dock_id_name == "Station Alpha");
}

static void t_apply_kv_items_empty_clears()
{
    reset_globals();
    g_cfg.resource = "old";
    g_ship_kv[5] = {{"items", ""}};
    Config c = eff_cfg(5);
    CHECK(c.has_items);
    CHECK(c.items.empty());
    CHECK(c.resource.empty());
    CHECK(c.amount == 0);
}

static void t_dock_lists()
{
    reset_globals();
    CHECK(split_csv(" 1, ,2 ,") == (std::vector<std::string>{"1", "2"}));
    CHECK(dock_list("1, 2,,x,0,3") == (std::vector<int>{1, 2, 3}));
    g_cfg.ore_docks[2] = {9};
    g_ship_kv[5] = {{"unload_docks_cobalt", "5,6"}, {"refuel_docks", "7"}};
    Config c = eff_cfg(5);
    CHECK((c.ore_docks[2] == std::vector<int>{5, 6}));
    CHECK((c.refuel_docks == std::vector<int>{7}));
    CHECK(c.ore_docks[0].empty());
    g_ship_kv[5] = {{"unload_docks_cobalt", ""}};          // present but empty clears the list
    c = eff_cfg(5);
    CHECK(c.ore_docks[2].empty());
    CHECK((eff_cfg(6).ore_docks[2] == std::vector<int>{9})); // other ship keeps the global list
}

static void t_eff_cfg_items_row()
{
    reset_globals();
    g_ship_kv[7] = {{"items", "ITEM_A:4,ITEM_B:9"}};
    g_item_idx[7] = 1;
    Config c = eff_cfg(7);
    CHECK(c.resource == "ITEM_B" && c.amount == 9);

    g_item_idx[7] = 9;                              // out of range -> row 0
    c = eff_cfg(7);
    CHECK(c.resource == "ITEM_A" && c.amount == 4);

    g_item_idx[7] = -1;                             // negative -> row 0
    c = eff_cfg(7);
    CHECK(c.resource == "ITEM_A" && c.amount == 4);
}

static void t_eff_cfg_does_not_touch_global()
{
    reset_globals();
    g_cfg.amount = 3;
    g_ship_kv[9] = {{"amount", "50"}, {"items", "X:1"}};
    Config c = eff_cfg(9);
    CHECK(c.resource == "X" && c.amount == 1);
    CHECK(g_cfg.amount == 3);                       // global unchanged
    CHECK(!g_cfg.has_items);
    Config other = eff_cfg(10);                     // no section: plain global copy
    CHECK(other.amount == 3);
}

// ---------- mb_logic.hpp: command line ----------

static void t_parse_cmd_line()
{
    int seq = -1, sid = -1;
    std::string cmd;
    CHECK(parse_cmd_line("123|41529|start", seq, sid, cmd));
    CHECK(seq == 123 && sid == 41529 && cmd == "start");

    CHECK(parse_cmd_line("1730000123456|41529|stop", seq, sid, cmd));   // 13-digit ms epoch: last 9 kept
    CHECK(seq == 123456);

    CHECK(parse_cmd_line("1|2|  dock  ", seq, sid, cmd));               // cmd trimmed
    CHECK(cmd == "dock");

    CHECK(parse_cmd_line("1|2|a|b", seq, sid, cmd));                    // ACTUAL: cmd keeps later pipes
    CHECK(cmd == "a|b");

    CHECK(!parse_cmd_line("", seq, sid, cmd));
    CHECK(!parse_cmd_line("1|2", seq, sid, cmd));                       // one pipe
    CHECK(!parse_cmd_line("x|2|cmd", seq, sid, cmd));                   // seq not digits
    CHECK(!parse_cmd_line("-1|2|cmd", seq, sid, cmd));                  // sign not allowed
    CHECK(!parse_cmd_line("|2|cmd", seq, sid, cmd));                    // empty seq
    CHECK(!parse_cmd_line("1||cmd", seq, sid, cmd));                    // empty ship
    CHECK(!parse_cmd_line("1|-2|cmd", seq, sid, cmd));                  // ship not digits
    CHECK(!parse_cmd_line("1|2|", seq, sid, cmd));                      // empty cmd
    CHECK(!parse_cmd_line("1|2|   ", seq, sid, cmd));                   // blank cmd
}

static void t_cmd_seq_is_new()
{
    CHECK(cmd_seq_is_new(5, 4));
    CHECK(!cmd_seq_is_new(5, 5));
    CHECK(cmd_seq_is_new(0, 999999999));            // wrap-around is still new
}

// ---------- mb_logic.hpp: belt and warp ----------

static void t_belt()
{
    CHECK(belt_off(""));
    CHECK(belt_off("none"));
    CHECK(!belt_off("auto"));
    CHECK(!belt_off("1008"));

    CHECK(belt_want("1008") == 1008);
    CHECK(belt_want("auto") == 0);
    CHECK(belt_want("") == 0);
    CHECK(belt_want("none") == 0);
    CHECK(belt_want("12a") == 0);
    CHECK(belt_want("-5") == 0);

    CHECK(belt_score(5, 5, 5, 100.0) == -2.0);      // wanted wins over current
    CHECK(belt_score(3, 0, 3, 250.0) == -1.0);      // current sector
    CHECK(belt_score(7, 0, 3, 250.0) == 250.0);     // other: distance
}

static void t_csq()
{
    const int64_t a[3] = {0, 0, 0}, b[3] = {1, 2, 2};
    CHECK(csq(a, b) == 9.0);
    CHECK(csq(b, a) == 9.0);
}

static void t_sector_contains()
{
    const int64_t c[3] = {0, 0, 0}, he[3] = {2, 2, 2};
    const int64_t in1[3] = {2, -2, 0}, edge[3] = {-2, 2, 2};
    const int64_t out1[3] = {3, 0, 0}, out2[3] = {0, 0, -3};
    CHECK(sector_contains(c, he, in1));
    CHECK(sector_contains(c, he, edge));            // box edge is inside
    CHECK(!sector_contains(c, he, out1));
    CHECK(!sector_contains(c, he, out2));
}

static void t_warp_fuel()
{
    CHECK(warp_fuel_need(0.0) == 0);
    CHECK(warp_fuel_need(1.0) == 2);                // 2.048 km -> 1 item, x2 round trip
    CHECK(warp_fuel_need(25.0) == 4);               // 51.2 km -> 2 items, x2
    CHECK(warp_fuel_need(100.0) == 10);             // 204.8 km -> 5 items, x2

    CHECK(warp_fuel_ok(true, 25.0, 0, 4));          // same system: need 4 <= drive 4
    CHECK(!warp_fuel_ok(true, 25.0, 0, 3));
    CHECK(warp_fuel_ok(false, 9999.0, 5, 10));      // other system: 2 * jump_cost <= drive, distance ignored
    CHECK(!warp_fuel_ok(false, 0.0, 5, 9));
    CHECK(warp_drive_pick(true, 100, 300) == 100);  // getter >0 wins
    CHECK(warp_drive_pick(true, 0, 300) == 300);    // getter 0 (miner: fuel in cargo) -> cargo count
    CHECK(warp_drive_pick(false, -1, 300) == 300);  // getter failed -> cargo count
    CHECK(warp_drive_pick(true, 0, 0) == 0);        // both empty -> 0
    CHECK(warp_drive_pick(false, -1, -1) == -1);    // both unreadable -> -1
    CHECK(warp_has_drive_pick(100) == 1); CHECK(warp_has_drive_pick(0) == -1); CHECK(warp_has_drive_pick(-1) == -1);   // 0 never returned (ambiguous)
}

// ---------- mb_logic.hpp: rules ----------

static void t_cargo_pct()
{
    CHECK(cargo_pct_calc(10, 2, 0) == 0);
    CHECK(cargo_pct_calc(2, 2, 0) == 0);            // no items used: 0 even with no base
    CHECK(cargo_pct_calc(10, 2, 4) == 50);          // 4 / 8
    CHECK(cargo_pct_calc(10, 2, 8) == 100);
    CHECK(cargo_pct_calc(10, 2, 9) == 100);         // clamped
    CHECK(cargo_pct_calc(10, 0, 1) == 10);
    CHECK(cargo_pct_calc(2, 2, 1) == -1);           // no free slot base
    CHECK(cargo_pct_calc(2, 3, 1) == -1);
}

static void t_fuel_low()
{
    FuelCfg f;
    f.threshold = 300;
    CHECK(fuel_low(f, 299));
    CHECK(!fuel_low(f, 300));
    CHECK(fuel_low(f, 0));
    CHECK(!fuel_low(f, -1));                        // unreadable: never low
}

// WHY: st_hold refuel waits only for dock_fuel_idx(...). A warp-only dock must serve warp alone, so deuterium (on, low) cannot hold the ship.
static void t_refuel_hold_served()
{
    Config c;
    c.fuel[2].on = 1;                                       // deuterium enabled and below target
    std::vector<DockTag> tags(1);
    tags[0].id = 7; tags[0].refuel = true; tags[0].fuel = FUEL_BIT[1];   // [REFUEL][WARP] dock
    CHECK((dock_fuel_idx(c, tags, 7) == std::vector<int>{1}));           // warp only
    CHECK((dock_fuel_idx(c, tags, 7, 1 << 1) == std::vector<int>{}));    // warp vetoed on this ship -> nothing served
    CHECK((dock_fuel_idx(c, tags, 9) == std::vector<int>{0, 1, 2}));     // untagged dock: all enabled fuels (old rule)
}

static void t_got_delta()
{
    CHECK(got_delta(10, 4) == 6);
    CHECK(got_delta(4, 10) == 0);
    CHECK(got_delta(5, 5) == 0);
}

static void t_row_done()
{
    CHECK(!row_done(0, 1000));                      // amount 0 = unlimited
    CHECK(!row_done(5, 4));
    CHECK(row_done(5, 5));
    CHECK(row_done(5, 6));
}

static void t_item_next()
{
    bool w = true;
    CHECK(item_next(0, 3, w) == 1 && !w);
    CHECK(item_next(2, 3, w) == 0 && w);            // passed last row: wrap
    CHECK(item_next(0, 1, w) == 0 && w);
}

static void t_collect_verdict()
{
    CHECK(collect_verdict(0, 1, 1) == COL_DONE);
    CHECK(collect_verdict(3, 1, 1) == COL_WAIT);
    CHECK(collect_verdict(3, 30, 0) == COL_GIVEUP);
    CHECK(collect_verdict(3, 5, 8) == COL_GIVEUP);
    CHECK(collect_verdict(0, 99, 99) == COL_DONE);
}

static void t_sweep()
{
    CHECK(sweep_nearest({5, 2, 9}, {0, 0, 0}) == 1);
    CHECK(sweep_nearest({5, 2, 9}, {0, 1, 0}) == 0);
    CHECK(sweep_nearest({1}, {1}) == -1);
    CHECK(sweep_nearest({}, {}) == -1);
    CHECK(sweep_fly_back(true, 4096) == true);
    CHECK(sweep_fly_back(true, 4097) == false);
    CHECK(sweep_fly_back(false, 1) == false);
}

static void t_ore_scan_due()
{
    CHECK(ore_scan_due(true, 1000, 1001, 60000) == true);     // forced
    CHECK(ore_scan_due(false, 0, 5, 60000) == true);          // never run
    CHECK(ore_scan_due(false, 1000, 60999, 60000) == false);  // within the period
    CHECK(ore_scan_due(false, 1000, 61000, 60000) == true);   // period passed
}

static void t_idle_limit()
{
    CHECK(idle_limit(5, true) == 30.0);      // rock alive: at least IDLE_ROCK_MIN_S
    CHECK(idle_limit(45, true) == 45.0);     // longer setting kept
    CHECK(idle_limit(5, false) == 5.0);      // rock gone: idle_seconds as set
    CHECK(idle_limit(0, true) == 0.0);       // 0 = off
}

static void t_hull_dropped()
{
    CHECK(!hull_dropped(-1, 0));                    // no baseline: never a drop
    CHECK(hull_dropped(350, 320));
    CHECK(!hull_dropped(350, 350));
    CHECK(!hull_dropped(350, 351));
    CHECK(!hull_dropped(0, 0));
}

static void t_dead_scan()
{
    CHECK(SHIP_DEAD_SCANS == 2);
    int n = 0;
    n = dead_scan_next(n, true);  CHECK(n == 1 && !dead_confirmed(n));   // one signal: not destroyed yet
    n = dead_scan_next(n, false); CHECK(n == 0 && !dead_confirmed(n));   // transient: reset
    n = dead_scan_next(n, true);  CHECK(!dead_confirmed(n));
    n = dead_scan_next(n, true);  CHECK(n == 2 && dead_confirmed(n));    // two in a row: destroyed
    n = dead_scan_next(n, true);  CHECK(dead_confirmed(n));              // stays destroyed while the signal lasts
}

static void t_dock_limit_giveup()
{
    CHECK(MINE_DOCK_RETRIES == 10);
    CHECK(!dock_limit_giveup(9));
    CHECK(dock_limit_giveup(10));
    CHECK(dock_limit_giveup(11));
}

static void t_loop_guards()
{
    // no-yield skip after 3 visits, rock lost HALT at 5, idle poll HALT at 12, dwait cap at 900 s, fuel floor
    CHECK(!noy_skip_now(2));
    CHECK(noy_skip_now(3));
    CHECK(rock_claim_live(true, false));
    CHECK(!rock_claim_live(true, true));
    CHECK(!rock_claim_live(false, false));
    CHECK(!rock_lost_halt(4));
    CHECK(rock_lost_halt(5));
    CHECK(!nr_wipe_due(11) && nr_wipe_due(12) && !nr_wipe_due(0) && nr_wipe_due(24));
    CHECK(NR_RETRY_PAUSE_S == 60.0);
    CHECK(nr_hop_mode(false, true, true) == 0 && nr_hop_mode(true, false, false) == 0 && nr_hop_mode(true, false, true) == 1 && nr_hop_mode(true, true, true) == 2);
    CHECK(belt_cand_ok(true, true, 0) == false && belt_cand_ok(false, true, 3) == true);
    CHECK(belt_cand_ok(true, false, -1) == true && belt_cand_ok(false, false, -1) == false);
    {
        std::vector<SecCount> v = { {2213, L"Asteroid Field", 0}, {2215, L"Asteroid Field", 0}, {2225, L"Asteroid Field", 64, true}, {1, L"A", 1}, {2, L"B", 2}, {3, L"C", 3} };
        CHECK(no_ore_text(v, 4, 60) == L"no sector has the ore (rocks: Asteroid Field 2213 0, Asteroid Field 2215 0, Asteroid Field 2225 64+, A 1 1, +2 more); searching again in 60 s");
        CHECK(no_ore_text({}, 4, 60) == L"no sector has the ore (rocks: ); searching again in 60 s");
        CHECK(search_line(L"ITEM_Silica", 2213, L"AF", 0, -1, -1, L"skip") == L"SEARCH sector=2213 'AF' ore=ITEM_Silica reg=0 loaded=- nearest=- verdict=skip");
        CHECK(search_line(L"X", 1, L"a", 5, 0, 120, L"c").find(L" DISAGREE") != std::wstring::npos);
        CHECK(search_line(L"X", 1, L"a", 5, 3, 120, L"c").find(L"DISAGREE") == std::wstring::npos);
        CHECK(search_line(L"X", 1, L"a", -1, 0, -1, L"c").find(L"DISAGREE") == std::wstring::npos);
        CHECK(search_line(L"X", 1, L"a", 64, 0, 5, L"c", true).find(L"reg=64+") != std::wstring::npos);
        CHECK(search_line(L"X", 1, L"a", 64, 0, 5, L"c").find(L"reg=64 ") != std::wstring::npos);
    }
    // drive tank: validated only after a warp left the getter lower; the trigger adds it only then
    CHECK(!warp_tank_validate(false, 100, 100) && !warp_tank_validate(false, 100, 101) && warp_tank_validate(false, 100, 85));
    CHECK(!warp_tank_validate(false, -1, 85) && !warp_tank_validate(false, 100, -1) && warp_tank_validate(true, 100, 100));
    CHECK(warp_trigger_fuel(false, 10, 100) == 10 && warp_trigger_fuel(true, 10, 100) == 110 && warp_trigger_fuel(true, 10, -1) == 10 && warp_trigger_fuel(true, -1, 100) == -1);
    CHECK(MINE_DWAIT_MAX_S == 900.0);
    CHECK(!dwait_halt(900.0));
    CHECK(dwait_halt(900.5));
    CHECK(dwait_requeue_start(30.0, 10.0) == 20.0);
    CHECK(dwait_requeue_start(30.0, 30.0) == 0.0);
    CHECK(dwait_requeue_start(30.0, 45.0) < 0.0);
    // every rock in range skipped: a rock exists ignoring the skip list but none with it
    CHECK(all_rocks_skipped(true, false));
    CHECK(!all_rocks_skipped(true, true));
    // belt leave: never while a rock of the ore is in the sector (even soft-hidden); only after the empty limit
    CHECK(!fl_belt_leave_ok(true, 99.0, 10.0));
    CHECK(!fl_belt_leave_ok(true, 0.0, 10.0));
    CHECK(!fl_belt_leave_ok(false, 9.9, 10.0));
    CHECK(fl_belt_leave_ok(false, 10.0, 10.0));
    // path-skipped rocks: one retry per ttl (list non-empty and retry stamp old or never)
    CHECK(fl_skip_retry_due(true, 1e18, 300000.0));
    CHECK(fl_skip_retry_due(true, 300000.0, 300000.0));
    CHECK(!fl_skip_retry_due(true, 299999.0, 300000.0));
    CHECK(!fl_skip_retry_due(false, 1e18, 300000.0));
    CHECK(!all_rocks_skipped(false, false));
    CHECK(fuel_amount_floor(100, 300) == 300);
    CHECK(fuel_amount_floor(500, 300) == 500);
    CHECK(fuel_amount_floor(0, 0) == 0);
}

static void t_rock_depleted()
{
    // before the first ore of a rock: never (the no-yield watchdog applies)
    CHECK(!rock_depleted(0, 0.0, true, false));
    CHECK(!rock_depleted(0, 60.0, true, false));
    // after ore: 5 s with no ore = depleted, less = not yet
    CHECK(rock_depleted(1, DEPLETE_S, true, false));
    CHECK(rock_depleted(8500, 9.0, true, false));
    CHECK(!rock_depleted(8500, DEPLETE_S - 0.1, true, false));
    // cargo full: no (the cargo-full rule takes it); laser off: no
    CHECK(!rock_depleted(8500, 30.0, true, true));
    CHECK(!rock_depleted(8500, 30.0, false, false));
    CHECK(DEPLETE_S == 5.0);
}

static void t_setting_clamp()
{
    const SettingBound* idle = find_setting_bound("idle_seconds");
    CHECK(idle != nullptr);
    CHECK(find_setting_bound("no_such_key") == nullptr);
    double o = -1.0;
    CHECK(clamp_setting(*idle, 10, o) && o == 30.0);       // below min -> min
    CHECK(clamp_setting(*idle, 9999, o) && o == 3600.0);   // above max -> max
    CHECK(!clamp_setting(*idle, 0, o) && o == 0.0);        // 0 = off, allowed and kept
    CHECK(!clamp_setting(*idle, 45, o) && o == 45.0);      // in range untouched
    const SettingBound* att = find_setting_bound("max_attempts");   // no off value: 0 -> min 1
    CHECK(att != nullptr);
    CHECK(clamp_setting(*att, 0, o) && o == 1.0);
    CHECK(clamp_setting(*att, 11, o) && o == 10.0);

    // clamp_kv: out of range clamped (one msg each), 0 = off kept, empty and unparsable left alone
    std::map<std::string, std::string> kv = {
        {"idle_seconds", "10"}, {"dock_hold_limit", "0"}, {"radius", "500km"}, {"max_radius", "0"},
        {"mining_distance", "abc"}, {"warp_range", ""}, {"fuel_warp_amount", "9000"}, {"warp_trip_km", "500"}};
    std::vector<std::string> msgs;
    clamp_kv(kv, msgs);
    CHECK(kv["idle_seconds"] == "30");
    CHECK(kv["dock_hold_limit"] == "0");
    CHECK(kv["radius"] == "100000m");
    CHECK(kv["max_radius"] == "0");
    CHECK(kv["mining_distance"] == "abc");
    CHECK(kv["warp_range"] == "");
    CHECK(kv["fuel_warp_amount"] == "5000");
    CHECK(kv["warp_trip_km"] == "100");
    CHECK(msgs.size() == 4);
    // warp_range below its min: 500 m -> 1000 m
    std::map<std::string, std::string> kv2 = {{"warp_range", "500"}};
    std::vector<std::string> m2;
    clamp_kv(kv2, m2);
    CHECK(kv2["warp_range"] == "1000m");
    CHECK(m2.size() == 1);
    CHECK(parse_distance(kv["radius"]) == 100000.0);
}

static void t_unload_chain_more()
{
    CHECK(unload_chain_more(-1, 5));
    CHECK(unload_chain_more(5, 3));
    CHECK(!unload_chain_more(5, 5));
    CHECK(!unload_chain_more(5, 0));
    CHECK(!unload_chain_more(-1, 0));
}

static void t_unload_leftover_keep()
{
    CHECK(unload_leftover_keep(4, true));
    CHECK(unload_leftover_keep(10, true));
    CHECK(!unload_leftover_keep(11, true));
    CHECK(!unload_leftover_keep(4, false));
    CHECK(!unload_leftover_keep(-1, true));
}

static void t_unload_cand()
{
    // ore 0 cargo+docks, 1 cargo+docks, 2 cargo no docks, 3 docks only, 5 cargo+docks, 6 none
    const std::vector<bool> cargo = {true, true, true, false, false, true, false};
    const std::vector<bool> docks = {true, true, false, true, false, true, false};
    const std::vector<int> got = unload_cand(cargo, docks);
    CHECK(got.size() == 3 && got[0] == 0 && got[1] == 1 && got[2] == 5);
    // silica (5) in cargo, waterice (4) has docks but is not in cargo: waterice is never a candidate
    const std::vector<bool> in1 = {false, false, false, false, false, true, false};
    const std::vector<bool> dk1 = {false, false, false, false, true, true, false};
    const std::vector<int> got1 = unload_cand(in1, dk1);
    CHECK(got1.size() == 1 && got1[0] == 5);
    CHECK(unload_cand(std::vector<bool>(7, false), docks).empty());
}

static void t_unload_misc()
{
    const std::vector<int> got = unload_misc_ores({true, false, true, false, false, false, false}, {false, false, true, false, false, false, false});
    CHECK(got.size() == 1 && got[0] == 0);
    CHECK(unload_misc_ores(std::vector<bool>(7, false), std::vector<bool>(7, false)).empty());
    CHECK(unload_misc_trip(0, 1, 0, true));
    CHECK(unload_misc_trip(0, 0, 2, true));
    CHECK(!unload_misc_trip(1, 1, 0, true));
    CHECK(!unload_misc_trip(0, 1, 0, false));
    CHECK(!unload_misc_trip(0, 0, 0, true));
}

static void t_refuel_stalled()
{
    CHECK(!refuel_stalled(true, 60, 10.0, 10, 60.0));   // all delivered
    CHECK(!refuel_stalled(false, 0, 10.0, 10, 60.0));   // idle off
    CHECK(!refuel_stalled(false, 60, 9.0, 10, 60.0));   // before wait
    CHECK(!refuel_stalled(false, 60, 10.0, 10, 59.0));  // not idle long enough
    CHECK(refuel_stalled(false, 60, 10.0, 10, 60.0));   // all true, boundaries included
}

static void t_mine_radius()
{
    Config c;
    c.belt = "none";   // belt mode caps the radius, see below
    c.radius = "";
    CHECK(mine_radius_m(c) == -1.0);                // unset = unlimited
    c.radius = "5km";
    CHECK(mine_radius_m(c) == 5000.0);
    c.radius = "10km";
    c.max_radius = "2km";
    CHECK(mine_radius_m(c) == 10000.0);             // max_radius no longer clamps
    Config d; CHECK(d.radius == "0");
    c.radius = "0";
    CHECK(mine_radius_m(c) == -1.0);
    c.radius = "abc";
    CHECK(mine_radius_m(c) == -1.0);
    c.radius = "nan";
    CHECK(mine_radius_m(c) == -1.0);
    c.belt = "auto";                                // belt mode: rocks beyond 50 km count as none (warp instead)
    c.radius = "";
    CHECK(mine_radius_m(c) == MINE_BELT_NEAR_M);
    c.radius = "5km";
    CHECK(mine_radius_m(c) == 5000.0);
    c.radius = "200km";
    CHECK(mine_radius_m(c) == MINE_BELT_NEAR_M);
    c.warp_range = "20km";
    CHECK(mine_radius_m(c) == 20000.0);              // own warp range caps the radius
    c.radius = "";
    CHECK(mine_radius_m(c) == 20000.0);
    c.warp_range = "bad";
    CHECK(mine_radius_m(c) == MINE_BELT_NEAR_M);    // bad = default 50 km
}

static void t_station()
{
    CHECK(station_destroyable("BP_StationObject_C", "BP_StationObject_C"));
    CHECK(!station_destroyable("BP_AllyStationObject_C", "BP_StationObject_C"));
    CHECK(!station_destroyable("BP_AbandonedStationObject_01_C", "BP_StationObject_C"));
    CHECK(!station_destroyable("BPO_TradingOutpost_01_C", "BP_StationObject_C"));
    CHECK(!station_destroyable("", "BP_StationObject_C"));
    CHECK(!station_destroyable("BP_StationObject_C", ""));
    CHECK(station_row(7, "My|Base\n", "BP_StationObject_C", 3, "BP_StationObject_C") == "7|My Base |BP_StationObject_C|3|1");
    CHECK(station_row(8, "Outpost", "BP_AllyStationObject_C", 2, "BP_StationObject_C") == "8|Outpost|BP_AllyStationObject_C|2|0");
    auto dtxt = [](const RowObj& r) { std::string o; for (const char* k : {"id", "name", "obj", "class", "display", "sid", "sname", "kind"}) { std::string v; rv_str_get(r, k, v); o += (o.empty() ? "" : "|") + v; } return o; };
    CHECK(dtxt(fl_dock_row(5, "Dock A", "Dock_C_1", "BP_Dock_C", "Dock A", 12, "Home")) == "5|Dock A|Dock_C_1|BP_Dock_C|Dock A|12|Home|-1");
    CHECK(dtxt(fl_dock_row(5, "Dock A", "Dock_C_1", "BP_Dock_C", "Dock A", -1, "x")) == "5|Dock A|Dock_C_1|BP_Dock_C|Dock A|-1||-1");
    CHECK(dtxt(fl_dock_row(5, "", "o", "c", "", 0, "")) == "5||o|c||-1||-1");
    CHECK(dtxt(fl_dock_row(1, "n", "o", "c", "d", 3, "Ba|se\r\nX")) == "1|n|o|c|d|3|Ba se  X|-1");
    CHECK(dtxt(fl_dock_row(1, "a|b", "o", "c", "d", 3, "S")) == "1|a|b|o|c|d|3|S|-1");
    CHECK(dtxt(fl_dock_row(9, "N", "O", "C", "D", 4, "S")).rfind("9|N|O|C|D|", 0) == 0);
    CHECK(dtxt(fl_dock_row(9, "N", "O", "C", "D", 4, "S")).find('\n') == std::string::npos);
    CHECK(dtxt(fl_dock_row(5, "D", "o", "c", "d", 4, "")) == "5|D|o|c|d|4||-1");
    CHECK(parse_station_id("123") == 123);
    CHECK(parse_station_id("") == 0);
    CHECK(parse_station_id("0") == 0);
    CHECK(parse_station_id("12a") == 0);
    CHECK(parse_station_id("-5") == 0);
    CHECK(parse_station_id("1234567890") == 0);
}

// ---------- dock network (mb_logic.hpp, net_*) ----------

static void t_net_free_go()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    const NetVerdict v = net_pick(d, s, t, 10, P_UNLOAD, NetReq(), {1}, 0, 5.0);
    CHECK(v.k == NetVerdict::GO && v.dock == 1);
    CHECK(d[1].resv == 10 && d[1].why == P_UNLOAD && d[1].since == 5.0);
    CHECK(s[10].ticket == 0 && s[10].waits_dock == 0);
}

static void t_net_busy_wait()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    d[1].occ = 7;
    const NetVerdict v = net_pick(d, s, t, 11, P_UNLOAD, NetReq(), {1}, 0, 6.0);
    CHECK(v.k == NetVerdict::WAIT && v.dock == 1 && v.holder == 7 && v.reason == NR_WAIT_BUSY);
    CHECK(s[11].ticket == 1 && s[11].waits_dock == 1 && s[11].blocked_by == 7);
    CHECK(d[1].queue.size() == 1 && d[1].queue[0] == 11);
}

static void t_net_second_dock()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    d[1].occ = 7;
    const NetVerdict v = net_pick(d, s, t, 12, P_UNLOAD, NetReq(), {1, 2}, 0, 0);
    CHECK(v.k == NetVerdict::GO && v.dock == 2 && d[2].resv == 12);
    const NetVerdict f = net_pick(d, s, t, 13, P_PICK, NetReq(), {1}, 2, 0);   // fixed dock 2 is busy now
    CHECK(f.k == NetVerdict::WAIT && f.dock == 2 && f.holder == 0 && f.reason == NR_WAIT_QUEUE);   // holder = occupant only; 12 holds a reservation
}

static void t_net_fifo()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    d[1].occ = 7;
    net_pick(d, s, t, 11, P_UNLOAD, NetReq(), {1}, 0, 1);
    net_pick(d, s, t, 12, P_UNLOAD, NetReq(), {1}, 0, 2);
    CHECK(s[11].ticket == 1 && s[12].ticket == 2);
    CHECK(d[1].queue.size() == 2 && d[1].queue[0] == 11);
    d[1].occ = 0;                                                    // dock freed
    const NetVerdict nw = net_pick(d, s, t, 13, P_UNLOAD, NetReq(), {1}, 0, 3);  // newcomer must not jump the queue
    CHECK(nw.k == NetVerdict::WAIT && nw.reason == NR_WAIT_QUEUE && s[13].ticket == 3);
    net_grant_tick(d, s, 4);
    CHECK(d[1].resv == 11 && s[11].granted && d[1].queue.size() == 2 && d[1].queue[0] == 12);
    const NetVerdict w12 = net_pick(d, s, t, 12, P_UNLOAD, NetReq(), {1}, 0, 5);
    CHECK(w12.k == NetVerdict::WAIT && w12.reason == NR_WAIT_QUEUE);
    const NetVerdict g11 = net_pick(d, s, t, 11, P_UNLOAD, NetReq(), {1}, 0, 6);
    CHECK(g11.k == NetVerdict::GO && d[1].resv == 11 && !s[11].granted);
    net_release_ship(d, s, 11);                                     // 11 done
    net_grant_tick(d, s, 7);
    CHECK(d[1].resv == 12 && s[12].granted);
}

static void t_net_go_drops_other_grant()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    d[2].resv = 10;                                                 // granted dock 2 earlier
    const NetVerdict v = net_pick(d, s, t, 10, P_UNLOAD, NetReq(), {1, 2}, 0, 0);
    CHECK(v.k == NetVerdict::GO && v.dock == 1);
    CHECK(d[1].resv == 10 && d[2].resv == 0);
}

static void t_net_self_occupant()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    d[1].occ = 5;                                                   // ship 5 is docked at dock 1
    const NetVerdict v = net_pick(d, s, t, 5, P_UNLOAD, NetReq(), {1}, 0, 0);
    CHECK(v.k == NetVerdict::GO && v.dock == 1 && d[1].resv == 5);
    CHECK(d[1].queue.empty() && s[5].waits_dock == 0 && s[5].ticket == 0);

    // full dock the ship sits at: not a candidate, so it waits but never queues for its own dock
    std::map<int, NetDock> d2; std::map<int, NetShip> s2; long t2 = 0;
    d2[1].occ = 7; d2[1].full = true;
    const NetVerdict w = net_pick(d2, s2, t2, 7, P_UNLOAD, NetReq(), {1}, 0, 0);
    CHECK(w.k == NetVerdict::WAIT && w.holder == 0 && w.holder != 7);
    CHECK(d2[1].queue.empty());
}

static void t_net_queue_never_occupant()
{
    // ship 9 occupies dock 1 but is still in its queue (stale): reconcile removes it and clears its wait
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    d[1].occ = 9; d[1].queue = {9, 11};
    s[9].sid = 9; s[9].wanted = {1}; s[9].ticket = 1; s[9].waits_dock = 1; s[9].blocked_by = 9;
    s[11].sid = 11; s[11].wanted = {1}; s[11].ticket = 2; s[11].waits_dock = 1; s[11].blocked_by = 9;
    net_reconcile(d, s, std::map<int, int>{{1, 9}}, std::map<int, int>{{9, 1}, {11, 0}}, std::set<int>{1});
    CHECK(d[1].queue.size() == 1 && d[1].queue[0] == 11);
    CHECK(s[9].waits_dock == 0 && s[9].ticket == 0 && s[9].blocked_by == 0);
    CHECK(s[11].blocked_by == 9);                                   // holder of 11's dock is 9, not 11
    CHECK(s[9].blocked_by != 9 && s[11].blocked_by != 11);
}

static void t_net_blocked_by_never_self()
{
    // a stored self-block (stale) is cleared by reconcile
    std::map<int, NetDock> d; std::map<int, NetShip> s;
    d[1].exists = true;
    s[11].sid = 11; s[11].blocked_by = 11; s[11].waits_dock = 0;
    net_reconcile(d, s, std::map<int, int>{}, std::map<int, int>{{11, 0}}, std::set<int>{1});
    CHECK(s[11].blocked_by == 0);
}

static void t_net_not_configured()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    const NetVerdict v = net_pick(d, s, t, 10, P_UNLOAD, NetReq(), {}, 0, 0);
    CHECK(v.k == NetVerdict::ERR && v.reason == NR_NOT_CONFIGURED);
}

static void t_net_dock_gone()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    d[1].exists = false;
    const NetVerdict v = net_pick(d, s, t, 10, P_UNLOAD, NetReq(), {1}, 0, 0);
    CHECK(v.k == NetVerdict::ERR && v.reason == NR_DOCK_GONE);
}

static void t_net_full()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    d[1].full = true;
    const NetVerdict v = net_pick(d, s, t, 10, P_UNLOAD, NetReq(), {1, 2}, 0, 0);
    CHECK(v.k == NetVerdict::GO && v.dock == 2);

    std::map<int, NetDock> d2; std::map<int, NetShip> s2;
    d2[1].full = true;
    const NetVerdict w = net_pick(d2, s2, t, 10, P_UNLOAD, NetReq(), {1}, 0, 0);
    CHECK(w.k == NetVerdict::WAIT && w.reason == NR_WAIT_FULL);
    CHECK(d2[1].queue.size() == 1);
    d2[1].full = false;                                             // space again
    net_grant_tick(d2, s2, 1);
    CHECK(d2[1].resv == 10 && s2[10].granted);
}

static void t_net_bad_holder()
{
    CHECK(net_bad_holder(HS_PARKED, true, false, 1, 0.0));     // parked: no dwell
    CHECK(!net_bad_holder(HS_PARKED, true, false, 0, 0.0));    // no waiter
    CHECK(net_bad_holder(HS_WORKING, false, false, 1, 25.0));  // empty of this dock's ores, dwell passed
    CHECK(net_bad_holder(HS_WORKING, true, true, 1, 0.0));     // dock full: no dwell
    CHECK(!net_bad_holder(HS_WORKING, true, false, 1, 500.0)); // unloading (ore left): never
    CHECK(!net_bad_holder(HS_WORKING, false, true, 0, 500.0)); // no waiter
    CHECK(!net_bad_holder(HS_WORKING, false, false, 1, 5.0));  // empty, but still in the dwell
    CHECK(!net_bad_holder(HS_WORKING, false, false, 1, NET_DWELL_S - 0.5));
    CHECK(net_bad_holder(HS_PARKED, false, false, 1, 0.0));    // halted and empty
    CHECK(!net_bad_holder(HS_WORKING, true, false, 3, 60.0));  // refuel holder with fuel still needed (guard sets has_ore): never kicked
    CHECK(net_bad_holder(HS_WORKING, true, false, 1, 300.0, 300.0));   // stalled holder, dock_hold_limit reached: released
    CHECK(!net_bad_holder(HS_WORKING, true, false, 1, 299.0, 300.0));  // stalled, limit not yet reached
    CHECK(!net_bad_holder(HS_WORKING, true, false, 0, 900.0, 300.0));  // no waiter: never
    CHECK(!net_bad_holder(HS_WORKING, true, false, 1, 900.0, 0.0));   // no stall limit, ore in cargo: never
}

static void t_unload_stalled()
{
    CHECK(!unload_stalled(true, 60, 10.0, 10, 60.0));
    CHECK(!unload_stalled(false, 0, 10.0, 10, 60.0));
    CHECK(!unload_stalled(false, 60, 9.0, 10, 60.0));
    CHECK(!unload_stalled(false, 60, 10.0, 10, 59.0));
    CHECK(unload_stalled(false, 60, 10.0, 10, 60.0));
}

static void t_net_reconcile()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s;
    d[1].resv = 5; d[1].queue = {5};
    d[2].resv = 6;
    d[3].resv = 9; d[3].occ = 8;
    s[5].sid = 5; s[5].ticket = 1; s[5].wanted = {1}; s[5].waits_dock = 1;
    s[6].sid = 6; s[6].granted = true;
    s[9].sid = 9;
    const std::map<int, int> occupant = {{3, 8}};
    const std::map<int, int> heading = {{5, 2}, {6, 0}};     // 9 and 8 are dead
    net_reconcile(d, s, occupant, heading, std::set<int>{1, 2, 3});
    CHECK(d[1].resv == 0);                                   // holder 5 heads elsewhere
    CHECK(d[2].resv == 6);                                   // granted ship keeps its grant
    CHECK(d[3].resv == 0 && d[3].occ == 0);                  // dead holder and dead occupant
    CHECK(!s.count(9) && s.count(5) && s.count(6));
    CHECK(d[1].queue.size() == 1);
    net_reconcile(d, s, occupant, heading, std::set<int>{1, 3});   // dock 2 gone
    CHECK(!d[2].exists && d[2].resv == 0);
}

static void t_net_release()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    d[1].occ = 7;
    net_pick(d, s, t, 10, P_UNLOAD, NetReq(), {1}, 0, 0);              // waits, ticket 1
    d[2].resv = 10;
    net_release_ship(d, s, 10);
    CHECK(d[1].queue.empty() && d[2].resv == 0);
    CHECK(!s.count(10));
}

static void t_net_text()
{
    CHECK(net_ship_text(NR_WAIT_BUSY, "Unload Silica 1", "Cleaner", 129, 1, 3) == "Waiting for Unload Silica 1 (2:09 occupied by Cleaner) - queue 1/3");
    CHECK(net_ship_text(NR_WAIT_BUSY, "Unload Silica 1", "Cleaner", 9, 1, 1) == "Waiting for Unload Silica 1 (0:09 occupied by Cleaner)");   // one waiter: no queue text
    CHECK(net_ship_text(NR_WAIT_QUEUE, "Unload Silica 1", "", 65, 2, 2) == "Waiting for Unload Silica 1 (1:05) - queue 2/2");
    CHECK(net_ship_text(NR_WAIT_FULL, "X", "", 0, 0, 0) == "Dock full (X), waiting for space");
    CHECK(net_ship_text(NR_WAIT_PARKED, "X", "S", 0, 0, 0) == "Dock X held by idle ship S, no second dock to leave to");
    CHECK(net_ship_text(NR_NOTHING_TO_UNLOAD, "", "", 0, 0, 0) == "Nothing to unload");
    CHECK(net_mmss(0) == "0:00" && net_mmss(59.9) == "0:59" && net_mmss(600) == "10:00" && net_mmss(-3) == "0:00");
    CHECK(net_wait_log(NR_WAIT_BUSY, "Unload Silica 1", "Cleaner", 0, false) == "Waiting for Unload Silica 1 (occupied by Cleaner)");
    CHECK(net_wait_log(NR_WAIT_BUSY, "Unload Silica 1", "Cleaner", 129, true) == "Still waiting for Unload Silica 1 (2:09 occupied by Cleaner)");
    CHECK(net_wait_log(NR_WAIT_QUEUE, "Unload Silica 1", "", 0, false) == "Waiting for Unload Silica 1");
}

static void t_net_log_gate()
{
    LogGate g;
    CHECK(log_gate(g, "a|5|busy", 100.0, 0.0, 60.0) == GATE_NEW);      // first wait line
    CHECK(log_gate(g, "a|5|busy", 101.0, 0.0, 60.0) == GATE_NONE);     // same key, every second: nothing
    CHECK(log_gate(g, "a|5|busy", 159.0, 0.0, 60.0) == GATE_NONE);
    CHECK(log_gate(g, "a|5|busy", 160.0, 0.0, 60.0) == GATE_REMIND);   // reminder once per 60 s
    CHECK(log_gate(g, "a|7|busy", 161.0, 0.0, 60.0) == GATE_NEW);      // holder changed: new line at once
    LogGate q;
    CHECK(log_gate(q, "2/3", 0.0, 10.0, 1e18) == GATE_NEW);
    CHECK(log_gate(q, "1/3", 4.0, 10.0, 1e18) == GATE_NONE);           // queue changed < 10 s after last line: later
    CHECK(log_gate(q, "1/3", 11.0, 10.0, 1e18) == GATE_NEW);           // logged once 10 s passed
    CHECK(log_gate(q, "1/3", 500.0, 10.0, 1e18) == GATE_NONE);         // no reminder for queue
}

static void t_net_score_order()
{
    NetReq full; full.cargo_pct = 98;
    NetReq low; low.cargo_pct = 10;
    NetReq fuel; fuel.cargo_pct = 50; fuel.fuel_low = true;
    NetReq plain; plain.cargo_pct = 50;
    CHECK(net_score(full, P_UNLOAD, 0, false) > net_score(low, P_UNLOAD, 500, false));   // cargo beats waiting time
    CHECK(net_score(fuel, P_UNLOAD, 0, false) > net_score(plain, P_UNLOAD, 0, false));   // fuel low breaks a cargo tie
    CHECK(net_score(plain, P_UNLOAD, 0, false) > net_score(low, P_UNLOAD, 599, false));  // any cargo step beats the longest wait
    CHECK(net_score(plain, P_UNLOAD, 300, false) > net_score(plain, P_UNLOAD, 10, false));
    CHECK(net_score(low, P_UNLOAD, 600, false) > net_score(full, P_UNLOAD, 599, false)); // aged beats everything
    CHECK(net_score(low, P_UNLOAD, 1, true) == net_score(full, P_REFUEL, 2, true));      // aged: same tier, ticket decides
    CHECK(net_prio_why(full, 0, false) == "cargo 98%" && net_prio_why(fuel, 0, false) == "cargo 50%");
    NetReq ff; ff.fuel_low = true;
    CHECK(net_prio_why(ff, 0, false) == "fuel low" && net_prio_why(plain, 0, false) == "cargo 50%");
    CHECK(net_prio_why(NetReq(), 30, false) == "waiting" && net_prio_why(NetReq(), 600, false) == "aged");
}

static void t_net_higher_cargo_wins()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    NetReq full; full.cargo_pct = 98;
    NetReq low; low.cargo_pct = 10;
    d[1].occ = 7;
    CHECK(net_pick(d, s, t, 21, P_UNLOAD, low, {1}, 0, 1).k == NetVerdict::WAIT);   // low ship waits first (ticket 1)
    CHECK(net_pick(d, s, t, 20, P_UNLOAD, full, {1}, 0, 2).k == NetVerdict::WAIT);  // full ship waits later (ticket 2)
    d[1].occ = 0;                                         // dock free, both queued
    CHECK(net_pick(d, s, t, 21, P_UNLOAD, low, {1}, 0, 3).k == NetVerdict::WAIT);   // full ship is ahead: no GO for the low ship
    CHECK(net_pick(d, s, t, 20, P_UNLOAD, full, {1}, 0, 4).k == NetVerdict::GO && d[1].resv == 20);
    net_release_ship(d, s, 20);
    net_grant_tick(d, s, 5);
    CHECK(d[1].resv == 21 && s[21].granted);              // next free dock goes to the waiting low ship
}

static void t_net_non_preempt()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    d[1].occ = 7;
    CHECK(net_pick(d, s, t, 30, P_UNLOAD, NetReq(), {1}, 0, 0).k == NetVerdict::WAIT);
    CHECK(net_pick(d, s, t, 30, P_UNLOAD, NetReq(), {1}, 0, NET_AGE_S + 1).k == NetVerdict::WAIT);   // now aged: prio 9e6
    CHECK(s[30].prio == net_score(NetReq(), P_UNLOAD, 0, true) && s[30].prio_why == "aged");
    net_grant_tick(d, s, NET_AGE_S + 2);
    CHECK(d[1].occ == 7 && d[1].resv == 0 && !s[30].granted);   // the holder is never sent away by a grant
}

static void t_net_flee_no_slot()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s; long t = 0;
    const NetVerdict v = net_pick(d, s, t, 40, P_FLEE, NetReq(), {1}, 0, 0);   // dock 1 is free, but a flee takes no slot
    CHECK(v.k == NetVerdict::WAIT && v.dock == 1 && d[1].resv == 0 && d[1].queue.empty());
    CHECK(s[40].waits_dock == 1 && s[40].ticket == 0);
    net_grant_tick(d, s, 1);
    CHECK(d[1].resv == 0 && !s[40].granted);                                  // never granted
    std::map<int, NetDock> d2; std::map<int, NetShip> s2;
    d2[1].occ = 41;                                                           // a flee ship already docked here keeps its dock
    CHECK(net_pick(d2, s2, t, 41, P_FLEE, NetReq(), {1}, 0, 0).k == NetVerdict::GO && d2[1].resv == 41);
}

static void t_net_slots()
{
    NetDock nd;
    CHECK(net_slot_assign(nd, 10) == 1 && net_slot_assign(nd, 11) == 2);
    CHECK(net_slot_assign(nd, 10) == 1);                    // stable
    net_slot_free(nd, 10);
    CHECK(net_slot_assign(nd, 12) == 1);                    // freed slot reused
    CHECK(net_slot_assign(nd, 13) == 3 && nd.line_slots == 3);
}

static void t_net_slot_pos()
{
    const double east[3] = {0, 1, 0};
    double o[3];
    net_slot_pos(east, 1, o);
    CHECK(std::fabs(o[0]) < 1e-9 && std::fabs(o[1] - 150.0) < 1e-9 && std::fabs(o[2]) < 1e-9);
    net_slot_pos(east, 2, o);
    CHECK(std::fabs(o[1] - 250.0) < 1e-9);
    const double big[3] = {5, 0, 0};                        // length not 1: still metres
    net_slot_pos(big, 1, o);
    CHECK(std::fabs(o[0] - 150.0) < 1e-9);
}

static void t_net_offset_carry()
{
    const int64_t ch0[3] = {5, -2, 0};
    const double loc0[3] = {134217000.0, 100.0, 0.0};   // near the +X chunk border
    const double off[3] = {10.0, -1.0, 0.0};             // metres
    const double rpm = 65536.0;
    int64_t ch[3];
    double loc[3];
    net_offset_pos(ch0, loc0, off, rpm, ch, loc);
    CHECK(ch[0] == 6 && std::fabs(loc[0] - (134217000.0 + 10.0 * rpm - 134217728.0)) < 1e-6);   // carried into chunk x+1
    CHECK(ch[1] == -3 && std::fabs(loc[1] - (100.0 - rpm + 134217728.0)) < 1e-6);          // y goes below 0 raw: carry -1 to chunk y-3
    CHECK(loc[1] >= 0.0 && loc[1] < 134217728.0);                                            // loc always inside the chunk
    CHECK(ch[2] == 0 && std::fabs(loc[2]) < 1e-9);
}

static void t_net_line_spacing()
{
    // 8 docks 80 m apart on one row, 6 slots each: every pair of slot points must stay >= 50 m apart
    std::vector<std::array<double, 3>> pts;
    std::vector<std::array<double, 3>> docks;
    for (int i = 0; i < 8; ++i)
    {
        const std::array<double, 3> dk = {80.0 * i, 0.0, 0.0};
        double dir[3] = {1, 0, 0};
        CHECK(net_line_dir_fix(dk.data(), dir, 6, pts));
        for (int k = 1; k <= 6; ++k)
        {
            double o[3];
            net_slot_pos(dir, k, o);
            pts.push_back({dk[0] + o[0], dk[1] + o[1], dk[2] + o[2]});
        }
        docks.push_back(dk);
    }
    bool ok = true;
    for (size_t a = 0; a < pts.size(); ++a)
        for (size_t b = a + 1; b < pts.size(); ++b)
        {
            const double dx = pts[a][0] - pts[b][0], dy = pts[a][1] - pts[b][1], dz = pts[a][2] - pts[b][2];
            if (std::sqrt(dx * dx + dy * dy + dz * dz) < 50.0 - 1e-6) ok = false;
        }
    CHECK(ok);
    // a dock already clear keeps its direction
    const std::array<double, 3> far = {5000.0, 5000.0, 0.0};
    double keep[3] = {0, 1, 0};
    CHECK(net_line_dir_fix(far.data(), keep, 6, pts) && keep[0] == 0 && keep[1] == 1);
}

static void t_net_clear_expired()
{
    NetDock nd;
    nd.resv = 10; nd.since = 0;
    CHECK(!net_clear_expired(nd, 59.0) && nd.resv == 10);
    CHECK(net_clear_expired(nd, 60.0) && nd.resv == 0 && nd.since == 0);
    NetDock here;                                          // ship already docked there: never expired
    here.resv = 10; here.occ = 10; here.since = 0;
    CHECK(!net_clear_expired(here, 500.0) && here.resv == 10);
}

static void t_net_reconcile_expiry()
{
    std::map<int, NetDock> d; std::map<int, NetShip> s;
    d[1].resv = 10; d[1].since = 0; d[1].occ = 0; d[1].queue = {10};
    s[10].sid = 10; s[10].granted = true; s[10].ticket = 1; s[10].wanted = {1};
    net_reconcile(d, s, {}, {{10, 1}}, std::set<int>{1}, 59.0);
    CHECK(d[1].resv == 10);                                  // not yet expired
    net_reconcile(d, s, {}, {{10, 1}}, std::set<int>{1}, 61.0);
    CHECK(d[1].resv == 0);                                   // expired, reservation released
    CHECK(std::find(d[1].queue.begin(), d[1].queue.end(), 10) == d[1].queue.end());
}

static void t_dock_undock_first()
{
    CHECK(!dock_undock_first(0, 1));          // not docked: no undock
    CHECK(!dock_undock_first(2, 2));          // docked at the target: continue there
    CHECK(dock_undock_first(2, 1));           // docked elsewhere: undock first
    CHECK(!dock_undock_first(1, 0));          // no target: nothing to do
}

static void t_undock_ghost()
{
    CHECK(undock_ghost_clear(false, 0, NET_DWELL_S));      // Dock gone, timer 0, dwell passed: clear
    CHECK(!undock_ghost_clear(false, 0, NET_DWELL_S - 0.5)); // dwell not passed yet
    CHECK(!undock_ghost_clear(true, 0, 100.0));            // Dock still alive: not a ghost
    CHECK(!undock_ghost_clear(false, 3, 100.0));           // exit timer running
}

static void t_combat_flee()
{
    CHECK(TARGET_FLEE_READS == 2);
    int s = 0;
    s = target_streak_next(s, 1); CHECK(s == 1 && !target_flee_trigger(true, s, false));   // one read: no flee yet
    s = target_streak_next(s, 0); CHECK(s == 0);                                           // a clean read resets
    s = target_streak_next(s, 3); s = target_streak_next(s, 1); CHECK(s == 2 && target_flee_trigger(true, s, false));   // two in a row: flee
    CHECK(!target_flee_trigger(true, 0, false));               // IsShipInCombat alone never flees (streak 0)
    CHECK(!target_flee_trigger(false, 5, false));              // flee_on_target = 0: never
    CHECK(!target_flee_trigger(true, 5, true));                // latched (already fled for this attack): no second flee
    bool l = true;
    CHECK(target_latch_next(l, true));                         // still attacked: stays latched
    CHECK(!target_latch_next(l, false));                       // attack over: released
    CHECK(!target_latch_next(false, true));                    // never set without a flee
}

static void t_hazard_flee()
{
    // hazard = hull drop with no hostile targeter
    CHECK(hazard_flee(0));
    CHECK(!hazard_flee(1));
    // stuck = last 3 speed samples below 1 m/s
    CHECK(speed_stuck({5.0, 0.5, 0.2, 0.1}));
    CHECK(!speed_stuck({0.1, 0.2, 5.0}));
    CHECK(!speed_stuck({0.1, 0.2}));                           // fewer than 3 samples
    CHECK(!speed_stuck({0.0, 0.0, 0.0, 0.0, 0.0, 1.0}));      // 1.0 is not below 1 m/s
    // hull rate per second over 1 s samples
    NEAR(hull_rate_per_s({100, 80, 60}), 20.0, 1e-9);
    NEAR(hull_rate_per_s({214, 174, 134, 94, 54, 14}), 40.0, 1e-9);
    CHECK(hull_rate_per_s({100}) == 0.0);
    CHECK(hull_rate_per_s({50, 60}) == 0.0);                  // a gain is not a loss
    // move-away due: 5 s after the flee, drop in the last 2 s, nothing else moving
    CHECK(!hazard_move_due(4.9, 0.0, false, false));
    CHECK(hazard_move_due(5.0, 0.0, false, false));
    CHECK(!hazard_move_due(5.0, 3.0, false, false));          // no fresh drop
    CHECK(!hazard_move_due(5.0, 0.0, true, false));           // move job running
    CHECK(!hazard_move_due(5.0, 0.0, false, true));           // dock job running
}

static void t_targett_entry()
{
    CHECK(!target_entry_hostile(true, true, false, true));    // our own mining ship
    CHECK(!target_entry_hostile(true, false, true, true));    // same owner or faction as the ship
    CHECK(target_entry_hostile(true, false, false, true));    // readable, other side
    CHECK(target_entry_hostile(false, false, false, true));   // unreadable object entry
    CHECK(!target_entry_hostile(false, false, false, false)); // unreadable, not an object type
    CHECK(clamp_tarray_num(-5) == 0);
    CHECK(clamp_tarray_num(7) == 7);
    CHECK(clamp_tarray_num(250000) == TARRAY_NUM_MAX);
    CHECK(SHIP_DEAD_SCANS == 2 && SHIP_MISSING_SCANS == 3);   // signal A stays at 2, signal B (missing from the list) needs 3
    CHECK(!dead_confirmed(2, SHIP_MISSING_SCANS) && dead_confirmed(3, SHIP_MISSING_SCANS));
    CHECK(dead_confirmed(2));
}

static void t_combat_log()
{
    CHECK(combat_log_trim("abc\n", 10) == "abc\n");            // under cap: unchanged
    const std::string big = "line1\nline2\nline3\nline4\n";     // 24 bytes, cap 10: drop the older half
    const std::string cut = combat_log_trim(big, 10);
    CHECK(cut == "line4\n");                                   // cut after the first newline past the middle (index 12)
    CHECK(combat_log_trim("nonewline_past_cap_xxxxxxxxxxxxxxxxxxxxxx", 10).empty());   // no newline past the middle: nothing kept
    CHECK(attacker_text(1, L"DMSPlayerShipObject", 42, L"Raider", L"Pirates", 1234.7, false) ==
          L"#1 DMSPlayerShipObject id=42 name='Raider' owner='Pirates' dist=1234m");
    CHECK(attacker_text(2, L"Rock", 7, L"", L"n/a", -1.0, true) == L"#2 Rock id=7 name='' owner='n/a' dist=n/a own");
}

static void t_net_unload_first()
{
    CHECK(net_unload_first(true, P_REFUEL));
    CHECK(!net_unload_first(true, P_UNLOAD));
    CHECK(!net_unload_first(false, P_REFUEL));
    CHECK(!net_unload_first(true, P_UNDOCK_TARGET));
}

static void t_friendly_hold_default()
{
    Config c;
    CHECK(c.esc_friendly_hold == 1);   // friendly-fire hold on by default (ships only)
    CHECK(c.fight_los_hold == 1);   // line-of-fire hold on by default
    CHECK(c.fight_los_timeout_s == 45);
    CHECK(log_pass(L"ATK tick ship=1 role=attack mission=1", false, false));   // always-on attacker and line-of-fire lines pass without probes
    CHECK(log_pass(L"LOS hold ship=1 tgt=2 rock=3 d=400", false, false));
    {   // los_angle_point: shooter (1000,0,0), target origin, R = +y, U = +z; points at range 1000 in the order +90, -90, 180, up, down
        const double S[3] = {1000, 0, 0}, T[3] = {0, 0, 0}, R[3] = {0, 1, 0}, U[3] = {0, 0, 1};
        const double dir[5][3] = {{0, 1, 0}, {0, -1, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
        for (int k = 0; k < 5; ++k)
        {
            double P[3];
            los_angle_point(S, T, k, R, U, P);
            CHECK(std::fabs(P[0] - 1000.0 * dir[k][0]) < 1e-6 && std::fabs(P[1] - 1000.0 * dir[k][1]) < 1e-6 && std::fabs(P[2] - 1000.0 * dir[k][2]) < 1e-6);
        }
        const double Rb[3] = {1, 0, 0};   // right along the bearing: falls back to up for the right axis
        double P[3];
        los_angle_point(S, T, 0, Rb, U, P);
        CHECK(std::fabs(P[0]) < 1e-6 && std::fabs(P[1]) < 1e-6 && std::fabs(P[2] - 1000.0) < 1e-6);
    }
    {   // LOS approach point: kept while the ship moves, renewed only on slot start / advance
        const double T[3] = {0, 0, 0}, R[3] = {0, 1, 0}, U[3] = {0, 0, 1};
        const double S0[3] = {1000, 0, 0}, S1[3] = {900, 300, 0};
        double P[3] = {0, 0, 0};
        df_los_pt(P, true, S0, T, 0, R, U);   // slot 0 starts: +90 deg point (0,1000,0)
        CHECK(std::fabs(P[0]) < 1e-6 && std::fabs(P[1] - 1000.0) < 1e-6);
        const double Q[3] = {P[0], P[1], P[2]};
        double moved[3];
        los_angle_point(S1, T, 0, R, U, moved);
        CHECK(std::fabs(moved[0] - Q[0]) > 1.0 || std::fabs(moved[1] - Q[1]) > 1.0);   // a per-tick recompute would have moved it
        df_los_pt(P, false, S1, T, 0, R, U);   // ship moved, no slot change: point kept
        CHECK(P[0] == Q[0] && P[1] == Q[1] && P[2] == Q[2]);
        df_los_pt(P, true, S1, T, 1, R, U);   // slot advance: new point (-90 deg from the new bearing)
        CHECK(std::fabs(P[0] - Q[0]) > 1.0 || std::fabs(P[1] - Q[1]) > 1.0);
    }
    CHECK(c.atk_stations == 1);   // enemy-station attack on by default
    CHECK(c.atk_station_finish_pct == 50);   // finish rule default
}

static void t_fl_fuel_needed()
{
    CHECK(fl_fuel_needed(100, 300, 1));     // below the amount
    CHECK(!fl_fuel_needed(300, 300, 1));    // at the amount: done
    CHECK(!fl_fuel_needed(400, 300, 1));
    CHECK(!fl_fuel_needed(0, 300, 0));      // fuel not enabled
    CHECK(fl_fuel_needed(-1, 300, 1));      // unreadable: still needed (hold_left rule)
}

static void t_trip_progress()
{
    double b = -1.0;
    CHECK(trip_progress(b, 10000.0));
    CHECK(!trip_progress(b, 9700.0));
    CHECK(trip_progress(b, 9500.0));
    CHECK(b == 9500.0);
    CHECK(!trip_progress(b, 0.0));
    CHECK(!trip_progress(b, 9800.0));
    CHECK(trip_warp_wanted(5001.0, 5));
    CHECK(!trip_warp_wanted(5000.0, 5));
    CHECK(!trip_warp_wanted(0.0, 5));
    CHECK(!trip_warp_wanted(9000.0, 0));
    CHECK(!trip_warp_wanted(9000.0, -3));
    CHECK(trip_same_sector(1008, 1008));
    CHECK(!trip_same_sector(1008, 1247));
    CHECK(!trip_same_sector(0, 0));
    CHECK(!trip_same_sector(1008, 0));
}

static void t_ob_dt()
{
    CHECK(ob_dt(0.25, false) == 0.25);
    CHECK(ob_dt(0.25, true) == 0.0);
    double t = 0; for (int i = 0; i < 100; ++i) t += ob_dt(0.1, true);
    CHECK(t == 0.0);
    for (int i = 0; i < 60; ++i) t += ob_dt(0.1, false);
    CHECK(t >= 5.0);
}

// clear-path geometry: segment vs sphere (in front, behind, beyond the end, tangent)
static void t_path_block()
{
    const double a[3] = {0, 0, 0}, b[3] = {1000, 0, 0};
    const double front[3] = {500, 100, 0}, beyond[3] = {1500, 0, 0};
    NEAR(seg_point_dist(a, b, beyond), 500.0, 1e-9);           // clamped: distance to the end point
    NEAR(seg_point_dist(a, b, front), 100.0, 1e-9);
}

// waypoint and stand-off geometry
static void t_path_waypoint()
{
    const double a[3] = {0, 0, 0};
    // stand-off: from the rock centre toward the ship, at the given distance
    const double rc[3] = {1000, 0, 0};
    double so[3] = {0, 0, 0};
    standoff_point(a, rc, 200.0, so);
    NEAR(so[0], 800.0, 1e-9); NEAR(so[1], 0.0, 1e-9); NEAR(so[2], 0.0, 1e-9);
}

// flee hold distance from base size, flee move kind (real warp vs flight), slot offset length
static void t_flee_real_warp_hold()
{
    CHECK(station_extent_m({}, 4.0) < 0.0);
    CHECK(std::fabs(station_extent_m({{3, 4, 0}, {0, 0, 0}}, 4.0) - 20.0) < 1e-9);
    CHECK(std::fabs(station_extent_m({{0, 0, 0}, {300, 400, 0}}, 4.0) - 2000.0) < 1e-9);
    CHECK(flee_hold_dist_m(20.0, {}) == 1000.0);
    CHECK(flee_hold_dist_m(2000.0, {}) == 2300.0);
    CHECK(flee_hold_dist_m(50000.0, {}) == 6000.0);
    CHECK(flee_hold_dist_m(-1.0, {900.0}) == 1200.0);
    CHECK(flee_hold_dist_m(-1.0, {5000.0}) == 1000.0);
    {
        const double up[3] = {0.0, 0.0, 1.0};
        const auto f1 = net_float_point(2000.0, {}, up, 1);
        const auto f3 = net_float_point(2000.0, {}, up, 3);
        CHECK(f1[0] == 0.0 && f1[1] == 0.0 && f1[2] == 2300.0);
        CHECK(f3[2] == 2500.0);
        const double dx[3] = {-1.0, 0.0, 0.0};
        CHECK(net_float_point(-1.0, {900.0}, dx, 2)[0] == -1300.0);
    }
    CHECK(flee_move_kind(true, 239000.0, 5, true, false, true, false) == FLEE_REAL);
    CHECK(flee_move_kind(true, 3000.0, 5, true, false, true, false) == FLEE_FLY);
    CHECK(flee_move_kind(true, 239000.0, 5, false, false, true, false) == FLEE_FLY);
    CHECK(flee_move_kind(true, 239000.0, 5, true, true, true, false) == FLEE_FLY);
    CHECK(flee_move_kind(true, 239000.0, 5, true, false, false, false) == FLEE_FLY);
    CHECK(flee_move_kind(true, 239000.0, 5, true, false, true, true) == FLEE_FLY);
    CHECK(flee_move_kind(false, 0.0, 5, true, false, true, false) == FLEE_REAL);
    CHECK(flee_move_kind(true, 239000.0, 0, true, false, true, false) == FLEE_FLY);
    const double dir[3] = {0.34, -0.94, 0.0};
    double off1[3] = {0, 0, 0}, off2[3] = {0, 0, 0};
    net_slot_pos(dir, 1, off1);
    net_slot_pos(dir, 2, off2, 1000.0);
    CHECK(std::fabs(std::sqrt(off1[0] * off1[0] + off1[1] * off1[1] + off1[2] * off1[2]) - 150.0) < 1e-6);
    CHECK(std::fabs(std::sqrt(off2[0] * off2[0] + off2[1] * off2[1] + off2[2] * off2[2]) - 1100.0) < 1e-6);
}

// idle flee: start a move-away only when no holding spot, not holding, retry wait over, no move or dock job
static void t_flee_idle_move()
{
    CHECK(flee_idle_move_due(false, 0, 1.0, false, false));
    CHECK(!flee_idle_move_due(true, 0, 1.0, false, false));
    CHECK(!flee_idle_move_due(false, 2, 5.0, false, false));
    CHECK(!flee_idle_move_due(false, 0, 0.4, false, false));
    CHECK(!flee_idle_move_due(false, 0, 2.0, true, false));
    CHECK(!flee_idle_move_due(false, 0, 2.0, false, true));
}

// attacker distance from chunk + raw loc (65536 raw per m, 2048 m chunks); hit class needs any targeter or combat
static void t_attack_dist_and_flee_class()
{
    const int64_t c0[3] = {0, 240, 0}, c1[3] = {0, 241, 0};
    const double a[3] = {0, 0, 0}, b[3] = {20671200.0, 0, 0};
    const double d = abs_dist_m(c0, a, c0, b, 65536.0, 2048.0);
    CHECK(std::fabs(d - 315.4) < 0.1);
    CHECK(d <= 5000.0);
    CHECK(std::fabs(abs_dist_m(c0, a, c1, a, 65536.0, 2048.0) - 2048.0) < 1e-6);
    CHECK(target_entry_near(d, 5000.0));
    CHECK(!target_entry_near(60000.0, 5000.0));
    CHECK(!hazard_flee_full(1, 0, false));
    CHECK(!hazard_flee_full(0, 3, false));
    CHECK(!hazard_flee_full(0, 0, true));
    CHECK(hazard_flee_full(0, 0, false));
}

static void t_safety_net()
{
    CHECK(safety_allowed({}, 100.0));
    CHECK(safety_allowed({10.0, 20.0}, 100.0));
    CHECK(!safety_allowed({10.0, 20.0, 30.0}, 100.0));
    CHECK(safety_allowed({10.0, 20.0, 30.0}, 400.0));   // all older than 300 s
    CHECK(!safety_restart_due(9.9));
    CHECK(safety_restart_due(10.0));
}

// GetShields double -> whole units; a shield drop from doubles triggers DMG_SHIELD
static void t_flee_guard_shield_units()
{
    CHECK(shield_whole(-1.0) == -1);
    CHECK(shield_whole(0.0) == 0);
    CHECK(shield_whole(59.9) == 59);
    CHECK(shield_whole(60.0) == 60);
    CHECK(shield_whole(1e12) == 2147483647);
    CHECK(shield_whole(std::nan("")) == -1);
    CHECK(!shield_dropped(shield_whole(59.2), shield_whole(59.9)));   // regeneration inside one unit
    CHECK(damage_drop_kind(500, 500, shield_whole(40.0), shield_whole(25.5), false) == DMG_SHIELD);
}

// flee dock list: cargo candidates win; empty cargo falls back to ore docks, then refuel docks, unique
static void t_flee_fallback_docks()
{
    const std::vector<int> r1 = flee_fallback_docks({5}, {{7}, {8}}, {9});
    CHECK(r1 == std::vector<int>({5}));
    const std::vector<int> r2 = flee_fallback_docks({}, {{7, 8}, {8, 6}}, {9, 7});
    CHECK(r2 == std::vector<int>({7, 8, 6, 9}));
    const std::vector<int> r3 = flee_fallback_docks({}, {{}, {}}, {});
    CHECK(r3.empty());
    const std::vector<int> r4 = flee_fallback_docks({}, {{}, {}}, {3});
    CHECK(r4 == std::vector<int>({3}));
}

// shield and hull drop with regeneration: a rise is never a drop; the baseline follows each sample
static void t_shield_drop()
{
    CHECK(!shield_dropped(-1, 50));            // no baseline yet
    CHECK(!shield_dropped(50, -1));            // unreadable shield
    CHECK(!shield_dropped(50, 60));            // regeneration
    CHECK(shield_dropped(60, 55));             // loss measured from the regenerated value
    CHECK(!shield_dropped(60, 60));
    CHECK(damage_drop_kind(350, 320, 40, 0, false) == DMG_HULL);
    CHECK(damage_drop_kind(350, 350, 40, 20, false) == DMG_SHIELD);
    CHECK(damage_drop_kind(350, 350, 40, 20, true) == DMG_NONE);   // docked: ignored
    CHECK(damage_drop_kind(350, 350, -1, -1, false) == DMG_NONE);
    CHECK(damage_drop_kind(350, 360, 40, 60, false) == DMG_NONE);  // both rose
    int drops = 0;
    int32_t base = 50;
    const int32_t seq[] = {60, 70, 55, 55, 80};
    for (int32_t s : seq) { if (shield_dropped(base, s)) ++drops; base = s; }
    CHECK(drops == 1);
}

// fast sample period: a rock within SLOW_ZONE_M (500 m, surface) of the ship
static void t_fast_sample()
{
    CHECK(fast_sample_due(0.0));
    CHECK(fast_sample_due(500.0));
    CHECK(!fast_sample_due(500.5));
    CHECK(!fast_sample_due(1500.0));
    NEAR(FAST_SAMPLE_S, 0.25, 1e-12);
}

// perf helpers: box prefilter, per-check budget, slow-check log/skip timing, snapshot rebuild
static void t_path_perf()
{
    const double a[3] = {0, 0, 0}, b[3] = {1000, 0, 0};
    const double near[3] = {500, 4000, 0}, far[3] = {500, 9000, 0}, past[3] = {-6000, 0, 0};
    CHECK(!path_box_reject(a, b, near, PATH_RMAX_M));   // 4 km off the path: inside the 5 km box
    CHECK(path_box_reject(a, b, far, PATH_RMAX_M));     // 9 km off: rejected
    CHECK(path_box_reject(a, b, past, PATH_RMAX_M));    // 6 km before the start
    // slow check: over 3 ms only
    CHECK(!path_over_budget(3.0)); CHECK(path_over_budget(3.01));
    // slow log: first time always, then every 30 s
    CHECK(path_slow_log_due(0, 1000));
    CHECK(!path_slow_log_due(10000, 39999));
    CHECK(path_slow_log_due(10000, 40000));
    // slow ship skips its periodic checks for 10 s
    const uint64_t until = path_skip_until(50000);
    CHECK(until == 60000);
    CHECK(path_skip_active(until, 59999));
    CHECK(!path_skip_active(until, 60000));
    // periodic check due at 2 s of approach
    CHECK(!path_watch_due(1.99)); CHECK(path_watch_due(2.0));
    NEAR(PATH_SLOW_MS, 3.0, 1e-12);
    CHECK(PATH_CANDIDATES == 8);
}

// approach Throttle (approach_throttle, mb_logic.hpp): full speed beyond APPROACH_RAMP_M, linear to 1 inside, 0 at or past the stand-off point
static void t_approach_throttle()
{
    CHECK(approach_throttle(5000.0, 40.0, 10) == 10);
    CHECK(approach_throttle(500.0, 40.0, 10) == 10);
    CHECK(approach_throttle(250.0, 40.0, 10) == 5);
    CHECK(approach_throttle(250.0, 40.0, 4) == 2);
    CHECK(approach_throttle(1.0, 0.0, 10) == 1);         // ceil: the last metres still move
    CHECK(approach_throttle(0.0, 0.0, 10) == 0);
    CHECK(approach_throttle(-3.0, 0.0, 10) == 0);
    CHECK(approach_throttle(250.0, 40.0, 0) == 0);
    CHECK(approach_throttle(300.0, 99.0, 10) == approach_throttle(300.0, 0.0, 10));   // speed does not change the ramp
    int prev = 0;
    bool mono = true;
    for (double d = 1.0; d <= 600.0; d += 1.0)   // never falls as the ship gets farther, always 0..max
    {
        const int t = approach_throttle(d, 0.0, 10);
        if (t < prev || t < 0 || t > 10) mono = false;
        prev = t;
    }
    CHECK(mono);
}

// bubble geometry (mb_logic.hpp): look-ahead and clearance
static void t_bubble()
{
    CHECK(bubble_look_ahead(0.0) == 100.0);
    CHECK(bubble_look_ahead(20.0) == 100.0);               // 80 m < minimum
    CHECK(bubble_look_ahead(50.0) == 200.0);               // 4 s x 50 m/s
    CHECK(bubble_look_ahead(-5.0) == 100.0);
    CHECK(bubble_clear_m(12.0, 30.0) == 42.0);             // ship radius + 30 m clearance
}

// bubble ladder (bubble_step): brake on a hit, replan after the stop, give up after BUBBLE_MAX_REPLAN replans
static void t_bubble_ladder()
{
    BubbleState s;
    CHECK(bubble_step(s, false, 50.0, 5) == BBA_NONE);
    CHECK(bubble_step(s, true, 50.0, 5) == BBA_BRAKE && s.braking && s.pending == BBA_REPLAN);
    CHECK(bubble_step(s, true, 10.0, 5) == BBA_NONE);      // still braking: no action until stopped
    CHECK(bubble_step(s, false, 2.0, 5) == BBA_REPLAN && !s.braking && s.replans == 1);
    CHECK(bubble_step(s, true, 40.0, 5) == BBA_BRAKE && s.pending == BBA_REPLAN);
    CHECK(bubble_step(s, false, 0.5, 5) == BBA_REPLAN && s.replans == 2);
    CHECK(bubble_step(s, true, 40.0, 5) == BBA_BRAKE && s.pending == BBA_RETARGET);   // 2 replans done: give up
    CHECK(bubble_step(s, false, 1.0, 5) == BBA_RETARGET && s.replans == 0 && !s.braking);
    CHECK(bubble_step(s, true, 40.0, 6) == BBA_BRAKE && s.pending == BBA_REPLAN);      // new target: fresh count
    CHECK(bubble_step(s, true, 40.0, 6) == BBA_NONE);
}

// bubble scope (stage 2b): activation rule, phase per move job, fix per phase
static void t_bubble_scope()
{
    // activation: game autopilot always wins; our thrust job or speed > 3 m/s is active; else idle
    CHECK(bubble_why(true, false, false, true, 50.0) == BW_AUTOPILOT);
    CHECK(bubble_why(false, true, false, true, 50.0) == BW_DOCK_AUTOPILOT);
    CHECK(bubble_why(false, false, true, true, 50.0) == BW_TRAVEL);
    CHECK(bubble_why(false, false, false, true, 0.0) == BW_ACTIVE);      // our approach job, ship still
    CHECK(bubble_why(false, false, false, false, 5.0) == BW_ACTIVE);     // drifting, no job
    CHECK(bubble_why(false, false, false, false, 2.0) == BW_IDLE);       // not moving, no job
    CHECK(bubble_why(false, false, false, false, 3.0) == BW_IDLE);       // at the threshold: not moving
    CHECK(bubble_why_name(BW_AUTOPILOT)[0] != 0 && bubble_why_name(BW_IDLE)[0] != 0);
    // phase from the move job flags
    CHECK(bubble_phase(true, false, false, false) == BPH_SEEK);
    CHECK(bubble_phase(true, true, false, false) == BPH_WAYPOINT);
    CHECK(bubble_phase(true, false, true, false) == BPH_ORE);
    CHECK(bubble_phase(true, true, true, false) == BPH_ORE);             // ore flight wins over point
    CHECK(bubble_phase(false, false, false, true) == BPH_MINE);          // drift
    CHECK(bubble_phase(false, false, false, false) == BPH_NONE);
    CHECK(std::string(bubble_phase_name(BPH_ORE)) == "ore");
    // fix per phase: SEEK replans (skip on retarget); waypoint/ore: waypoint while wp < 2, then skip; mine: nudge when near, else resume
    CHECK(bubble_fix(BPH_SEEK, BBA_REPLAN, 0, false) == BF_REPLAN);
    CHECK(bubble_fix(BPH_SEEK, BBA_RETARGET, 0, false) == BF_SKIP);
    CHECK(bubble_fix(BPH_WAYPOINT, BBA_REPLAN, 0, false) == BF_WAYPOINT);
    CHECK(bubble_fix(BPH_WAYPOINT, BBA_REPLAN, 1, false) == BF_WAYPOINT);
    CHECK(bubble_fix(BPH_WAYPOINT, BBA_REPLAN, 2, false) == BF_SKIP);   // BUBBLE_MAX_WP = 2 used
    CHECK(bubble_fix(BPH_ORE, BBA_REPLAN, 2, true) == BF_SKIP);
    CHECK(bubble_fix(BPH_MINE, BBA_REPLAN, 0, true) == BF_NUDGE);
    CHECK(bubble_fix(BPH_MINE, BBA_REPLAN, 0, false) == BF_RESUME);
    CHECK(std::string(bubble_fix_name(BF_NUDGE)) == "nudge" && std::string(bubble_fix_name(BF_WAYPOINT)) == "waypoint");
    // too near: centre distance below ship radius + rock radius + 10 m
    CHECK(bubble_too_near(29.0, 12.0, 8.0));
    CHECK(!bubble_too_near(30.0, 12.0, 8.0));
    CHECK(BUBBLE_NUDGE_M == 100.0 && BUBBLE_MAX_WP == 2);
    // state keeps the flight count and the resume destination
    BubbleState s;
    s.wp = 1; s.resume = true; s.dst[0] = 5.0;
    CHECK(s.wp == 1 && s.resume && s.dst[0] == 5.0);
}

// path2: replan cooldown and wp gate, rock-lost counting, progress, start grace, strikes, bubble closing
static void t_path2_rules()
{
    // rock-lost counting: only a really gone rock, not our own cancels, not a rock still there
    CHECK(rock_lost_next(2, true, true, false) == 3);
    CHECK(rock_lost_next(2, true, false, false) == 2);              // rock still there: free retry
    CHECK(rock_lost_next(2, true, true, true) == 2);                // own cancel
    CHECK(rock_lost_next(2, false, true, false) == 2);              // not a rock-lost result
    CHECK(!lost_progress(50.0) && lost_progress(50.5));              // progress must be more than 50 m
    // bubble: brake only ahead and closing
    CHECK(!bubble_brake_ok(-0.2, 100.0, 90.0, true, 30.0));         // behind
    CHECK(!bubble_brake_ok(0.0, 100.0, 90.0, true, 30.0));          // beside
    CHECK(bubble_brake_ok(0.9, 100.0, 110.0, true, 30.0));          // ahead and closing (range fell 10 m)
    CHECK(!bubble_brake_ok(0.9, 100.0, 90.0, true, 30.0));          // ahead but opening
    CHECK(bubble_brake_ok(0.9, 100.0, 0.0, false, 30.0));           // first sight, moving
    CHECK(!bubble_brake_ok(0.9, 100.0, 0.0, false, 0.0));           // first sight, not moving
}

// sweep return arrival (sweep_arrive) and flee target range (target_entry_near)
static void t_sweep_return_flee()
{
    CHECK(sweep_arrive(1.0, 500.0, true) == SA_WAIT);      // inside 1000 m but before the 2 s settle minimum
    CHECK(sweep_arrive(3.0, 500.0, true) == SA_ARRIVED);
    CHECK(sweep_arrive(2.0, 1000.0, true) == SA_ARRIVED);  // boundary: 1000 m counts
    CHECK(sweep_arrive(3.0, 1000.5, true) == SA_WAIT);     // 1000.5 m: not yet
    CHECK(sweep_arrive(3.0, 500.0, false) == SA_WAIT);     // jumping: system 0, still travelling
    CHECK(sweep_arrive(5.0, -1.0, true) == SA_WAIT);       // position unreadable while jumping
    CHECK(sweep_arrive(29.9, 5000.0, false) == SA_WAIT);
    CHECK(sweep_arrive(30.0, 5000.0, false) == SA_GIVE_UP); // 30 s cap, not arrived
    CHECK(sweep_arrive(30.0, -1.0, true) == SA_GIVE_UP);
    // flee range: a targeter within the range (or unreadable distance) counts, a farther one does not
    CHECK(target_entry_near(4999.0, 5000.0));
    CHECK(target_entry_near(5000.0, 5000.0));
    CHECK(!target_entry_near(5001.0, 5000.0));
    CHECK(!target_entry_near(70000.0, 5000.0));            // 70 km: far
    CHECK(target_entry_near(-1.0, 5000.0));                // unreadable distance counts as near
    CHECK(target_entry_near(-1.0, 1000.0));
    CHECK(!target_entry_near(1500.0, 1000.0));              // 1 km range: 1.5 km is far
}

// far-trip warp for our flights: decision order, landing candidates, sweep reachability
static void t_flight_warp()
{
    // 10 km, warp_trip_km 5, same system and sector, 100 warp items in the drive: warp
    CHECK(flight_warp_why(10000.0, 5, true, 3, 3, false, false, false, false, 100, 4.88) == FW_WARP);
    CHECK(flight_warp_why(4000.0, 5, true, 3, 3, false, false, false, false, 100, 1.95) == FW_NEAR);   // inside the trip distance
    CHECK(flight_warp_why(10000.0, 0, true, 3, 3, false, false, false, false, 100, 4.88) == FW_OFF);   // km 0: warp off
    CHECK(flight_warp_why(10000.0, 5, true, 3, 3, false, false, true, false, 100, 4.88) == FW_AUTOPILOT);   // game autopilot (or docking, passed as one)
    CHECK(flight_warp_why(10000.0, 5, true, 3, 3, false, true, false, false, 100, 4.88) == FW_TRAVEL);
    CHECK(flight_warp_why(10000.0, 5, true, 3, 3, true, false, false, false, 100, 4.88) == FW_DOCKED);
    CHECK(flight_warp_why(10000.0, 5, true, 3, 3, false, false, false, true, 100, 4.88) == FW_PILOTED);
    CHECK(flight_warp_why(10000.0, 5, false, 3, 3, false, false, false, false, 100, 4.88) == FW_OTHER_SYSTEM);
    CHECK(flight_warp_why(10000.0, 5, true, 0, 3, false, false, false, false, 100, 4.88) == FW_WARP);   // one side unknown: allowed
    CHECK(flight_warp_why(10000.0, 5, true, 3, 0, false, false, false, false, 100, 4.88) == FW_WARP);
    CHECK(flight_warp_why(10000.0, 5, true, 0, 0, false, false, false, false, 100, 4.88) == FW_WARP);   // both unknown: allowed
    CHECK(flight_warp_why(10000.0, 5, true, 3, 3, false, false, false, false, 100, 4.88) == FW_WARP);   // same known sector
    CHECK(!sectors_conflict(0, 3) && !sectors_conflict(3, 0) && !sectors_conflict(0, 0) && !sectors_conflict(3, 3));
    CHECK(sectors_conflict(3, 4));   // both known, different
    CHECK(flight_warp_why(10000.0, 5, true, 3, 4, false, false, false, false, 100, 4.88) == FW_WARP);   // sectors do not block a warp
    CHECK(flight_warp_why(10000.0, 5, true, 3, 3, false, false, false, false, 0, 4.88) == FW_NO_FUEL);
    CHECK(!flight_unreachable(FW_OTHER_SECTOR) && flight_unreachable(FW_OTHER_SYSTEM));
    CHECK(!flight_unreachable(FW_NO_FUEL) && !flight_unreachable(FW_WARP));
    // landing candidates toward T = (5000,0,0) from the origin: base 300 m short, 600 m short, 200 m sideways both ways
    const double T[3] = {5000, 0, 0}, dir[3] = {1, 0, 0};
    double L[3];
    landing_candidate(0, T, dir, L); CHECK(std::fabs(L[0] - 4700) < 1e-9 && std::fabs(L[1]) < 1e-9);
    landing_candidate(1, T, dir, L); CHECK(std::fabs(L[0] - 4400) < 1e-9);
    landing_candidate(2, T, dir, L); CHECK(std::fabs(L[0] - 4700) < 1e-9 && std::fabs(L[1] + 200) < 1e-9);
    landing_candidate(3, T, dir, L); CHECK(std::fabs(L[0] - 4700) < 1e-9 && std::fabs(L[1] - 200) < 1e-9);
    CHECK(!point_blocked(20.0, 8.0, 8.0));    // 20 m from an 8 m rock with 8 m clearance: block radius 14.4
    CHECK(point_blocked(10.0, 8.0, 8.0));
    CHECK(point_blocked(30.0, 35.0, 8.0));    // big rock: block radius 36
    CHECK(flight_warp_why(10000.0, 5, true, 3, 3, false, false, false, false, 100, 4.88) == FW_WARP);
}

// tuning (fix/0.2.3-tune): block radius, leg clearance, waypoint candidates and pick, retarget score, 60 s approach cap
static void t_tune_geom()
{
    // retarget score: a blocked candidate loses to a clear one unless it is 1500 m nearer
    CHECK(std::fabs(pick_score(100.0, false) - 100.0) < 1e-9);
    CHECK(pick_score(500.0, true) > pick_score(1000.0, false));
    CHECK(pick_score(2000.0, true) > pick_score(1000.0, false));
    // 60 s cap from the first path event
    CHECK(!appr_capped(0, 999999));                                  // no path event yet
    CHECK(!appr_capped(10000, 69999));
    CHECK(appr_capped(10000, 70000));
    CHECK(!appr_capped(70000, 80000) && appr_capped(70000, 130000));
}

static void t_reg_abs_m()
{
    // chunk (1, 0, -1) + loc raw (65536, 0, 131072) at 65536 raw per m = (2048 + 1, 0, -2048 + 2) m
    const int64_t ch[3] = {1, 0, -1};
    const double loc[3] = {65536.0, 0.0, 131072.0};
    double c[3];
    reg_abs_m(ch, loc, 65536.0, c);
    NEAR(c[0], 2049.0, 1e-9);
    NEAR(c[1], 0.0, 1e-9);
    NEAR(c[2], -2046.0, 1e-9);
}

// ---------- box probe and reg_check parsers (mb_logic.hpp, mb_registry_logic.hpp) ----------
static void t_box_probe_parse()
{
    int sid = 0, mode = -1;
    double lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
    CHECK(probe_parse_box("probe_collision_box:41529:-50:-50:-50:50:50:50", sid, lo, hi, mode));
    CHECK(sid == 41529 && mode == PROBE_BOX_LOCAL && lo[0] == -50.0 && hi[2] == 50.0);
    CHECK(probe_parse_box("probe_collision_box:7:0:0:0:1:2:3:world", sid, lo, hi, mode) && mode == PROBE_BOX_WORLD && hi[1] == 2.0);
    CHECK(probe_parse_box("probe_collision_box:7:0:0:0:1:2:3:raw", sid, lo, hi, mode) && mode == PROBE_BOX_RAW);
    CHECK(probe_parse_box("probe_collision_box:7:0:0:0:1:2:3:local", sid, lo, hi, mode) && mode == PROBE_BOX_LOCAL);
    CHECK(!probe_parse_box("probe_collision_box:7:0:0:0:1:2:3:bogus", sid, lo, hi, mode));
    CHECK(!probe_parse_box("probe_collision_box:7:0:0:0:1:2", sid, lo, hi, mode));        // 6 numbers
    CHECK(!probe_parse_box("probe_collision_box:0:0:0:0:1:2:3", sid, lo, hi, mode));      // ship id
    CHECK(!probe_parse_box("probe_collision_box:x:0:0:0:1:2:3", sid, lo, hi, mode));
    CHECK(!probe_parse_box("probe_collision_box:7:5:0:0:1:2:3", sid, lo, hi, mode));      // min > max on x
    CHECK(!probe_parse_box("probe_collision_box:7:0:0:0:nan:2:3", sid, lo, hi, mode));
    CHECK(!probe_parse_box("probe_collision_box:7::0:0:1:2:3", sid, lo, hi, mode));       // empty number
    CHECK(!probe_parse_box("probe_collision_boxwatch:7:5", sid, lo, hi, mode));           // other command
    double secs = 0.0;
    CHECK(probe_parse_boxwatch("probe_collision_boxwatch:41529:30", sid, secs, mode) && sid == 41529 && secs == 30.0 && mode == PROBE_BOX_LOCAL);
    CHECK(probe_parse_boxwatch("probe_collision_boxwatch:7:20:world", sid, secs, mode) && mode == PROBE_BOX_WORLD && secs == 20.0);
    CHECK(probe_parse_boxwatch("probe_collision_boxwatch:7:500", sid, secs, mode) && secs == PROBE_WATCH_MAX_S);   // clamped
    CHECK(!probe_parse_boxwatch("probe_collision_boxwatch:7:20:raw", sid, secs, mode));   // raw refused
    CHECK(!probe_parse_boxwatch("probe_collision_boxwatch:7", sid, secs, mode));
    CHECK(!probe_parse_boxwatch("probe_collision_boxwatch:7:0", sid, secs, mode));
    CHECK(!probe_parse_boxwatch("probe_collision_boxwatch:7:x", sid, secs, mode));
    CHECK(probe_split("a::b").size() == 3 && probe_split("").size() == 1);
}

static void t_box_probe_uu_fwd()
{
    const double m_lo[3] = {1, 2, 3}, m_hi[3] = {4, 5, 6}, ship[3] = {1000, 0, -200};
    double lo[3], hi[3];
    probe_box_uu(PROBE_BOX_LOCAL, m_lo, m_hi, ship, lo, hi);
    NEAR(lo[0], 100.0, 1e-9); NEAR(lo[1], 200.0, 1e-9); NEAR(lo[2], 300.0, 1e-9); NEAR(hi[2], 600.0, 1e-9);
    probe_box_uu(PROBE_BOX_WORLD, m_lo, m_hi, ship, lo, hi);
    NEAR(lo[0], 1100.0, 1e-9); NEAR(lo[2], 100.0, 1e-9); NEAR(hi[0], 1400.0, 1e-9);
    probe_box_uu(PROBE_BOX_RAW, m_lo, m_hi, ship, lo, hi);
    NEAR(lo[0], 1.0, 1e-9); NEAR(hi[2], 6.0, 1e-9);   // typed numbers as they are
    NEAR(probe_box_fwd_m(0), 25.0, 1e-9);
    NEAR(probe_box_fwd_m(3), 25.0, 1e-9);             // 15 m, floored to 25
    NEAR(probe_box_fwd_m(10), 50.0, 1e-9);
    NEAR(probe_box_fwd_m(20), 100.0, 1e-9);
    double al[3], ah[3], fl[3], fh[3];
    probe_watch_boxes(10, al, ah, fl, fh);
    NEAR(al[0], -50.0, 1e-9); NEAR(ah[2], 50.0, 1e-9);
    NEAR(fl[0], 0.0, 1e-9); NEAR(fh[0], 50.0, 1e-9); NEAR(fl[1], -15.0, 1e-9); NEAR(fh[2], 15.0, 1e-9);
}

// ---------- runner ----------

struct Case { const char* name; void (*fn)(); };

static void t_watchdog()
{
    CHECK(!wd_is_stalled(9.9));
    CHECK(wd_is_stalled(10.0));
    CHECK(wd_is_stalled(120.0));
    CHECK(wd_line_due(0, true, 0.0));          // first line of an episode is due at once
    CHECK(!wd_line_due(1, false, 29.9));       // repeat waits 30 s
    CHECK(wd_line_due(1, false, 30.0));
    CHECK(!wd_line_due(WD_MAX_LINES, true, 999.0)); // hard cap
    CHECK(!wd_line_due(WD_MAX_LINES, false, 999.0));
    CHECK(wd_line_due(WD_MAX_LINES - 1, false, 30.0));
}

static void t_probe()
{
    int sid = 0;
    double secs = 0.0;
    CHECK(probe_parse_watch("probe_avoid_watch:41529:30", sid, secs) && sid == 41529 && secs == 30.0);
    CHECK(probe_parse_watch("probe_avoid_watch:7:500", sid, secs) && sid == 7 && secs == 120.0);   // clamped
    CHECK(!probe_parse_watch("probe_avoid_watch:7", sid, secs));
    CHECK(!probe_parse_watch("probe_avoid_watch:x:5", sid, secs));
    CHECK(!probe_parse_watch("probe_avoid_watch:7:0", sid, secs));
    CHECK(!probe_parse_watch("probe_avoid_watch:7:-3", sid, secs));
    CHECK(!probe_parse_watch("probe_avoid", sid, secs));
    CHECK(probe_parse_sid("probe_avoid:41529", sid) && sid == 41529);
    CHECK(!probe_parse_sid("probe_avoid", sid));
    CHECK(!probe_parse_sid("probe_avoid:", sid));
    CHECK(probe_watch_more(0, 0.0, 30.0));
    CHECK(!probe_watch_more(PROBE_WATCH_MAX_LINES, 0.0, 30.0));   // line cap
    CHECK(!probe_watch_more(PROBE_WATCH_MAX_LINES - 1, 0.0, 30.0)); // last line kept for the end line
    CHECK(probe_watch_more(PROBE_WATCH_MAX_LINES - 2, 0.0, 30.0));
    CHECK(!probe_watch_more(10, 30.0, 30.0));                     // time asked for
    CHECK(probe_name_match(L"bAvoidanceEnabled"));
    CHECK(probe_name_match(L"WorldImpulse"));
    CHECK(probe_name_match(L"bAutopilot"));
    CHECK(!probe_name_match(L"Throttle"));
}

static void t_probe_collision()
{
    CHECK(probe_m_to_q16(1.0) == 65536);
    CHECK(probe_m_to_q16(-0.5) == -32768);
    CHECK(probe_m_to_q16(2.5) == 163840);
    CHECK(probe_m_to_q16(1.0 / 65536.0) == 1);
    CHECK(probe_m_to_q16(0.0) == 0);
    NEAR(probe_m_to_uu(1.25), 125.0, 1e-9);
    CHECK(probe_fwd_m(0) == 5.0);
    CHECK(probe_fwd_m(-3) == 5.0);
    CHECK(probe_fwd_m(1) == 5.0);
    CHECK(probe_fwd_m(3) == 15.0);
    CHECK(probe_fwd_m(10) == 50.0);
    const uint8_t bytes[3] = {0x00, 0xff, 0x0a};
    CHECK(probe_hex(bytes, 3) == L"00 ff 0a");
    CHECK(probe_hex(bytes, 0).empty());
    int sid = 0;
    double v[3] = {0.0, 0.0, 0.0};
    CHECK(probe_parse_call("probe_collision_call:41529:1.5:-2:20", sid, v) && sid == 41529 && v[0] == 1.5 && v[1] == -2.0 && v[2] == 20.0);
    CHECK(probe_parse_call("probe_collision_call:41529:1e2:0:0", sid, v) && v[0] == 100.0);
    CHECK(!probe_parse_call("probe_collision_call:41529:1:2", sid, v));
    CHECK(!probe_parse_call("probe_collision_call:41529:1:2:3:4", sid, v));
    CHECK(!probe_parse_call("probe_collision_call:0:1:2:3", sid, v));
    CHECK(!probe_parse_call("probe_collision_call:41529:x:2:3", sid, v));
    CHECK(!probe_parse_call("probe_collision_call:41529::2:3", sid, v));
    CHECK(!probe_parse_call("probe_collision_call:41529:1:2:nan", sid, v));
    CHECK(!probe_parse_call("probe_avoid:41529:1:2:3", sid, v));
    double secs = 0.0;
    CHECK(probe_parse_cwatch("probe_collision_watch:41529:5", sid, secs) && sid == 41529 && secs == 5.0);
    CHECK(probe_parse_cwatch("probe_collision_watch:7:500", sid, secs) && secs == 120.0);
    CHECK(!probe_parse_cwatch("probe_avoid_watch:7:5", sid, secs));
    CHECK(probe_parse_sid_pfx("probe_collision:41529", "probe_collision:", sid) && sid == 41529);
    CHECK(!probe_parse_sid_pfx("probe_collision:", "probe_collision:", sid));
}

// ---------- mb_registry_logic.hpp (what is left after the registry moved to MSCore) ----------

static void t_reg_helpers()
{
    const double pm[3] = {-1.0, 2047.9, 2048.0};
    int64_t cm[3];
    reg_chunk_of_m(pm, cm);
    CHECK(cm[0] == -1 && cm[1] == 0 && cm[2] == 1);
    RegRock r;
    NEAR(reg_eff_rad(r), REG_RAD_UNKNOWN_M, 1e-12);   // radius not read: the conservative default
    r.rad_known = true; r.rad_m = 8.0;
    NEAR(reg_eff_rad(r), 8.0, 1e-12);
    r.rad_m = -3.0;
    NEAR(reg_eff_rad(r), 0.0, 1e-12);
    r.rad_m = 0.0;
    NEAR(reg_eff_rad(r), 0.0, 1e-12);                 // read and zero stays zero
}

static void t_mining_world_ready()
{
    CHECK(mining_world_ready(true, false));
    CHECK(!mining_world_ready(false, false));
    CHECK(!mining_world_ready(true, true));
    CHECK(!mining_world_ready(false, true));
}

// low power: response grace, dock loop guard, approach timeout and Throttle cap, power name matchers, low_power_return bound
static void t_lowpower()
{
    CHECK(!lowpower_due(9.9));
    CHECK(lowpower_due(10.0));
    CHECK(lowpower_due(12.5));
    CHECK(!lowpower_halt_at_dock(false, true));   // no low-power trip: the dock stage is not stopped
    CHECK(!lowpower_halt_at_dock(true, false));   // power restored at the dock: go on
    CHECK(lowpower_halt_at_dock(true, true));     // still low power after the dock stage of a low-power trip: HALT
    NEAR(approach_timeout_s(300.0, true, 0.333), 300.0 / 0.333, 1e-9);
    CHECK(approach_timeout_s(300.0, false, 0.333) == 300.0);
    CHECK(approach_timeout_s(300.0, true, 0.0) == 300.0);   // unreadable fraction: base
    CHECK(approach_timeout_s(300.0, true, 1.0) == 300.0);   // full speed in low power: base
    CHECK(lowpower_throttle_cap(10, true, 5) == 5);
    CHECK(lowpower_throttle_cap(3, true, 5) == 3);
    CHECK(lowpower_throttle_cap(10, false, 5) == 10);
    CHECK(lowpower_throttle_cap(10, true, 0) == 10);
    CHECK(power_name_match(std::wstring(L"PowerGenRate")));
    CHECK(power_name_match(std::wstring(L"ThrusterPowerDraw")));
    CHECK(power_name_match(std::wstring(L"bInLowPowerMode")));
    CHECK(!power_name_match(std::wstring(L"Health")));
    CHECK(power_obj_match(std::wstring(L"BP_ThrusterComponent_C")));
    CHECK(!power_obj_match(std::wstring(L"DMSPlayerShipObject")));
    const SettingBound* b = find_setting_bound("low_power_return");
    CHECK(b != nullptr);
    double out = -1.0;
    CHECK(b && clamp_setting(*b, 5.0, out));
    CHECK(out == 1.0);
    CHECK(b && !clamp_setting(*b, 0.0, out));
    CHECK(out == 0.0);
}

// probe_power: highlight and buffer matchers, 1 s watch cadence, watch line text
static void t_power_probe_fmt()
{
    CHECK(power_highlight_match(std::wstring(L"bAutoPullFuel")));
    CHECK(power_highlight_match(std::wstring(L"FeedMode")));
    CHECK(power_highlight_match(std::wstring(L"bEnabled")));
    CHECK(!power_highlight_match(std::wstring(L"Health")));
    CHECK(power_buffer_match(std::wstring(L"StoredFuel")));
    CHECK(!power_buffer_match(std::wstring(L"Health")));
    CHECK(power_obj_match(std::wstring(L"BP_FuelCell_C")));
    double acc = 0.0;
    CHECK(!power_watch_due(acc, 0.4));
    CHECK(power_watch_due(acc, 0.7));   // 1.1 s total: due, 0.1 s left over
    CHECK(!power_watch_due(acc, 0.5));
    CHECK(power_watch_due(acc, 0.5));
    const std::wstring line = power_watch_line(3.0, true, true, L"5", L"2", L"fuel=10", L"hydrogen=7");
    CHECK(line.find(L"lp=LOW") != std::wstring::npos);
    CHECK(line.find(L"PowerGenRate=5") != std::wstring::npos);
    CHECK(line.find(L"cargo:hydrogen=7") != std::wstring::npos);
    CHECK(power_watch_line(0.0, false, false, L"-", L"-", L"-", L"-").find(L"lp=unknown") != std::wstring::npos);
}

// power grid rules, brown-out log change, reactor auto input (due / rate / attempt cap), refuel unload rule
static void t_power_grid_auto()
{
    CHECK(power_no_power(40.0, 0.0, 0.0));        // Nickel Miner 1: consumes 40, makes nothing
    CHECK(!power_no_power(0.0, 0.0, 0.0));        // idle, nothing consumed
    CHECK(!power_no_power(200.0, 80.0, 0.4));     // Big Miner 1: brown-out, not dead
    CHECK(power_brownout(200.0, 80.0, 0.4));
    CHECK(power_brownout(280.0, 80.0, 0.29));     // Cleaner 2
    CHECK(!power_brownout(0.0, 80.0, 1.0));       // idle ship
    CHECK(!power_brownout(40.0, 0.0, 0.0));       // dead is not brown-out
    CHECK(power_bo_event(false, true) == 1);
    CHECK(power_bo_event(true, false) == 2);
    CHECK(power_bo_event(true, true) == 0);       // no line while the state holds
    CHECK(power_bo_event(false, false) == 0);
    // grace: no power for 10 s counts as the response, not before
    CHECK(!lowpower_due(9.0));
    CHECK(lowpower_due(10.0));
    double acc = 0.0;
    CHECK(!period_due(acc, 59.0, REACTOR_AUTO_PERIOD_S));
    CHECK(period_due(acc, 1.0, REACTOR_AUTO_PERIOD_S));  // 60 s: due
    CHECK(!period_due(acc, 30.0, REACTOR_AUTO_PERIOD_S));
    // auto input: off -> write once, then rate limit 30 s, then give-up after 3 writes
    CHECK(reactor_auto_action(true, 0, false, 0, 1000) == RA_NONE);             // already on
    CHECK(reactor_auto_action(false, 0, false, 0, 1000) == RA_WRITE);           // first write
    CHECK(reactor_auto_action(false, 1, false, 1000, 20000) == RA_NONE);        // 19 s after the last: rate limited
    CHECK(reactor_auto_action(false, 1, false, 1000, 31000) == RA_WRITE);       // 30 s: next write
    CHECK(reactor_auto_action(false, REACTOR_AUTO_MAX, false, 1000, 99999) == RA_GIVEUP);
    CHECK(reactor_auto_action(false, REACTOR_AUTO_MAX, true, 1000, 99999) == RA_NONE);   // give-up line written once
    CHECK(reactor_auto_action(true, REACTOR_AUTO_MAX, false, 1000, 99999) == RA_NONE);   // on now: nothing
    // refuel: unload first only when full (>= 90 % or no space)
    CHECK(!refuel_needs_unload(27, false));
    CHECK(!refuel_needs_unload(89, false));
    CHECK(refuel_needs_unload(90, false));
    CHECK(refuel_needs_unload(10, true));
    CHECK(!refuel_needs_unload(-1, false));       // unknown cargo: refuel directly
}

static void t_fleet_assign()
{
    reset_globals();
    using M = std::map<int, std::pair<int, int>>;
    const std::vector<std::pair<int, int>> sl = {{0, 10}, {0, 11}, {1, 20}};
    M cur;
    fleet_assign(sl, {1, 2, 3, 4, 5}, cur);
    int n[3] = {0, 0, 0};
    for (auto& kv : cur) for (int k = 0; k < 3; ++k) if (kv.second == sl[k]) ++n[k];
    CHECK(n[0] == 2 && n[1] == 2 && n[2] == 1);
    CHECK(cur[1] == sl[0] && cur[2] == sl[1] && cur[3] == sl[2] && cur[4] == sl[0] && cur[5] == sl[1]);
    M keep = cur;
    fleet_assign(sl, {1, 2, 3, 4, 5, 6}, cur);
    CHECK(cur[1] == keep[1] && cur[5] == keep[5]);
    CHECK(cur[6] == sl[2]);   // emptiest slot (counts 2,2,1)
    fleet_assign({{0, 10}, {1, 20}}, {1, 2, 3, 4, 5, 6}, cur);   // dock 11 removed
    CHECK(cur.size() == 6 && cur[2] != std::make_pair(0, 11) && cur[2].second != 11);
    int m[2] = {0, 0};
    for (auto& kv : cur) { if (kv.second.second == 10) ++m[0]; else if (kv.second.second == 20) ++m[1]; }
    CHECK(m[0] + m[1] == 6 && m[0] >= 2 && m[1] >= 2);
    fleet_assign({}, {1, 2}, cur);
    CHECK(cur.empty());
    M o; fleet_assign({{0, 10}, {0, 11}}, {7}, o);
    CHECK(o[7] == std::make_pair(0, 10));   // tie -> first slot
    M o2; fleet_assign({{0, 10}, {0, 11}}, {8, 7}, o2);
    CHECK(o2[8] == std::make_pair(0, 10) && o2[7] == std::make_pair(0, 11));   // ships list order
    M o3 = {{9, {0, 10}}}; fleet_assign({{0, 10}}, {7}, o3);
    CHECK(o3.count(9) == 0 && o3.count(7) == 1);   // ship not in list dropped
    // eff_cfg
    reset_globals();
    DockTag a; a.id = 30; a.ores = {1}; DockTag b; b.id = 31; b.ores = {1};
    g_dock_tags = {a, b};
    g_fleet_assign[5] = {1, 31};
    Config c = eff_cfg(5);
    CHECK(c.has_items && c.items.size() == 1 && c.items[0].first == std::string(ORE_ITEM[1]) && c.items[0].second == 0);
    CHECK(c.resource == ORE_ITEM[1] && c.ore_docks[1].size() == 2 && c.ore_docks[1][0] == 31 && c.ore_docks[1][1] == 30);
    CHECK(!eff_cfg(6).has_items);
    g_ship_names[5] = "Miner [TITANIUM]";
    c = eff_cfg(5);
    CHECK(c.items.size() == 1 && c.items[0].first == std::string(ORE_ITEM[1]) && c.ore_docks[1][0] == 31);   // ship name is display only: pool ore kept
    g_ship_names.clear(); g_ship_kv[5]["items"] = "ITEM_Silica:9";
    c = eff_cfg(5);
    CHECK(c.items.size() == 1 && c.items[0].first == std::string(ORE_ITEM[1]) && c.ore_docks[1][0] == 31);   // pool ore beats a leftover INI items=
}

static void t_ship_tags()
{
    reset_globals();
    using V = std::vector<std::pair<int, int>>;
    CHECK((ship_tags_parse("[TITANIUM]") == V{{0, 0}}));
    CHECK((ship_tags_parse("[TITANIUM:200]") == V{{0, 200}}));
    CHECK((ship_tags_parse("Miner [Titanium : 200]") == V{{0, 200}}));
    CHECK((ship_tags_parse("[NICKEL:100] [TITANIUM:50]") == V{{1, 100}, {0, 50}}));
    CHECK((ship_tags_parse("[Water Ice:7]") == V{{4, 7}}));
    CHECK((ship_tags_parse("Medium Miner 1 [ICE]") == V{{4, 0}}));
    CHECK((ship_tags_parse("[ice:30]") == V{{4, 30}}));
    CHECK((ship_tags_parse("[FOO] [MISC] [TITANIUM]") == V{{0, 0}}));
    CHECK((ship_tags_parse("[TITANIUM:x]") == V{{0, 0}}));
    CHECK((ship_tags_parse("[TITANIUM:-5]") == V{{0, 0}}));
    CHECK((ship_tags_parse("[TITANIUM:]") == V{{0, 0}}));
    CHECK((ship_tags_parse("[TITANIUM:5] [TITANIUM:9]") == V{{0, 5}}));
    CHECK(ship_tags_parse("[TITANIUM").empty());
    CHECK(ship_tags_parse("no tags").empty());
    CHECK(ship_tags_items(ship_tags_parse("[NICKEL:100] [TITANIUM:50]")) == "ITEM_NickelOre:100,ITEM_TitaniumOre:50");
    reset_globals();
    g_ship_kv[7]["items"] = "ITEM_Silica:9";
    g_ship_names[7] = "[NICKEL:100] [TITANIUM:50]";
    Config c = eff_cfg(7);
    CHECK(c.items.size() == 1);   // name tags have no effect: INI items kept
    CHECK(c.resource == "ITEM_Silica");
    CHECK(c.amount == 9);
    g_item_idx[7] = 1;
    c = eff_cfg(7);
    CHECK(c.resource == "ITEM_Silica");
    CHECK(c.amount == 9);
    g_item_idx.clear();
    g_ship_names[7] = "plain";
    c = eff_cfg(7);
    CHECK(c.resource == "ITEM_Silica");
    c = eff_cfg(8);
    CHECK(c.resource != ORE_ITEM[1]);
    CHECK(g_ship_kv[7]["items"] == "ITEM_Silica:9");
}

static void t_dock_tags()
{
    reset_globals();
    DockTag a = dock_tag_parse(7, "Main [TITANIUM] [auto-filter]");
    CHECK((a.ores == std::vector<int>{0}) && a.autof && !a.misc);
    CHECK((dock_tag_parse(1, "Ice [Water Ice]").ores == std::vector<int>{4}));
    CHECK((dock_tag_parse(1, "[ICE]").ores == std::vector<int>{4}));
    CHECK(dock_tag_parse(1, "[MISC]").misc);
    CHECK(dock_tag_parse(1, "Titanium plates").ores.empty());
    CHECK(dock_tag_parse(1, "[NICKEL").ores.empty());
    CHECK(dock_tag_parse(1, "[FOO] [x]").ores.empty());
    CHECK((dock_tag_parse(1, "[titanium][NICKEL]").ores == std::vector<int>{0, 1}));
    DockTag multi = dock_tag_parse(30, "[AUTO-FILTER] [NICKEL] [COBALT]"); CHECK(multi.autof && (multi.ores == std::vector<int>{1, 2}));
    CHECK((autofilter_pairs({multi}, {Config()}) == std::vector<std::pair<int, int>>{{30, 1}, {30, 2}}));   // several ores: one pair each, tag order (dock_filter.lua spreads them over the slots)
    DockTag ok1 = dock_tag_parse(31, "[AUTO-FILTER] [NICKEL]"); CHECK(ok1.autof && ok1.ores.size() == 1);
    DockTag ms = dock_tag_parse(32, "[MISC] [NICKEL] [COBALT]"); CHECK(ms.misc && ms.ores.size() == 2);
    // fleet_tag_user_owned: Fleet-written single tag with same ore = not user's
    CHECK(!fleet_tag_user_owned(ship_tags_parse("Bob [NICKEL]"), 1));
    CHECK(!fleet_tag_user_owned(ship_tags_parse("Bob [NICKEL]"), 3));   // own entry, ore differs, single tag: still Fleet's
    CHECK(fleet_tag_user_owned(ship_tags_parse("Bob [NICKEL]"), -1));   // no own entry: user's
    CHECK(!fleet_tag_user_owned(ship_tags_parse("Bob"), -1));
    CHECK(!fleet_tag_user_owned(ship_tags_parse("Bob"), 1));
    CHECK(fleet_tag_user_owned(ship_tags_parse("Bob [NICKEL] [COBALT]"), 1));
    g_dock_tags = {dock_tag_parse(10, "[TITANIUM]"), dock_tag_parse(11, "[MISC]")};
    g_cfg.ore_docks[0] = {5, 10}; g_cfg.ore_docks[2] = {9};
    Config c = eff_cfg(1);
    CHECK((c.ore_docks[0] == std::vector<int>{10, 5}));
    CHECK((c.ore_docks[1] == std::vector<int>{11}));
    CHECK((c.ore_docks[2] == std::vector<int>{9}));
    CHECK((g_cfg.ore_docks[0] == std::vector<int>{5, 10}));
    DockTag p1 = dock_tag_parse(20, "[AUTO-FILTER] [NICKEL]"), p2 = dock_tag_parse(21, "[AUTO-FILTER]"), p3 = dock_tag_parse(22, "[AUTO-FILTER] [MISC] [TITANIUM]"), p4 = dock_tag_parse(23, "[COBALT]");
    Config m; m.ore_docks[3] = {21};
    auto pr = autofilter_pairs({p1, p2, p3, p4}, {m});
    CHECK((pr == std::vector<std::pair<int, int>>{{20, 1}, {21, 3}}));
    g_cfg.misc_docks = {40, 11};
    c = eff_cfg(1);
    CHECK((c.misc_docks == std::vector<int>{11, 40}));
    CHECK((c.ore_docks[1] == std::vector<int>{11, 40}));
    CHECK((c.ore_docks[2] == std::vector<int>{9}));
    g_dock_tags.clear();
    c = eff_cfg(1);
    CHECK((c.ore_docks[1] == std::vector<int>{40, 11}));
    std::map<std::string, std::string> kvm{{"unload_docks_misc", "7,8,x"}};
    Config kc; apply_kv(kc, kvm, true);
    CHECK((kc.misc_docks == std::vector<int>{7, 8}));
    Config m2; m2.misc_docks = {21};
    CHECK(autofilter_pairs({p2}, {m, m2}).empty());
    DockTag rf = dock_tag_parse(1, "Fuel [REFUEL] [hydrogen] [Warp]");
    CHECK(rf.refuel && rf.fuel == 5 && !rf.misc);
    CHECK(dock_tag_parse(1, "[REFUEL]").refuel && dock_tag_parse(1, "[REFUEL]").fuel == 0);
    CHECK(dock_tag_parse(1, "[DEUTERIUM]").fuel == 2 && !dock_tag_parse(1, "[DEUTERIUM]").refuel);
    g_dock_tags = {dock_tag_parse(50, "[REFUEL] [HYDROGEN]"), dock_tag_parse(51, "[REFUEL]"), dock_tag_parse(60, "[PARKING] [REFUEL]"), dock_tag_parse(11, "[MISC]")};
    g_cfg.refuel_docks = {9, 51}; g_cfg.misc_docks = {50}; g_cfg.ore_docks[0] = {50, 5};
    c = eff_cfg(1);
    CHECK((c.refuel_docks == std::vector<int>{50, 51, 9}));
    CHECK((c.park_docks == std::vector<int>{60}));
    CHECK((c.misc_docks == std::vector<int>{11}));
    CHECK((c.ore_docks[0] == std::vector<int>{5}));
    CHECK(autofilter_pairs({dock_tag_parse(70, "[REFUEL] [AUTO-FILTER] [NICKEL]")}, {Config()}).empty());
    CHECK((refuel_by_fuel({50, 51, 9}, g_dock_tags, 2) == std::vector<int>{51, 9}));
    CHECK((refuel_by_fuel({50, 51, 9}, g_dock_tags, 1) == std::vector<int>{50, 51, 9}));
    CHECK(refuel_by_fuel({50}, g_dock_tags, 2).empty());   // no serving dock = empty, no fallback
    { Config gc; gc.fuel[0] = {1, 300, 300}; gc.fuel[1] = {1, 300, 300}; gc.fuel[2] = {1, 300, 300};
      int64_t a[N_FUEL] = {800, 0, 0}, b[N_FUEL] = {0, 0, 0}, d[N_FUEL] = {800, 0, 800}, e[N_FUEL] = {-1, 0, 0};
      CHECK(!fuel_group_low(gc, a));        // H800/D0: hydrogen held, not low
      CHECK(fuel_group_low(gc, b));         // H0/D0: low
      CHECK(!fuel_group_low(gc, d));
      CHECK(fuel_group_low(gc, e));         // unreadable member skipped
      Config gd = gc; gd.fuel[0].on = 0;    // only deuterium enabled, hydrogen still counts as held
      CHECK(!fuel_group_low(gd, a) && fuel_group_low(gd, b));
      Config gw = gc; gw.fuel[0].on = 0; gw.fuel[2].on = 0;   // only warp enabled: group never low
      CHECK(!fuel_group_low(gw, b));
      Config gh = gc; gh.fuel[0] = {0, 0, 0}; gh.fuel[2] = {1, 50, 300};   // 2026-12-03: H off thr 0, D on thr 50
      int64_t h0d22[N_FUEL] = {0, 0, 22}, h0d60[N_FUEL] = {0, 0, 60}, h100d22[N_FUEL] = {100, 0, 22};
      CHECK(fuel_group_low(gh, h0d22));     // H 0 not held, D 22 < 50: low
      CHECK(!fuel_group_low(gh, h0d60));    // D 60 held, not low
      CHECK(!fuel_group_low(gh, h100d22)); }  // H 100 held (thr 0): keeps working
    { // dock tags only route: [DEUTERIUM] dock, fuel_deuterium_on=0 -> NO deuterium need, no refuel
      std::vector<DockTag> dt = {dock_tag_parse(70, "[REFUEL] [DEUTERIUM]")};
      Config dc; dc.fuel[0] = {0, 300, 300}; dc.fuel[1] = {1, 300, 300}; dc.fuel[2] = {0, 300, 300}; dc.refuel_docks = {70};
      int64_t none[N_FUEL] = {0, 500, 0};   // H 0, D 0, W 500
      CHECK(!(fuel_need_mask(dc, none) & FUEL_BIT[2]));   // D off: no D need
      CHECK(!fuel_group_low(dc, none));                    // H off + D off: nothing to refuel
      CHECK(dock_offers_fuel(dc, dt, 2));                  // the dock still routes D (routing only)
      CHECK(!dock_offers_fuel(dc, dt, 2, 1 << 2));         // per-ship explicit off stays off
      CHECK(!dock_offers_fuel(dc, dt, 1));                 // warp refuel skipped with only D docks
      dt.push_back(dock_tag_parse(71, "[REFUEL]")); dc.refuel_docks = {70, 71};
      CHECK(dock_offers_fuel(dc, dt, 1) == (dc.fuel[1].on != 0));   // mask-0 dock offers warp
      Config dn = dc; dn.refuel_docks = {71};
      CHECK(dock_offers_fuel(dn, dt, 1)); }
    CHECK((refuel_by_fuel({50, 51, 9}, g_dock_tags, 0) == std::vector<int>{50, 51, 9}));
    Config fc; fc.fuel[0] = {1, 300, 300}; fc.fuel[1] = {0, 300, 300}; fc.fuel[2] = {1, 300, 300};
    int64_t h1[N_FUEL] = {500, 0, 100}, h2[N_FUEL] = {500, 0, 500};
    CHECK(fuel_need_mask(fc, h1) == 2 && fuel_need_mask(fc, h2) == 3);
    using IV = std::vector<int>;
    { std::vector<DockTag> t2 = {dock_tag_parse(218053, "[REFUEL] [WARP]"), dock_tag_parse(515506, "[REFUEL] [WARP]"),
                                 dock_tag_parse(522502, "[REFUEL] [DEUTERIUM]"), dock_tag_parse(522504, "[REFUEL] [DEUTERIUM]")};
      const IV c2 = {218053, 515506, 522502, 522504};
      CHECK(fuel_pick_bit(c2, t2, 6) == 2); CHECK(fuel_pick_bit(c2, t2, 4) == 4); CHECK(fuel_pick_bit(IV{218053}, t2, 2) == 0);
      CHECK((refuel_by_fuel(c2, t2, 2) == IV{522502, 522504}));
      CHECK(fuel_unserved(IV{218053, 515506}, t2, 6) == 2); CHECK(fuel_unserved(c2, t2, 6) == 0);
      Config k2; k2.fuel[1] = {1, 400, 400}; k2.fuel[2] = {1, 400, 400};
      CHECK(!fl_dock_serves(k2, t2, 218053, 2)); CHECK(fl_dock_serves(k2, t2, 218053, 4));
      CHECK(fl_dock_serves(k2, t2, 522502, 6)); CHECK(fl_dock_serves(k2, t2, 0, 2)); }
    std::vector<DockTag> ft = {dock_tag_parse(50, "[REFUEL] [DEUTERIUM]"), dock_tag_parse(51, "[REFUEL]"),
                               dock_tag_parse(52, "[REFUEL] [HYDROGEN] [DEUTERIUM]"), dock_tag_parse(53, "[REFUEL] [WARP]")};
    Config uc; uc.fuel[0] = {1, 300, 300}; uc.fuel[1] = {1, 300, 300}; uc.fuel[2] = {0, 300, 300};
    CHECK(dock_fuel_idx(uc, ft, 50) == IV{2});
    CHECK(dock_fuel_idx(uc, ft, 51) == (IV{0, 1}));
    CHECK(dock_fuel_idx(uc, ft, 99) == (IV{0, 1}));
    CHECK(dock_fuel_idx(uc, ft, 52) == (IV{0, 2}));
    CHECK(dock_fuel_idx(uc, ft, 50, 4).empty());
    CHECK(dock_fuel_idx(fc, ft, 53) == IV{1});
    reset_globals();
}

static void t_parking()
{
    reset_globals();
    CHECK(dock_tag_parse(1, "[PARKING]").park);
    DockTag pb = dock_tag_parse(2, "Bay [parking] [titanium]"); CHECK(pb.park && (pb.ores == std::vector<int>{0}));
    CHECK(!dock_tag_parse(1, "[PARK]").park);
    g_dock_tags = {dock_tag_parse(9, "[PARKING]")};
    g_cfg.misc_docks = {9}; g_cfg.ore_docks[0] = {9, 5}; g_cfg.refuel_docks = {9};
    Config c = eff_cfg(1);
    CHECK(c.misc_docks.empty() && c.refuel_docks.empty());
    CHECK((c.ore_docks[0] == std::vector<int>{5}));
    CHECK(c.ore_docks[1].empty());
    DockTag pa = dock_tag_parse(8, "[PARKING] [AUTO-FILTER] [NICKEL]");
    Config m; CHECK(autofilter_pairs({pa}, {m}).empty());
    g_dock_tags.clear();
    std::vector<DockTag> mix = {dock_tag_parse(3, "[PARKING]"), dock_tag_parse(5, "[MISC]"), dock_tag_parse(9, "[PARKING]")};
    CHECK((park_ids(mix) == std::vector<int>{3, 9}));
    CHECK((park_order({1, 2, 3}, {500, -1, 100}) == std::vector<int>{3, 1, 2}));
    CHECK(!park_wanted({}, 0, false, false));
    CHECK(!park_wanted({3}, 0, true, false));
    CHECK(!park_wanted({3}, 0, false, true));
    CHECK(!park_wanted({3}, 3, false, false));
    CHECK(park_wanted({3}, 0, false, false));
    // manual parking_docks merged with tags; stripped from other lists
    reset_globals();
    g_dock_tags = {dock_tag_parse(9, "[PARKING]")};
    g_cfg.park_docks = {7, 9}; g_cfg.ore_docks[1] = {7, 3}; g_cfg.misc_docks = {7}; g_cfg.refuel_docks = {7};
    Config e = eff_cfg(1);
    CHECK((e.park_docks == std::vector<int>{9, 7}));
    CHECK((e.ore_docks[1] == std::vector<int>{3}));
    CHECK(e.misc_docks.empty() && e.refuel_docks.empty());
    { Config k; apply_kv(k, {{"parking_docks", "4,5,x"}}, false); CHECK((k.park_docks == std::vector<int>{4, 5})); }
    g_ship_kv[1] = {{"parking_docks", "8"}};
    CHECK((eff_cfg(1).park_docks == std::vector<int>{9, 8}));
    { Config pc; pc.park_docks = {7}; CHECK(autofilter_pairs({dock_tag_parse(7, "[AUTO-FILTER] [NICKEL]")}, {pc}).empty()); }
    reset_globals();
}

// ship no-go sphere (mining ships as blockers): zone test, yield timer, tiebreak, path through a ship sphere, leaving-sphere ignore
static void t_ship_zone()
{
    CHECK(zone_hold_for(false, 0, 1, 5, 2));
    CHECK(zone_hold_for(true, 10, 1, 20, 2));
    CHECK(!zone_hold_for(true, 20, 1, 10, 2));
    CHECK(zone_hold_for(true, 10, 1, 10, 2));
    CHECK(!zone_hold_for(true, 10, 2, 10, 1));
    CHECK(!beam_yield_due(14.9));
    CHECK(beam_yield_due(15.0));
    const double o[3] = {0, 0, 0}, p49[3] = {49, 0, 0}, p51[3] = {51, 0, 0};
    CHECK(in_ship_zone(p49, o));
    CHECK(!in_ship_zone(p51, o));
    PathRock sr;
    sr.c[0] = sr.c[1] = sr.c[2] = 0.0;
    sr.r = block_r_m(ship_zone_rad_m(), 20.0);
    const double a1[3] = {-1000, 60, 0}, b1[3] = {1000, 60, 0}, a2[3] = {-1000, 200, 0}, b2[3] = {1000, 200, 0};
    double dd = 0.0;
    CHECK(path_first_blocker(a1, b1, &sr, 1, dd) == 0);
    CHECK(path_first_blocker(a2, b2, &sr, 1, dd) == -1);
    const double ia[3] = {50, 0, 0}, ib[3] = {200, 0, 0}, ib2[3] = {-200, 0, 0};
    CHECK(ship_blk_ignore(ia, ib, o, 320.0));
    CHECK(!ship_blk_ignore(ia, ib2, o, 320.0));
}

static void t_shield_from_raw()
{
    // raw PNum Value is Q16: 65536 = 1 unit; negative = unreadable (-1); whole units floor
    CHECK(shield_from_raw(-65536) == -1);
    CHECK(shield_from_raw(0) == 0);
    CHECK(shield_from_raw(65536LL * 60) == 60);
    CHECK(shield_from_raw(65536LL * 60 + 100) == 60);
}

static void t_data_dir()
{
    namespace fs = std::filesystem;
    // Fleet's data folder is its own DLL folder
    CHECK(mb_data_dir_from("X/Mods/MSFleet/dlls") == fs::path("X/Mods/MSFleet/dlls"));
    CHECK(mb_data_dir_from(mb_data_dir_from("X/Mods/MSFleet/dlls")) == mb_data_dir_from("X/Mods/MSFleet/dlls"));
    // standalone detection by module path (case and slash style ignored, exact file name)
    CHECK(mb_is_standalone_path(L"C:\\G\\ue4ss\\Mods\\MiningBenchMod\\dlls\\main.dll"));
    CHECK(mb_is_standalone_path(L"C:/G/ue4ss/Mods/MiningBenchMod/dlls/main.dll"));
    CHECK(mb_is_standalone_path(L"C:\\G\\UE4SS\\MODS\\MININGBENCHMOD\\DLLS\\MAIN.DLL"));
    CHECK(!mb_is_standalone_path(L"C:\\G\\ue4ss\\Mods\\MSFleet\\dlls\\main.dll"));
    CHECK(!mb_is_standalone_path(L"C:\\G\\ue4ss\\Mods\\ShipControl\\dlls\\main.dll"));
    CHECK(!mb_is_standalone_path(L"C:\\G\\ue4ss\\Mods\\MiningBenchMod\\dlls\\other.dll"));
    CHECK(!mb_is_standalone_path(L""));
}

static void t_fleetlogic()
{
    const std::set<int> p = fl_parse_ids("5\r\n  7 \n\nabc\n0\n-3\n5\n12x\n9\n");
    CHECK(p.size() == 3);
    CHECK(p.count(5) && p.count(7) && p.count(9));
    CHECK(fl_parse_ids("").empty());
    CHECK(fl_parse_ids("0\n-1\nx\n").empty());
    CHECK(fl_encode_ids({9, 2, 5}) == "2\n5\n9\n");
    CHECK(fl_encode_ids({}).empty());
    const std::set<int> rt = {1, 40, 3};
    CHECK(fl_parse_ids(fl_encode_ids(rt)) == rt);
    CHECK(fl_caps(false, false) == 0);
    CHECK(fl_caps(true, false) == 1);
    CHECK(fl_caps(false, true) == 2);
    CHECK(fl_caps(true, true) == 3);
    CHECK(!fl_laser_ok(0) && fl_laser_ok(1) && !fl_laser_ok(2) && fl_laser_ok(3));
    CHECK(laser_dropped(true, false) && !laser_dropped(true, true) && !laser_dropped(false, false) && !laser_dropped(false, true));
    // MSCore mining caps -> presence read and Fleet caps (API 15)
    CHECK(pres_read_of_caps(-1) == -1 && pres_read_of_caps(0) == 0 && pres_read_of_caps(1) == 1 && pres_read_of_caps(2) == 1 && pres_read_of_caps(3) == 1);
    CHECK(pres_read_of_caps(4) == 0 && pres_read_of_caps(-1) == -1 && clean_only_caps(2) && !clean_only_caps(1) && !clean_only_caps(3) && !clean_only_caps(-1));
    CHECK(log_pass(L"CLEAN ship=1 start", false, false) == true);
    CHECK(fl_caps_of_mscore(-1) == 0 && fl_caps_of_mscore(1) == 1 && fl_caps_of_mscore(2) == 2 && fl_caps_of_mscore(3) == 3);
    CHECK(fl_role_mask(-1) == 7 && fl_role_mask(-2) == 7 && !fl_role_ok(fl_role_mask(-1), FL_R_ATTACK) && !fl_role_ok(fl_role_mask(-1), FL_R_DEFEND));
    { std::set<int> e = {5, 6}; const std::set<int> r = fl_esc_blk_ids(e, 9); CHECK(r.size() == 3 && r.count(5) && r.count(9)); CHECK(fl_esc_blk_ids(e, 0).size() == 2); }
    CHECK(fl_role_mask(0) == (2 | 4) && fl_role_mask(1) == (1 | 2 | 4) && fl_role_mask(4) == (2 | 4 | 8 | 16) && fl_role_mask(5) == 31);
    CHECK(fl_role_mask(2) == (2 | 4 | 32) && fl_role_mask(16) == (2 | 4));
    CHECK(fl_role_ok(fl_role_mask(0), FL_R_HAUL) && !fl_role_ok(fl_role_mask(0), FL_R_ATTACK) && !fl_role_ok(fl_role_mask(0), FL_R_MINE));
    CHECK(fl_row(4, "a|b", 3, true, false, "", 50, 0, 100, "") == "4|a b|3|1|0|-|50|0|100|-\n");
    CHECK(fl_row(4, "n\r\n", 1, false, true, "o|w", -1, -1, -1, "-") == "4|n  |1|0|1|o w|-1|-1|-1|-\n");
    CHECK(fl_row(1, "x", 0, false, false, "z", -5, 250, 101, "Nickel:7:D") == "1|x|0|0|0|z|-1|100|100|Nickel:7:D\n");
    CHECK(fl_row(1, "a|b|c", 0, false, false, "z", 1, 2, 3, "").find("a b c|") != std::string::npos);
    CHECK(fl_dist_q(-3) == -1 && fl_dist_q(532) == 530 && fl_dist_q(1449) == 1400 && fl_dist_q(33400) == 33000 && fl_dist_q(0) == 0);
    // integration: Mine role with INI items= still considered, user ore tag in name not; default pool row; assign shape for jobs_model.lua
    CHECK(fl_mine_considered(true, false) && !fl_mine_considered(true, true) && !fl_mine_considered(false, false));
    CHECK(fleet_tag_user_owned(ship_tags_parse("Bob [NICKEL]"), -1) && !fl_mine_considered(true, fleet_tag_user_owned(ship_tags_parse("Bob [NICKEL]"), -1)));
    CHECK(fl_mine_considered(true, fleet_tag_user_owned(ship_tags_parse("Bob"), -1)));
    // lost FleetTags entry: exact single tag = pool ore -> Fleet's; differs / amount / two tags / no pool row -> user's
    {
        auto user = [](const char* nm, int fleet_ore, int pool_ore) { const auto t = ship_tags_parse(nm); return fleet_tag_user_owned(t, fleet_ore) && !fl_tag_pool_match(t, pool_ore); };
        CHECK(!user("Bob [NICKEL]", -1, 1));
        CHECK(user("Bob [NICKEL]", -1, 2));
        CHECK(user("Bob [NICKEL:100]", -1, 1));
        CHECK(user("Bob [NICKEL] [COBALT]", -1, 1));
        CHECK(user("Bob [NICKEL]", -1, -1));
        CHECK(!user("Bob [NICKEL]", 1, -1));   // own entry still Fleet's
        CHECK(!user("Bob", -1, 1));
    }
    CHECK(pl_encode({pl_default_row("titanium", 5)}) == "titanium:5:0:1:0:0:180");   // same literal as tests/test_fleet_pooldef.py
    CHECK(pl_active(pl_default_row("silica", 9)) && pl_parse("titanium:5:0:0:0:0:180")[0].autom == 0);
    CHECK(fl_assign(4, 65281, "Bay 1") == "Water ice:65281:Bay 1" && fl_assign(4, 65281, "") == "Water ice:65281:65281");   // jobs_model: ore label, dockId, dockName
    CHECK(fl_assign(0, 70123, "Dock Alpha") == "Titanium:70123:Dock Alpha");
    CHECK(fl_assign(-1, 5, "D") == "-" && fl_assign(9, 5, "D") == "-" && fl_assign(1, 0, "D") == "-" && fl_assign(1, -3, "D") == "-");   // 9 ores now (index 7, 8 valid)
    CHECK(fl_assign(2, 9, "a:b|c\r\nd") == "Cobalt:9:a b c  d");
    CHECK(fl_assign(3, 42, "") == "Iridium:42:42");
    CHECK(fl_ore_label(4) == "Water ice" && fl_ore_label(5) == "Silica" && fl_ore_label(6) == "Graphite" && fl_ore_label(1) == "Nickel");
    CHECK(fl_ore_label(-1).empty() && fl_ore_label(9).empty() && fl_ore_label(7) == "Lonsdaleite");   // 9 ores (E2/E3): index 7 Lonsdaleite, 8 Strange Matter Crystal
    CHECK(fl_assign(6, 3, "G").find('|') == std::string::npos);
    CHECK(fl_row(2, "s", 1, false, true, "o", 1, 2, 3, fl_assign(0, 8, "X")) == "2|s|1|0|1|o|1|2|3|Titanium:8:X\n");
    {   // FleetShips row patch: same cached rows, new plan -> only the assign column changes
        std::vector<FlRowIn> rows = {FlRowIn{4, "a", 3, true, "", 50, 0, 100}, FlRowIn{5, "b|c", 1, false, "o", -1, -1, -1}};
        std::map<int, std::pair<int, int>> as;
        auto txt = [&](int id) { const auto a = as.find(id); return a == as.end() ? std::string() : fl_assign(a->second.first, a->second.second, "D"); };
        const std::string t0 = fl_rows_text(rows, txt);
        CHECK(t0 == "4|a|3|0|1|-|50|0|100|-\n5|b c|1|0|0|o|-1|-1|-1|-\n");
        as[5] = {1, 9};
        const std::string t1 = fl_rows_text(rows, txt);
        CHECK(t1 != t0 && t1 == "4|a|3|0|1|-|50|0|100|-\n5|b c|1|0|0|o|-1|-1|-1|Nickel:9:D\n");
        CHECK(fl_rows_text(std::vector<FlRowIn>{}, txt).empty());
    }
    {   // pool learning: assigned ore item, trip-start snapshot, skip reasons, log rate limit
        const char* items[3] = {"I0", "I1", "I2"};
        CHECK(std::string(fl_learn_item(1, items, 3)) == "I1" && !fl_learn_item(-1, items, 3) && !fl_learn_item(3, items, 3));
        std::map<int, std::pair<int, int>> as = {{7, {1, 65}}};
        const FlTrip t = fl_trip_snap(100.0, as, 7, 3);
        CHECK(t.t0 == 100.0 && t.ore == 1 && t.dock == 65);
        as[7] = {2, 70};   // re-plan mid-trip: the snapshot keeps the trip-start ore/dock
        CHECK(t.ore == 1 && t.dock == 65 && fl_trip_snap(101.0, as, 7, 3).ore == 2);
        std::map<int, std::pair<int, int>> bad = {{9, {5, 1}}, {10, {1, 0}}};
        CHECK(fl_trip_snap(5.0, as, 8, 3).ore == -1 && fl_trip_snap(5.0, bad, 9, 3).ore == -1 && fl_trip_snap(5.0, bad, 10, 3).ore == -1);
        CHECK(std::string(fl_learn_skip(-1, 10, 0)) == "no-assign" && std::string(fl_learn_skip(1, -1, 0)) == "neg" && std::string(fl_learn_skip(1, 10, -1)) == "neg" && std::string(fl_learn_skip(1, 5, 6)) == "neg");
        CHECK(std::string(fl_learn_skip(1, 5, 5)) == "items<=0" && std::string(fl_learn_skip(1, 10, 4)).empty());
        std::map<std::string, double> last;
        CHECK(fl_skip_log_ok(last, "7:chain", 0) && !fl_skip_log_ok(last, "7:chain", 29) && fl_skip_log_ok(last, "7:neg", 29) && fl_skip_log_ok(last, "7:chain", 30));
    }
    CHECK(fl_pct(50, 100) == 50 && fl_pct(1, 3) == 33 && fl_pct(2, 3) == 67);
    CHECK(fl_pct(5, 0) == -1 && fl_pct(-1, 10) == -1 && fl_pct(std::nan(""), 10) == -1);
    CHECK(fl_pct(150, 100) == 100 && fl_pct(0, 10) == 0);
    CHECK(fl_power_pct(100, 50) == 50 && fl_power_pct(0, 5) == -1 && fl_power_pct(10, 50) == 100);
    CHECK(fl_power_pct(std::nan(""), 5) == -1 && fl_power_pct(10, std::nan("")) == -1 && fl_power_pct(-1, 5) == -1);
    CHECK(fl_speed(0,0,0,0,0,0,1) == 0 && fl_speed(0,0,0,10000,0,0,1) == 100 && fl_speed(0,0,0,100,0,0,1) == 1);
    CHECK(fl_speed(0,0,0,100,0,0,0) == -1 && fl_speed(0,0,0,100,0,0,6) == -1 && fl_speed(0,0,0,100,0,0,-1) == -1);
    CHECK(fl_speed(0,0,0,100,0,0,std::nan("")) == -1 && fl_speed(std::nan(""),0,0,1,1,1,1) == -1);
    CHECK(fl_speed(0,0,0,300,400,0,1) == 5 && fl_speed(0,0,0,300,400,0,2) == 3);
    CHECK(fl_detail_head(4, 12, 50, 90, 100, -1, -1, 3, 10, true, 12) == "4|12|50|90|100|-1|-1|3|10|1|12\n");
    CHECK(fl_detail_head(1, -5, -2, -3, -4, -5, -6, -7, -8, false, -9) == "1|-1|-1|-1|-1|-1|-1|-1|-1|0|-1\n");
    CHECK(fl_detail_head(1, 0, 250, 0, 0, 0, 0, 0, 0, false, 0) == "1|0|100|0|0|0|0|0|0|0|0\n");
    CHECK(fl_detail_head(2, 0, 0, 0, 0, 0, 0, 5, 20, false, 22) == "2|0|0|0|0|0|0|5|20|0|22\n");
    CHECK(fl_detail_head(2, 0, 0, 0, 0, 0, 0, 5, 20, false, -1) == "2|0|0|0|0|0|0|5|20|0|-1\n");
    CHECK(fl_detail_head(2, 0, 0, 0, 0, 0, 0, 5, 20, true, 22).substr(0, 8) == "2|0|0|0|" && fl_detail_head(2, 0, 0, 0, 0, 0, 0, 5, 20, true, 22).find("|1|22\n") != std::string::npos);
    CHECK(fl_detail_item("a|b", 5, "") == "a b|5|-\n");
    CHECK(fl_detail_item("x", -9, "K") == "x|0|K\n");
    CHECK(fl_detail_item("n\r\n", 1, "k|\ny") == "n  |1|k  y\n");
    CHECK(fl_detail_item("Titanium", 1234567890123LL, "ITEM_TitaniumOre") == "Titanium|1234567890123|ITEM_TitaniumOre\n");
    CHECK(fl_detail_head(7, 0, 0, 1, 1, 1, 1, 0, 0, false, 3).back() == '\n');
    CHECK(!fl_is_capable(false, false));
    CHECK(fl_is_capable(true, false) && fl_is_capable(false, true) && fl_is_capable(true, true));
}

static void t_fleet_nonmining()
{
    // is_mining_ship rule (std::find over g_mine_ids): same expression on a local list
    std::vector<int> mining;
    auto is_b = [&](int s) { return std::find(mining.begin(), mining.end(), s) != mining.end(); };
    CHECK(!is_b(42361));
    mining = {7, 9};
    CHECK(is_b(7) && is_b(9));
    CHECK(!is_b(42361));
    // net hooks: lookup with default, never inserts
    struct St { int st = 0; double t = 0.0; };
    std::map<int, St> gm;
    gm[7].t = 3.5;
    const size_t n0 = gm.size();
    const St d{};
    CHECK(fl_get_or(gm, 42361, d).t == 0.0);
    CHECK(fl_get_or(gm, 42361, d).st == 0);
    CHECK(gm.size() == n0);
    CHECK(fl_get_or(gm, 7, d).t == 3.5);
    CHECK(gm.size() == n0 && gm.count(42361) == 0);
    // unmanaged holder release
    CHECK(fl_unmanaged_release(false, false, true));
    CHECK(!fl_unmanaged_release(true, false, true));    // mining ship: never touched here
    CHECK(!fl_unmanaged_release(false, true, true));    // job running: let it finish
    CHECK(!fl_unmanaged_release(false, false, false));  // not holding
    // claim decision
    CHECK(fl_should_claim(true, false));
    CHECK(!fl_should_claim(true, true));
    CHECK(!fl_should_claim(false, false));
    CHECK(!fl_should_claim(false, true));
}

typedef std::vector<int> Plan;
static void t_act_stop_hold()
{
    // stop_all alone = just the stop, same for mining and non-mining
    CHECK((fl_action_plan("stop_all", true) == Plan{FS_STOP_ALL}));
    CHECK((fl_action_plan("stop_all", false) == Plan{FS_STOP_ALL}));
    // Start loop / Hold (mine_stop): no stop first (Mining UI sends the command alone)
    CHECK((fl_action_plan("mine_start", true) == Plan{FS_MINE_START}));
    CHECK((fl_action_plan("mine_stop", true) == Plan{FS_MINE_STOP}));
    CHECK((fl_action_plan("mine_start", false) == fl_action_plan("mine_start", true)));   // the act itself refuses a non-mining ship (no MineSt)
    CHECK((fl_action_plan("mine_stop", false) == fl_action_plan("mine_stop", true)));
    // Warp to sector: one ship, no stop
    CHECK((fl_action_plan("warp_belt", true) == Plan{FS_WARP_BELT}));
    CHECK((fl_action_plan("warp_belt", false) == Plan{FS_WARP_BELT}));
}
static void t_act_dock_group()
{
    const char* cmds[] = { "dock_mining", "dock_refuel", "dock_auto" };   // Unload, Refuel, Dock(All)
    for (const char* c : cmds)
    {
        const Plan pb = fl_action_plan(c, true), pn = fl_action_plan(c, false);
        CHECK(pb.size() == 2 && pn.size() == 2);
        CHECK(pb[0] == FS_STOP_ALL && pn[0] == FS_STOP_ALL);   // stop first, mining and non-mining
        CHECK(pb[1] == FS_DOCK_TRIP);                          // mining: trip/hold states
        CHECK(pn[1] == FS_DOCK_JOB);                           // non-mining: dock job, never a MineSt
    }
}
static void t_act_undock_park_collect()
{
    CHECK((fl_action_plan("undock", true) == Plan{FS_STOP_ALL, FS_UNDOCK}));
    CHECK((fl_action_plan("undock", false) == Plan{FS_STOP_ALL, FS_UNDOCK}));
    CHECK((fl_action_plan("collect_ore", true) == Plan{FS_STOP_ALL, FS_COLLECT}));
    CHECK((fl_action_plan("collect_ore", false) == Plan{FS_STOP_ALL, FS_COLLECT}));
    CHECK((fl_action_plan("park", true) == Plan{FS_STOP_ALL, FS_PARK}));
    CHECK((fl_action_plan("park", false) == Plan{FS_STOP_ALL, FS_PARK}));     // park is FINAL for any ship (no mining check, E3)
    // Dock picker: dock_to:<id>
    CHECK((fl_action_plan("dock_to:12", true) == Plan{FS_STOP_ALL, FS_DOCK_TO}));
    CHECK((fl_action_plan("dock_to:12", false) == Plan{FS_STOP_ALL, FS_DOCK_TO}));
    // Recall: stop first, then the recall step (undock, warp to player sector, best-effort dock) for any ship
    CHECK((fl_action_plan("recall", true) == Plan{FS_STOP_ALL, FS_RECALL}));
    CHECK((fl_action_plan("recall", false) == Plan{FS_STOP_ALL, FS_RECALL}));
}
static void t_act_unknown_idem()
{
    CHECK(fl_action_plan("", true).empty() && fl_action_plan("", false).empty());
    CHECK(fl_action_plan("nope", true).empty());
    CHECK(fl_action_plan("laser_on", true).empty());         // dev commands are not actions
    CHECK(fl_action_plan("stop_all_ships", true).empty());   // global fan-out stays in run_cmd (act_stop per mining ship)
    CHECK(fl_action_plan("mine_start_all", true).empty());
    CHECK(fl_action_plan("dock_to", true).empty());          // no colon: not the picker command
    // every plan that holds STOP_ALL has it FIRST and only once
    const char* all[] = { "stop_all", "dock_mining", "dock_refuel", "dock_auto", "undock", "recall", "park", "collect_ore", "dock_to:3" };
    for (const char* c : all) for (int b = 0; b < 2; ++b)
    {
        const Plan p = fl_action_plan(c, b != 0);
        CHECK(!p.empty() && p[0] == FS_STOP_ALL && std::count(p.begin(), p.end(), (int)FS_STOP_ALL) == 1);
    }
    // fake ship state: stop twice (Mining UI stop_all + the action's own stop) changes nothing the second time
    struct Fake { bool halted = false; bool slot = true; bool pick = true; int jobs = 1; bool autopilot = true; int stops = 0;
        void stop() { halted = true; slot = false; pick = false; jobs = 0; autopilot = false; ++stops; } };
    Fake f; f.stop();
    CHECK(f.halted && !f.slot && !f.pick && f.jobs == 0 && !f.autopilot);
    Fake g = f; g.stop();
    CHECK(g.halted == f.halted && g.slot == f.slot && g.pick == f.pick && g.jobs == f.jobs && g.autopilot == f.autopilot && g.stops == 2);
    // UI sends {stop_all, dock_refuel}; engine plan for dock_refuel also starts with a stop: two stops, same end state as one
    Fake h; for (int st : Plan{FS_STOP_ALL}) { (void)st; h.stop(); } for (int st : fl_action_plan("dock_refuel", true)) if (st == FS_STOP_ALL) h.stop();
    CHECK(h.stops == 2 && h.halted && !h.slot && !h.pick && h.jobs == 0);
}

static void t_repair()
{
    CHECK(fl_repair_need(100, 100) == 0);
    CHECK(fl_repair_need(99, 100) == 1);
    CHECK(fl_repair_need(90, 100) == 1);
    CHECK(fl_repair_need(89, 100) == 2);
    CHECK(fl_repair_need(70, 100) == 3);
    CHECK(fl_repair_need(-5, 100) == 11);
    CHECK(fl_repair_need(120, 100) == 0);
    CHECK(fl_repair_next(0, 1, 5.0) == 2);
    CHECK(fl_repair_next(3, 1, 0.5) == 0);
    CHECK(fl_repair_next(3, 0, 1.0) == 1);
    CHECK(fl_repair_next(3, 2, 2.0) == 1);
    CHECK(fl_repair_next(3, 3, 2.0) == 3);
    CHECK(fl_repair_next(-1, 1, 9.0) == 2);
    CHECK(fl_repair_wanted(true, true, true));
    CHECK(!fl_repair_wanted(false, true, true));
    CHECK(!fl_repair_wanted(true, false, true));
    CHECK(!fl_repair_wanted(true, true, false));
    CHECK(fl_refuel_done_next(true, false, true) == FL_RD_RESUME);
    CHECK(fl_refuel_done_next(true, true, true) == FL_RD_PARK);
    CHECK(fl_refuel_done_next(false, false, true) == FL_RD_PARK);
    CHECK(fl_refuel_done_next(false, false, false) == FL_RD_UNDOCK);
    CHECK(fl_refuel_done_next(true, true, false) == FL_RD_UNDOCK);
    CHECK(fl_park_blocked(true, false, false));
    CHECK(!fl_park_blocked(true, false, true));
    CHECK(fl_park_blocked(false, true, true));
    CHECK(!fl_park_blocked(false, false, false));
    Config c;
    CHECK(!c.fleet_repair_on_refuel);
    std::map<std::string, std::string> kv; kv["fleet_repair_on_refuel"] = "1";
    apply_kv(c, kv, true);                          // global only: a per-ship section does not set it
    CHECK(!c.fleet_repair_on_refuel);
    const SettingBound* b = find_setting_bound("fleet_repair_on_refuel");
    CHECK(b && b->min == 0 && b->max == 1);
}

// removed docks: dock memory rules + apply_dock_tags known-dock filter
static void t_dock_known()
{
    CHECK(fl_dock_gone(true, false));      // unseen + station loaded = gone
    CHECK(!fl_dock_gone(false, false));    // unseen + station unloaded = kept (stale)
    CHECK(!fl_dock_row_ok(true, false, false)); CHECK(fl_dock_row_ok(true, false, true));   // dead object = dropped
    CHECK(!fl_dock_row_ok(true, false, true, 0)); CHECK(fl_dock_row_ok(true, false, true, 1)); CHECK(fl_dock_row_ok(true, false, true, -1));   // unlisted (MSCore 30) = dropped
    CHECK(!fl_dock_known_valid(false, false, 1));   // first empty scan = keep everything
    CHECK(fl_dock_known_valid(false, false, 2));    // second empty scan = valid (all docks removed)
    CHECK(fl_dock_known_valid(false, true, 0)); CHECK(fl_dock_known_valid(true, false, 0));
    std::map<int, std::string> rows{{1, "a"}, {2, "b"}};
    CHECK(fl_dock_known(rows) == (std::set<int>{1, 2}));
    g_dock_tags.clear();
    g_dock_known = {1, 2}; g_dock_known_valid = true;
    Config c; c.park_docks = {1, 2, 3}; c.refuel_docks = {9}; c.misc_docks = {3}; c.ore_docks[0] = {4};
    c.ore_docks[1] = {2, 4};
    apply_dock_tags(c);
    CHECK((c.park_docks == std::vector<int>{1, 2}));
    CHECK(c.refuel_docks.empty() && c.misc_docks.empty() && c.ore_docks[0].empty());   // 9, 3, 4 removed
    CHECK((c.ore_docks[1].empty()));   // 2 is parking, 4 removed
    g_dock_known_valid = false;
    Config d; d.park_docks = {1, 2, 3}; apply_dock_tags(d);
    CHECK((d.park_docks == std::vector<int>{1, 2, 3}));   // invalid: unchanged
    g_dock_known = {}; g_dock_known_valid = true;
    Config e; e.park_docks = {1, 2, 3}; apply_dock_tags(e);
    CHECK(e.park_docks.empty());                           // all removed
    g_dock_known_valid = false; g_dock_known.clear();
}

// station names: 60 s walk throttle, busy tick skip, and the fleet_station_names kill-switch bound/clamp
static void t_stations_stale()
{
    // a dock not seen is gone only when its station is loaded; otherwise it is kept as stale
    CHECK(fl_dock_gone(true, false));
    CHECK(!fl_dock_gone(true, true));
    CHECK(!fl_dock_gone(false, false));
    CHECK(!fl_dock_gone(false, true));
    // MSCore pad flags: valid bit clear = unknown (-1); bit0 = player station class
    CHECK(fl_station_player(0) == -1);
    CHECK(fl_station_player(1) == -1);
    CHECK(fl_station_player(2) == 0);
    CHECK(fl_station_player(3) == 1);
    // stations.json row: '|', CR, LF in the name become spaces; stale and player as given
    {
        const RowObj r = fl_station_row(41740, "A|B\r\n", 2, true, -1);
        std::string v;
        CHECK(rv_str_get(r, "name", v) && v == "A B  ");
        CHECK(rv_str_get(r, "stale", v) && v == "1");
        CHECK(rv_str_get(r, "player", v) && v == "-1");
    }
}

static void t_station_names()
{
    // throttle: never walked + idle = walk; busy = no walk; 60 s exactly = walk, 59.9 s = no walk
    CHECK(fl_station_walk_due(100000ULL, 0ULL, false));
    CHECK(!fl_station_walk_due(100000ULL, 0ULL, true));
    CHECK(!fl_station_walk_due(100000ULL, 50000ULL, false));
    CHECK(!fl_station_walk_due(159999ULL, 100000ULL, false));
    CHECK(fl_station_walk_due(160000ULL, 100000ULL, false));
    CHECK(!fl_station_walk_due(200000ULL, 100000ULL, true));
    // kill switch: key is bounded 0..1
    const SettingBound* b = find_setting_bound("fleet_station_names");
    CHECK(b != nullptr);
    CHECK(b && b->min == 0 && b->max == 1);
    std::map<std::string, std::string> kv{{"fleet_station_names", "5"}};
    std::vector<std::string> msgs;
    clamp_kv(kv, msgs);
    CHECK(kv["fleet_station_names"] == "1");
    kv["fleet_station_names"] = "0";
    msgs.clear();
    clamp_kv(kv, msgs);
    CHECK(kv["fleet_station_names"] == "0" && msgs.empty());
    // dock row skip-on-fault, keep-previous, log-once
    CHECK(fl_dock_row_ok(true, false));
    CHECK(!fl_dock_row_ok(true, true));
    CHECK(!fl_dock_row_ok(false, false));
    CHECK(!fl_dock_row_ok(false, true));
    CHECK(fl_dock_scan_keep_prev(true));
    CHECK(!fl_dock_scan_keep_prev(false));
    bool logged = false;
    CHECK(!fl_dock_fault_log_once(logged, false) && !logged);
    CHECK(fl_dock_fault_log_once(logged, true) && logged);
    CHECK(!fl_dock_fault_log_once(logged, true));
    CHECK(!fl_dock_fault_log_once(logged, false));
    // walk due edge: 0 ms elapsed is not due; busy always wins over a long gap
    CHECK(!fl_station_walk_due(160000ULL, 160000ULL, false));
    CHECK(!fl_station_walk_due(900000ULL, 100000ULL, true));
}

static void t_escort()
{
    // parse: 2 groups, dup id 2 kept in first only, bad lines ignored, bare 5 merged into groups[0], empty form = diamond
    const std::vector<EscGroup> g = fl_esc_parse("captain|300|diamond|1,2,3\nwing|500||4,2\nbad line\n|100|x|5\n5\n");
    CHECK(g.size() == 2);
    CHECK(g.size() == 2 && g[0].target == "captain" && g[0].dist == 300 && g[0].form == "diamond");
    CHECK(g.size() == 2 && g[0].ids.size() == 4 && g[0].ids.back() == 5);
    CHECK(g.size() == 2 && g[1].target == "wing" && g[1].dist == 500 && g[1].form == "diamond");
    CHECK(g.size() == 2 && g[1].ids.size() == 1 && g[1].ids[0] == 4);
    // stance: optional 5th field stay|break; old 4-field line and bad value = stay
    const std::vector<EscGroup> gs = fl_esc_parse("captain|300|diamond|1,2|break\nwing|500||4\nfoo|100|diamond|5|x\n");
    CHECK(gs.size() == 3 && gs[0].stance == "break" && gs[0].ids.size() == 2);
    CHECK(gs.size() == 3 && gs[1].stance == "stay");
    CHECK(gs.size() == 3 && gs[2].stance == "stay");
    // slot: radial +x -> (100,0,0); zero radial -> -fw; both zero -> (1,0,0); |off| == dist
    const double fw[3] = {1, 0, 0}, rad[3] = {3, 0, 0}, zero[3] = {0, 0, 0}, fwy[3] = {0, 1, 0}, rr[3] = {1, 2, 3};
    double off[3] = {0, 0, 0};
    fl_esc_slot("diamond", 0, 1, fw, zero, rad, 100, off);
    NEAR(off[0], 100, 1e-9); NEAR(off[1], 0, 1e-9); NEAR(off[2], 0, 1e-9);
    fl_esc_slot("diamond", 0, 1, fwy, zero, zero, 100, off);
    NEAR(off[0], 0, 1e-9); NEAR(off[1], -100, 1e-9); NEAR(off[2], 0, 1e-9);
    fl_esc_slot("diamond", 0, 1, zero, zero, zero, 100, off);
    NEAR(off[0], 100, 1e-9); NEAR(off[1], 0, 1e-9); NEAR(off[2], 0, 1e-9);
    fl_esc_slot("diamond", 0, 1, fw, zero, rr, 100, off);
    NEAR(std::sqrt(off[0] * off[0] + off[1] * off[1] + off[2] * off[2]), 100, 1e-9);
    // formations: fw=(1,0,0) a, R=(0,1,0) b, d=100, radial (3,0,0) unused when form valid
    const double R[3] = {0, 1, 0}, fwy2[3] = {0, 1, 0}, Rneg[3] = {-1, 0, 0};
    auto S = [&](const char* f, int i, int n, const double* F, const double* Rr, double e0, double e1, double e2) {
        double o[3];
        fl_esc_slot(f, i, n, F, Rr, rad, 100, o);
        NEAR(o[0], e0, 1e-4); NEAR(o[1], e1, 1e-4); NEAR(o[2], e2, 1e-4);
    };
    S("diamond", 0, 5, fw, R, 0, 100, 0);   S("diamond", 1, 5, fw, R, 0, -100, 0);
    S("diamond", 2, 5, fw, R, 100, 0, 0);   S("diamond", 3, 5, fw, R, -100, 0, 0);
    S("diamond", 4, 5, fw, R, 0, 200, 0);
    S("circle", 0, 4, fw, R, 0, 100, 0);    S("circle", 1, 4, fw, R, 100, 0, 0);
    S("circle", 2, 4, fw, R, 0, -100, 0);   S("circle", 3, 4, fw, R, -100, 0, 0);
    S("circle", 0, 1, fw, R, 0, 100, 0);
    S("arrow", 0, 3, fw, R, -86.60254, 50, 0);
    S("arrow", 1, 3, fw, R, -86.60254, -50, 0);
    S("arrow", 2, 3, fw, R, -173.20508, 100, 0);
    S("line", 0, 3, fw, R, 0, 100, 0);      S("line", 1, 3, fw, R, 0, -100, 0);
    S("line", 2, 3, fw, R, 0, 200, 0);
    S("column", 0, 3, fw, R, -100, 0, 0);   S("column", 2, 3, fw, R, -300, 0, 0);
    S("box", 0, 5, fw, R, -70.71068, 70.71068, 0);  S("box", 1, 5, fw, R, -70.71068, -70.71068, 0);
    S("box", 2, 5, fw, R, 70.71068, 70.71068, 0);   S("box", 3, 5, fw, R, 70.71068, -70.71068, 0);
    S("box", 4, 5, fw, R, -141.42136, 141.42136, 0);
    {
        const double r3[3] = {3, 0, 0};
        double o[3];
        fl_esc_slot("diamond", 0, 1, fw, R, r3, 100, o); NEAR(o[0], 0, 1e-6); NEAR(o[1], 100, 1e-6); NEAR(o[2], 0, 1e-6);
        fl_esc_slot("zzz", 0, 1, fw, R, r3, 100, o); NEAR(o[0], 100, 1e-6); NEAR(o[1], 0, 1e-6); NEAR(o[2], 0, 1e-6);
        fl_esc_slot("diamond", 0, 1, zero, R, r3, 100, o); NEAR(o[0], 100, 1e-6); NEAR(o[1], 0, 1e-6); NEAR(o[2], 0, 1e-6);
    }
    S("column", 0, 1, fwy2, Rneg, 0, -100, 0);
    S("diamond", 0, 1, fwy2, Rneg, -100, 0, 0);
    S("circle", 1, 2, fw, R, 0, -100, 0);
    S("circle", 1, 4, fw, R, 100, 0, 0);
    // decide: start outside band, hold inside, far past max, job gap wait / retarget / small shift wait
    CHECK(fl_esc_decide(500, 300, 60, 0, false, 0, 4, 3000) == ESC_START);
    CHECK(fl_esc_decide(330, 300, 60, 0, false, 0, 4, 3000) == ESC_HOLD);
    CHECK(fl_esc_decide(5000, 300, 60, 0, false, 0, 4, 3000) == ESC_FAR);
    CHECK(fl_esc_decide(500, 300, 60, 200, true, 1, 4, 3000) == ESC_WAIT);
    CHECK(fl_esc_decide(500, 300, 60, 200, true, 4, 4, 3000) == ESC_RETARGET);
    CHECK(fl_esc_decide(500, 300, 60, 100, true, 4, 4, 3000) == ESC_WAIT);
    // ready: refuel before undock, retry timer, busy/piloted waits
    CHECK(fl_ready_next(false,false,false,0,true)  == RDY_READY);
    CHECK(fl_ready_next(true ,false,false,0,true)  == RDY_UNDOCK_START);
    CHECK(fl_ready_next(true ,false,true ,0,true)  == RDY_REFUEL_START);
    CHECK(fl_ready_next(true ,false,true ,1,true)  == RDY_REFUELLING);
    CHECK(fl_ready_next(true ,false,true ,0,false) == RDY_WAIT);
    CHECK(fl_ready_next(true ,true ,false,0,true)  == RDY_WAIT);
    CHECK(fl_ready_next(true ,true ,true ,1,true)  == RDY_REFUELLING);
    CHECK(fl_ready_next(true ,true ,false,2,true)  == RDY_UNDOCKING);
    CHECK(fl_ready_next(false,false,true ,1,true)  == RDY_REFUEL_START);
    CHECK(fl_ready_next(false,false,false,1,true)  == RDY_READY);
    // config: escort_on bounded 0..1, clamp 5 -> 1
    CHECK(find_setting_bound("escort_on") != nullptr);
    std::map<std::string, std::string> kv{{"escort_on", "5"}};
    std::vector<std::string> msgs;
    clamp_kv(kv, msgs);
    CHECK(kv["escort_on"] == "1");
    // auto start on load: bounded 0..1, clamp 5 -> 1
    CHECK(find_setting_bound("auto_start_on_load") != nullptr);
    std::map<std::string, std::string> kv_as{{"auto_start_on_load", "5"}};
    clamp_kv(kv_as, msgs);
    CHECK(kv_as["auto_start_on_load"] == "1");
    // E3 far-follow decision (pure)
    CHECK(!fl_detour_timeout(0)); CHECK(!fl_detour_timeout(15.0)); CHECK(fl_detour_timeout(15.1));
    // detour hold: never while fighting, never when stalled (2 s, under 3 m/s) or timed out
    CHECK(fl_detour_hold(false, 0.0, 0.0)); CHECK(fl_detour_hold(false, 1.9, 0.0)); CHECK(!fl_detour_hold(false, 2.1, 0.0));
    CHECK(fl_detour_hold(false, 10.0, 20.0)); CHECK(!fl_detour_hold(false, 15.1, 20.0)); CHECK(!fl_detour_hold(true, 0.0, 20.0));
    CHECK(fl_detour_stalled(2.1, 2.9)); CHECK(!fl_detour_stalled(2.1, 3.0)); CHECK(!fl_detour_stalled(1.9, 0.0));
    CHECK(fl_far_real(true, false, 0, 5)); CHECK(fl_far_real(false, true, 10, 5)); CHECK(fl_far_real(false, false, 5001, 5)); CHECK(!fl_far_real(false, false, 5000, 5)); CHECK(!fl_far_real(false, false, 99999, 0));
    CHECK(fl_follow_decide(false, true, 0, false, true) == FOL_NONE); CHECK(fl_follow_decide(true, false, 0, false, true) == FOL_OFF); CHECK(fl_follow_decide(true, true, 5, false, true) == FOL_WAIT_COOL);
    CHECK(fl_follow_decide(true, true, 0, true, true) == FOL_WAIT_BUSY); CHECK(fl_follow_decide(true, true, 0, true, false) == FOL_WAIT_BUSY); CHECK(fl_follow_decide(true, true, 0, false, false) == FOL_NO_FUEL);
    CHECK(fl_follow_decide(true, true, 0, false, true) == FOL_WARP);
    // E3 config keys: bounded settings
    CHECK(find_setting_bound("escort_follow") != nullptr && find_setting_bound("escort_warp_gap_s") != nullptr);
    std::map<std::string, std::string> kvi{{"escort_follow", "7"}, {"escort_warp_gap_s", "500"}};
    std::vector<std::string> msgsi;
    clamp_kv(kvi, msgsi);
    CHECK(kvi["escort_follow"] == "1" && kvi["escort_warp_gap_s"] == "120");
    std::map<std::string, std::string> kvg{{"escort_warp_gap_s", "1"}};
    std::vector<std::string> msgsg;
    clamp_kv(kvg, msgsg);
    CHECK(kvg["escort_warp_gap_s"] == "5");
    CHECK(find_setting_bound("escort_defend") != nullptr);
    std::map<std::string, std::string> kvd{{"escort_defend", "7"}};
    std::vector<std::string> msgsd;
    clamp_kv(kvd, msgsd);
    CHECK(kvd["escort_defend"] == "1");
    CHECK(find_setting_bound("escort_fight") != nullptr);
    std::map<std::string, std::string> kve{{"escort_fight", "7"}};
    std::vector<std::string> msgse;
    clamp_kv(kve, msgse);
    CHECK(kve["escort_fight"] == "1");
    CHECK(find_setting_bound("escort_fight_range_m") != nullptr);
    std::map<std::string, std::string> kvr{{"escort_fight_range_m", "99999"}};
    std::vector<std::string> msgsr;
    clamp_kv(kvr, msgsr);
    CHECK(kvr["escort_fight_range_m"] == "20000");
    CHECK(fl_stall_next(10, true, 1) == 0.0); CHECK(fl_stall_next(10, false, 1) == 11.0);
    CHECK(fl_undock_stall(10, 0, 0, 0)); CHECK(fl_undock_stall(12, 0.5, 0.1, 1)); CHECK(!fl_undock_stall(9.9, 0, 0, 0));
    CHECK(!fl_undock_stall(10, 1.0, 0, 0)); CHECK(!fl_undock_stall(10, 0, 0.5, 0)); CHECK(!fl_undock_stall(10, 0, 0, 2));
    CHECK(!fl_refuel_stalled(59.9, 10)); CHECK(fl_refuel_stalled(60.0, 10));
    CHECK(!fl_refuel_stalled(100, 300)); CHECK(fl_refuel_stalled(330, 300));
    // S2 engine settings: dock_retry_seconds 1-300, refuel_stall_seconds 10-600
    CHECK(find_setting_bound("dock_retry_seconds") != nullptr && find_setting_bound("refuel_stall_seconds") != nullptr);
    std::map<std::string, std::string> kvs{{"dock_retry_seconds", "0"}, {"refuel_stall_seconds", "0"}};
    std::vector<std::string> msgss;
    clamp_kv(kvs, msgss);
    CHECK(kvs["dock_retry_seconds"] == "1" && kvs["refuel_stall_seconds"] == "10");
    std::map<std::string, std::string> kvs2{{"dock_retry_seconds", "999"}, {"refuel_stall_seconds", "9999"}};
    std::vector<std::string> msgss2;
    clamp_kv(kvs2, msgss2);
    CHECK(kvs2["dock_retry_seconds"] == "300" && kvs2["refuel_stall_seconds"] == "600");
    CHECK(fl_stagger_next(1.0, 0.25) == 0.75); CHECK(fl_stagger_next(0.25, 0.5) == 0.0); CHECK(fl_stagger_next(0.0, 0.25) == 0.0);
}

static void t_fire_compact()
{
    std::vector<std::pair<std::string, bool>> w(5, {"BP_BasicCannonObject_B_C", false});
    w.push_back({"Laser_C", true});
    CHECK(fl_fire_compact(w) == "BP_BasicCannonObject_B_C x5=0 Laser_C=1");
    w[1].second = true; w[2].second = true;
    CHECK(fl_fire_compact(w) == "BP_BasicCannonObject_B_C x5=2/5 Laser_C=1");
    CHECK(fl_fire_compact({}) == "");
    CHECK(fl_fire_due("", "a", 0, 5));
    CHECK(!fl_fire_due("a", "a", 1000, 2000));
    CHECK(fl_fire_due("a", "b", 1000, 2000));
    CHECK(fl_fire_due("a", "a", 1000, 61000));
    CHECK(!fl_fire_due("a", "a", 1000, 60999));
}

// PoolReal rows: ship 49963 learned 231.98 on titanium@78932 (1 sample). Assigned there -> only that row shows 232 and learned=1.
// Assigned to waterice@63828 (no own stat) -> estimate falls back to the ship avg: 232 shown on the waterice row, learned=0 (not a row mixup).
static void t_pool_real_rows()
{
    static const char* const keys[] = {"titanium", "nickel", "waterice", "silica"};
    std::vector<PlRow> live(2);
    live[0].ore = "titanium"; live[0].dock = 78932; live[0].autom = 1;
    live[1].ore = "waterice"; live[1].dock = 63828; live[1].autom = 1;
    std::map<PlKey,PlStat> st; std::map<int,double> cap;
    pl_record(st, cap, 49963, "titanium", 78932, 231.98, 60.0, false);
    { const int nn = st.at(PlKey{49963, "titanium", 78932}).n; CHECK(nn == 1); }
    pl_record(st, cap, 49963, "titanium", 78932, 100.0, 60.0, false);   // second run accumulates (mean), n=2
    { const int nn = st.at(PlKey{49963, "titanium", 78932}).n; CHECK(nn == 2); }
    st.clear();
    pl_record(st, cap, 49963, "titanium", 78932, 231.98, 60.0, false);
    std::vector<PlShip> ps(1); ps[0].sid = 49963;
    for (const PlRow& r : live) ps[0].y.push_back(pl_ship_estimate(st, 49963, r.ore, r.dock, 0.0));
    std::map<int,std::pair<int,int>> as; as[49963] = {0, 78932};
    PlOut o; o.sum.assign(2, 0.0); o.sum[0] = ps[0].y[0];
    CHECK(pl_real_text(live, o.sum, as, st, keys, 4) == "titanium|78932|232|1|1\nwaterice|63828|0|0|0\n");
    as[49963] = {2, 63828}; o.sum[0] = 0; o.sum[1] = ps[0].y[1];
    CHECK(pl_real_text(live, o.sum, as, st, keys, 4) == "titanium|78932|0|0|0\nwaterice|63828|232|1|0\n");
}

static void t_ini_splice()
{
    const std::string blk = "\n# a: x\na=1\n";
    auto cnt = [](const std::string& s, const std::string& k) { size_t n = 0, p = 0; while ((p = s.find(k, p)) != std::string::npos) { ++n; p += k.size(); } return n; };
    // no section: appended
    CHECK(ini_splice("x=1\n", blk) == "x=1\n\n# a: x\na=1\n");
    // one section: inserted before it
    CHECK(ini_splice("x=1\n[ship.5]\ny=2\n", blk) == "x=1\n\n# a: x\na=1\n\n[ship.5]\ny=2\n");
    // comment block above the section stays with the section
    CHECK(ini_splice("x=1\n\n# per ship\n# more\n[ship.5]\ny=2\n", blk) == "x=1\n\n\n# a: x\na=1\n\n# per ship\n# more\n[ship.5]\ny=2\n");
    // CRLF kept
    std::string r = ini_splice("x=1\r\n[ship.5]\r\ny=2\r\n", blk);
    CHECK(r == "x=1\r\n\r\n# a: x\r\na=1\r\n\r\n[ship.5]\r\ny=2\r\n");
    // no trailing newline
    CHECK(ini_splice("x=1", blk) == "x=1\n\n# a: x\na=1\n");
    CHECK(ini_splice("x=1\r\ny=2", blk) == "x=1\r\ny=2\r\n\r\n# a: x\r\na=1\r\n");
    // idempotent: the caller skips keys already present, so a second run adds an empty block set; splicing twice never touches existing text
    std::string once = ini_splice("x=1\n[ship.5]\ny=2\n", blk);
    CHECK(cnt(once, "a=1") == 1);
    // user-edited values untouched
    std::string ed = ini_splice("a=99\n# note\n[ship.5]\ny=2\n", "\n# b: x\nb=1\n");
    CHECK(ed.find("a=99\n") == 0 && ed.find("y=2\n") != std::string::npos && cnt(ed, "a=") == 1 && ed.find("b=1") < ed.find("[ship.5]"));
    // section-first file
    CHECK(ini_splice("[ship.5]\ny=2\n", blk) == "\n# a: x\na=1\n\n[ship.5]\ny=2\n");
}

static void t_fmt()
{
    CHECK(fmt_num(3) == "3"); CHECK(fmt_num(2.5) == "2.5"); CHECK(fmt_num(0.5) == "0.5"); CHECK(fmt_num(0) == "0"); CHECK(fmt_num(20000) == "20000"); CHECK(fmt_num(-1) == "-1");
    std::map<std::string, std::string> kv = {{"esc_lead_t_max_s", "11"}, {"esc_fire_gate_deg", "0.1"}, {"esc_turn_rate_pct", "999"}, {"max_radius", "999999"}};
    std::vector<std::string> msgs; clamp_kv(kv, msgs);
    CHECK(kv["esc_lead_t_max_s"] == "10"); CHECK(kv["esc_fire_gate_deg"] == "0.5"); CHECK(kv["esc_turn_rate_pct"] == "400");
    CHECK(kv["max_radius"].back() == 'm');
}

static void t_migrate()
{
    bool ch = true;
    // first load: the old default is rewritten in the file text
    std::string t = "# c\nesc_turn_rate_pct=150\nx=1\n";
    std::string r = ini_replace_value(t, "esc_turn_rate_pct", "150", "300", ch);
    CHECK(ch); CHECK(r == "# c\nesc_turn_rate_pct=300\nx=1\n");
    // a later reload (no migration): 150 typed stays 150, bounds clamp only
    std::map<std::string, std::string> kv = {{"esc_turn_rate_pct", "150"}, {"esc_lead_t_max_s", "1.2"}, {"esc_fire_gate_deg", "2.5"}, {"escort_gap_s", "4"}};
    std::vector<std::string> msgs; clamp_kv(kv, msgs);
    CHECK(msgs.empty()); CHECK(kv["esc_turn_rate_pct"] == "150"); CHECK(kv["esc_lead_t_max_s"] == "1.2"); CHECK(kv["escort_gap_s"] == "4");
    kv["esc_turn_rate_pct"] = "50"; clamp_kv(kv, msgs); CHECK(kv["esc_turn_rate_pct"] == "100");
    // esc_lead_t_max_s 2.5 -> 0 and esc_bullet_mps 400 -> 148 (MIGS in mb_config.hpp, same ini_replace_value call); the migrated values survive clamp_kv
    CHECK(ini_replace_value("esc_lead_t_max_s=2.5\n", "esc_lead_t_max_s", "2.5", "0", ch) == "esc_lead_t_max_s=0\n"); CHECK(ch);
    CHECK(ini_replace_value("esc_bullet_mps=400\n", "esc_bullet_mps", "400", "148", ch) == "esc_bullet_mps=148\n"); CHECK(ch);
    { std::map<std::string, std::string> kv3 = {{"esc_lead_t_max_s", "0"}, {"esc_bullet_mps", "148"}, {"esc_bullet_learn", "1"}}; std::vector<std::string> m3; clamp_kv(kv3, m3); CHECK(m3.empty()); CHECK(kv3["esc_lead_t_max_s"] == "0"); CHECK(kv3["esc_bullet_mps"] == "148"); CHECK(kv3["esc_bullet_learn"] == "1"); }
    // ini_replace_value cases
    CHECK(ini_replace_value("a=1\n", "b", "1", "2", ch) == "a=1\n"); CHECK(!ch);                      // no match
    CHECK(ini_replace_value("a=5\nb=1\n", "a", "1", "2", ch) == "a=5\nb=1\n"); CHECK(!ch);          // other value untouched
    CHECK(ini_replace_value("a=1\r\nb=1\r\n", "a", "1", "2", ch) == "a=2\r\nb=1\r\n"); CHECK(ch);  // CRLF
    CHECK(ini_replace_value("a=1\nb=1\n", "b", "1", "2", ch) == "a=1\nb=2\n"); CHECK(ch);           // LF
    CHECK(ini_replace_value("a=1", "a", "1", "2", ch) == "a=2"); CHECK(ch);                            // no trailing newline
    CHECK(ini_replace_value("# a=1\na=1\n", "a", "1", "2", ch) == "# a=1\na=2\n");                  // comment kept
    CHECK(ini_replace_value("a = 1 \n", "a", "1", "2", ch) == "a = 2 \n"); CHECK(ch);                 // spaces kept
    CHECK(ini_replace_value("x=0\n[ship.5]\na=1\n", "a", "1", "2", ch) == "x=0\n[ship.5]\na=1\n"); CHECK(!ch);   // ship section untouched
    CHECK(ini_replace_value("aa=1\n", "a", "1", "2", ch) == "aa=1\n"); CHECK(!ch);                   // exact key
    // ini_remove_key: the removed esc_burst_hold line is dropped on first load; everything else stays
    CHECK(ini_remove_key("# c\r\nesc_burst_hold=1\r\nx=1\r\n", "esc_burst_hold", ch) == "# c\r\nx=1\r\n"); CHECK(ch);   // CRLF
    CHECK(ini_remove_key("a=1\nesc_burst_hold = 0\nb=2", "esc_burst_hold", ch) == "a=1\nb=2"); CHECK(ch);   // LF, spaces
    CHECK(ini_remove_key("a=1\n# esc_burst_hold=1\n", "esc_burst_hold", ch) == "a=1\n# esc_burst_hold=1\n"); CHECK(!ch);   // comment kept
    CHECK(ini_remove_key("x=0\n[ship.5]\nesc_burst_hold=1\n", "esc_burst_hold", ch) == "x=0\n[ship.5]\nesc_burst_hold=1\n"); CHECK(!ch);   // ship section untouched
    CHECK(ini_remove_key("esc_burst_hold_x=1\n", "esc_burst_hold", ch) == "esc_burst_hold_x=1\n"); CHECK(!ch);   // exact key
    {   // an unknown key left in the INI is harmless: clamp_kv leaves it, no message
        std::map<std::string, std::string> kv2 = {{"esc_burst_hold", "1"}, {"esc_turn_rate_pct", "300"}}; std::vector<std::string> m2; clamp_kv(kv2, m2);
        CHECK(m2.empty()); CHECK(kv2["esc_turn_rate_pct"] == "300");
    }
}

static void t_fast_cfg()
{
    Config c;   // pass-13 fast-target knobs: defaults
    CHECK(c.esc_fast_v_mps == 100); CHECK(c.esc_fight_range_fast_lo_m == 100); CHECK(c.esc_fight_range_fast_hi_m == 400);   // pass 16: 250/350 (engaging closer makes the enemy fly away) CHECK(c.esc_target_radius_m == 12); CHECK(c.esc_spray_gate_deg == 10.0);   // pass 14: fast band default 200/300 (was 120/250) CHECK(c.esc_fast_reach_m == 300);
    NEAR(c.esc_lead_t_max_s, 0.0, 1e-12); CHECK(c.esc_bullet_mps == 138); CHECK(c.esc_bullet_learn == 1); CHECK(c.esc_lead_sweep_pct == 15);
    // pass 16: preferred / minimum distance, small band default, band_from_pref
    CHECK(c.esc_fight_dist_m == 300); CHECK(c.esc_min_dist_m == 100); CHECK(c.esc_dodge_when_hit == 1); CHECK(c.esc_weave_after_hit_s == 4);   /* pass 18: dodge only when hit, 4 s window */ CHECK(c.esc_fight_range_small_lo_m == 50); CHECK(c.esc_fight_range_small_hi_m == 300); CHECK(c.esc_fast_reach_m == 600);
    { int lo = 250, hi = 350; band_from_pref(300, lo, hi); CHECK(lo == 250 && hi == 350); }
    { int lo = 250, hi = 350; band_from_pref(500, lo, hi); CHECK(lo == 450 && hi == 550); }
    { int lo = 250, hi = 350; band_from_pref(150, lo, hi); CHECK(lo == 100 && hi == 200); }
    { int lo = 250, hi = 350; band_from_pref(1500, lo, hi); CHECK(lo == 1450 && hi == 1550); }
    { int lo = 150, hi = 350; band_from_pref(500, lo, hi); CHECK(lo == 150 && hi == 350); }   // overridden pair stays
    { int lo = 250, hi = 400; band_from_pref(500, lo, hi); CHECK(lo == 250 && hi == 400); }
    { int lo = 200, hi = 300; band_from_pref(500, lo, hi); CHECK(lo == 200 && hi == 300); }
}

static void t_clean()
{
    using R = ClutterRow;
    auto row = [](int id, int cnt, int sys, int64_t x) { R r; r.id = id; r.count = cnt; r.sys = sys; r.ch[0] = x; return r; };
    const std::vector<R> rows = { row(10, 5, 1, 10), row(11, 9, 1, 100), row(12, 9, 1, 20), row(13, 0, 1, 0), row(14, 7, 2, 0), row(15, 3, 1, 1) };
    const int64_t me[3] = {0, 0, 0};
    CHECK((clean_order(rows, 1, me, std::set<int>{15}) == std::vector<int>{2, 1, 0}));   // count desc, tie nearest (12 before 11), 15 tried, 13 empty, 14 other system
    CHECK((clean_order(rows, 1, me, std::set<int>{}) == std::vector<int>{2, 1, 0, 5}));
    CHECK(clean_order(rows, 3, me, std::set<int>{}).empty());
    CHECK(clean_order({}, 1, me, std::set<int>{}).empty());
    R a = row(10, 5, 1, 10); a.ch[1] = -2;
    CHECK(rows_encode(clutter_rows({a})) == "[{\"id\":\"10\",\"count\":\"5\",\"at\":\"1,10,-2,0\"}]");
    CHECK(rows_encode(clutter_rows({})) == "[]");
    const std::vector<CleanLine> cl = clean_parse("5|any\n7|12\n#c\nbad\n0|any\n9|x\n11\r\n");
    CHECK(cl.size() == 4);
    CHECK(cl[0].id == 5 && cl[0].area == "any" && cl[0].sector == 0);
    CHECK(cl[1].id == 7 && cl[1].area == "sector" && cl[1].sector == 12);
    CHECK(cl[2].id == 9 && cl[2].area == "any");
    CHECK(cl[3].id == 11 && cl[3].area == "any");
    CHECK(clean_parse("").empty());
    for (const CleanLine& l : cl) CHECK(l.kinds == 7);   // old 1/2-field rows: all kinds
    const std::vector<CleanLine> c3 = clean_parse("5|any|2\n7|12|5\n9|any|x\n11|3|0\n13|any|15\n15|any|\n");
    CHECK(c3.size() == 6);
    CHECK(c3[0].kinds == 2 && c3[1].sector == 12 && c3[1].kinds == 5 && c3[2].kinds == 7);
    CHECK(c3[3].sector == 3 && c3[3].kinds == 0 && c3[4].kinds == 7 && c3[5].kinds == 7);
    const std::vector<CleanLine> cg = clean_parse("5|any|7|9\n6|any|7\n8|12\n");
    CHECK(cg.size() == 3 && cg[0].grp == 9 && cg[0].kinds == 7 && cg[1].grp == 0 && cg[2].sector == 12 && cg[2].grp == 0);
    CHECK((fl_action_plan("clean_on", true) == Plan{FS_STOP_ALL, FS_CLEAN}));
    CHECK((fl_action_plan("clean_on", false) == Plan{FS_STOP_ALL, FS_CLEAN}));
    CHECK(fl_role_mask(3) == (1 | 2 | 4 | 32) && fl_role_mask(7) == 63 && fl_role_mask(1) == 7 && fl_role_mask(2) == (2 | 4 | 32) && fl_role_mask(-1) == 7 && fl_role_mask(6) == 62);
    CHECK(fl_role_ok(fl_role_mask(3), FL_R_CLEAN) && !fl_role_ok(fl_role_mask(5), FL_R_CLEAN));
}

// ---------- belt idle / tried reset (mining CHECK + SEEK) ----------

static void t_belt_idle_tried()
{
    // tried sector with ore again: cleared; without ore or not tried: kept
    CHECK(fl_belt_tried_reset(true, true));
    CHECK(!fl_belt_tried_reset(true, false));
    CHECK(!fl_belt_tried_reset(false, true));
    // idle go-home: no rock + idle_nr_t at the limit; limit 0 = off
    CHECK(fl_idle_home(true, 300.0, 300.0));
    CHECK(!fl_idle_home(true, 299.0, 300.0));
    CHECK(!fl_idle_home(false, 400.0, 300.0));
    CHECK(!fl_idle_home(true, 400.0, 0.0));
}

// ---------- log_pass (log_line filter, B5) ----------

static bool cfg_same(const Config& a, const Config& b)
{
    for (int i = 0; i < N_FUEL; ++i) if (a.fuel[i].on != b.fuel[i].on || a.fuel[i].threshold != b.fuel[i].threshold || a.fuel[i].amount != b.fuel[i].amount) return false;
    return a.dock_hold_limit == b.dock_hold_limit && a.wait_seconds == b.wait_seconds && a.fleet_repair_on_refuel == b.fleet_repair_on_refuel && a.resource == b.resource && a.amount == b.amount
        && a.warp_trip_km == b.warp_trip_km && a.esc_retreat_hull_pct == b.esc_retreat_hull_pct && a.escort_fight == b.escort_fight && a.flee_on_target == b.flee_on_target && a.atk_big_enable == b.atk_big_enable;
}
static void t_ship_overlay()
{
    reset_globals();
    const Config base = eff_cfg(5);
    CHECK(ss_parse("{\"ship\":{\"5\":{\"gen.note\":\"x\"}}}", g_ss));
    CHECK(cfg_same(eff_cfg(5), base));
    g_ss = SsDoc();
    CHECK(cfg_same(eff_cfg(5), base));
    CHECK(ss_parse("{\"ship\":{\"5\":{\"fuel.h2.on\":false}}}", g_ss));
    { const Config c = eff_cfg(5); CHECK(c.fuel[0].on == 0); CHECK(c.fuel[1].on == 1); CHECK(c.fuel[2].on == 0); }
    CHECK(eff_cfg(6).fuel[0].on == 1);
    CHECK(g_cfg.fuel[0].on == 1);
    CHECK(ss_parse("{\"ship\":{\"5\":{\"fuel.d2.on\":true,\"fuel.warp.below\":99999,\"fuel.h2.below\":400,\"fuel.h2.upto\":10,\"dock.hold_limit\":5,\"dock.wait\":999,\"dock.repair\":true}}}", g_ss));
    { const Config c = eff_cfg(5); CHECK(c.fuel[2].on == 1); CHECK(c.fuel[1].threshold == 5000); CHECK(c.fuel[0].threshold == 400); CHECK(c.fuel[0].amount == 400); CHECK(c.dock_hold_limit == 30); CHECK(c.wait_seconds == 300); CHECK(c.fleet_repair_on_refuel); }
    CHECK(ss_parse("{\"ship\":{\"5\":{\"dock.hold_limit\":0,\"fuel.h2.on\":1}}}", g_ss));
    { const Config c = eff_cfg(5); CHECK(c.dock_hold_limit == 0); CHECK(c.fuel[0].on == 1); }
    g_ss = SsDoc();
}

static void t_thruster()
{
    reset_globals();
    SsDoc d;
    CHECK(ss_parse("{\"v\":1,\"ship\":{\"7\":{\"fuel.thruster\":\"d2\"},\"8\":{\"fuel.thruster\":\"h2\"},\"9\":{\"fuel.thruster\":\"best\"},\"10\":{\"fuel.thruster\":\"d2\",\"fuel.d2.on\":false}}}", d));
    const Config base;
    Config c7 = base; ss_apply(c7, d, 7, "", "");
    CHECK(c7.fuel[2].on == 1); CHECK(c7.fuel[0].on == 0); CHECK(c7.fuel[1].on == base.fuel[1].on);
    Config c8 = base; ss_apply(c8, d, 8, "", "");
    CHECK(c8.fuel[0].on == 1); CHECK(c8.fuel[2].on == 0);
    Config c9 = base; ss_apply(c9, d, 9, "", "");
    CHECK(cfg_same(c9, base));
    Config c10 = base; ss_apply(c10, d, 10, "", "");
    CHECK(c10.fuel[2].on == 0);
    CHECK(ss_fuel_veto(d, 7, "", "") == (1 << 0)); CHECK(ss_fuel_veto(d, 8, "", "") == (1 << 2));
    CHECK(ss_fuel_veto(d, 9, "", "") == 0); CHECK(ss_fuel_veto(d, 99, "", "") == 0);
}

static void t_dock_override()
{
    reset_globals();
    SsDoc d;
    CHECK(ss_parse("{\"v\":1,\"ship\":{\"1\":{\"dock.refuel\":\"11\",\"dock.park\":\"22\"},\"2\":{\"dock.refuel\":\"99\",\"dock.park\":\"zz\"},\"3\":{\"dock.refuel\":\"\",\"dock.park\":\"\"},\"4\":{\"dock.refuel\":\"33\",\"dock.park\":\"44\"}}}", d));
    Config base; base.refuel_docks = { 10, 11 }; base.park_docks = { 22, 23 }; base.ore_docks[0] = { 33 }; base.misc_docks = { 44 };
    Config c1 = base; ss_apply(c1, d, 1, "", "");
    CHECK(c1.refuel_docks == std::vector<int>({ 11 })); CHECK(c1.refuel_dock_id == 11); CHECK(c1.park_docks == std::vector<int>({ 22 }));
    Config c2 = base; ss_apply(c2, d, 2, "", "");
    CHECK(c2.refuel_docks == base.refuel_docks); CHECK(c2.park_docks == base.park_docks); CHECK(c2.refuel_dock_id == base.refuel_dock_id);
    Config c3 = base; ss_apply(c3, d, 3, "", "");
    CHECK(c3.refuel_docks == base.refuel_docks); CHECK(c3.park_docks == base.park_docks);
    Config c4 = base; ss_apply(c4, d, 4, "", "");   // ore / misc ids count as known
    CHECK(c4.refuel_docks == std::vector<int>({ 33 })); CHECK(c4.park_docks == std::vector<int>({ 44 }));
}

static void t_move_combat()
{
    reset_globals();
    SsDoc d;
    CHECK(ss_parse("{\"v\":1,\"ship\":{\"3\":{\"move.warp_trip_km\":500,\"combat.retreat_hull\":0,\"combat.fight\":false,\"combat.flee\":false,\"combat.big_avoid\":false}}}", d));
    const Config base;
    Config c = base; ss_apply(c, d, 3, "", "");
    CHECK(c.warp_trip_km == 100); CHECK(c.esc_retreat_hull_pct == 1); CHECK(c.escort_fight == 0); CHECK(c.flee_on_target == 0); CHECK(c.atk_big_enable == 0);
    Config c2 = base; ss_apply(c2, d, 4, "", "");
    CHECK(cfg_same(c2, base));
}

static void t_mine_overlay()
{
    reset_globals();
    SsDoc d;
    CHECK(ss_parse("{\"v\":1,\"ship\":{\"1\":{\"mine.radius\":5,\"mine.mdist\":200,\"mine.wrange\":80,\"mine.belt\":\"12\"},\"2\":{\"mine.radius\":0,\"mine.belt\":\"none\"},\"3\":{\"mine.radius\":999999,\"mine.mdist\":0,\"mine.wrange\":0,\"mine.belt\":\"x1\"}}}", d));
    const Config base;
    Config c1 = base; ss_apply(c1, d, 1, "", "");
    CHECK(c1.radius == "5km"); CHECK(c1.mining_distance == "200m"); CHECK(c1.warp_range == "80km"); CHECK(c1.belt == "12");
    Config c2 = base; ss_apply(c2, d, 2, "", "");
    CHECK(c2.radius == "0"); CHECK(c2.belt == "none");
    Config c3 = base; ss_apply(c3, d, 3, "", "");
    CHECK(c3.radius == "100000km"); CHECK(c3.mining_distance == "1m"); CHECK(c3.warp_range == "1km"); CHECK(c3.belt == base.belt);
    Config c4 = base; ss_apply(c4, d, 4, "", "");
    CHECK(cfg_same(c4, base)); CHECK(c4.radius == base.radius);
    SsDoc dk;   // mine.docks: csv of dock ids (Manual dock mode); absent = empty
    CHECK(ss_parse("{\"v\":1,\"ship\":{\"9\":{\"mine.docks\":\"12,40\"}}}", dk));
    Config k1 = base; ss_apply(k1, dk, 9, "", "");
    CHECK(k1.manual_docks == std::vector<int>({12, 40}));
    Config k2 = base; ss_apply(k2, dk, 8, "", "");
    CHECK(k2.manual_docks.empty());
    SsDoc jj;   // mine.jolly: bool flag; absent = off
    CHECK(ss_parse("{\"v\":1,\"ship\":{\"9\":{\"mine.jolly\":true}}}", jj));
    Config j1 = base; ss_apply(j1, jj, 9, "", "");
    CHECK(j1.jolly);
    Config j2 = base; ss_apply(j2, jj, 8, "", "");
    CHECK(!j2.jolly);
}

static void t_autostart()
{
    reset_globals();
    SsDoc e;
    CHECK(ss_autostart_load(e, true)); CHECK(!ss_autostart_load(e, false));
    SsDoc d;
    CHECK(ss_parse("{\"v\":1,\"global\":{\"gen.autostart_load\":false}}", d));
    CHECK(!ss_autostart_load(d, true));
    SsDoc w;
    CHECK(ss_parse("{\"v\":1,\"global\":{\"gen.autostart_load\":\"no\"}}", w));
    CHECK(ss_autostart_load(w, true)); CHECK(!ss_autostart_load(w, false));
    // per ship: ship layer first, then global, else cfg default
    CHECK(ss_autostart_ship(e, 7, "", "", true)); CHECK(!ss_autostart_ship(e, 7, "", "", false));
    SsDoc p;
    CHECK(ss_parse("{\"v\":1,\"ship\":{\"7\":{\"gen.autostart_load\":false},\"9\":{\"gen.autostart_load\":true}}}", p));
    CHECK(!ss_autostart_ship(p, 7, "", "", true));
    CHECK(ss_autostart_ship(p, 8, "", "", true)); CHECK(!ss_autostart_ship(p, 8, "", "", false));
    CHECK(ss_autostart_ship(p, 9, "", "", false));
    CHECK(!ss_autostart_ship(d, 7, "", "", true)); CHECK(ss_autostart_ship(p, 9, "", "", true));
}

static void t_home_box()
{
    HomeBox b; b.on = true; b.sec = 789; b.sys = 1;
    b.ch[0] = 0; b.ch[1] = 395; b.ch[2] = 0; b.he[0] = 2; b.he[1] = 2; b.he[2] = 2;
    const double in[3] = {100.0 * 2048 * 1, 100.0 * 2048 * 395.5, 0};   // uu (100 per m)
    const double out[3] = {0, 100.0 * 2048 * 460, 0};
    CHECK(home_box_has_uu(b, in));
    CHECK(!home_box_has_uu(b, out));
    Config c; c.belt = "none"; c.radius = "";
    CHECK(home_rule_on(c));
    c.radius = "50km"; CHECK(!home_rule_on(c));
    c.radius = ""; c.belt = "12"; CHECK(!home_rule_on(c));
    CHECK(log_pass(L"ROCKPICK ship=1 home_sec=789", false, false));
}

static void t_log_pass()
{
    for (const wchar_t* l : {L"ATK go ship=1 want=1903", L"ATK arrive ship=1", L"ATK clear ship=1", L"ATK enemy ship=1 tag=go", L"ATK far_visible ship=1 sec=1903", L"ATK approach_lost ship=1 why=area", L"ATK return_docked ship=1 dock=79768", L"ATK warp_end ship=1 s=8", L"SOS x", L"devclear ok"})
        CHECK(log_pass(l, false, false));
    CHECK(!log_pass(L"PROBE atk ship=1 st=FIGHT", false, false));
    CHECK(!log_pass(L"[FLEET] PROBE station_gate ship=1", false, false));
    CHECK(log_pass(L"[FLEET] PROBE station_gate ship=1", false, true));
    CHECK(log_pass(L"[FLEET] PROBE station_gate ship=1", true, false));
    CHECK(log_pass(L"PROBE ledger/Dock mismatch: ship 1", false, false));
    CHECK(!log_pass(L"PROBE ghost-heal ship=1 at=job_start r=1 ghost-dock healed ship=1 dockid=79791 parent=BP_StationObjectActor_C_5", false, false));
    CHECK(log_pass(L"PROBE ghost-heal ship=1 at=job_start r=1 ghost-dock healed ship=1 dockid=79791 parent=BP_StationObjectActor_C_5", false, true));
    CHECK(!log_pass(L"WARPREAL watch variant=A", false, false));
    CHECK(log_pass(L"SEARCH sector=1 'a' ore=x reg=0", false, false));
    CHECK(log_pass(L"SEARCH wipe ship=1 tried=0", false, false));
    CHECK(log_pass(L"SEARCH docked hop ship=1 from=1 to=2", false, false));
    CHECK(log_pass(L"WARPFLIGHT start x", false, false));
    CHECK(!log_pass(L"DOCKDIAG id=1 name='x'", false, false));
    CHECK(log_pass(L"ERROR x", false, false));
    CHECK(log_pass(L"[FLEET] mining loop start", false, false));
    CHECK(!log_pass(L"PROBE ShipControl turn ship=1", false, false));
}

// chunk hold reason masks (mb_fleetlogic.hpp fl_hold_*)
static void t_hold_mask()
{
    CHECK(fl_hold_set(0, CHR_MINE) == 1);
    CHECK(fl_hold_drop(CHR_MINE | CHR_ATK, CHR_MINE) == CHR_ATK && !fl_hold_last(fl_hold_drop(CHR_MINE | CHR_ATK, CHR_MINE)));
    CHECK(fl_hold_last(fl_hold_drop(CHR_TRAVEL, CHR_TRAVEL)));
    CHECK(fl_hold_drop(0, CHR_ATK) == 0);
    CHECK(fl_hold_drop(fl_hold_set(fl_hold_set(0, CHR_ATK), CHR_ATK), CHR_ATK) == 0);
    // own_only: a full cube of another reason is never downgraded; a lone own-chunk hold stays own-only
    CHECK(fl_hold_own_only(true, CHR_TRAVEL, CHR_TRAVEL));
    CHECK(!fl_hold_own_only(true, CHR_ATK | CHR_TRAVEL, CHR_ATK));
    CHECK(!fl_hold_own_only(true, CHR_ATK | CHR_TRAVEL, CHR_TRAVEL));
    CHECK(!fl_hold_own_only(false, CHR_ATK, CHR_ATK));
    // corner jitter: keep the cube for a 1-chunk flip, re-centre from 2, never for a target or a one-chunk hold
    CHECK(fl_hold_keep_cube(0, false, false, false));
    CHECK(fl_hold_keep_cube(1, false, false, false));
    CHECK(!fl_hold_keep_cube(2, false, false, false));
    CHECK(!fl_hold_keep_cube(1, true, false, false));
    CHECK(!fl_hold_keep_cube(1, false, true, false));
    CHECK(!fl_hold_keep_cube(0, false, false, true));
}

// attacker hold size (mb_fleetlogic.hpp fl_edge_near / fl_want_cube / fl_scan_ready / fl_keep_settle)
static void t_atk_cube()
{
    const int64_t ch[3] = {0, 0, 0};
    const double rpm = 134217728.0 / 2048.0, mid = 67108864.0;
    const double c3[3] = {mid, mid, mid};
    CHECK(!fl_edge_near(ch, c3, 800.0, rpm));
    const double e1[3] = {134217728.0 - 50.0 * rpm, mid, mid};
    CHECK(fl_edge_near(ch, e1, 800.0, rpm));
    const double e0[3] = {mid, 0.0, mid};
    CHECK(fl_edge_near(ch, e0, 800.0, rpm));
    const double z0[3] = {mid, mid, 0.0};
    CHECK(fl_edge_near(ch, z0, 800.0, rpm) && !fl_edge_near(ch, c3, 1000.0, rpm) && fl_edge_near(ch, c3, 1100.0, rpm));
    const unsigned long long D = 5000;
    CHECK(fl_want_cube(false, true, true, false, 6000, D));
    CHECK(fl_want_cube(true, false, true, false, 6000, D));
    CHECK(!fl_want_cube(true, false, false, false, 6000, D));
    CHECK(!fl_want_cube(false, true, true, false, 1000, D));
    CHECK(fl_want_cube(true, false, false, false, 1000, D));
    CHECK(fl_want_cube(false, false, false, true, 6000, D));
    CHECK(!fl_want_cube(false, false, true, false, 6000, D));
    CHECK(!fl_hold_on_target(true, false, 99999, 700));
    CHECK(fl_hold_on_target(false, true, 700 + 3001, 700));
    CHECK(!fl_hold_on_target(false, true, 700 + 2500, 700));
    CHECK(fl_hold_on_target(true, true, 700 + 2500, 700));
    CHECK(!fl_hold_on_target(true, true, 700 + 1999, 700));
    CHECK(!fl_scan_ready(false, false, false, 9999, 9999, 4000));
    CHECK(!fl_scan_ready(true, true, true, 9999, 9999, 4000));
    CHECK(fl_scan_ready(true, true, false, 4000, 0, 4000));
    CHECK(!fl_scan_ready(true, true, false, 3999, 0, 4000));
    CHECK(!fl_scan_ready(true, false, true, 9999, 3999, 4000));
    CHECK(fl_scan_ready(true, false, true, 9999, 4000, 4000));
    CHECK(fl_scan_ready(true, false, false, 4000, 0, 4000));   // shrunk cube: own chunk settled is enough
    CHECK(fl_keep_settle(true, 100, 900) == 100 && fl_keep_settle(false, 100, 900) == 900);
}

// dock_mode: global clamp 1-4 (default 2), per-ore dock_mode_<ore> 0-4 (default 0), missing key = default, dock_mode_of override vs global, global-only in per-ship kv
static void t_dock_mode()
{
    reset_globals();
    std::vector<std::string> msgs;
    std::map<std::string, std::string> kv = {{"dock_mode", "9"}};
    clamp_kv(kv, msgs);
    CHECK(kv["dock_mode"] == "4");
    kv = {{"dock_mode", "0"}};
    clamp_kv(kv, msgs);
    CHECK(kv["dock_mode"] == "1");
    Config c;
    CHECK(c.dock_mode == 2);                                   // default Rotation
    for (int i = 0; i < N_ORE; ++i) CHECK(c.dock_mode_ore[i] == 0);
    apply_kv(c, {{"dock_mode", "3"}}, false);
    CHECK(c.dock_mode == 3);
    apply_kv(c, {{"dock_mode", "7"}}, false);                  // apply_kv clamps too
    CHECK(c.dock_mode == 4);
    apply_kv(c, {{"dock_mode", ""}}, false);                   // empty = default 2
    CHECK(c.dock_mode == 2);
    apply_kv(c, {{"dock_mode_nickel", "4"}, {"dock_mode_cobalt", "9"}, {"dock_mode_titanium", "0"}}, false);
    CHECK(c.dock_mode_ore[1] == 4);
    CHECK(c.dock_mode_ore[2] == 4);                            // clamped
    CHECK(c.dock_mode_ore[0] == 0);
    CHECK(c.dock_mode_ore[3] == 0);                            // missing key = 0
    Config p;
    apply_kv(p, {{"dock_mode", "1"}, {"dock_mode_nickel", "3"}}, true);   // per ship: dock_mode is global only, per-ore is allowed
    CHECK(p.dock_mode == 2);
    CHECK(p.dock_mode_ore[1] == 3);
    c.dock_mode = 3; c.dock_mode_ore[1] = 0; c.dock_mode_ore[2] = 4;
    CHECK(dock_mode_of(c, 1) == 3);                            // 0 = use global
    CHECK(dock_mode_of(c, 2) == 4);                            // override wins
}

static void t_jump_cancel()
{
    CHECK(jc_wanted(true, false, true, false, false));
    CHECK(!jc_wanted(false, false, true, false, false));
    CHECK(!jc_wanted(true, true, true, false, false));
    CHECK(!jc_wanted(true, false, false, false, false));
    CHECK(!jc_wanted(true, false, true, true, false));
    CHECK(!jc_wanted(true, false, true, false, true));
    CHECK(log_pass(L"DOCK jump-target cancelled ship=65281 at=dock-stall", false, false));
    CHECK(log_pass(L"DOCK jump-target cancel failed ship=65281: MSCore too old", false, false));
}

int main()
{
    const Case cases[] = {
        {"ini_splice", t_ini_splice},
        {"thruster", t_thruster},
        {"move_combat", t_move_combat},
        {"mine_overlay", t_mine_overlay},
        {"dock_override", t_dock_override},
        {"autostart", t_autostart},
        {"fast_cfg", t_fast_cfg},
        {"fmt", t_fmt}, {"migrate", t_migrate},
        {"pool_real_rows", t_pool_real_rows},
        {"qmul_identity", t_qmul_identity}, {"qconj", t_qconj}, {"cross_dot_norm_dist", t_cross_dot_norm_dist},
        {"quat_angle", t_quat_angle}, {"rotvec_zero", t_rotvec_zero},
        {"trim", t_trim}, {"to_int", t_to_int}, {"parse_distance", t_parse_distance}, {"parse_items", t_parse_items},
        {"ok_res", t_ok_res},
        {"shield_from_raw", t_shield_from_raw}, {"data_dir", t_data_dir}, {"fleetlogic", t_fleetlogic}, {"hold_mask", t_hold_mask}, {"atk_cube", t_atk_cube},
        {"apply_kv_empty_keeps_old", t_apply_kv_empty_keeps_old}, {"apply_kv_dock_per_ship", t_apply_kv_dock_per_ship},
        {"apply_kv_items_empty_clears", t_apply_kv_items_empty_clears}, {"dock_lists", t_dock_lists}, {"eff_cfg_items_row", t_eff_cfg_items_row},
        {"eff_cfg_does_not_touch_global", t_eff_cfg_does_not_touch_global}, {"trip_progress", t_trip_progress}, {"ob_dt", t_ob_dt},
        {"fl_fuel_needed", t_fl_fuel_needed}, {"friendly_hold_default", t_friendly_hold_default},
        {"parse_cmd_line", t_parse_cmd_line}, {"cmd_seq_is_new", t_cmd_seq_is_new},
        {"belt", t_belt}, {"csq", t_csq}, {"sector_contains", t_sector_contains}, {"warp_fuel", t_warp_fuel},
        {"cargo_pct", t_cargo_pct}, {"fuel_low", t_fuel_low}, {"refuel_hold_served", t_refuel_hold_served}, {"got_delta", t_got_delta}, {"row_done", t_row_done},
        {"item_next", t_item_next}, {"collect_verdict", t_collect_verdict}, {"sweep", t_sweep}, {"ore_scan_due", t_ore_scan_due}, {"idle_limit", t_idle_limit}, {"hull_dropped", t_hull_dropped}, {"dead_scan", t_dead_scan},
        {"dock_limit_giveup", t_dock_limit_giveup}, {"loop_guards", t_loop_guards}, {"setting_clamp", t_setting_clamp},{"unload_chain_more", t_unload_chain_more}, {"unload_leftover_keep", t_unload_leftover_keep},{"unload_cand", t_unload_cand}, {"unload_misc", t_unload_misc},{"refuel_stalled", t_refuel_stalled}, {"mine_radius", t_mine_radius},
        {"station", t_station}, {"mining_world_ready", t_mining_world_ready},
        {"net_free_go", t_net_free_go}, {"net_busy_wait", t_net_busy_wait}, {"net_second_dock", t_net_second_dock},
        {"net_fifo", t_net_fifo}, {"net_go_drops_other_grant", t_net_go_drops_other_grant}, {"net_not_configured", t_net_not_configured}, {"net_dock_gone", t_net_dock_gone},
        {"net_full", t_net_full}, {"net_bad_holder", t_net_bad_holder}, {"unload_stalled", t_unload_stalled},
        {"net_log_gate", t_net_log_gate}, {"net_self_occupant", t_net_self_occupant}, {"net_queue_never_occupant", t_net_queue_never_occupant}, {"net_blocked_by_never_self", t_net_blocked_by_never_self},
        {"net_reconcile", t_net_reconcile}, {"net_release", t_net_release}, {"net_text", t_net_text},
        {"watchdog", t_watchdog}, {"probe", t_probe}, {"probe_collision", t_probe_collision},
        {"net_score_order", t_net_score_order}, {"net_higher_cargo_wins", t_net_higher_cargo_wins}, {"net_non_preempt", t_net_non_preempt},
        {"net_flee_no_slot", t_net_flee_no_slot}, {"net_slots", t_net_slots}, {"net_slot_pos", t_net_slot_pos}, {"net_offset_carry", t_net_offset_carry}, {"net_line_spacing", t_net_line_spacing},
        {"net_clear_expired", t_net_clear_expired}, {"net_reconcile_expiry", t_net_reconcile_expiry}, {"net_unload_first", t_net_unload_first}, {"dock_undock_first", t_dock_undock_first}, {"undock_ghost", t_undock_ghost},
        {"combat_flee", t_combat_flee}, {"combat_log", t_combat_log},
        {"hazard_flee", t_hazard_flee}, {"targett_entry", t_targett_entry},
        {"path_block", t_path_block}, {"path_perf", t_path_perf}, {"path_waypoint", t_path_waypoint}, {"shield_drop", t_shield_drop}, {"safety_net", t_safety_net}, {"flee_guard_shield_units", t_flee_guard_shield_units}, {"flee_fallback_docks", t_flee_fallback_docks}, {"attack_dist_and_flee_class", t_attack_dist_and_flee_class}, {"flee_idle_move", t_flee_idle_move}, {"flee_real_warp_hold", t_flee_real_warp_hold},{"fast_sample", t_fast_sample},
        {"dock_tags", t_dock_tags}, {"dock_known", t_dock_known},
        {"ship_tags", t_ship_tags}, {"fleet_assign", t_fleet_assign},
        {"parking", t_parking},
        {"rock_depleted", t_rock_depleted},
        {"ship_zone", t_ship_zone},
        {"approach_throttle", t_approach_throttle}, {"bubble", t_bubble}, {"bubble_ladder", t_bubble_ladder}, {"bubble_scope", t_bubble_scope}, {"tune_geom", t_tune_geom}, {"flight_warp", t_flight_warp}, {"sweep_return_flee", t_sweep_return_flee}, {"path2_rules", t_path2_rules},
        {"reg_abs_m", t_reg_abs_m}, {"reg_helpers", t_reg_helpers},
        {"box_probe_parse", t_box_probe_parse}, {"box_probe_uu_fwd", t_box_probe_uu_fwd},
        {"lowpower", t_lowpower}, {"power_probe_fmt", t_power_probe_fmt}, {"power_grid_auto", t_power_grid_auto}, {"repair", t_repair}, {"fleet_nonmining", t_fleet_nonmining}, {"act_stop_hold", t_act_stop_hold}, {"act_dock_group", t_act_dock_group}, {"act_undock_park_collect", t_act_undock_park_collect}, {"act_unknown_idem", t_act_unknown_idem}, {"station_names", t_station_names}, {"stations_stale", t_stations_stale}, {"escort", t_escort}, {"fire_compact", t_fire_compact}, {"clean", t_clean}, {"belt_idle_tried", t_belt_idle_tried}, {"log_pass", t_log_pass}, {"home_box", t_home_box}, {"ship_overlay", t_ship_overlay}, {"dock_mode", t_dock_mode}, {"jump_cancel", t_jump_cancel},
    };
    for (const Case& c : cases)
    {
        g_cur = c.name;
        c.fn();
    }
    std::printf("test_logic: %d passed, %d failed (%d checks)\n", g_pass, g_fail, g_pass + g_fail);
    return g_fail == 0 ? 0 : 1;
}
