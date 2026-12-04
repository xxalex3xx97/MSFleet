// FILE: tests/test_attack.cpp
// WHAT: unit checks for mb_attack.hpp (target pick, big gate, hysteresis, avoid, state machine, FleetAttack/FleetDefend parsers).
// RUN: tests\run.ps1 (step test_attack). DEPENDS ON: mods/MSFleet/mb_attack.hpp (std headers only).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "mb_attack.hpp"
#include "mb_defend.hpp"
#include "mb_deadrows.hpp"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b, e) CHECK(std::fabs((double)(a) - (double)(b)) <= (e))

static AtkRow row(int id, double d, double hull = 100, bool protect = false, bool big = false)
{
    return AtkRow{id, d, d, hull, 1000, true, big, protect, true};
}
static AtkCfg cfg(int pick = 0) { return AtkCfg{0, 30000, true, 100, 2000, pick}; }
static const std::set<int> NOB;

static AtkIn in(AtkState st, int tgt, double dt, double da = 0)
{
    AtkIn i{}; i.st = st; i.target = tgt; i.d_target = dt; i.d_anchor = da; i.has_anchor = true; i.leash_m = 20000;
    i.engage_m = 1500; i.warp_min_m = 6000; i.rung = RUNG_CALM; i.avoid = false; i.idle_mode = 0;
    return i;
}

static void test_sweep()
{
    using V = std::vector<std::array<int, 3>>;
    auto has = [](const V& v, int x, int y, int z) { return std::find(v.begin(), v.end(), std::array<int, 3>{x, y, z}) != v.end(); };
    const int64_t l2[3] = {-2, -2, -2}, h2[3] = {2, 2, 2}, l3[3] = {-3, -3, -3}, h3[3] = {3, 3, 3};
    V r = sweep_ring_cubes(1, l2, h2);
    CHECK(r.size() == 1 && has(r, 0, 0, 0));
    r = sweep_ring_cubes(2, l2, h2);
    CHECK(r.size() == 8);
    for (int x : {-1, 1}) for (int y : {-1, 1}) for (int z : {-1, 1}) CHECK(has(r, x, y, z));
    r = sweep_ring_cubes(3, l3, h3);
    CHECK(r.size() == 26 && !has(r, 1, 1, 1) && has(r, -2, -2, -2) && has(r, 2, 2, 2));
    { std::set<std::array<int, 3>> u(r.begin(), r.end()); CHECK(u.size() == r.size()); }
    const int64_t l0[3] = {0, 0, 0}, h0[3] = {2, 2, 2};
    r = sweep_ring_cubes(2, l0, h0);
    CHECK(r.size() == 1 && has(r, 1, 1, 1));
    const int64_t le[3] = {3, 0, 0};
    CHECK(sweep_ring_cubes(2, le, h3).empty());
    CHECK(sweep_kmax(l2, h2) == 2);
    CHECK(sweep_kmax(l3, h3) == 3);
    CHECK(sweep_kmax(l0, h0) == 2);
    const int64_t ln[3] = {-5, 1, 1}, hn[3] = {-1, 2, 3};
    CHECK(sweep_kmax(ln, hn) == 5);
    const int64_t lz[3] = {0, 0, 0};
    CHECK(sweep_kmax(lz, lz) == 0);
    const int64_t hb[3] = {40, 40, 40}, lb[3] = {-40, -40, -40};
    CHECK(sweep_ring_cubes(40, lb, hb).size() == SWEEP_SLOTS);
    CHECK(sweep_ring_partial(129) && !sweep_ring_partial(128));

    auto I = [](uint64_t now, int kmax = 3) { return SweepIn{true, true, 0, false, false, kmax, now}; };
    {   // order, timing, complete, idle restart
        SweepSt s; SweepOut o = sweep_step(s, I(1000));
        CHECK(o.act == SA_PLACE && o.ring == 1 && s.ph == SW_SETTLE);   // no timer before the first sweep
        CHECK(sweep_step(s, I(4999)).act == SA_NONE);
        o = sweep_step(s, I(5000)); CHECK(o.act == SA_PLACE && o.ring == 2);
        o = sweep_step(s, I(9000)); CHECK(o.act == SA_PLACE && o.ring == 3);
        CHECK(sweep_step(s, I(12999)).act == SA_NONE);
        o = sweep_step(s, I(13000)); CHECK(o.act == SA_COMPLETE && s.swept_clear && s.done_once && s.ph == SW_WAIT);
        CHECK(sweep_step(s, I(17999)).act == SA_NONE);
        o = sweep_step(s, I(18000)); CHECK(o.act == SA_PLACE && o.ring == 1 && !s.swept_clear);
        CHECK(sweep_step(s, SweepIn{true, true, 2, true, false, 3, 18001}).act == SA_FOUND);   // fight clears
        CHECK(!s.swept_clear);
    }
    {   SweepSt s; SweepIn n = I(0); n.hold_ready = false; CHECK(sweep_step(s, n).act == SA_NONE && s.ph == SW_WAIT); }
    {   // found + paused
        SweepSt s; sweep_step(s, I(0)); sweep_step(s, I(4000));
        SweepOut o = sweep_step(s, SweepIn{true, true, 1, true, false, 3, 4500});
        CHECK(o.act == SA_FOUND && o.ring == 2 && s.ph == SW_PAUSED && !s.swept_clear);
        CHECK(sweep_step(s, SweepIn{true, true, 0, true, false, 3, 5000}).act == SA_NONE && s.ph == SW_PAUSED);
        CHECK(sweep_step(s, SweepIn{true, true, 0, false, false, 3, 6000}).act == SA_RELEASE_ALL && s.ph == SW_WAIT && s.k == 0);
        SweepSt t; sweep_step(t, I(0)); sweep_step(t, SweepIn{true, true, 1, true, false, 3, 10});
        CHECK(sweep_step(t, SweepIn{true, true, 0, true, true, 3, 20}).act == SA_RELEASE_ALL);
    }
    {   // !active mid-sweep
        SweepSt s; sweep_step(s, I(0));
        CHECK(sweep_step(s, SweepIn{false, true, 0, false, false, 3, 10}).act == SA_RELEASE_ALL);
        s.ph = SW_WAIT; s.k = 0; s.done_once = true; s.swept_clear = true;
        CHECK(sweep_step(s, SweepIn{false, true, 0, false, false, 3, 20}).act == SA_NONE && !s.done_once && !s.swept_clear);
        CHECK(sweep_step(s, I(30)).act == SA_PLACE);   // no timer after re-arrival
    }
    {   SweepSt s; SweepOut o = sweep_step(s, I(0, 0)); CHECK(o.act == SA_COMPLETE && s.swept_clear && s.ph == SW_WAIT); }
    {   SweepSt s; s.partial = true; sweep_step(s, I(0, 1)); CHECK(sweep_step(s, I(4000, 1)).act == SA_COMPLETE && !s.swept_clear); }
    CHECK(sweep_owner(5, 0, 0) != 1000000000 + 5);
    CHECK(sweep_owner(0, 0, 0) > 1000000000 + 1000000);   // CH_OWNER_BASE = 1000000000 (mb_chunkhold.hpp), + ship id
    std::set<int> ids;
    for (int sid = 0; sid < 50; ++sid) for (int h = 0; h < 2; ++h) for (int sl = 0; sl < 128; ++sl) ids.insert(sweep_owner(sid, h, sl));
    CHECK(ids.size() == 50u * 2 * 128);
}

int main()
{
    test_sweep();
    // strength / big
    CHECK(atk_strength({{100, true}, {50, true}, {900, false}, {-5, true}}) == 150);
    CHECK(atk_strength({}) == 0);
    CHECK(atk_big_ok(100, 100, 100));
    CHECK(!atk_big_ok(99, 100, 100));
    CHECK(atk_big_ok(50, 100, 50));
    CHECK(!atk_big_ok(49, 100, 50));

    // atk_nearest_known
    {
        CHECK(atk_nearest_known({}, NOB) == -1);
        std::vector<AtkRow> r = {row(1, 900), row(2, 300), row(3, 100), row(4, 50), row(5, 80), row(6, 700)};
        r[2].alive = false; r[3].hull = 0; r[4].in_area = false; r[5].station = true;
        CHECK(atk_nearest_known(r, NOB) == 1);
        CHECK(atk_nearest_known(r, {2}) == 5);   // station eligible
        CHECK(atk_nearest_known(r, {2, 6, 1}) == -1);
    }
    // empty / closest
    CHECK(atk_pick({}, cfg(), 0, -1, NOB).id == -1);
    {
        std::vector<AtkRow> r{row(1, 500), row(2, 300), row(3, 900)};
        AtkPick p = atk_pick(r, cfg(), 0, -1, NOB);
        CHECK(p.id == 2); CHECK(p.tier == 2); CHECK(!p.kept); CHECK(!p.avoid);
        CHECK(atk_pick(r, cfg(2), 0, -1, NOB).id == 2);   // attacker = closest
        CHECK(atk_pick(r, cfg(1), 0, -1, NOB).id == 3);   // farthest
    }
    // tie by id
    CHECK(atk_pick({row(7, 300), row(4, 300)}, cfg(), 0, -1, NOB).id == 4);

    // tier 1 beats nearer tier 2
    {
        AtkPick p = atk_pick({row(1, 100), row(2, 5000, 100, true)}, cfg(), 0, -1, NOB);
        CHECK(p.id == 2); CHECK(p.tier == 1);
        CHECK(atk_pick({row(1, 100), row(2, 5000, 100, true), row(3, 4000, 100, true)}, cfg(), 0, -1, NOB).id == 3);   // closest within tier 1
        CHECK(atk_pick({row(1, 100), row(2, 5000, 100, true), row(3, 4000, 100, true)}, cfg(1), 0, -1, NOB).id == 2);
    }

    // hull modes
    {
        std::vector<AtkRow> r{row(1, 100, 80), row(2, 900, 20), row(3, 500, 95)};
        CHECK(atk_pick(r, cfg(3), 0, -1, NOB).id == 2);   // lowhull
        CHECK(atk_pick(r, cfg(4), 0, -1, NOB).id == 3);   // highhull
    }

    // exclusions
    {
        AtkRow dead = row(1, 100); dead.alive = false;
        AtkRow h0 = row(2, 110, 0);
        AtkRow out = row(3, 120); out.in_area = false;
        AtkRow ok = row(4, 900);
        CHECK(atk_pick({dead, h0, out, ok}, cfg(), 0, -1, NOB).id == 4);
        CHECK(atk_pick({row(5, 100), ok}, cfg(), 0, -1, {5}).id == 4);
        CHECK(atk_pick({dead, h0, out}, cfg(), 0, -1, NOB).id == -1);
        CHECK(atk_pick({row(5, 100)}, cfg(), 0, -1, {5}).id == -1);
    }

    // big gate
    {
        AtkRow b = row(1, 300, 500, false, true); b.max_hull = 1000;
        AtkRow s = row(2, 900);
        CHECK(atk_pick({b, s}, cfg(), 999, -1, NOB).id == 2);   // weak: big out
        CHECK(atk_pick({b, s}, cfg(), 1000, -1, NOB).id == 1);  // exactly ratio 100: in
        AtkCfg off = cfg(); off.big_on = false;
        CHECK(atk_pick({b, s}, off, 99999, -1, NOB).id == 2);
        AtkCfg r50 = cfg(); r50.big_ratio_pct = 50;
        CHECK(atk_pick({b, s}, r50, 500, -1, NOB).id == 1);
        CHECK(atk_pick({b, s}, r50, 499, -1, NOB).id == 2);
        CHECK(atk_pick({b}, cfg(), 10, -1, NOB).id == -1);
    }

    // avoid
    {
        AtkRow b = row(1, 1500, 500, false, true); b.max_hull = 1000;
        AtkPick p = atk_pick({b, row(2, 5000)}, cfg(), 10, -1, NOB);
        CHECK(p.id == 2); CHECK(p.avoid); CHECK(p.avoid_id == 1);
        AtkRow far = b; far.d_self = 2500;
        p = atk_pick({far, row(2, 5000)}, cfg(), 10, -1, NOB);
        CHECK(!p.avoid); CHECK(p.avoid_id == -1);
        p = atk_pick({b, row(2, 5000)}, cfg(), 5000, -1, NOB);   // engageable: no avoid
        CHECK(!p.avoid); CHECK(p.id == 1);
        p = atk_pick({row(3, 100), row(2, 5000)}, cfg(), 10, -1, NOB);   // small near: no avoid
        CHECK(!p.avoid);
        AtkRow b2 = b; b2.id = 9; b2.d_self = 800;
        p = atk_pick({b, b2}, cfg(), 10, -1, NOB);
        CHECK(p.id == -1); CHECK(p.avoid_id == 9);   // nearest big
        AtkRow bd = b; bd.alive = false;
        CHECK(!atk_pick({bd}, cfg(), 10, -1, NOB).avoid);
    }

    // hysteresis
    {
        std::vector<AtkRow> r{row(1, 1000), row(2, 900)};   // cur=1: diff 100 <= max(25,150)
        AtkPick p = atk_pick(r, cfg(), 0, 1, NOB);
        CHECK(p.id == 1); CHECK(p.kept);
        r = {row(1, 1000), row(2, 800)};                    // sticky: a nearer same-tier enemy never takes over a valid current target (was: switch at diff 200 > 150)
        p = atk_pick(r, cfg(), 0, 1, NOB);
        CHECK(p.id == 1); CHECK(p.kept);
        r = {row(1, 100), row(2, 60)};                      // sticky (was: switch at diff 40 > 25)
        CHECK(atk_pick(r, cfg(), 0, 1, NOB).id == 1);
        r = {row(1, 100), row(2, 80)};                      // diff 20 <= 25
        CHECK(atk_pick(r, cfg(), 0, 1, NOB).id == 1);
        r = {row(1, 100), row(2, 50, 100, true)};           // best in tier 1, cur tier 2: kept until the 4 s min dwell, then preempt once
        CHECK(atk_pick(r, cfg(), 0, 1, NOB).id == 1);
        { AtkCfg c = cfg(); c.dwell_s = 3.9; CHECK(atk_pick(r, c, 0, 1, NOB).id == 1); c.dwell_s = 4.0; AtkPick q = atk_pick(r, c, 0, 1, NOB); CHECK(q.id == 2 && std::string(q.why) == "preempt"); }
        { AtkCfg c = cfg(); c.sticky_m = 500; AtkPick q = atk_pick({row(1, 600), row(2, 300)}, c, 0, 1, NOB); CHECK(q.id == 2 && std::string(q.why) == "range"); }   // beyond sticky_m: lost
        { AtkRow b = row(1, 100); AtkPick q = atk_pick({b, row(2, 300)}, cfg(), 0, 1, {1}); CHECK(q.id == 2 && std::string(q.why) == "blacklist"); }
        { AtkRow dd = row(1, 100); dd.alive = false; AtkPick q = atk_pick({dd, row(2, 300)}, cfg(), 0, 1, NOB); CHECK(q.id == 2 && std::string(q.why) == "dead"); }
        { AtkRow ar = row(1, 100); ar.in_area = false; AtkPick q = atk_pick({ar, row(2, 300)}, cfg(), 0, 1, NOB); CHECK(q.id == 2 && std::string(q.why) == "leash"); }
        { int c = 1; for (int t = 0; t < 60; ++t) { AtkPick q = atk_pick({row(1, 300 + (t % 2) * 100), row(2, 350 + ((t + 1) % 2) * 100), row(3, 320)}, cfg(), 0, c, NOB); CHECK(q.id == 1); c = q.id; } }   // 3 enemies swinging 100 m: never switches
        AtkRow dead = row(1, 100); dead.alive = false;
        CHECK(atk_pick({dead, row(2, 500)}, cfg(), 0, 1, NOB).id == 2);   // cur ineligible
        CHECK(atk_pick({row(1, 100), row(2, 90)}, cfg(), 0, 1, {1}).id == 2);   // cur blacklisted
        CHECK(atk_pick({row(1, 100)}, cfg(), 0, 1, NOB).id == 1 && !atk_pick({row(1, 100)}, cfg(), 0, 1, NOB).kept);   // cur is best
    }

    // why_out
    {
        AtkRow dead = row(1, 100); dead.alive = false;
        std::string why;
        atk_pick({dead, row(2, 300, 50, true)}, cfg(), 0, -1, NOB, &why);
        CHECK(why.find("1:100:100:2:dead") != std::string::npos);
        CHECK(why.find("2:300:50:1:ok") != std::string::npos);
    }

    // state machine
    {
        AtkIn i = in(AS_IDLE, -1, 0);
        CHECK(atk_step(i).st == AS_IDLE);
        AtkOut o = atk_step(in(AS_IDLE, 5, 9000));
        CHECK(o.st == AS_APPROACH); CHECK(o.warp); CHECK(!o.drop_target);
        o = atk_step(in(AS_IDLE, 5, 6000));
        CHECK(o.st == AS_APPROACH); CHECK(!o.warp);   // exactly warp_min: no warp
        o = atk_step(in(AS_IDLE, 5, 2500));
        CHECK(o.st == AS_APPROACH); CHECK(!o.warp);
        o = atk_step(in(AS_APPROACH, 5, 1500));
        CHECK(o.st == AS_FIGHT);
        o = atk_step(in(AS_FIGHT, 5, 400));
        CHECK(o.st == AS_FIGHT); CHECK(!o.warp);
        // leash
        i = in(AS_FIGHT, 5, 400, 25000);
        o = atk_step(i);
        CHECK(o.st == AS_RETURN); CHECK(o.drop_target);
        i.has_anchor = false; o = atk_step(i);
        CHECK(o.st == AS_FIGHT); CHECK(!o.drop_target);
        i = in(AS_FIGHT, 5, 400, 20000);   // exactly leash: not exceeded
        CHECK(atk_step(i).st == AS_FIGHT);
        // retreat latch
        i = in(AS_FIGHT, 5, 400); i.rung = RUNG_RETREAT;
        CHECK(atk_step(i).st == AS_RETREAT);
        i.st = AS_RETREAT; i.target = -1;
        CHECK(atk_step(i).st == AS_RETREAT);
        i.rung = RUNG_EVADE;
        CHECK(atk_step(i).st == AS_RETURN);
        i = in(AS_RETREAT, 5, 400); i.rung = RUNG_CALM;
        CHECK(atk_step(i).st == AS_RETURN);   // exit goes to RETURN even with a target
        // no target after fight
        i = in(AS_FIGHT, -1, 0); i.has_anchor = false; i.idle_mode = 0;
        CHECK(atk_step(i).st == AS_IDLE);
        i.has_anchor = true;
        CHECK(atk_step(i).st == AS_RETURN);
        i.has_anchor = false; i.idle_mode = 1;
        CHECK(atk_step(i).st == AS_RETURN);
        i.idle_mode = 2; CHECK(atk_step(i).st == AS_RETURN);
        i.idle_mode = 3; CHECK(atk_step(i).st == AS_RETURN);
        i = in(AS_APPROACH, -1, 0); i.has_anchor = false;
        CHECK(atk_step(i).st == AS_IDLE);
        // whole sector, hold, no leash: no target -> IDLE, never RETURN to the anchor
        i = in(AS_FIGHT, -1, 0); i.leash_m = 0; i.idle_mode = 0;
        CHECK(atk_step(i).st == AS_IDLE);
        i = in(AS_APPROACH, -1, 0); i.leash_m = 0; i.idle_mode = 0;
        CHECK(atk_step(i).st == AS_IDLE);
        i.leash_m = 30000; CHECK(atk_step(i).st == AS_RETURN);
        i = in(AS_FIGHT, -1, 0); i.leash_m = 0; i.idle_mode = 1; CHECK(atk_step(i).st == AS_RETURN);
        // return -> idle
        i = in(AS_RETURN, -1, 0, 800); i.idle_mode = 1;
        o = atk_step(i);
        CHECK(o.st == AS_RETURN); CHECK(!o.do_idle_action);
        i.d_anchor = 150; o = atk_step(i);
        CHECK(o.st == AS_IDLE); CHECK(o.do_idle_action);
        i.idle_mode = 0; o = atk_step(i);
        CHECK(o.st == AS_IDLE); CHECK(!o.do_idle_action);
        i = in(AS_RETURN, -1, 0, 151); i.idle_mode = 2;
        CHECK(atk_step(i).st == AS_RETURN);
        i = in(AS_RETURN, -1, 0, 5000); i.has_anchor = false; i.idle_mode = 0;
        CHECK(atk_step(i).st == AS_IDLE);
        // return interrupted by a new target
        i = in(AS_RETURN, 8, 3000, 500);
        CHECK(atk_step(i).st == AS_APPROACH);
        // idle stays idle, no action
        o = atk_step(in(AS_IDLE, -1, 0, 0));
        CHECK(o.st == AS_IDLE); CHECK(!o.do_idle_action);
        // avoid passes through: no state change, no warp
        i = in(AS_IDLE, -1, 0); i.avoid = true;
        o = atk_step(i);
        CHECK(o.st == AS_IDLE); CHECK(!o.warp); CHECK(!o.drop_target);
    }

    // attack parser
    {
        std::vector<AtkAttackLine> v;
        CHECK(atk_parse_attack("# hdr\n\n12|center|50|lowhull|40|dock|0\n", v));
        CHECK(v.size() == 1);
        CHECK(v[0].id == 12); CHECK(v[0].search == "center"); NEAR(v[0].km, 50, 1e-9);
        CHECK(v[0].pick == 3); CHECK(v[0].flee == 40); CHECK(v[0].idle == 1); CHECK(!v[0].big);
        // defaults
        CHECK(!atk_has_group(0)); CHECK(atk_has_group(42361));
        CHECK(atk_parse_attack("7", v));
        CHECK(v[0].id == 7); CHECK(v[0].search == "whole"); NEAR(v[0].km, 30, 1e-9); CHECK(v[0].pick == 0);
        CHECK(v[0].flee == 30); CHECK(v[0].idle == 0); CHECK(v[0].big);
        CHECK(atk_parse_attack("7|adjacent", v));
        CHECK(v[0].search == "adjacent"); NEAR(v[0].km, 30, 1e-9); CHECK(v[0].big);
        CHECK(atk_parse_attack("7|hold|5|farthest", v));
        CHECK(v[0].search == "hold"); CHECK(v[0].pick == 1); CHECK(v[0].flee == 30);
        // sector id
        CHECK(atk_parse_attack("3|42", v));
        CHECK(v[0].search == "sector"); CHECK(v[0].sector == 42);
        // clamp
        CHECK(atk_parse_attack("1|whole|5000|closest|250\n2|whole|0|closest|-9", v));
        NEAR(v[0].km, 1000, 1e-9); CHECK(v[0].flee == 100);
        NEAR(v[1].km, 1, 1e-9); CHECK(v[1].flee == 0);
        // CRLF + spaces
        CHECK(atk_parse_attack("4 | center | 20 | attacker | 10 | follow | 1\r\n5|whole\r\n", v));
        CHECK(v.size() == 2); CHECK(v[0].pick == 2); CHECK(v[0].idle == 2); CHECK(v[0].big); CHECK(v[0].search == "center");
        CHECK(v[1].id == 5);
        // duplicate id: last wins
        CHECK(atk_parse_attack("9|center\n9|hold|10|highhull", v));
        CHECK(v.size() == 1); CHECK(v[0].search == "hold"); CHECK(v[0].pick == 4);
        // coop column (11th): default 0 = Independent, 1 = Help
        CHECK(atk_parse_attack("7|whole|30|closest|30|hold|1|0|return|0", v)); CHECK(!v[0].coop);
        CHECK(atk_parse_attack("7|whole|30|closest|30|hold|1|0|return|0|1", v)); CHECK(v[0].coop);
        CHECK(atk_parse_attack("7|whole|30|closest|30|hold|1|0|return|0|0", v)); CHECK(!v[0].coop);
        CHECK(atk_parse_attack("7", v)); CHECK(!v[0].coop);
        // emer + grp columns (12th, 13th): default off / 0; old 11-column lines still parse
        CHECK(atk_parse_attack("7|whole|30|closest|30|hold|1|0|return|0|0|1|4", v)); CHECK(v[0].emer); CHECK(v[0].grp == 4);
        CHECK(atk_parse_attack("7|whole|30|closest|30|hold|1|0|return|0|0|0|0", v)); CHECK(!v[0].emer); CHECK(v[0].grp == 0);
        CHECK(atk_parse_attack("7|whole|30|closest|30|hold|1|0|return|0|1", v)); CHECK(!v[0].emer); CHECK(v[0].grp == 0); CHECK(v[0].coop);
        // bad id skipped; bad enums default
        CHECK(atk_parse_attack("abc|center\n-3|center\n0|hold\n|x\n6|bogus|zz|nope|xx|nowhere|7", v));
        CHECK(v.size() == 1); CHECK(v[0].id == 6); CHECK(v[0].search == "whole"); NEAR(v[0].km, 30, 1e-9);
        CHECK(v[0].pick == 0); CHECK(v[0].flee == 30); CHECK(v[0].idle == 0); CHECK(v[0].big);
        CHECK(!atk_parse_attack("# only comment\n\nxx", v));
        CHECK(v.empty());
    }

    // defend parser
    {
        std::vector<AtkDefendLine> v;
        CHECK(atk_parse_defend("20|ship:5|10|18|50|highhull|0\n", v));
        CHECK(v.size() == 1);
        CHECK(v[0].id == 20); CHECK(v[0].anchor_kind == 1); CHECK(v[0].anchor_id == 5);
        NEAR(v[0].radius_km, 10, 1e-9); NEAR(v[0].giveup_km, 18, 1e-9); CHECK(v[0].flee == 50);
        CHECK(v[0].pick == 4); CHECK(!v[0].ret);
        CHECK(atk_parse_defend("21|dock:8", v));
        CHECK(v[0].anchor_kind == 2); CHECK(v[0].anchor_id == 8);
        NEAR(v[0].radius_km, 15, 1e-9); NEAR(v[0].giveup_km, 25, 1e-9); CHECK(v[0].flee == 30); CHECK(v[0].pick == 0); CHECK(v[0].ret);
        CHECK(atk_parse_defend("22|none", v));
        CHECK(v[0].anchor_kind == 0); CHECK(v[0].anchor_id == -1);
        CHECK(atk_parse_defend("23|ship:x|2000|0.2", v));
        CHECK(v[0].anchor_kind == 0); NEAR(v[0].radius_km, 1000, 1e-9); NEAR(v[0].giveup_km, 1, 1e-9);
        CHECK(atk_parse_defend("24|planet:3", v));
        CHECK(v[0].anchor_kind == 0);
        CHECK(atk_parse_defend("26|sector:12", v));
        CHECK(v[0].anchor_kind == 3); CHECK(v[0].anchor_id == 12);
        CHECK(atk_parse_defend("27|sector:x", v));
        CHECK(v[0].anchor_kind == 0);
        CHECK(atk_parse_defend("28|ship:5|10", v));
        CHECK(v[0].anchor_kind == 1 && v[0].anchor_id == 5);
        CHECK(atk_parse_defend("29|dock:6", v));
        CHECK(v[0].anchor_kind == 2 && v[0].anchor_id == 6);
        CHECK(atk_parse_defend("# c\r\n25|dock:1|15|25|30|closest|1\r\n25|ship:2\r\nzz|none\r\n", v));
        CHECK(v.size() == 1); CHECK(v[0].anchor_kind == 1); CHECK(v[0].anchor_id == 2);
        CHECK(atk_parse_defend("30", v));
        CHECK(v[0].anchor_kind == 0);
        CHECK(!atk_parse_defend("bad|none", v));
        CHECK(atk_parse_defend("40|none|15|25|30|closest|1|hold|0|77\n", v));
        CHECK(v[0].grp == 77);
        CHECK(atk_parse_defend("41|none", v));
        CHECK(!atk_has_group(v[0].grp));
    }

    // glue helpers
    CHECK(atk_pad_alive(1, 5) && !atk_pad_alive(0, 5) && !atk_pad_alive(1, 0));
    CHECK(atk_pad_big(4, 0) && atk_pad_big(0, 1500) && !atk_pad_big(2, 1499));
    CHECK(atk_pad_task(0x0A01) == 0x0A && atk_pad_task(1) == 0);
    { AtkThr t = atk_thr(0, 50, 25, 60); CHECK(t.evade == 0 && t.retreat == 0 && t.noshield == 0 && t.evade_shield == 0); }
    { AtkThr t = atk_thr(30, 50, 25, 60); CHECK(t.evade == 50 && t.retreat == 30 && t.noshield == 60 && t.evade_shield == 25); }
    { AtkThr t = atk_thr(60, 50, 25, 40); CHECK(t.evade == 70 && t.retreat == 60 && t.noshield == 60); }
    { CbV3 o = atk_stop_off(CbV3{3000, 0, 0}, 1200); NEAR(o.x, 1800, 1e-6); NEAR(o.y, 0, 1e-6); }
    { CbV3 o = atk_stop_off(CbV3{500, 0, 0}, 1200); CHECK(cb_len(o) == 0); }
    CHECK(atk_area_ok("whole", 1, 1e9, 0, 0, 0));
    CHECK(atk_area_ok("sector", 1, 1e9, 7, 3, 7) && !atk_area_ok("sector", 1, 0, 3, 3, 7) && !atk_area_ok("sector", 1, 0, 0, 0, 0));
    CHECK(atk_area_ok("adjacent", 1, 1e9, 3, 3, 0) && !atk_area_ok("adjacent", 1, 0, 4, 3, 0));
    CHECK(atk_area_ok("hold", 15, 15000, 0, 0, 0) && !atk_area_ok("center", 15, 15001, 0, 0, 0));
    // mission sector margin: box +1 chunk, 5 km, only while the ship is inside the wanted sector
    {
        const int64_t wch[3] = {10, 10, 10}, whe[3] = {2, 2, 2};
        const int64_t e_in[3] = {13, 10, 10}, e_out[3] = {14, 10, 10}, e_far[3] = {20, 10, 10};
        CHECK(atk_box_margin_ok(e_in, wch, whe) && !atk_box_margin_ok(e_out, wch, whe) && !atk_box_margin_ok(e_far, wch, whe));
        CHECK(atk_area_margin_ok(7, 7, false, 1e9, false));                  // sector match
        CHECK(atk_area_margin_ok(8, 7, true, 180, false));                   // ship in sector, enemy 180 m away
        CHECK(!atk_area_margin_ok(8, 7, false, 180, true));                  // ship outside sector: no margin
        CHECK(atk_area_margin_ok(8, 7, true, 6000, true));                   // enemy in the grown box
        CHECK(!atk_area_margin_ok(8, 7, true, 6000, false));                 // beyond 5 km and not near the box
        CHECK(!atk_area_margin_ok(8, 0, true, 180, true));                   // no wanted sector
        CHECK(atk_area_ok("sector", 1, 0, 8, 7, 7) == false);                // non-mission sector unchanged
    }

    // idle modes
    { std::vector<CbV3> v{{0, 0, 0}, {300, 0, 0}, {0, 300, 0}}; CbV3 c = atk_centroid(v); NEAR(c.x, 100, 1e-9); NEAR(c.y, 100, 1e-9); CHECK(cb_len(atk_centroid({})) == 0); }
    { CbV3 s1 = atk_follow_slot(CbV3{1000, 0, 0}, CbV3{1, 0, 0}, CbV3{}, 600); NEAR(s1.x, 400, 1e-9); NEAR(s1.y, 0, 1e-9); }
    { CbV3 s2 = atk_follow_slot(CbV3{1000, 0, 0}, CbV3{}, CbV3{0, 0, 0}, 600); NEAR(s2.x, 400, 1e-9); }
    { CbV3 s3 = atk_follow_slot(CbV3{0, 0, 0}, CbV3{0, 0, 2}, CbV3{}, 600); NEAR(s3.z, -600, 1e-9); }

    // corpses (Health 0 enemy still listed by the game, live finding 2026-11-22): GONE everywhere, kill ends the fight and the next living enemy is picked
    {
        struct R { int id; int sys; int hull; int pad; double d_m; double rel_m[3]; };   // MsEnemy layout (mb_mscore.hpp is not testable here)
        std::set<int> dead;
        R rs[5] = {{1, 1, 0, 0x0200, 100, {}}, {2, 1, 50, 1 | (4 << 8), 300, {}}, {3, 1, 0, 1, 50, {}}, {4, 1, 40, 0, 400, {}}, {5, 1, -1, 8, 10, {}}};   // corpse, live, hull0 with alive bit, live from an old MSCore (pad 0), unknown-health
        const int n = dr_drop(rs, 5, dead);
        CHECK(n == 2 && rs[0].id == 2 && rs[1].id == 4);
        CHECK(dead.count(1) && dead.count(3) && dead.count(5) && !dead.count(2) && !dead.count(4));
        CHECK(dr_drop(rs, 0, dead) == 0 && dr_drop<R>(nullptr, 3, dead) == 3);
        // a corpse row is never picked / blacklisted-as-target / max_hull source: atk_pick skips it, picks the living one even though it is farther
        std::vector<AtkRow> ar{AtkRow{1, 100, 100, 0, 50, false, false, false, true}, AtkRow{2, 300, 300, 50, 50, true, false, false, true}};
        std::string why;
        AtkPick p = atk_pick(ar, cfg(), 0, -1, NOB, &why);
        CHECK(p.id == 2 && why.find("1:100:0:") != std::string::npos);
        // kill: the current target goes hull 50 -> 0 (row now a corpse): fight ends (cur target lost, why dead) and the next living enemy is picked
        ar[1].hull = 0; ar[1].alive = false; ar.push_back(AtkRow{9, 700, 700, 30, 30, true, false, false, true});
        AtkPick k = atk_pick(ar, cfg(), 0, 2, NOB);
        CHECK(k.id == 9 && !k.kept);
        // team fight pick (escort): corpse never targeted even when nearest, kill -> the next living one
        std::vector<DfThreat> th{DfThreat{1, 50, 50, CbV3{}, 0, true, false}, DfThreat{2, 300, 300, CbV3{}, 50, true, false}};
        CHECK(df_pick_nearest(th, -1, {}, 1e9) == 2);
        th[1].hull = 0; th.push_back(DfThreat{9, 700, 700, CbV3{}, 30, true, false});
        CHECK(df_pick_nearest(th, 2, {}, 1e9) == 9);
        CHECK(df_target_gone(th, 2, 0.0) == DFG_HULL0);
        // dropped corpse: absent + remembered as dead -> hull0 (kill), kill? text
        CHECK(dr_kill_line(2, 312, 9) == L"PROBE fight kill? tgt=2 d=312 after_s=9");
        // hit counters: shots only advance with fire-on seconds of a living target; the ratio helper never inflates from a dead target (0 s fired -> 0)
        CHECK(df_hit_pct(0.0, 0) == 0.0 && df_shots(0.0) == 0.0);
    }

    {   // front-first pick (pass 14): same tier, within 20% of the nearest, nearest the nose; ang 0 = ignore
        std::vector<AtkRow> r{row(1, 100), row(2, 115), row(3, 130), row(4, 110, 100, true)};
        r[0].ang_deg = 60; r[1].ang_deg = 5; r[2].ang_deg = 1; r[3].ang_deg = 80;
        CHECK(atk_pick(r, cfg(), 0, -1, NOB).id == 4);             // protect tier first, whatever the angle
        r.pop_back();
        CHECK(atk_pick(r, cfg(), 0, -1, NOB).id == 2);             // 3 is beyond 120 m
        CHECK(atk_pick(r, cfg(), 0, 1, NOB).id == 1);              // current kept (sticky)
        CHECK(atk_pick(r, cfg(1), 0, -1, NOB).id == 3);            // farthest unaffected
        r[0].ang_deg = r[1].ang_deg = r[2].ang_deg = 0;
        CHECK(atk_pick(r, cfg(), 0, -1, NOB).id == 1);             // no angles: nearest
    }

    {   // enemy stations: converter (dr_stations) + pad helper
        struct TStRow { int32_t id, sys, hull, max_hull, flags, build_pct; double d_m, rel_m[3], radius_m; };
        struct TEnRow { int32_t id, sys, hull, pad; double d_m, rel_m[3]; };
        TStRow in[3] = {{1, 5, 3000, 20000, 1 | 4, 40, 800.0, {1, 2, 3}, 120.0}, {2, 5, 0, 20000, 0, -1, 900.0, {0, 0, 0}, -1.0}, {3, 5, -1, -1, 2, -1, 950.0, {0, 0, 0}, -1.0}};
        TEnRow out[4]; std::set<int> dead; std::map<int, StInfo> info;
        const int n = dr_stations(in, 3, out, 4, dead, info);
        CHECK(n == 1); CHECK(out[0].id == 1); CHECK(out[0].pad == 17); CHECK(atk_pad_station(out[0].pad));
        CHECK(atk_pad_alive(out[0].pad, out[0].hull)); CHECK(!atk_pad_big(out[0].pad, 0.0));
        NEAR(out[0].d_m, 800.0, 1e-9); NEAR(out[0].rel_m[2], 3.0, 1e-9);
        CHECK(dead.count(2) == 1); CHECK(dead.count(3) == 0);   // corpse remembered, unreadable not
        CHECK(info.size() == 1); CHECK(info[1].radius_m == 120.0); CHECK(info[1].max_hull == 20000); CHECK(info[1].build_pct == 40);
        in[0].flags = 1;   // radius flag clear
        CHECK(dr_stations(in, 1, out, 4, dead, info) == 1); CHECK(info[1].radius_m == 0.0);
        TStRow two[2] = {in[0], in[0]}; two[1].id = 9;
        CHECK(dr_stations(two, 2, out, 1, dead, info) == 1);   // max clamp
        CHECK(dr_stations(static_cast<const TStRow*>(nullptr), 0, out, 4, dead, info) == 0);
        CHECK(!atk_pad_station(1)); CHECK(!atk_pad_station(1 | 4 | (7 << 8))); CHECK(atk_pad_station(17));
    }
    {   // enemy stations: tiers, preempt / resume, keeper, big gate (ADDENDUM numbers)
        auto S = [](int id, double d) { AtkRow a = row(id, d, 5000); a.max_hull = 20000; a.big = true; a.station = true; return a; };
        auto E = [](int id, double d) { return row(id, d, 30); };
        auto P = [](int id, double d) { return row(id, d, 30, true); };
        AtkCfg c{0, 1e9, true, 150, 1500, 0}; c.near_m = 1500;
        std::string why;
        { AtkPick p = atk_pick({S(10, 800)}, c, 3000, -1, NOB); CHECK(p.id == 10); CHECK(p.tier == 2); CHECK(p.avoid_id == -1); }                       // 1
        { c.dwell_s = 1; AtkPick p = atk_pick({S(10, 500), E(1, 1200)}, c, 3000, 10, NOB); CHECK(p.id == 10); CHECK(p.tier == 2); }   // 2 new ship must not steal a station
        { AtkPick p = atk_pick({S(10, 500), E(1, 1200)}, c, 3000, 1, NOB); CHECK(p.id == 1); CHECK(p.kept); }                                              // 3 current ship kept: station is not preempted by a ship, ship not dwelt
        { AtkPick p = atk_pick({S(10, 500)}, c, 3000, 1, NOB); CHECK(p.id == 10); CHECK(p.tier == 2); CHECK(!strcmp(p.why, "dead")); }                    // 4 ship dead -> resume station
        { AtkPick p = atk_pick({S(10, 500)}, c, 3000, 10, NOB); CHECK(p.id == 10); }                                                                       // 5
        { AtkPick p = atk_pick({S(10, 500), E(2, 5000)}, c, 3000, -1, NOB, &why); CHECK(p.id == 10); CHECK(why.find("2:5000:30:4:ok") != std::string::npos); }   // 6 far ship = tier 4
        { AtkPick p = atk_pick({E(2, 5000)}, c, 3000, -1, NOB); CHECK(p.id == 2); CHECK(p.tier == 2); }                                                    // 7 no station: far ship stays tier 2
        { c.dwell_s = 2; AtkPick p = atk_pick({S(10, 500), E(2, 5000)}, c, 3000, 2, NOB); CHECK(p.id == 2); CHECK(p.kept); }                               // 8a dwell < 4 s
        { c.dwell_s = 5; AtkPick p = atk_pick({S(10, 500), E(2, 5000)}, c, 3000, 2, NOB); CHECK(p.id == 10); CHECK(!strcmp(p.why, "preempt")); }           // 8b
        { c.dwell_s = 0; AtkPick p = atk_pick({S(10, 500), P(3, 1400)}, c, 3000, 10, NOB); CHECK(p.id == 3); CHECK(p.tier == 1); CHECK(!strcmp(p.why, "preempt")); }   // 9
        { AtkCfg h = c; h.station_hold = true; AtkPick p = atk_pick({S(10, 500), P(3, 1400)}, h, 3000, 10, NOB); CHECK(p.id == 10); CHECK(p.kept); CHECK(p.cur_tier == 2 && p.st_any); }   // 9b coop 0: tier-1 protect does not preempt a current station
        { AtkCfg k = c; k.keeper = true; CHECK(atk_pick({S(10, 500), E(1, 1200)}, k, 3000, -1, NOB).id == 10);                                             // 10a
          CHECK(atk_pick({E(1, 1200)}, k, 3000, -1, NOB).id == 1);                                                                                         // 10b no station: keeper behaves normally
          CHECK(atk_pick({S(10, 500), P(3, 1400)}, k, 3000, -1, NOB).id == 10); }                                                                          // keeper ignores tier 1 too
        { AtkPick p = atk_pick({S(10, 500)}, c, 100, -1, NOB); CHECK(p.id == 10); CHECK(p.avoid_id == -1); }                                              // 11 station: no big skip, no avoid
        { std::set<int> bl{10}; CHECK(atk_pick({S(10, 500)}, c, 3000, -1, bl).id == -1); }                                                                 // 12
    }
    {   // attackers range rule (station_first): zone station tier 1, ships otherwise, preempt on entry, search nearest enemy
        auto SZ = [](int id, double d) { AtkRow a = row(id, d, 5000); a.max_hull = 20000; a.big = true; a.station = true; a.st_zone = true; return a; };
        auto SF = [](int id, double d) { AtkRow a = row(id, d, 5000); a.max_hull = 20000; a.big = true; a.station = true; return a; };
        auto E = [](int id, double d) { return row(id, d, 30); };
        auto P = [](int id, double d) { return row(id, d, 30, true); };
        AtkCfg c{0, 1e9, true, 150, 1500, 0}; c.near_m = 1500;
        AtkCfg f = c; f.station_first = true;
        CHECK(atk_pick({P(3, 100), SZ(10, 3000)}, f, 3000, -1, NOB).id == 10);                 // zone station over protect ship
        { AtkPick p = atk_pick({E(1, 100), SZ(10, 3000)}, f, 3000, 1, NOB); CHECK(p.id == 10); CHECK(!strcmp(p.why, "preempt")); }   // ship dropped at once for a zone station
        CHECK(atk_pick({P(3, 50), SZ(10, 3000)}, f, 3000, 10, NOB).id == 10);                  // current zone station kept under fire
        CHECK(atk_pick({E(1, 300), E(2, 100)}, f, 3000, -1, NOB).id == 2);                    // only ships: nearest
        CHECK(atk_pick({E(1, 800), SF(10, 3000)}, f, 3000, -1, NOB).id == 1);                 // station outside zone: near ship first
        CHECK(atk_pick({E(2, 5000), SF(10, 3000)}, f, 3000, -1, NOB).id == 10);               // search: nearest enemy (station 3 km < ship 5 km)
        CHECK(atk_pick({E(2, 2000), SF(10, 3000)}, f, 3000, -1, NOB).id == 2);                // search: nearest enemy (ship 2 km < station 3 km)
        { AtkPick p = atk_pick({E(1, 800), SF(10, 3000)}, f, 3000, 10, NOB); CHECK(p.id == 1); CHECK(!strcmp(p.why, "preempt")); }   // current station left the zone: ship at once
        { AtkCfg k = f; k.keeper = true; CHECK(atk_pick({SZ(10, 500), E(1, 1200)}, k, 3000, -1, NOB).id == 10);   // keeper: ships skipped while a zone station exists
          CHECK(atk_pick({SF(10, 3000), E(1, 800)}, k, 3000, -1, NOB).id == 1); }                                  // no zone station: keeper does not block ships
        CHECK(atk_pick({P(3, 100), SZ(10, 3000)}, c, 3000, -1, NOB).id == 3);                 // regression: station_first off -> protect ship
        CHECK(atk_st_zone(1000, 500, false)); CHECK(!atk_st_zone(1001, 500, false));          // zone 2 x reach
        CHECK(atk_st_zone(1250, 500, true)); CHECK(!atk_st_zone(1251, 500, true));            // current station 1.25 x hysteresis
        CHECK(!atk_st_zone(10, 0, false));                                                    // unknown reach: out
    }
    {   // mission columns (E2a): cols 7/8, defaults, old 7-col lines
        std::vector<AtkAttackLine> v;
        CHECK(atk_parse_attack("5|whole|30|0|30|hold|1|1|defend\n", v)); CHECK(v.size() == 1);
        CHECK(v[0].mission); CHECK(v[0].after == 1);
        CHECK(atk_parse_attack("5|3|30|0|30|hold|1|1|stay\n", v)); CHECK(v[0].search == "sector" && v[0].sector == 3);
        CHECK(v[0].mission); CHECK(v[0].after == 2);
        CHECK(atk_parse_attack("5|3|30|0|30|hold|1|1|bogus\n", v)); CHECK(v[0].after == 0);
        CHECK(atk_parse_attack("5|whole|30|0|30|hold|1|0\n", v)); CHECK(!v[0].mission); CHECK(v[0].after == 0);
        CHECK(atk_parse_attack("5|whole|30|0|30|hold|1|2|defend\n", v)); CHECK(v[0].mission);   // out of range -> clamped to 1
        CHECK(atk_parse_attack("7|whole|30|0|30|hold|1\n", v)); CHECK(v[0].id == 7 && !v[0].mission && v[0].after == 0 && v[0].big);   // old 7-col line
        CHECK(atk_parse_attack("7|whole\n", v)); CHECK(!v[0].mission && v[0].after == 0);
    }
    {   // mission step (E2a): GO -> FIGHT -> RETURN / DONE, sticky DONE
        AtkMissionIn m{AM_GO, false, 3, true, false, false};
        CHECK(atk_mission_step(m) == AM_GO);
        m.in_sector = true; CHECK(atk_mission_step(m) == AM_FIGHT);
        m = AtkMissionIn{AM_FIGHT, true, 2, true, false, false}; CHECK(atk_mission_step(m) == AM_FIGHT);
        m.left = 0; CHECK(atk_mission_step(m) == AM_RETURN);
        m.scan_ok = false; CHECK(atk_mission_step(m) == AM_FIGHT);   // failed scan keeps FIGHT
        m.scan_ok = true; m.in_sector = false; CHECK(atk_mission_step(m) == AM_FIGHT);
        m.in_sector = true; m.stay = true; CHECK(atk_mission_step(m) == AM_DONE);
        m = AtkMissionIn{AM_RETURN, false, 0, true, false, false}; CHECK(atk_mission_step(m) == AM_RETURN);
        m.at_home = true; CHECK(atk_mission_step(m) == AM_DONE);
        m = AtkMissionIn{AM_DONE, false, 5, false, false, false}; CHECK(atk_mission_step(m) == AM_DONE);
        m = AtkMissionIn{AM_RETURN, false, 0, true, true, false, false, true}; CHECK(atk_mission_step(m) == AM_RETURN);   // at home, return to dock, not docked
        m.docked = true; CHECK(atk_mission_step(m) == AM_DONE);                                                       // docked = done
        m = AtkMissionIn{AM_RETURN, false, 0, true, true, false, false, false}; CHECK(atk_mission_step(m) == AM_DONE); // at home, no dock wanted
        m = AtkMissionIn{AM_RETURN, false, 0, true, false, false, true, true}; CHECK(atk_mission_step(m) == AM_DONE);   // return to dock: docked anywhere (park dock) = done, not at home
        m = AtkMissionIn{AM_RETURN, false, 0, true, true, false, false, true}; CHECK(atk_mission_step(m) == AM_RETURN); // at home but not docked = still return
        m = AtkMissionIn{AM_RETURN, false, 0, true, false, false, false, false}; CHECK(atk_mission_step(m) == AM_RETURN); // no dock wanted, not at home
        CHECK(!atk_dock_wait_expired(-1.0, 60.0)); CHECK(!atk_dock_wait_expired(0.0, 60.0)); CHECK(!atk_dock_wait_expired(59.9, 60.0));   // not waiting / under limit
        CHECK(atk_dock_wait_expired(60.0, 60.0)); CHECK(atk_dock_wait_expired(61.0, 60.0));                                             // limit reached = park
    }
    {   // clear grace (BUG 5): an empty scan without a ready hold, or younger than the grace, is no clear
        uint64_t since = 0; const uint64_t G = ATK_CLEAR_GRACE_MS;
        CHECK(G == 10000);
        CHECK(!atk_clear_grace(since, false, true, 0, 1000, G)); CHECK(since == 0);                 // 1 no hold
        CHECK(!atk_clear_grace(since, false, true, 0, 100000, G)); CHECK(since == 0);
        AtkMissionIn m{AM_FIGHT, true, 0, false, false, false}; CHECK(atk_mission_step(m) == AM_FIGHT);
        CHECK(!atk_clear_grace(since, true, true, 0, 1000, G)); CHECK(since == 1000);               // 2 hold ready, empty
        CHECK(!atk_clear_grace(since, true, true, 0, 10999, G));
        const bool ok = atk_clear_grace(since, true, true, 0, 11000, G); CHECK(ok);
        m.scan_ok = ok; CHECK(atk_mission_step(m) == AM_RETURN); m.stay = true; CHECK(atk_mission_step(m) == AM_DONE);
        since = 1000;                                                                               // 3 enemies reset the clock
        CHECK(!atk_clear_grace(since, true, true, 2, 5000, G)); CHECK(since == 0);
        CHECK(!atk_clear_grace(since, true, true, 0, 6000, G)); CHECK(since == 6000);
        CHECK(!atk_clear_grace(since, true, true, 0, 15999, G)); CHECK(atk_clear_grace(since, true, true, 0, 16000, G));
        since = 1000; CHECK(!atk_clear_grace(since, false, true, 0, 8000, G)); CHECK(since == 0);   // 4 hold lost mid-grace
        since = 1000; CHECK(!atk_clear_grace(since, true, false, 0, 8000, G)); CHECK(since == 0);   // 5 left the sector
        since = 0;                                                                                  // 6 truly empty sector
        CHECK(!atk_clear_grace(since, true, true, 0, 20000, G)); CHECK(!atk_clear_grace(since, true, true, 0, 25000, G)); CHECK(atk_clear_grace(since, true, true, 0, 30000, G));
        CHECK(atk_clear_rule(true, true, false) == ACR_SWEEP); CHECK(atk_clear_rule(false, true, false) == ACR_GRACE);   // 7 clear rule choice
        CHECK(atk_clear_rule(true, false, false) == ACR_GRACE); CHECK(atk_clear_rule(true, true, true) == ACR_GRACE);
    }
    {   // mission text (E2a)
        CHECK(atk_mission_text(AM_GO, 4, 0, 0, 0) == "Flying to sector 4");
        CHECK(atk_mission_text(AM_FIGHT, 4, 2, 3, 0) == "Station 2 of 3 under attack");
        CHECK(atk_mission_text(AM_FIGHT, 4, 1, 3, 0) == "Station 3 of 3 under attack");
        CHECK(atk_mission_text(AM_FIGHT, 4, 0, 3, 5) == "Ships: 5 left");
        CHECK(atk_mission_text(AM_RETURN, 4, 0, 0, 0) == "Sector clear, returning");
        CHECK(atk_mission_text(AM_DONE, 4, 0, 0, 0) == "Done");
        {   // shared sector count: fresh entry wins (any ship), stale or missing falls back to own
            std::map<int, std::tuple<uint64_t, int, int>> g;
            CHECK(atk_secleft_show(g, 4, 6000, 5000, 1, 2) == std::make_pair(1, 2));
            g[4] = std::make_tuple(uint64_t(2000), 3, 4);
            CHECK(atk_secleft_show(g, 4, 6000, 5000, 1, 2) == std::make_pair(3, 4));
            CHECK(atk_secleft_show(g, 4, 7001, 5000, 1, 2) == std::make_pair(1, 2));
            CHECK(atk_secleft_show(g, 5, 6000, 5000, 1, 2) == std::make_pair(1, 2));
            CHECK(atk_secleft_show(g, 4, 1000, 5000, 1, 2) == std::make_pair(1, 2));
        }
    }
    {   // current alias, warp column, home_m, defend station/loiter columns
        std::vector<AtkAttackLine> v;
        CHECK(atk_parse_attack("1|current", v)); CHECK(v[0].search == "adjacent");
        CHECK(atk_parse_attack("1|whole|30|closest|30|hold|1|0|return|1", v)); CHECK(v[0].warp);
        CHECK(atk_parse_attack("7|whole|30|0|30|hold|1", v)); CHECK(!v[0].warp);
        std::vector<AtkDefendLine> d;
        CHECK(atk_parse_defend("5|station:12|15|25|30|closest|0|circle|2", d));
        CHECK(d[0].anchor_kind == 4 && d[0].anchor_id == 12 && d[0].loiter == 1); NEAR(d[0].lkm, 2, 1e-9);
        CHECK(atk_parse_defend("5|ship:1|15|25|30|closest|0", d)); CHECK(d[0].loiter == 0);
        CHECK(atk_parse_defend("5|station:1|15|25|30|closest|0|drift|0", d)); CHECK(d[0].loiter == 2);
        CHECK(atk_parse_defend("5|station:1|15|25|30|closest|0|circle|500", d)); NEAR(d[0].lkm, 100, 1e-9);
        CHECK(atk_warp_thr_m(true, 5) == 5000); CHECK(atk_warp_thr_m(true, 0) == 1e18); CHECK(atk_warp_thr_m(false, 5) == 1e18);
        AtkIn hi = in(AS_RETURN, -1, 0, 900); hi.home_m = 1000;
        CHECK(atk_step(hi).st == AS_IDLE);
        AtkIn lo = in(AS_RETURN, -1, 0, 900);
        CHECK(atk_step(lo).st == AS_RETURN);
    }
    {   // loiter pure helpers
        const double R = 1000.0;
        CbV3 p = atk_circle_point(CbV3{R, 0, 0}, R, 25.0);
        NEAR(cb_len(p), R, 1e-6); NEAR(std::atan2(p.y, p.x) * 180.0 / 3.14159265358979, 25.0, 1e-6);
        CbV3 c = atk_circle_point(CbV3{}, R, 0.0); NEAR(c.x, R, 1e-9); NEAR(c.y, 0, 1e-9);
        CbV3 f = atk_circle_point(CbV3{-5000, 3000, 0}, R, 25.0); NEAR(cb_len(f), R, 1e-6);
        CHECK(cb_len(atk_drift_point(1000, 1, 1, 1)) <= 1000 + 1e-9);
        CHECK(cb_len(atk_drift_point(1000, .5, .5, .5)) == 0);
        NEAR(atk_loiter_r_m(3, false, 0), 3000, 1e-9); NEAR(atk_loiter_r_m(0.1, false, 0), 200, 1e-9);
        NEAR(atk_loiter_r_m(0, true, 0), 1000, 1e-9); NEAR(atk_loiter_r_m(0, true, 2000), 3000, 1e-9);
        NEAR(atk_loiter_r_m(0, false, 0), 2000, 1e-9);
    }
    {   // station bases
        std::map<int, std::string> nm{{7, "Alpha"}};
        std::vector<StPt> p{{1, 7, 5, 0, 0, 0}, {2, 7, 5, 1000, 0, 0}};
        std::vector<StBase> b = st_bases(p, nm);
        CHECK(b.size() == 1); CHECK(b[0].id == 7); CHECK(b[0].ndocks == 2); NEAR(b[0].extent, 500, 1e-9);
        NEAR(b[0].cx, 500, 1e-9); NEAR(b[0].cy, 0, 1e-9); CHECK(b[0].name == "Alpha"); CHECK(b[0].first_dock == 1); CHECK(b[0].sys == 5);
        p = {{1, 7, 5, 0, 0, 0}, {2, 8, 5, 100, 0, 0}};
        b = st_bases(p, {}); CHECK(b.size() == 2); CHECK(b[0].name == "");
        p = {{4, -1, 5, 0, 0, 0}, {2, -1, 5, 2000, 0, 0}};
        b = st_bases(p, {}); CHECK(b.size() == 1); CHECK(b[0].id == ST_CLUSTER_BASE + 2); CHECK(b[0].ndocks == 2);
        p = {{1, -1, 5, 0, 0, 0}, {2, -1, 5, 5000, 0, 0}};
        CHECK(st_bases(p, {}).size() == 2);
        p = {{1, -1, 5, 0, 0, 0}, {2, -1, 6, 10, 0, 0}};
        CHECK(st_bases(p, {}).size() == 2);
        CHECK(st_bases({}, {}).empty());
        NEAR(st_search_m(0), 1000, 1e-9); NEAR(st_search_m(800), 1600, 1e-9);
    }
    {   // base dock lists: real-station docks + loose docks mixed
        std::map<int, std::string> nm{{7, "Alpha"}};
        std::vector<StPt> p{{12, 7, 5, 0, 0, 0}, {3, 7, 5, 1000, 0, 0}, {9, -1, 5, 50000, 0, 0}, {4, -1, 5, 50100, 0, 0}, {20, -1, 5, 50000, 100, 0}};
        std::vector<StBase> b = st_bases(p, nm);
        CHECK(b.size() == 2);
        const StBase* st = nullptr; const StBase* lo = nullptr;
        for (const StBase& x : b) { if (x.id == 7) st = &x; else lo = &x; }
        CHECK(st && lo);
        if (st) { CHECK((st->docks == std::vector<int>{3, 12})); CHECK(st->docks.size() == static_cast<size_t>(st->ndocks)); }
        if (lo) { CHECK((lo->docks == std::vector<int>{4, 9, 20})); CHECK(lo->docks.size() == static_cast<size_t>(lo->ndocks)); }
    }
    {   // mission hunt: a lost target never sends the ship home; stations of other sectors are not in area
        for (AtkState s : {AS_APPROACH, AS_FIGHT, AS_RETURN})
        {
            AtkIn i = in(s, -1, 0); i.idle_mode = 1; i.hunt = true;
            CHECK(atk_step(i).st == AS_IDLE);
        }
        AtkIn h = in(AS_APPROACH, -1, 0); h.idle_mode = 1;
        CHECK(atk_step(h).st == AS_RETURN);
        h.st = AS_FIGHT; CHECK(atk_step(h).st == AS_RETURN);
        h.hunt = true; h.rung = RUNG_RETREAT; CHECK(atk_step(h).st == AS_RETREAT);
        CHECK(atk_mission_hunting(true, AM_GO)); CHECK(atk_mission_hunting(true, AM_FIGHT));
        CHECK(!atk_mission_hunting(true, AM_RETURN)); CHECK(!atk_mission_hunting(true, AM_DONE)); CHECK(!atk_mission_hunting(false, AM_FIGHT));
        CHECK(atk_mission_step({AM_FIGHT, false, 16, false, false, false, false, false}) == AM_FIGHT);
        CHECK(atk_mission_step({AM_FIGHT, true, 16, true, false, false, false, false}) == AM_FIGHT);
        CHECK(atk_mission_step({AM_FIGHT, true, 0, false, false, false, false, false}) == AM_FIGHT);
        CHECK(atk_mission_step({AM_FIGHT, true, 0, true, false, false, false, false}) == AM_RETURN);
        CHECK(atk_mission_step({AM_FIGHT, true, 0, true, false, true, false, false}) == AM_DONE);
        CHECK(atk_ready_skip(true, true, true, AM_RETURN));
        CHECK(!atk_ready_skip(false, true, true, AM_RETURN)); CHECK(!atk_ready_skip(true, false, true, AM_RETURN)); CHECK(!atk_ready_skip(true, true, false, AM_RETURN));
        CHECK(!atk_ready_skip(true, true, true, AM_DONE)); CHECK(!atk_ready_skip(true, true, true, AM_GO)); CHECK(!atk_ready_skip(true, true, true, AM_FIGHT));
        CHECK(atk_mission_step({AM_RETURN, true, 0, true, false, false, true, true}) == AM_DONE);
        CHECK(atk_mission_step({AM_RETURN, true, 0, true, false, false, false, true}) == AM_RETURN);
        CHECK(!atk_area_margin_ok(789, 1903, true, 240000, false));
        CHECK(atk_area_margin_ok(1903, 1903, false, 1e9, false));
        CHECK(atk_area_margin_ok(789, 1903, true, 3000, false));
        AtkRow r = row(5, 100); r.in_area = true; r.alive = true; r.hull = 10;
        std::set<int> bl;
        CHECK(std::string(atk_lost_why({r}, 9, bl)) == "no_row");
        CHECK(std::string(atk_lost_why({r}, 5, bl)) == "pick");
        bl.insert(5); CHECK(std::string(atk_lost_why({r}, 5, bl)) == "black"); bl.clear();
        r.in_area = false; CHECK(std::string(atk_lost_why({r}, 5, bl)) == "area");
        r.alive = false; CHECK(std::string(atk_lost_why({r}, 5, bl)) == "dead");
    }
    {   // always-on ATK log lines
        CHECK(atk_arr_line(L"go", 7, 12, 3, false, 5, 4, 10, 2, 1, 1, 6, 2, 1234.9, 2, true, 2) ==
              L"ATK go ship=7 want=12 self_sec=3 insec=0 secs=5 rc=4 rows=10 in_sector=2 ships=1 st=1 drop_area=6 drop_dead=2 near_m=1234 left=2 hold_ready=1 hold=cube");
        CHECK(atk_arr_line(L"clear", 1, 2, 2, true, 0, 0, 0, 0, 0, 0, 0, 0, -1.0, 0, false, 0).find(L"near_m=-1 left=0 hold_ready=0 hold=none") != std::wstring::npos);
        CHECK(atk_arr_line(L"arrive", 1, 2, 2, true, 0, 0, 0, 0, 0, 0, 0, 0, 5.0, 0, true, 1).find(L"hold=own") != std::wstring::npos);
        AtkEn e; e.id = 42; e.esec = 12; e.hull = 900; e.ch[0] = 1; e.ch[1] = -2; e.ch[2] = 3; e.loc[0] = 1.25; e.loc[1] = -2; e.loc[2] = 0; e.rel[0] = 10; e.rel[1] = 20; e.rel[2] = -30; e.d_m = 37.9;
        CHECK(atk_enemy_line(L"go", 7, e, 99) == L"ATK enemy ship=7 tag=go id=42 esec=12 ech=1,-2,3 loc=1.2,-2.0,0.0 rel_m=10.0,20.0,-30.0 d_m=37 hull=900 tick=99");
    }
    std::printf("test_attack: %d pass, %d fail\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
