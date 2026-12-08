// FILE: tests/test_defend.cpp
// WHAT: unit checks for the pure defend block in mb_defend.hpp (armed caps, stance Stay/Break state machine, targets, slot return).
// WHY: these decide when an escort engages, gives up and returns to its slot; the checks keep those rules fixed. No game needed.
// RUN: tests\run.ps1 (step test_defend). Or by hand: cl /nologo /EHsc /std:c++17 /I mods\MSFleet tests\test_defend.cpp
// DEPENDS ON: mods/MSFleet/mb_defend.hpp, mods/MSFleet/mb_combat.hpp (std headers only).
// NOTE: CHECK counts failures and keeps going; the summary line prints the pass and fail counts.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "mb_defend.hpp"
#include "mb_fleetlogic.hpp"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b, e) CHECK(std::fabs((double)(a) - (double)(b)) <= (e))

// Full-triple check: state, target and hold_slot.
static bool is(const DfOut& o, DfState s, int t, bool h) { return o.state == s && o.target == t && o.hold_slot == h; }

// Defaults: enabled, caps 4 (armed), stance Break, state INSLOT, no current target, in slot, weapon range 1000.
static DfIn mk(std::vector<DfThreat> th = {})
{
    DfIn in{};
    in.enabled = true;
    in.caps = 4;
    in.stance = DF_BREAK;
    in.state = DF_INSLOT;
    in.cur_target = -1;
    in.self_to_slot_m = 0;
    in.weapon_range_m = 1000;
    in.engage_m = DF_ENGAGE_M;
    in.giveup_m = DF_GIVEUP_M;
    in.th = th;
    return in;
}

static void t_armed()
{
    CHECK(df_armed(4));
    CHECK(df_armed(5));
    CHECK(df_armed(12));
    CHECK(!df_armed(0));
    CHECK(!df_armed(1));
    CHECK(!df_armed(2));
    CHECK(!df_armed(3));
    CHECK(!df_armed(8));
    CHECK(!df_armed(16));
    CHECK(!df_armed(-1));
    CHECK(!df_armed(-2));
}

static void t_gate()
{
    DfIn in = mk({{7, 1000, 1000}});
    in.enabled = false;
    CHECK(is(df_step(in), DF_INSLOT, -1, true));

    in = mk({{7, 1000, 1000}}); in.caps = 8;
    CHECK(is(df_step(in), DF_INSLOT, -1, true));
    in = mk({{7, 1000, 1000}}); in.caps = -1;
    CHECK(is(df_step(in), DF_INSLOT, -1, true));
    in = mk({{7, 1000, 1000}}); in.caps = -2;
    CHECK(is(df_step(in), DF_INSLOT, -1, true));
}

static void t_break()
{
    CHECK(is(df_step(mk({{7, 10000, 10000}})), DF_ENGAGE, 7, false));
    CHECK(is(df_step(mk({{7, 16000, 16000}})), DF_INSLOT, -1, true));
    CHECK(is(df_step(mk({{4, 9000, 9000}, {5, 3000, 3000}})), DF_ENGAGE, 5, false));
    CHECK(is(df_step(mk({{4, 3000, 3000}, {5, 3000, 3000}})), DF_ENGAGE, 4, false));

    DfIn in = mk({{7, 20000, 20000}});
    in.state = DF_ENGAGE; in.cur_target = 7;
    CHECK(is(df_step(in), DF_ENGAGE, 7, false));

    in = mk({{7, 26000, 26000}});
    in.state = DF_ENGAGE; in.cur_target = 7;
    CHECK(is(df_step(in), DF_RETURN, -1, false));

    in = mk({{7, 12000, 12000}, {8, 2000, 2000}});
    in.state = DF_ENGAGE; in.cur_target = 7;
    CHECK(is(df_step(in), DF_ENGAGE, 8, false));   // never locked on a farther target

    in = mk();
    in.state = DF_RETURN; in.self_to_slot_m = 500;
    CHECK(is(df_step(in), DF_RETURN, -1, false));

    in = mk();
    in.state = DF_RETURN; in.self_to_slot_m = 30;
    CHECK(is(df_step(in), DF_INSLOT, -1, true));

    in = mk({{7, 5000, 5000}});
    in.state = DF_RETURN; in.self_to_slot_m = 500;
    CHECK(is(df_step(in), DF_ENGAGE, 7, false));
}

static void t_stay()
{
    DfIn in = mk({{7, 10000, 800}});
    in.stance = DF_STAY;
    CHECK(is(df_step(in), DF_INSLOT, 7, true));

    in = mk({{7, 10000, 1200}});
    in.stance = DF_STAY;
    CHECK(is(df_step(in), DF_INSLOT, -1, true));

    in = mk({{7, 10000, 800}});
    in.stance = DF_STAY; in.weapon_range_m = 0;
    CHECK(df_step(in).target == -1);

    in = mk({{1, 5000, 900}, {2, 5000, 400}});
    in.stance = DF_STAY;
    CHECK(df_step(in).target == 2);

    in = mk({{7, 16000, 100}});
    in.stance = DF_STAY;
    CHECK(df_step(in).target == -1);

    in = mk({{7, 10000, 800}});
    in.stance = DF_STAY; in.state = DF_ENGAGE; in.self_to_slot_m = 500;
    CHECK(is(df_step(in), DF_RETURN, -1, false));

    in = mk({{7, 10000, 800}});
    in.stance = DF_STAY; in.state = DF_ENGAGE; in.self_to_slot_m = 30;
    CHECK(is(df_step(in), DF_INSLOT, -1, true));
}

static CbV3 v(double x, double y, double z = 0) { return CbV3{x, y, z}; }

static void t_merge()
{
    std::vector<DfRow> fol = {{7, 1000, v(0, 0)}, {8, 2000, v(0, 0)}};
    std::vector<DfRow> self = {{7, 800, v(0, 800, 0)}};
    std::vector<DfThreat> m = df_merge(fol, self);
    CHECK(m.size() == 1);
    if (m.size() == 1)
    {
        CHECK(m[0].id == 7);
        NEAR(m[0].d_followed, 1000, 1e-9);
        NEAR(m[0].d_self, 800, 1e-9);
        NEAR(m[0].rel.y, 800, 1e-9);
    }
    CHECK(df_merge({}, self).empty());
    CHECK(df_merge(fol, {}).empty());
    CHECK(df_merge({}, {}).empty());
    // self-only ids are ignored
    CHECK(df_merge({{1, 500, v(0, 0)}}, {{2, 400, v(0, 0)}}).empty());
}

static void t_approach()
{
    CbV3 a = df_approach_off(v(1000, 0, 0), 700);
    NEAR(a.x, 300, 1e-9); NEAR(a.y, 0, 1e-9); NEAR(a.z, 0, 1e-9);
    a = df_approach_off(v(500, 0, 0), 700);
    NEAR(a.x, 0, 1e-9); NEAR(a.y, 0, 1e-9); NEAR(a.z, 0, 1e-9);
    a = df_approach_off(v(0, 0, 0), 700);
    NEAR(a.x, 0, 1e-9); NEAR(a.y, 0, 1e-9); NEAR(a.z, 0, 1e-9);
    a = df_approach_off(v(3000, 4000, 0), 1000);
    NEAR(a.x, 2400, 1e-9); NEAR(a.y, 3200, 1e-9); NEAR(a.z, 0, 1e-9);
}

static void t_range_fire()
{
    NEAR(df_range_m(500, 900), 500, 1e-9);
    NEAR(df_range_m(0, 900), 900, 1e-9);
    NEAR(df_range_m(0, -1), 0, 1e-9);
    NEAR(df_range_m(0, 0), 0, 1e-9);
    CHECK(df_fire_wanted(7, 3, 500, 700));
    CHECK(!df_fire_wanted(-1, 3, 500, 700));
    CHECK(!df_fire_wanted(7, 6, 500, 700));
    CHECK(!df_fire_wanted(7, 3, 800, 700));
    CHECK(!df_fire_wanted(7, 3, 500, 0));
}

static DfThreat T(int id, double ds, int hull = 1) { DfThreat t{}; t.id = id; t.d_followed = ds; t.d_self = ds; t.hull = hull; return t; }

static void t_pick_giveup()
{
    CHECK(df_pick_nearest({}, -1, {}, 1e9) == -1);
    // spread: the ship behind takes another enemy; a lone enemy (or all taken) is still focused
    CHECK(df_pick_nearest(df_spread({T(1, 300), T(2, 500)}, {1}), -1, {}, 1e9) == 2);
    CHECK(df_pick_nearest(df_spread({T(1, 300)}, {1}), -1, {}, 1e9) == 1);
    CHECK(df_pick_nearest(df_spread({T(1, 300), T(2, 500)}, {1, 2}), -1, {}, 1e9) == 1);
    CHECK(df_pick_nearest(df_spread({T(1, 300), T(2, 500)}, {}), -1, {}, 1e9) == 1);
    CHECK(df_pick_nearest({T(1, 500), T(2, 300), T(3, 900)}, -1, {}, 1e9) == 2);
    bool kept = false;
    CHECK(df_pick_nearest({T(1, 500), T(2, 490)}, 1, {}, 1e9, &kept) == 1 && kept);
    CHECK(df_pick_nearest({T(1, 500), T(2, 300)}, 1, {}, 1e9, &kept) == 1 && kept);   // sticky target rule: a nearer enemy never takes over a valid current target (was: switch on a 200 m margin)
    CHECK(df_pick_nearest({T(1, 100), T(2, 60)}, 1, {}, 1e9) == 1);                    // sticky: no distance-margin switching at all
    CHECK(df_pick_nearest({T(1, 100), T(2, 80)}, 1, {}, 1e9) == 1);
    CHECK(df_pick_nearest({T(1, 500), T(2, 300)}, -1, {2}, 1e9) == 1);
    CHECK(df_pick_nearest({T(2, 300)}, 2, {2}, 1e9) == -1);
    CHECK(df_pick_nearest({T(1, 500, 0), T(2, 900)}, -1, {}, 1e9) == 2);                      // dead (hull 0) excluded
    CHECK(df_pick_nearest({T(1, 500, 0)}, 1, {}, 1e9) == -1);                                 // current target died: dropped
    { DfThreat st = T(1, 100); st.mobile = false; CHECK(df_pick_nearest({st, T(2, 900)}, -1, {}, 1e9) == 2); }
    { std::vector<DfRow> f = {{7, 300, v(0, 0), 55}}, sf = {{7, 118, v(0, 118), 55}};          // own distance wins over the followed one
      std::vector<DfThreat> m = df_merge(f, sf); CHECK(m.size() == 1 && m[0].hull == 55); NEAR(m[0].d_self, 118, 1e-9); NEAR(m[0].d_followed, 300, 1e-9); }
    { CbV3 a = df_standoff_off(v(1000, 0, 0), 300); NEAR(a.x, 700, 1e-9); a = df_standoff_off(v(100, 0, 0), 300); NEAR(a.x, -200, 1e-9); a = df_standoff_off(v(0, 0, 0), 300); NEAR(a.x, 0, 1e-9); }
    CHECK(df_fire_ok(7, 5, 700) && df_fire_ok(7, 0, 100));
    CHECK(!df_fire_ok(7, 5.1, 300) && !df_fire_ok(7, 1, 701) && !df_fire_ok(-1, 0, 100));
    {   // orbit: approach, then goal on radius R, advances by speed*dt, flips on timer
        DfOrbit o; bool orb = true;
        CbV3 g = df_orbit_goal(v(1000, 0, 0), 300, 12, 0.5, 1, o, &orb);
        CHECK(!orb && !o.on); NEAR(g.x, 700, 1e-9);                       // approach: point 300 m short of the target
        g = df_orbit_goal(v(320, 0, 0), 300, 12, 0.5, 1, o, &orb);        // d == R + tol: orbit starts; escort bearing is 180 deg
        CHECK(orb && o.on);
        NEAR(cb_len(cb_sub(g, v(320, 0, 0))), 300, 1e-6);                  // goal is R from the target (target at rel)
        NEAR(std::cos(o.ang), std::cos(3.14159265358979323846 + 6.0 * 3.14159265358979323846 / 180.0), 1e-9);   // advanced 12 deg/s * 0.5 s
        CHECK(cb_len(g) > 1.0);                                            // never at the target-offset-zero... goal is not the escort pos trivial
        CbV3 tg = cb_sub(g, v(320, 0, 0)); CHECK(cb_len(tg) > 1.0);        // never the target itself
        const double a0 = o.ang; const int d0 = o.dir;
        for (int i = 0; i < 200 && o.dir == d0; ++i) df_orbit_goal(v(300, 0, 0), 300, 12, 0.1, 1, o);
        CHECK(o.dir == -d0);                                               // flipped within 7 s
        CHECK(o.ang != a0);
        const double f = df_flip_s(5, 3); CHECK(f >= 4.0 && f <= 7.0 && f == df_flip_s(5, 3));
        orb = true; df_orbit_goal(v(500, 0, 0), 300, 12, 0.5, 1, o, &orb); CHECK(!orb && !o.on);   // drifted out: approach again
    }
    { DfProg q; for (int i = 0; i < 7; ++i) df_prog_update(q, 3, true, 50, 1.0); CHECK(!df_nohit_due(q));
      df_prog_update(q, 3, true, 50, 1.0); CHECK(df_nohit_due(q)); q.nohit = true; CHECK(!df_nohit_due(q));
      DfProg w; for (int i = 0; i < 20; ++i) df_prog_update(w, 3, true, 50 - i, 1.0); CHECK(!df_nohit_due(w)); }
    DfProg p;
    int r = 0;
    for (int i = 0; i < 14; ++i) r |= df_prog_update(p, 7, true, 100, 1.0);
    CHECK(r == 0);
    CHECK(df_prog_update(p, 7, true, 100, 1.0) == 1);
    p = DfProg{};
    for (int i = 0; i < 130; ++i) { r = df_prog_update(p, 7, true, 1000 - i, 0.5); if (r) break; }
    CHECK(r == 2);
    p = DfProg{};
    for (int i = 0; i < 40; ++i) df_prog_update(p, 7, false, 100, 1.0);
    CHECK(df_prog_update(p, 7, false, 100, 1.0) == 0);
    df_prog_update(p, 7, true, 100, 10.0);
    CHECK(df_prog_update(p, 8, true, 100, 10.0) == 0 && p.tgt == 8);
    std::map<int, double> b;
    df_black_add(b, 5, 100.0);
    std::vector<DfThreat> th = {T(5, 10), T(6, 20)};
    CHECK(df_black_filter(th, b, 200.0).size() == 1 && df_black_filter(th, b, 200.0)[0].id == 6);
    CHECK(df_black_filter(th, b, 280.0).size() == 2);
    df_black_prune(b, 279.0); CHECK(b.size() == 1);
    df_black_prune(b, 280.0); CHECK(b.empty());
}

static void t_run()
{
    int zero = 0;
    for (int sid = 1; sid <= 40; ++sid)
    {
        DfRun st; unsigned h = sid * 7919u;
        for (int i = 0; i < 400; ++i)
        {
            h = h * 1664525u + 1013904223u;
            CbV3 rel{((h >> 4) % 2001) - 1000.0, ((h >> 12) % 2001) - 1000.0, ((h >> 20) % 201) - 100.0};
            if (i % 17 == 0) rel = CbV3{};
            const CbV3 g = df_run_goal(rel, 300.0, 12.0, 0.25, sid, st);
            if (cb_len(g) < 1.0) ++zero;
        }
    }
    CHECK(zero == 0);
    { DfRun st; CbV3 g = df_run_goal(CbV3{}, 300, 12, 0.1, 1, st); CHECK(cb_len(g) > 1.0); CHECK(g.x == 300.0); }
    { DfRun st; CbV3 g = df_run_goal(CbV3{300, 0, 0}, 0, 0, 0, 1, st); CHECK(cb_len(g) >= 1.0); }
    DfRun st; bool in = true;
    CbV3 rel{300, 0, 0};
    df_run_goal(rel, 300, 12, 0.5, 5, st, &in);
    CHECK(!in); CHECK(st.phase == DFP_ORBIT);
    for (int i = 0; i < 5; ++i) df_run_goal(rel, 300, 12, 0.5, 5, st, &in);
    CHECK(in); CHECK(st.phase == DFP_IN);
    CbV3 g = df_run_goal(rel, 300, 12, 0.1, 5, st, &in);
    CHECK(in); NEAR(cb_len(g), DF_RUN_MIN_OFF_M, 1e-6);  // |rel| == R: lateral nudge
    g = df_run_goal(CbV3{160, 0, 0}, 300, 12, 0.1, 5, st, &in);
    CHECK(in); CHECK(st.phase == DFP_IN); NEAR(g.x, -140.0, 1e-6);  // d < R: back off on the line
    { DfRun s2; s2.init = true; s2.phase = DFP_IN; s2.flip_t = 100; df_run_goal(CbV3{290, 0, 0}, 300, 12, 3.9, 5, s2, &in, 30.0); CHECK(in);
      df_run_goal(CbV3{290, 0, 0}, 300, 12, 0.2, 5, s2, &in, 30.0); CHECK(!in); CHECK(s2.phase == DFP_ORBIT); }
    { DfRun s3; for (int i = 0; i < 8; ++i) df_run_goal(CbV3{2000, 0, 0}, 300, 12, 0.5, 5, s3, &in); CHECK(in); CHECK(s3.phase == DFP_IN);
      NEAR(df_run_goal(CbV3{2000, 0, 0}, 300, 12, 0.1, 5, s3, &in).x, 1700.0, 1e-6); }
    { DfRun s4; s4.init = true; s4.flip_t = 100; CbV3 o = df_run_goal(CbV3{300, 0, 0}, 300, 12, 0.1, 1, s4); CbV3 gp = cb_sub(o, CbV3{300, 0, 0}); NEAR(cb_len(gp), 300.0, 1e-6); CHECK(cb_len(o) > 1.0); }
    { DfRun a, b; int fa = 0, fb = 0, first = 0;
      for (int i = 0; i < 100; ++i) { int d0 = a.dir; df_run_goal(CbV3{300, 0, 0}, 300, 12, 0.1, 9, a); df_run_goal(CbV3{300, 0, 0}, 300, 12, 0.1, 9, b); if (a.dir != d0) { ++fa; if (!first) first = i + 1; } if (a.dir != b.dir) ++fb; }
      CHECK(fa >= 1); CHECK(fb == 0); CHECK(first >= 40 && first <= 71); }
}

static void t_run2()
{
    // IN goal holds R on the line to the target
    for (double d : {350.0, 500.0, 1000.0, 5000.0}) { DfRun st; st.init = true; st.phase = DFP_IN; st.flip_t = 100; CbV3 rel{d * 0.6, d * 0.8, 0}; CbV3 g = df_run_goal(rel, 300, 12, 0.1, 1, st);
      CbV3 rest = cb_sub(rel, g); NEAR(cb_len(rest), 300.0, 1e-6); NEAR(cb_angle_deg(rest, rel), 0.0, 1e-3); }
    // never zero, never shorter than the min offset (random rels incl. |rel| ~ R)
    int bad = 0, nz = 0; unsigned h = 77;
    for (int i = 0; i < 20000; ++i)
    {
        h = h * 1664525u + 1013904223u; const double dd = 250.0 + ((h >> 8) % 1000) * 0.1; h = h * 1664525u + 1013904223u;
        CbV3 u{((h >> 4) % 2001) - 1000.0, ((h >> 12) % 2001) - 1000.0, ((h >> 20) % 201) - 100.0}; u = cb_unit(u);
        if (i % 50 == 0) u = CbV3{0, 0, 1};
        DfRun st; st.init = true; st.phase = DFP_IN; st.flip_t = 100; st.dir = (i & 1) ? 1 : -1;
        const CbV3 g = df_run_goal(cb_mul(u, (i % 3 == 0) ? 300.0 : dd), 300, 12, 0.1, 1, st);
        if (cb_len(g) < DF_RUN_MIN_OFF_M - 1e-6) ++bad;
        if (!(cb_len(g) > 0)) ++nz;
    }
    CHECK(bad == 0); CHECK(nz == 0);
    // ORBIT->IN only after dwell and only with ang <= 60
    { DfRun st; bool in = true; df_run_goal(CbV3{1000, 0, 0}, 300, 12, 2.9, 3, st, &in); CHECK(!in);
      df_run_goal(CbV3{1000, 0, 0}, 300, 12, 0.2, 3, st, &in, 90.0); CHECK(!in); CHECK(st.phase == DFP_ORBIT);
      df_run_goal(CbV3{1000, 0, 0}, 300, 12, 0.2, 3, st, &in, 60.5); CHECK(!in);
      df_run_goal(CbV3{1000, 0, 0}, 300, 12, 0.2, 3, st, &in, 60.0); CHECK(in); CHECK(st.phase == DFP_IN); }
    { DfRun st; bool in = true; df_run_goal(CbV3{3000, 0, 0}, 300, 12, 3.0, 3, st, &in); CHECK(in); }  // far away still goes IN
    // IN ends on time when never aimed; ends after the aim hold when aimed
    { DfRun st; bool in; st.init = true; st.phase = DFP_IN; st.flip_t = 100; for (int i = 0; i < 15; ++i) df_run_goal(CbV3{500, 0, 0}, 300, 12, 0.25, 3, st, &in, 30.0); CHECK(in);
      df_run_goal(CbV3{500, 0, 0}, 300, 12, 0.25, 3, st, &in, 30.0); CHECK(!in); }
    { DfRun st; bool in; st.init = true; st.phase = DFP_IN; st.flip_t = 100;
      for (int i = 0; i < 7; ++i) df_run_goal(CbV3{500, 0, 0}, 300, 12, 0.25, 3, st, &in, 2.0); CHECK(in);  // 1.75 s: aim hold met, dwell not
      df_run_goal(CbV3{500, 0, 0}, 300, 12, 0.25, 3, st, &in, 2.0); CHECK(!in); CHECK(st.phase == DFP_ORBIT); }  // 2.0 s: both met
    { DfRun st; bool in; st.init = true; st.phase = DFP_IN; st.flip_t = 100;
      for (int i = 0; i < 5; ++i) df_run_goal(CbV3{500, 0, 0}, 300, 12, 0.25, 3, st, &in, 2.0); CHECK(in); CHECK(st.aim_t >= 1.2); }
    { DfRun st; bool in; st.init = true; st.phase = DFP_IN; st.flip_t = 100;
      df_run_goal(CbV3{500, 0, 0}, 300, 12, 1.0, 3, st, &in, 2.0); df_run_goal(CbV3{500, 0, 0}, 300, 12, 0.4, 3, st, &in, 20.0);  // aim broken: counter resets
      CHECK(st.aim_t == 0.0); for (int i = 0; i < 4; ++i) df_run_goal(CbV3{500, 0, 0}, 300, 12, 0.25, 3, st, &in, 2.0); CHECK(in); }
    // fire wanted
    CHECK(df_fire_wanted_run(false, 5.0, 700.0) && df_fire_wanted_run(true, 0, 10));
    CHECK(!df_fire_wanted_run(true, 5.1, 300) && !df_fire_wanted_run(false, 3, 701));
    CHECK(df_fire_wanted_run(false, 5, 800, 900) && !df_fire_wanted_run(true, 90, 100));
    // long sim, ship moves toward the goal at 40 m/s: phases and dir never flip faster than the min dwell; dir only every 4-7 s
    for (int sid = 1; sid <= 6; ++sid)
    {
        DfRun st; bool in = false; CbV3 pos{900, 200, 0}, nose{1, 0, 0}; const CbV3 tgt{0, 0, 0}; const double dt = 0.1;
        double t = 0, last_ph = 0, last_dir = 0; int ph_bad = 0, dir_bad = 0, phases = 0, dirs = 0, fire = 0; bool ph0 = false; int dir0 = 1;
        for (int i = 0; i < 3000; ++i)
        {
            t += dt; const CbV3 rel = cb_sub(tgt, pos);
            const double ang = cb_angle_deg(nose, rel);
            const CbV3 g = df_run_goal(rel, 300, 12, dt, sid, st, &in, ang);
            if (i > 0 && in != ph0) { if (t - last_ph < DF_RUN_MIN_DWELL_S - 1e-6) ++ph_bad; last_ph = t; ++phases; }
            ph0 = in;
            if (i > 0 && st.dir != dir0) { const double dtn = t - last_dir; if (dirs > 0 && (dtn < 4.0 - 0.2 || dtn > 7.0 + 0.2)) ++dir_bad; last_dir = t; ++dirs; }
            dir0 = st.dir;
            const double l = cb_len(g), step = 40.0 * dt < l ? 40.0 * dt : l;
            nose = cb_unit(g); pos = cb_add(pos, cb_mul(nose, step));
            if (df_fire_wanted_run(in, cb_angle_deg(nose, cb_sub(tgt, pos)), cb_len(cb_sub(tgt, pos)))) ++fire;
        }
        CHECK(ph_bad == 0); CHECK(dir_bad == 0); CHECK(phases >= 4); CHECK(dirs >= 10); CHECK(fire > 0);
    }
}

static void t_lead()
{
    NEAR(df_lead(300, 600), 0.5, 1e-9);
    NEAR(df_lead(5000, 600), 2.0, 1e-9);
    NEAR(df_lead(300, 0), 0.0, 1e-9);
    CbV3 p = df_lead_pt(CbV3{300, 0, 0}, CbV3{0, 80, 0}, 600);
    NEAR(p.x, 300, 1e-9); NEAR(p.y, 40, 1e-9);
    p = df_lead_pt(CbV3{300, 0, 0}, CbV3{}, 600); NEAR(p.x, 300, 1e-9); NEAR(p.y, 0, 1e-9);
    p = df_lead_pt(CbV3{6000, 0, 0}, CbV3{0, 100, 0}); NEAR(p.y, 200, 1e-9);
    CbV3 v = df_vel_smooth(CbV3{10, 0, 0}, CbV3{20, 0, 0}); NEAR(v.x, 14.0, 1e-9);
    v = df_vel_smooth(CbV3{}, CbV3{0, 5, 0}, 1.0); NEAR(v.y, 5.0, 1e-9);
    v = df_vel_smooth(CbV3{3, 3, 3}, CbV3{3, 3, 3}); NEAR(v.x, 3, 1e-9); NEAR(v.z, 3, 1e-9);
    CbV3 c = df_captain_lead(CbV3{10, 0, 0}, CbV3{0, 4, 0}, 2.5); NEAR(c.x, 10, 1e-9); NEAR(c.y, 10, 1e-9);
    c = df_captain_lead(CbV3{1, 2, 3}, CbV3{9, 9, 9}, 0); NEAR(c.z, 3, 1e-9);
}

static void t_leash_gap_chg()
{
    CbV3 g = df_leash_goal(CbV3{600, 0, 0}, 1200); NEAR(g.x, 600, 1e-9);
    g = df_leash_goal(CbV3{3000, 4000, 0}, 1200); NEAR(cb_len(g), 1200, 1e-6); NEAR(g.x / g.y, 0.75, 1e-9);
    g = df_leash_goal(CbV3{0, 0, 1200}, 1200); NEAR(g.z, 1200, 1e-9);
    g = df_leash_goal(CbV3{}, 1200); NEAR(cb_len(g), 0, 1e-12);
    NEAR(esc_gap_s(0, false), 1.0, 1e-9);
    NEAR(esc_gap_s(5.0, false), 1.0, 1e-9);
    NEAR(esc_gap_s(5.1, false), 0.25, 1e-9);
    NEAR(esc_gap_s(0, true), 0.25, 1e-9);
    NEAR(esc_gap_s(50, true, 0.1), 0.1, 1e-9);
    NEAR(esc_gap_s(0, false, 2.0), 2.0, 1e-9);
    CbV3 o{}, fx{1, 0, 0}, fy{0, 1, 0};
    CHECK(captain_changed(o, o, fx, fx) == CAP_NONE);
    CHECK(captain_changed(o, CbV3{1.5, 0, 0}, fx, fx) == CAP_NONE);
    CHECK(captain_changed(o, CbV3{2.5, 0, 0}, fx, fx) == CAP_MOVE);
    CHECK(captain_changed(o, o, fx, fy) == CAP_ROTATE);
    CHECK(captain_changed(o, o, fx, cb_unit(CbV3{1, 0.01, 0})) == CAP_NONE);
    CHECK(captain_changed(o, CbV3{0, 0, 9}, fx, fy) == CAP_MOVE);
    CHECK(captain_changed(o, o, CbV3{}, fx) == CAP_NONE);
}

static void t_fire_why()
{
    CHECK(std::string(df_fire_why(1, false, false, 0, 0, 100, false)) == "rung");
    CHECK(std::string(df_fire_why(1, true, true, 0, 0, 100, false)) == "giveup");
    CHECK(std::string(df_fire_why(-1, true, false, 0, 0, 100, false)) == "notarget");
    CHECK(std::string(df_fire_why(1, true, false, 0, 200, 100, false)) == "range");
    CHECK(std::string(df_fire_why(1, true, false, 9, 50, 100, false)) == "ang");
    CHECK(std::string(df_fire_why(1, true, false, 1, 50, 100, true)) == "firefail");
    CHECK(std::string(df_fire_why(1, true, false, 1, 50, 100, false)) == "none");
}

// strafe plan: phases 1.5-3 s, weaving, no repeated pair, deterministic, bounded drift
static void t_strafe()
{
    for (int sid : {1, 77, 4242})
    {
        DfStrafe a, b;
        int r = 0, u = 0, br = 0, bu = 0;
        double x = 0, y = 0, worst = 0, wy = 0, since_flip = 0, max_flip = 0, phase_t = 0, minp = 99, maxp = 0;
        int pr = 9, pu = 9, lat = 0, changes = 0, same = 0;
        const double dt = 0.05;
        for (int i = 0; i < 1200; ++i)
        {
            df_strafe_step(a, dt, sid, r, u);
            df_strafe_step(b, dt, sid, br, bu);
            CHECK(r == br && u == bu);   // deterministic
            if (r != pr || u != pu)
            {
                if (pr != 9) { ++changes; minp = std::min(minp, phase_t); maxp = std::max(maxp, phase_t); if (pr == r && pu == u) ++same; }
                phase_t = 0; pr = r; pu = u;
            }
            phase_t += dt; since_flip += dt;
            if (r != 0) { if (lat != 0 && r != lat) since_flip = 0; lat = r; }
            max_flip = std::max(max_flip, since_flip);
            x += r * 30.0 * dt; y += u * 30.0 * dt;
            worst = std::max(worst, std::fabs(x)); wy = std::max(wy, std::fabs(y));
        }
        CHECK(changes > 20);
        CHECK(minp >= 1.5 - 1e-6);   // phases >= 1.5 s (the last phase may be cut by the loop end, not counted)
        CHECK(maxp <= 3.0 + dt + 1e-6);
        CHECK(same == 0);
        CHECK(max_flip <= 6.0 + dt);   // lateral flips within two phases
        CHECK(worst <= 150.0);
        CHECK(wy <= 150.0);
        CHECK(std::fabs(x) <= 150.0);
    }
}

// range band throttle
static void t_range_thr()
{
    CHECK(df_range_thr(350, 250, 450, 10) == 0);
    CHECK(df_range_thr(250, 250, 450, 10) == 0 && df_range_thr(450, 250, 450, 10) == 0);
    CHECK(df_range_thr(451, 250, 450, 10) == 1);
    CHECK(df_range_thr(460, 250, 450, 10) == 1);
    CHECK(df_range_thr(470, 250, 450, 10) == 2);
    CHECK(df_range_thr(550, 250, 450, 10) == 10);
    CHECK(df_range_thr(5000, 250, 450, 10) == 10);
    CHECK(df_range_thr(5000, 250, 450, 4) == 4);
    CHECK(df_range_thr(249, 250, 450, 10) == -1);
    CHECK(df_range_thr(230, 250, 450, 10) == -1);
    CHECK(df_range_thr(200, 250, 450, 10) == -3);
    CHECK(df_range_thr(100, 250, 450, 10) == -5);
    CHECK(df_range_thr(0, 250, 450, 10) == -5);
    int prev = -99; bool mono = true;
    for (double d = 0; d <= 1000; d += 1) { const int t = df_range_thr(d, 250, 450, 10); if (prev != -99 && t < prev) mono = false; prev = t; }
    CHECK(mono);   // monotone in d
    CHECK(df_fight_thr(600, 10, 250, 450, 10) == 10);
    CHECK(df_fight_thr(600, 25, 250, 450, 10) == 0);    // nose off: turn first
    CHECK(df_fight_thr(100, 90, 250, 450, 10) == -5);   // reverse any time
    CHECK(FIGHT_FACE_START_DEG == 3.0 && FIGHT_FACE_STOP_DEG == 1.5);
    CHECK(FIGHT_RANGE_LO_M == 50.0 && FIGHT_RANGE_HI_M == 300.0 && FIGHT_THR_CAP == 10);
    CHECK(FIGHT_LEASH_STAY_M == 600.0);
}

// toy fight: target 500 m away still, then moving 20 m/s sideways; escort = df_fight_thr (0.1 s gap) + strafe + instant-stop dynamics + ideal face
static void t_toy_fight()
{
    const double dt = 0.05, lo = 250, hi = 450, vstep = 4.0;   // m/s per throttle step
    for (int sid : {5, 91})
    {
        DfStrafe stf;
        double ex = 0, ey = 0, tx = 500, ty = 0, lo_seen = 1e9, hi_seen = 0, fire_t = 0, tot = 0, thr_t = 0;
        int thr = 0;
        for (int i = 0; i < 4000; ++i)
        {
            const double t = i * dt;
            if (t >= 30) ty += 20.0 * dt;
            int r = 0, u = 0; df_strafe_step(stf, dt, sid, r, u);
            double dx = tx - ex, dy = ty - ey; const double d = std::hypot(dx, dy); dx /= d; dy /= d;
            thr_t += dt;
            if (thr_t >= FIGHT_THR_GAP_S - 1e-9) { thr = df_fight_thr(d, 0.0, lo, hi, FIGHT_THR_CAP); thr_t = 0; }
            ex += dx * thr * vstep * dt - dy * r * 32.0 * dt;   // radial (throttle) + lateral (strafe), nose on the target
            ey += dy * thr * vstep * dt + dx * r * 32.0 * dt;
            const double dd = std::hypot(tx - ex, ty - ey);
            if (t > 15) { lo_seen = std::min(lo_seen, dd); hi_seen = std::max(hi_seen, dd); tot += dt; if (dd <= DF_REACH_M) fire_t += dt; }
        }
        CHECK(lo_seen >= lo - 60 && hi_seen <= hi + 60);
        CHECK(fire_t / tot >= 0.9);
    }
}

// ---- fight aim: lead_point, fire gate, strafe hold, hit counters, range band ----
static double true_intercept_deg(CbV3 rel, CbV3 v, double b, CbV3 nose)   // exact intercept (fixed point iteration to convergence) vs nose
{
    double t = cb_len(rel) / b;
    for (int i = 0; i < 50; ++i) t = cb_len(cb_add(rel, cb_mul(v, t))) / b;
    return cb_angle_deg(nose, cb_add(rel, cb_mul(v, t)));
}
static void t_aim()
{
    double ts = -1;
    CbV3 p = lead_point(CbV3{450, 0, 0}, CbV3{0, 20, 0}, CbV3{}, 400, false, 2.5, &ts);
    NEAR(p.x, 450, 1e-9); NEAR(p.y, 22.5, 0.2); NEAR(ts, 1.1264, 0.001);   // 20 m/s * ~1.125 s
    p = lead_point(CbV3{450, 0, 0}, CbV3{}, CbV3{}, 400, false);   // stationary: aim = target
    NEAR(p.x, 450, 1e-9); NEAR(p.y, 0, 1e-9); NEAR(p.z, 0, 1e-9);
    p = lead_point(CbV3{450, 0, 0}, CbV3{0, 20, 0}, CbV3{0, 20, 0}, 400, true);   // same velocity as us: relative still, no lead
    NEAR(p.y, 0, 1e-9);
    p = lead_point(CbV3{450, 0, 0}, CbV3{0, 20, 0}, CbV3{0, 20, 0}, 400, false, 2.5);   // not inheriting: own velocity ignored
    NEAR(p.y, 22.5, 0.2);
    p = lead_point(CbV3{450, 0, 0}, CbV3{0, 0, 0}, CbV3{0, 10, 0}, 400, true, 2.5);   // inherit: target seems to move -10 in y
    CHECK(p.y < -10);
    NEAR(p.y, -11.3, 0.3);
    p = lead_point(CbV3{450, 0, 0}, CbV3{0, 20, 0}, CbV3{0, 10, 0}, 400, true, 2.5);   // relative 10 m/s
    NEAR(p.y, 11.3, 0.3);
    p = lead_point(CbV3{450, 0, 0}, CbV3{0, 20, 0}, CbV3{}, 0, false, 2.5, &ts);   // bullet 0: aim = rel, t = 0
    NEAR(p.y, 0, 1e-9); NEAR(ts, 0, 1e-9);
    p = lead_point(CbV3{}, CbV3{0, 20, 0}, CbV3{}, 400, false, 2.5, &ts);   // zero rel
    NEAR(p.y, 0, 1e-9); NEAR(ts, 0, 1e-9);
    p = lead_point(CbV3{6000, 0, 0}, CbV3{0, 100, 0}, CbV3{}, 400, false, 2.5, &ts);   // clamp t_max
    NEAR(ts, 2.5, 1e-9); NEAR(p.y, 250, 1e-9);
    p = lead_point(CbV3{6000, 0, 0}, CbV3{0, 100, 0}, CbV3{}, 400, false, 1.0, &ts);
    NEAR(ts, 1.0, 1e-9); NEAR(p.y, 100, 1e-9);
    p = lead_point(CbV3{300, 0, 0}, CbV3{100, 0, 0}, CbV3{}, 400, false, 2.5, &ts);   // receding target: flight time grows
    CHECK(ts > 0.75 && p.x > 300);
    NEAR(p.x, 300 + 100 * ts, 1e-9);
    p = lead_point(CbV3{0, 500, 0}, CbV3{30, 0, 0}, CbV3{}, 400, false, 2.5, &ts);   // convergence: |P + v t| ~= b t within 1 m
    NEAR(cb_len(p), 400 * ts, 1.0);
    CHECK(DF_BULLET_MPS == 138.0 && DF_LEAD_T_MAX_S == 0.0);   // S3: fallback bullet 148 m/s, lead cap off by default (0 = no cap)
    // fire gate: angle to the lead point (explicit 2.5; the default is now 4.0)
    CHECK(df_fire_gate(2.5, 400, 2.5) && !df_fire_gate(2.6, 400, 2.5));
    CHECK(DF_FIRE_GATE_DEG == 2.0 && df_fire_gate(2.0, 400) && !df_fire_gate(2.1, 400));
    CHECK(df_fire_gate(0.0, 700) && !df_fire_gate(0.0, 701));
    CHECK(df_fire_gate(4.0, 300, 5.0) && !df_fire_gate(4.0, 300, 2.5));
    CHECK(df_fire_gate(9.9, 100, 10.0) && !df_fire_gate(0.4, 800, 0.5));
    {   // the gate applies to the LEAD angle, not the raw angle
        const CbV3 rel{450, 0, 0}, v{0, 20, 0};
        const CbV3 lp = lead_point(rel, v, CbV3{}, 400, false, 2.5);
        const CbV3 nose = cb_unit(lp);
        CHECK(df_fire_gate(cb_angle_deg(nose, lp), 450, 2.5));
        CHECK(!df_fire_gate(cb_angle_deg(nose, rel), 450, 2.5));   // a raw-angle gate would refuse the same shot
    }
    CHECK(df_strafe_hold(true, 5.1, 2.5) && !df_strafe_hold(true, 5.0, 2.5) && !df_strafe_hold(false, 90, 2.5));
    CHECK(df_strafe_hold(true, 1.1, 0.5) && !df_strafe_hold(true, 1.0, 0.5));
    NEAR(ESC_SHOT_PERIOD_S, 0.223214, 1e-5);
    NEAR(df_shots(1.0), 4.48, 1e-9); NEAR(df_shots(0.0), 0.0, 1e-9);
    NEAR(df_hit_pct(10.0, 12), 1200.0 / 44.8, 1e-9);
    NEAR(df_hit_pct(0.0, 3), 0.0, 1e-9);
    NEAR(df_hit_pct(1.0, 6), 600.0 / 4.48, 1e-9);
    DfBand b = df_range_band(true, 250, 450, 150, 350);
    CHECK(b.lo == 250 && b.hi == 450);
    b = df_range_band(false, 250, 450, 150, 350);
    CHECK(b.lo == 150 && b.hi == 350);
    CHECK(df_range_thr(500, b.lo, b.hi, 10) > 0 && df_range_thr(500, 250, 450, 10) > 0);
    CHECK(df_range_thr(300, b.lo, b.hi, 10) == 0 && df_range_thr(300, 250, 450, 10) == 0);
    CHECK(df_range_thr(200, b.lo, b.hi, 10) == 0 && df_range_thr(200, 250, 450, 10) < 0);   // small band holds at 200, big band backs off
    CHECK(df_fight_thr(400, 5, b.lo, b.hi, 10) > 0);
    {
        std::vector<DfRow> f{{1, 100, CbV3{}, 5, false}}, sr{{1, 90, CbV3{90, 0, 0}, 5, true}, {2, 50, CbV3{}, 5, false}};
        const std::vector<DfThreat> m = df_merge(f, sr);
        CHECK(m.size() == 1 && m[0].big && m[0].hull == 5 && m[0].mobile);
    }
}

// toy aim: crossers of 10/20/30 m/s at 200..500 m, bullets 400 m/s, velocity estimate with +-1 m/s noise. Hit proxy = nose within 2.5 deg of the exact intercept.
static void t_toy_aim()
{
    int n = 0, hit_lead = 0, hit_nolead = 0;
    for (double vt : {10.0, 20.0, 30.0})
        for (double d = 200; d <= 500; d += 25)
            for (int k = 0; k < 8; ++k)
            {
                const double ang = k * 0.7;
                const CbV3 rel{d * std::cos(ang), d * std::sin(ang), 0};
                const CbV3 tang{-std::sin(ang), std::cos(ang), 0};
                const CbV3 v = cb_mul(tang, vt);
                const CbV3 vest = cb_add(v, CbV3{std::sin(d + k), std::cos(d * k), 0});
                ++n;
                if (true_intercept_deg(rel, v, 400, cb_unit(lead_point(rel, vest, CbV3{}, 400, false))) <= 2.5) ++hit_lead;
                if (true_intercept_deg(rel, v, 400, cb_unit(rel)) <= 2.5) ++hit_nolead;
            }
    CHECK(n == 3 * 13 * 8);
    CHECK(hit_lead * 100 >= 80 * n);
    CHECK(hit_nolead * 100 < 50 * n);
    CHECK(hit_lead > 2 * hit_nolead);
    CHECK(true_intercept_deg(CbV3{450, 0, 0}, CbV3{0, 20, 0}, 400, CbV3{1, 0, 0}) > 2.5);
}

// ---- fight tick pieces: fire decision, dodge, idle guard, sweep ----
static void t_tick()
{
    const double G = 4.0, DG = 5.0;
    CHECK(df_fire_decide(true, false, 4.0, 90, 20, false, 400, G, DG) && !df_fire_decide(true, false, 4.1, 90, 20, false, 400, G, DG));
    CHECK(df_fire_decide(true, false, 30, 6.0, 5, false, 400, G, DG) && df_fire_decide(true, false, 30, 6.0, 90, false, 400, G, DG) && !df_fire_decide(true, false, 30, 6.1, 5, false, 400, G, DG));   // raw angle <= 1.5*gate opens it whatever the target speed (was: slow targets only, raw <= gate)
    CHECK(df_fire_decide(true, true, 7.9, 90, 20, false, 400, G, DG) && !df_fire_decide(true, true, 8.0, 90, 20, false, 400, G, DG));   // hysteresis 2*gate
    CHECK(!df_fire_decide(true, false, 7.9, 90, 20, false, 400, G, DG));
    CHECK(df_fire_decide(true, false, 5.0, 90, 20, true, 400, G, DG) && !df_fire_decide(true, false, 5.1, 90, 20, true, 400, G, DG));   // dodge gate
    CHECK(!df_fire_decide(true, true, 0, 0, 0, false, 701, G, DG) && df_fire_decide(true, true, 0, 0, 0, false, 700, G, DG));
    CHECK(!df_fire_decide(false, true, 0, 0, 0, false, 100, G, DG));
    {   // fire independent of movement: no movement input exists; the table over thr/sr/su/phase gives one answer
        int yes = 0, no = 0;
        for (int thr : {-5, 0, 5, 10}) for (int sr : {-1, 0, 1}) for (int su : {-1, 0, 1}) for (int ph = 0; ph < 2; ++ph)
        {
            (void)thr; (void)sr; (void)su; (void)ph;
            if (df_fire_decide(true, false, 2.0, 2.0, 20, false, 300, G, DG)) ++yes; else ++no;
        }
        CHECK(yes == 72 && no == 0);
    }
    double a = 0; for (int i = 0; i < 30; ++i) a = df_acc_update(CbV3{}, CbV3{0, 3, 0}, 0.1, a);   // 30 m/s^2 steady
    CHECK(a > 25 && df_dodge(a, 15) && !df_dodge(10, 15));
    NEAR(df_acc_update(CbV3{}, CbV3{5, 0, 0}, 0.0, 7.0), 7.0, 1e-12);
    DfBand b = df_dodge_band(DfBand{150, 350}, true, false);
    CHECK(b.hi == 250 && b.lo == 150);
    b = df_dodge_band(DfBand{220, 300}, true, false); CHECK(b.hi == 250 && b.lo == 200);
    b = df_dodge_band(DfBand{150, 350}, true, true); CHECK(b.hi == 350);
    b = df_dodge_band(DfBand{150, 350}, false, false); CHECK(b.hi == 350);
    b = df_dodge_band(DfBand{100, 200}, true, false); CHECK(b.hi == 200);
    CHECK(df_idle_guard(true, 0, 0, 0, false, 300, 250, 450) == DFI_NONE);
    CHECK(df_idle_guard(false, 3, 0, 0, false, 300, 250, 450) == DFI_NONE);
    CHECK(df_idle_guard(false, 0, 1, 0, false, 300, 250, 450) == DFI_NONE);
    CHECK(df_idle_guard(false, 0, 0, -1, false, 300, 250, 450) == DFI_NONE);
    CHECK(df_idle_guard(false, 0, 0, 0, true, 300, 250, 450) == DFI_NONE);
    CHECK(df_idle_guard(false, 0, 0, 0, false, 500, 250, 450) == DFI_FORWARD);
    CHECK(df_idle_guard(false, 0, 0, 0, false, 200, 250, 450) == DFI_REVERSE);
    CHECK(df_idle_guard(false, 0, 0, 0, false, 300, 250, 450) == DFI_WEAVE);
    CHECK(df_idle_guard(false, 0, 0, 0, false, 450, 250, 450) == DFI_WEAVE && df_idle_guard(false, 0, 0, 0, false, 250, 250, 450) == DFI_WEAVE);
    for (int fire = 0; fire < 2; ++fire) for (int thr : {-5, 0, 5}) for (int sr : {-1, 0, 1}) for (int su : {-1, 0, 1}) for (int tn = 0; tn < 2; ++tn)
    {
        const bool idle = !fire && thr == 0 && sr == 0 && su == 0 && !tn;
        CHECK((df_idle_guard(fire, thr, sr, su, tn, 300, 250, 450) != DFI_NONE) == idle);
    }
    double un = 0;
    CHECK(!df_sweep_reset(false, true, un, 0.05) && un > 0);   // one skipped tick: no reset (the old bug reset here)
    CHECK(!df_sweep_reset(true, true, un, 0.05) && un == 0);
    bool reset = false; for (int i = 0; i < 40 && !reset; ++i) reset = df_sweep_reset(false, true, un, 0.05);
    CHECK(reset && un > 0.6 && un < 0.7);                      // a long skip resets after the 0.6 s grace
    un = 0; CHECK(!df_sweep_reset(false, false, un, 5.0));
    {   // 10 s of the pieces: the fight block skipped one tick in ten, strafe phases advance, no reset, idle guard quiet while firing
        DfStrafe stf; double unseen = 0; int resets = 0, changes = 0, pr = 9, pu = 9, ig = 0;
        for (int i = 0; i < 200; ++i)
        {
            if (df_sweep_reset((i % 10) != 5, true, unseen, 0.05)) ++resets;
            int r = 0, u = 0; df_strafe_step(stf, 0.05, 91, r, u);
            if (r != pr || u != pu) { ++changes; pr = r; pu = u; }
            if (df_idle_guard(true, 0, r, u, true, 300, 250, 450) != DFI_NONE) ++ig;
        }
        CHECK(resets == 0 && changes >= 3 && ig == 0);
        CHECK(stf.t_phase < 3.1 && stf.init);
    }
}

// ---- sticky target, pause/frozen detection, idle guard with measured rotation, unreliable-velocity fire table ----
static DfIn engage_in(int cur, std::vector<DfThreat> th, double oor = 0.0)
{
    DfIn in{}; in.enabled = true; in.caps = 4; in.stance = DF_BREAK; in.state = DF_ENGAGE; in.cur_target = cur; in.self_to_slot_m = 0; in.weapon_range_m = 700; in.engage_m = 15000; in.giveup_m = 25000; in.th = std::move(th); in.cur_oor_s = oor;
    return in;
}
static void t_sticky()
{
    // 3 circling enemies, d_self swings 100 m per second (the nearest changes every second): the target picked at t=0 is kept for 60 s
    int cur = -1; int switches = 0; int first = -1;
    for (int t = 0; t < 60; ++t)
    {
        const double d1 = 300 + ((t % 2) ? 100 : 0), d2 = 400 + (((t + 1) % 2) ? 100 : 0), d3 = 350 + (((t / 2) % 2) ? 100 : -50);
        DfIn in = engage_in(cur, {T(1, d1), T(2, d2), T(3, d3)});
        if (cur < 0) in.state = DF_INSLOT;
        const DfOut o = df_step(in);
        CHECK(o.state == DF_ENGAGE);
        if (cur < 0) first = o.target; else { if (o.target != cur) ++switches; CHECK(o.kept && std::string(o.why) == "none"); }
        cur = o.target;
    }
    CHECK(first == 1 && switches == 0 && cur == 1);
    // current dies -> nearest remaining
    { const char* w = ""; CHECK(df_pick_nearest({T(1, 300, 0), T(2, 400), T(3, 350)}, 1, {}, 1e9, nullptr, 800, 0, &w) == 3 && std::string(w) == "dead"); }
    { const char* w = ""; CHECK(df_pick_nearest({T(2, 400), T(3, 350)}, 1, {}, 1e9, nullptr, 800, 0, &w) == 3 && std::string(w) == "dead"); }   // gone from the list
    // leaves the sticky range (> 800) -> switch to the nearest
    { const char* w = ""; CHECK(df_pick_nearest({T(1, 801), T(2, 400), T(3, 350)}, 1, {}, 1e9, nullptr, 800, 0, &w) == 3 && std::string(w) == "range"); }
    CHECK(df_pick_nearest({T(1, 800), T(2, 100)}, 1, {}, 1e9, nullptr, 800) == 1);          // exactly at the limit: kept
    CHECK(df_pick_nearest({T(1, 1500), T(2, 100)}, 1, {}, 1e9, nullptr, 3000) == 1);        // INI sticky 3000
    // blacklisted -> switch
    { const char* w = ""; CHECK(df_pick_nearest({T(1, 300), T(2, 400)}, 1, {1}, 1e9, nullptr, 800, 0, &w) == 2 && std::string(w) == "blacklist"); }
    // leash (distance from the followed ship > limit) -> switch
    { DfThreat a = T(1, 300); a.d_followed = 30000; const char* w = ""; CHECK(df_pick_nearest({a, T(2, 400)}, 1, {}, 25000, nullptr, 800, 0, &w) == 2 && std::string(w) == "leash"); }
    { DfThreat a = T(1, 300); a.d_followed = 30000; CHECK(df_pick_nearest({a}, 1, {}, 25000) == -1); }   // leash exceeded, nothing else: dropped
    // range rule: cur beyond reach (700) > 5 s and another inside reach -> that one; shorter / none inside reach -> kept
    { const char* w = ""; CHECK(df_pick_nearest({T(1, 750), T(2, 600)}, 1, {}, 1e9, nullptr, 800, 6.0, &w) == 2 && std::string(w) == "range"); }
    CHECK(df_pick_nearest({T(1, 750), T(2, 600)}, 1, {}, 1e9, nullptr, 800, 4.0) == 1);
    CHECK(df_pick_nearest({T(1, 750), T(2, 760)}, 1, {}, 1e9, nullptr, 800, 9.0) == 1);
    CHECK(df_pick_nearest({T(1, 650), T(2, 100)}, 1, {}, 1e9, nullptr, 800, 9.0) == 1);   // inside reach: never range-switched
    // hysteresis cannot swap a valid target (sweep the other enemy from 1000 m down to 1 m)
    for (int d = 1000; d >= 1; d -= 7) CHECK(df_pick_nearest({T(1, 500), T(2, d)}, 1, {}, 1e9, nullptr, 800) == 1);
    // new pick after a loss: nearest first, tie lowest id
    CHECK(df_pick_nearest({T(5, 300), T(4, 300), T(6, 200, 0)}, -1, {}, 1e9) == 4);
    // Stay stance: keeps the current target while valid, picks inside weapon range otherwise
    { DfIn in = engage_in(1, {T(1, 650), T(2, 300)}); in.stance = DF_STAY; in.state = DF_INSLOT; DfOut o = df_step(in); CHECK(o.target == 1 && o.kept); in.cur_target = -1; CHECK(df_step(in).target == 2); in.cur_target = 1; in.th[0].hull = 0; CHECK(df_step(in).target == 2); }
}
static void t_pause_watch()
{
    const double p0[3] = {10, 20, 30}, p1[3] = {10, 20, 30.005}, p2[3] = {10, 20, 31};
    int n = 0; CbV3 r = v(100, 0, 0), vv = v(5, 0, 0);
    CHECK(!df_paused_update(p0, p1, r, r, n, vv, vv) && n == 1);
    CHECK(!df_paused_update(p1, p0, r, r, n, vv, vv) && n == 2);
    CHECK(df_paused_update(p0, p0, r, r, n, vv, vv) && n == 3);      // 3 identical ticks: paused
    CHECK(df_paused_update(p0, p0, r, r, n, vv, vv) && n == 4);      // stays paused
    CHECK(!df_paused_update(p0, p2, r, r, n, vv, vv) && n == 0);     // escort moved: exit
    n = 5; CHECK(!df_paused_update(p0, p0, r, v(100.5, 0, 0), n, vv, vv) && n == 0);   // target moved
    n = 5; CHECK(!df_paused_update(p0, p0, r, r, n, vv, v(5.5, 0, 0)) && n == 0);       // target velocity changed
    {   // pause cap (Fix 1b): paused time over DF_PAUSE_CAP_S releases; not paused resets the accumulator
        double acc = 0.0; int k = 0;
        for (; k < 3; ++k) CHECK(!df_pause_cap_update(acc, true, 1.0));                  // 3.0 s: still allowed
        CHECK(df_pause_cap_update(acc, true, 0.5));                                       // 3.5 s: release
        CHECK(!df_pause_cap_update(acc, false, 0.5) && acc == 0.0);                        // not paused: reset
    }
    // Fix 1d: static target, identical samples, but ship out of reach (1478 m > 605 m) or commanding move: must not count as paused
    CHECK(!df_pause_may_count(false, 1478.0, 605.0, false, false));   // out of reach: not a pause
    CHECK(df_pause_may_count(false, 300.0, 605.0, false, false));     // in reach, idle: may count
    CHECK(!df_pause_may_count(false, 300.0, 605.0, true, false));     // commanding throttle/strafe
    CHECK(!df_pause_may_count(true, 300.0, 605.0, false, false));     // LOS hold
    CHECK(!df_pause_may_count(false, 300.0, 605.0, false, true));     // suppressed after cap
    // measured rotation drives the idle guard (face job running but the nose does not move -> the guard fires)
    CHECK(!df_turning(0.0) && !df_turning(5.0) && df_turning(5.1));
    CHECK(df_idle_guard(false, 0, 0, 0, df_turning(0.0), 300, 250, 450) == DFI_WEAVE);
    CHECK(df_idle_guard(false, 0, 0, 0, df_turning(0.0), 600, 250, 450) == DFI_FORWARD);
    CHECK(df_idle_guard(false, 0, 0, 0, df_turning(0.0), 100, 250, 450) == DFI_REVERSE);
    CHECK(df_idle_guard(false, 0, 0, 0, df_turning(20.0), 300, 250, 450) == DFI_NONE);
    // ang_stuck watchdog: lead angle not dropping >= 2 deg for > 1.5 s while active
    { double best = 1e9, t = 0; int fired = 0; for (int i = 0; i < 30; ++i) if (df_stuck_update(best, t, 20.0, true, 0.1)) { ++fired; t = 0; best = 1e9; } CHECK(fired == 1); }
    { double best = 1e9, t = 0; bool f = false; for (int i = 0; i < 100; ++i) f |= df_stuck_update(best, t, 90.0 - i * 0.5, true, 0.1); CHECK(!f); }   // improving 5 deg/s: never
    { double best = 1e9, t = 0; bool f = false; for (int i = 0; i < 100; ++i) f |= df_stuck_update(best, t, 20.0, false, 0.1); CHECK(!f); }                  // inactive: never
    // no_motion watchdog: idle > 2 s
    { double t = 0; int i = 0; while (!df_nomotion_update(t, true, 0.1)) ++i; CHECK(i >= 19 && i <= 21); CHECK(!df_nomotion_update(t, false, 0.1) && t == 0.0); }
    // lead velocity clamp: scaled to vmax (not dropped), unreliable flag
    { bool u = false; CbV3 c = df_lead_vel(v(0, 240, 0), 120, &u); NEAR(c.y, 120, 1e-9); CHECK(u); c = df_lead_vel(v(0, 100, 0), 120, &u); NEAR(c.y, 100, 1e-9); CHECK(!u); }
    // lead flight time clamp 0.7 s (default lowered 1.2 -> 0.7)
    { double ts = 0; lead_point(CbV3{6000, 0, 0}, CbV3{0, 100, 0}, CbV3{}, 400, false, DF_LEAD_T_MAX_S, &ts); NEAR(ts, 6.0, 1e-9); }   // was 15.4919: life unknown (0) -> sanity max 6 s
    // P2: frozen watchdog ignores a moving lead; soft blacklist 8 s
    CHECK(!df_lead_moved(CbV3{1, 0, 0}, CbV3{2, 0, 0}));
    CHECK(df_lead_moved(CbV3{1, 0, 0}, CbV3{std::cos(10.0 * 3.14159265358979 / 180.0), std::sin(10.0 * 3.14159265358979 / 180.0), 0}));
    CHECK(!df_lead_moved(CbV3{1, 0, 0}, CbV3{std::cos(4.0 * 3.14159265358979 / 180.0), std::sin(4.0 * 3.14159265358979 / 180.0), 0}));
    NEAR(DF_FROZEN_BLACKLIST_S, 8.0, 1e-12);
    // fire table with unreliable velocity (gate 4, dodge gate 5)
    const double G = 4.0, DG = 5.0;
    CHECK(df_fire_decide(true, false, 3.0, 90, 20, false, 300, G, DG, 700, false));      // reliable: lead error opens
    CHECK(df_fire_decide(true, false, 30, 6.0, 20, false, 300, G, DG, 700, false));       // reliable: raw <= 1.5*gate opens
    CHECK(!df_fire_decide(true, false, 30, 6.1, 20, false, 300, G, DG, 700, false));
    CHECK(!df_fire_decide(true, false, 1.0, 90, 200, false, 300, G, DG, 700, true));      // unreliable: a good lead error alone does not open
    CHECK(df_fire_decide(true, false, 30, 6.0, 200, false, 300, G, DG, 700, true));       // unreliable: raw <= 1.5*gate opens
    CHECK(!df_fire_decide(true, false, 30, 6.1, 200, false, 300, G, DG, 700, true));
    CHECK(df_fire_decide(true, true, 30, 7.9, 200, false, 300, G, DG, 700, true) && !df_fire_decide(true, true, 30, 8.0, 200, false, 300, G, DG, 700, true));   // hysteresis on raw 2*gate
    CHECK(!df_fire_decide(true, true, 1.0, 90, 200, false, 300, G, DG, 700, true));       // hysteresis does not use the unreliable lead
    CHECK(df_fire_decide(true, true, 7.9, 90, 20, false, 300, G, DG, 700, false) && !df_fire_decide(true, true, 8.0, 90, 20, false, 300, G, DG, 700, false));
    CHECK(df_fire_decide(true, false, 30, 7.5, 20, true, 300, G, DG, 700, true) && !df_fire_decide(true, false, 30, 7.6, 20, true, 300, G, DG, 700, true));   // dodge gate 5 -> raw 7.5
    CHECK(!df_fire_decide(true, false, 30, 1.0, 20, false, 701, G, DG, 700, true) && !df_fire_decide(false, true, 0, 0, 0, false, 100, G, DG, 700, true));
}

static DfThreat TZ(int id, double dfol, double dself) { DfThreat t{}; t.id = id; t.d_followed = dfol; t.d_self = dself; t.hull = 1; return t; }
// target gone predicate, hard recall, pause detector vs a moving slot, and the simulation "target removed externally while fighting -> follow resumes within 1 s"
static void t_gone_recall()
{
    const DfThreat live{7, 500, 400, CbV3{400, 0, 0}, 100, true, true};
    DfThreat h0 = live; h0.hull = 0;
    DfThreat dead = live; dead.mobile = false;
    DfThreat bad = live; bad.rel.x = std::nan("");
    CHECK(df_target_gone({live}, 7, 0.0) == DFG_NONE);
    CHECK(df_target_gone({h0}, 7, 0.0) == DFG_HULL0);
    CHECK(df_target_gone({dead}, 7, 0.0) == DFG_DEAD);
    CHECK(df_target_gone({bad}, 7, 0.0) == DFG_INVALID);
    CHECK(df_target_gone({live}, -1, 9.0) == DFG_NONE);          // no target: nothing to lose
    CHECK(df_target_gone({}, 7, 0.4) == DFG_NONE);               // absent, timer not over 0.5 s yet
    CHECK(df_target_gone({}, 7, 0.5) == DFG_NONE);               // boundary: needs MORE than 0.5 s
    CHECK(df_target_gone({}, 7, 0.51) == DFG_ABSENT);
    CHECK(df_target_gone({}, 7, 1e9) == DFG_ABSENT);
    CHECK(df_target_gone({}, 7, 0.1, 0.0) == DFG_ABSENT);        // max 0 = immediate
    CHECK(df_target_gone({live}, 8, 1.0) == DFG_ABSENT);         // another id present, ours missing
    CHECK(std::string(df_gone_why(DFG_HULL0)) == "hull0" && std::string(df_gone_why(DFG_ABSENT)) == "absent" && std::string(df_gone_why(DFG_DEAD)) == "dead" && std::string(df_gone_why(DFG_INVALID)) == "invalid");
    NEAR(df_absent_update(false, 0.3, 0.1), 0.4, 1e-9);
    NEAR(df_absent_update(true, 0.3, 0.1), 0.0, 1e-9);
    // fmove: never without a target
    CHECK(df_fmove(7, true, false));
    CHECK(!df_fmove(-1, true, false));
    CHECK(!df_fmove(7, false, false));
    CHECK(!df_fmove(7, true, true));
    // recall: limit = mult * zone, hysteresis back to 1.0 x zone
    CHECK(!df_recall(6000, 3000, 2.0, false));
    CHECK(df_recall(6001, 3000, 2.0, false));
    CHECK(!df_recall(5000, 3000, 2.0, false));
    CHECK(df_recall(5000, 3000, 2.0, true));      // stays recalled
    CHECK(df_recall(3001, 3000, 2.0, true));
    CHECK(!df_recall(3000, 3000, 2.0, true));     // back within 1.0 x zone: released
    CHECK(!df_recall(100, 3000, 2.0, true));
    CHECK(df_recall(3601, 3000, 1.2, false) && !df_recall(3600, 3000, 1.2, false));   // min mult 1.2
    CHECK(df_recall(15001, 3000, 5.0, false) && !df_recall(15000, 3000, 5.0, false)); // max mult 5.0
    // pause detector: identical pose / rel / v is a pause, but the slot moving (captain flying) is not
    const double p[3] = {1, 2, 3};
    int n = 0; bool pz = false;
    for (int i = 0; i < 5; ++i) pz = df_paused_update(p, p, CbV3{1, 1, 1}, CbV3{1, 1, 1}, n, CbV3{}, CbV3{}, 100.0, 100.0);
    CHECK(pz);
    n = 0; pz = false;
    for (int i = 0; i < 5; ++i) pz = df_paused_update(p, p, CbV3{1, 1, 1}, CbV3{1, 1, 1}, n, CbV3{}, CbV3{}, 100.0 + i * 5.0, 105.0 + i * 5.0);
    CHECK(!pz && n == 0);
    // SIM: fight a target, an outsider removes it at t = 1.0 s; the pick drops it, no fight movement, the follow decision starts within 1 s
    {
        std::vector<DfThreat> th = {live};
        DfIn in = mk();
        in.stance = DF_BREAK; in.engage_m = 3000; in.giveup_m = 3000; in.self_to_slot_m = 800;
        DfState st = DF_ENGAGE; int cur = 7;
        const double dt = 0.1; double t_rm = -1, t_follow = -1; bool fm_before = false;
        for (int k = 0; k < 40; ++k)
        {
            const double t = k * dt;
            if (k == 10) { th.clear(); t_rm = t; }   // external removal
            in.th = th; in.state = st; in.cur_target = cur;
            const DfOut o = df_step(in);
            st = o.state; cur = o.target;
            const bool fm = df_fmove(o.target, true, false);
            if (k < 10 && fm) fm_before = true;
            if (!fm && t_rm >= 0 && t_follow < 0)
                if (fl_esc_react(800.0, 100.0, 0.0, false, 1e3, 0.25, ECH_NONE) == ESC_START) t_follow = t;
        }
        CHECK(fm_before);
        CHECK(t_follow >= t_rm && t_follow - t_rm <= 1.0);
        CHECK(cur == -1 && st == DF_RETURN);
        // a second threat is picked at once instead
        th = {live, TZ(9, 800, 300)};
        st = DF_ENGAGE; cur = 7;
        th.erase(th.begin());
        in.th = th; in.state = st; in.cur_target = cur;
        const DfOut o2 = df_step(in);
        CHECK(o2.target == 9 && o2.state == DF_ENGAGE);
    }
    // group file: optional 6th field "recall" (multiplier of the zone), default 0 = INI
    const std::vector<EscGroup> g = fl_esc_parse("captain|300|diamond|1,2|break|3.5\nwing|500||4|stay\nx|100||5|stay|9\ny|100||6|stay|0.5\nz|100||7|stay|abc\nw|100||8|stay|2\n");
    CHECK(g.size() == 6);
    CHECK(g.size() == 6 && std::fabs(g[0].recall - 3.5) < 1e-9 && g[0].stance == "break");
    CHECK(g.size() == 6 && g[1].recall == 0.0);
    CHECK(g.size() == 6 && std::fabs(g[2].recall - 5.0) < 1e-9);   // clamped to 5.0
    CHECK(g.size() == 6 && std::fabs(g[3].recall - 1.2) < 1e-9);   // clamped to 1.2
    CHECK(g.size() == 6 && g[4].recall == 0.0);                    // not a number = INI
    CHECK(g.size() == 6 && std::fabs(g[5].recall - 2.0) < 1e-9);
    // group file: optional 7th field "flee" (hull %), default 30; 0 = never; clamped 0-100; bad = 30
    const std::vector<EscGroup> fg = fl_esc_parse("a|100||1|stay|0|0\nb|100||2|stay||45\nc|100||3|stay\nd|100||4|stay|0|abc\n");
    CHECK(fg.size() == 4 && fg[0].flee == 0 && fg[1].flee == 45 && fg[2].flee == 30 && fg[3].flee == 30);
    CHECK(fl_esc_flee_ok(-1, 100));          // ship not in a group
    CHECK(!fl_esc_flee_ok(0, 5));            // never
    CHECK(fl_esc_flee_ok(30, 29));
    CHECK(!fl_esc_flee_ok(30, 30));
    CHECK(fl_esc_flee_ok(30, -1));           // hull unreadable
    // lite flee: 8th field km 0-10, default 2; gate parts
    const std::vector<EscGroup> lg = fl_esc_parse("a|100||1|stay|0|30|3\nb|100||2|stay|0|30\nc|100||3|stay|0|30|99\n");
    CHECK(lg.size() == 3 && lg[0].lite == 3 && lg[1].lite == 2 && lg[2].lite == 10);
    CHECK(!fl_lite_unarmed(-1) && fl_lite_unarmed(0) && !fl_lite_unarmed(4) && !fl_lite_unarmed(5));
    CHECK(fl_lite_due(2, true, true, true) && !fl_lite_due(0, true, true, true) && !fl_lite_due(2, false, true, true));
    CHECK(!fl_lite_due(2, true, false, true) && !fl_lite_due(2, true, true, false));

    {   // lite flee direction: away from the enemy (ship - enemy), random vector when unknown
        const double sh[3] = {10, 0, 0}, en[3] = {0, 0, 0}, rz[3] = {0, 0, 1}, r0[3] = {0, 0, 0};
        double o[3];
        fl_lite_dir(sh, en, true, rz, o);
        CHECK(std::fabs(o[0] - 1.0) < 1e-9 && std::fabs(o[1]) < 1e-9 && std::fabs(o[2]) < 1e-9);
        fl_lite_dir(en, sh, true, rz, o);
        CHECK(std::fabs(o[0] + 1.0) < 1e-9 && std::fabs(o[1]) < 1e-9);
        fl_lite_dir(sh, en, false, rz, o);
        CHECK(o[0] == 0.0 && o[1] == 0.0 && o[2] == 1.0);
        fl_lite_dir(sh, en, false, r0, o);
        CHECK(o[0] == 1.0 && o[1] == 0.0 && o[2] == 0.0);
    }
}

static void t_zone()
{
    const double Z = 3000.0;
    // eligibility filter
    const std::vector<DfThreat> th = {TZ(1, 2900, 900), TZ(2, 3100, 100), TZ(3, 3000, 500), TZ(4, 5000, 50)};
    const std::vector<DfThreat> f = df_zone_filter(th, Z);
    CHECK(f.size() == 2);
    CHECK(f[0].id == 1 && f[1].id == 3);
    CHECK(df_zone_ok(TZ(9, 3000, 0), Z));
    CHECK(!df_zone_ok(TZ(9, 3000.5, 0), Z));
    CHECK(df_zone_filter({}, Z).empty());
    CHECK(df_zone_filter(th, 100).empty());
    CHECK(df_zone_filter(th, 20000).size() == 4);
    // nearest-to-escort enemy outside the zone is never picked
    CHECK(df_pick_nearest(df_zone_filter(th, Z), -1, {}, Z) == 3);
    CHECK(df_pick_nearest(th, -1, {}, Z) == 3);   // df_pick_nearest itself also filters by max_followed
    CHECK(df_pick_nearest({TZ(2, 3100, 100)}, -1, {}, Z) == -1);
    // sticky target beyond the zone is dropped, why=leash
    {
        bool kept = true; const char* why = "";
        const int t = df_pick_nearest({TZ(1, 3200, 100), TZ(2, 2500, 700)}, 1, {}, Z, &kept, 800.0, 0.0, &why);
        CHECK(t == 2); CHECK(!kept); CHECK(std::string(why) == "leash");
        const int u = df_pick_nearest({TZ(1, 2900, 100), TZ(2, 2500, 50)}, 1, {}, Z, &kept, 800.0, 0.0, &why);
        CHECK(u == 1); CHECK(kept);
    }
    // current target out detection
    CHECK(df_zone_cur_out(th, 2, Z));
    CHECK(!df_zone_cur_out(th, 1, Z));
    CHECK(!df_zone_cur_out(th, 77, Z));   // unknown id = dead, not leash
    CHECK(!df_zone_cur_out(th, -1, Z));
    // escort out of the zone + hysteresis 10%
    CHECK(!df_zone_out(false, 2999, Z));
    CHECK(!df_zone_out(false, 3000, Z));
    CHECK(df_zone_out(false, 3001, Z));
    CHECK(df_zone_out(true, 2900, Z));      // still out between 0.9 and 1.0 zone
    CHECK(df_zone_out(true, 2701, Z));
    CHECK(!df_zone_out(true, 2700, Z));     // back within 0.9*zone
    CHECK(!df_zone_out(false, 2800, Z));    // not out, no hysteresis
    CHECK(df_zone_out(true, 9999, Z));
    // blacklist for N seconds
    {
        std::map<int, double> b;
        df_black_add_s(b, 7, 100.0, 30.0);
        CHECK(b[7] == 130.0);
        const std::vector<DfThreat> a = {TZ(7, 100, 100), TZ(8, 100, 100)};
        CHECK(df_black_filter(a, b, 110.0).size() == 1);
        CHECK(df_black_filter(a, b, 130.0).size() == 2);
        df_black_prune(b, 131.0);
        CHECK(b.empty());
        df_black_add_s(b, 7, 0.0, 300.0);
        CHECK(df_black_filter(a, b, 299.0).size() == 1);
    }
    // Stay vs Break leash
    CHECK(df_zone_leash(DF_STAY, 600.0, 3000.0) == 600.0);
    CHECK(df_zone_leash(DF_STAY, 600.0, 500.0) == 500.0);     // Stay never above the zone
    CHECK(df_zone_leash(DF_BREAK, 600.0, 3000.0) == 3000.0);
    CHECK(df_zone_leash(DF_BREAK, 600.0, 500.0) == 500.0);
    // df_step: engage radius = zone for Stay and Break
    {
        DfIn in{}; in.enabled = true; in.caps = 4; in.stance = DF_BREAK; in.state = DF_INSLOT; in.cur_target = -1; in.self_to_slot_m = 0; in.weapon_range_m = 700; in.engage_m = Z; in.giveup_m = Z;
        in.th = {TZ(2, 3100, 100)};
        CHECK(df_step(in).target == -1 && df_step(in).state == DF_INSLOT);
        in.th = {TZ(2, 3100, 100), TZ(1, 2000, 600)};
        CHECK(df_step(in).target == 1 && df_step(in).state == DF_ENGAGE);
        in.stance = DF_STAY; in.th = {TZ(2, 3100, 100)};
        CHECK(df_step(in).target == -1);
        in.th = {TZ(1, 2000, 600)};
        CHECK(df_step(in).target == 1);
        in.cur_target = 1; in.th = {TZ(1, 3100, 100)};
        CHECK(df_step(in).target == -1);   // Stay sticky also drops a target beyond the zone
    }
}
// ---- fast-target class: raw aim, 0.7 s lead cap, fast band / reach / gate, toy dasher fight ----
static double fa_rng(unsigned& s) { s = s * 1664525u + 1013904223u; return static_cast<double>(s >> 8) / 16777216.0; }
// toy: aim error (deg) of one shot at time t0 = angle between the aim direction and the true intercept direction (target position after the real flight time).
static double fa_err(CbV3 rel0, CbV3 aim, const std::vector<CbV3>& pos, double t0, double dt)
{
    double ft = cb_len(rel0) / 400.0;
    for (int i = 0; i < 4; ++i) { const size_t k = static_cast<size_t>((t0 + ft) / dt); const CbV3 p = k < pos.size() ? pos[k] : pos.back(); ft = cb_len(p) / 400.0; }
    const size_t k = static_cast<size_t>((t0 + ft) / dt); const CbV3 p = k < pos.size() ? pos[k] : pos.back();
    return cb_angle_deg(aim, p);
}
static void t_fast()
{
    const CbV3 Z{};
    // df_fast
    CHECK(!df_fast(99, false, 100)); CHECK(df_fast(101, false, 100)); CHECK(df_fast(10, true, 100)); CHECK(!df_fast(100, false, 100)); CHECK(df_fast(60, false, 50));
    // lead cap 0.7 s: constants
    NEAR(DF_LEAD_T_MAX_S, 0.0, 1e-12); NEAR(DF_LEAD_VMAX_MPS, 100.0, 1e-12);
    // slow target 200 m, 40 m/s crossing: flight 0.5 s -> lead as before (lead_point)
    { double t = 0; const CbV3 rel{200, 0, 0}, v{0, 40, 0};
      const CbV3 a = df_aim_point(rel, v, Z, 400, false, 0.7, 100, false, &t); const CbV3 l = lead_point(rel, v, Z, 400, false, 0.7);
      NEAR(a.x, l.x, 1e-9); NEAR(a.y, l.y, 1e-9); CHECK(a.y > 10.0); CHECK(t > 0.4 && t <= 0.7); }
    // flight time over the cap (d 400 m = 1.0 s): aim at the current position
    { double t = 9; const CbV3 rel{400, 0, 0}; const CbV3 a = df_aim_point(rel, CbV3{0, 40, 0}, Z, 400, false, 0.7, 100, false, &t);
      NEAR(a.x, 400, 1e-9); NEAR(a.y, 28, 1e-9); NEAR(t, 0.7, 1e-12); }   // pass 16: beyond the cap = partial lead (flight time clamped), no raw
    // the cap knob matters: a 1.2 s cap still leads at 400 m
    { const CbV3 a = df_aim_point(CbV3{400, 0, 0}, CbV3{0, 40, 0}, Z, 400, false, 1.2, 100, false); CHECK(a.y > 20.0); }
    // fast target: aim == raw
    { double t = 5; const CbV3 rel{250, 30, -20}; const CbV3 a = df_aim_point(rel, CbV3{0, 283, 0}, Z, 400, false, 0.7, 100, true, &t);
      CHECK(a.y > 30 + 100); CHECK(t > 0.5 && t <= 0.7 + 1e-12); }   // pass 16: a fast target is led, never aimed raw
    // |v| over vmax: raw, NOT a scaled-down lead
    { const CbV3 a = df_aim_point(CbV3{200, 0, 0}, CbV3{0, 150, 0}, Z, 400, false, 0.7, 100, false); CHECK(a.y > 40); }   // pass 16: |v| over vmax is led too (no raw policy)
    { const CbV3 a = df_aim_point(CbV3{200, 0, 0}, CbV3{0, 100, 0}, Z, 400, false, 0.7, 100, false); CHECK(a.y > 10.0); }   // exactly vmax: still led
    { const CbV3 a = df_aim_point(CbV3{200, 0, 0}, CbV3{0, 60, 0}, Z, 400, false, 0.7, 100, true); CHECK(a.y > 10); }   // pass 16: fast flag (dodge) no longer forces raw
    { const CbV3 a = df_aim_point(Z, CbV3{0, 60, 0}, Z, 400, false, 0.7, 100, false); NEAR(cb_len(a), 0, 1e-12); }
    { const CbV3 a = df_aim_point(CbV3{200, 0, 0}, CbV3{0, 60, 0}, Z, 0, false, 0.7, 100, false); NEAR(a.y, 0, 1e-12); }
    { const CbV3 a = df_aim_point(CbV3{200, 0, 0}, CbV3{0, 60, 0}, CbV3{0, 60, 0}, 400, true, 0.7, 100, false); NEAR(a.y, 0, 1e-9); }   // inherit: relative velocity 0
    // range band: fast / small / big
    { DfBand b = df_band_pick(false, true, 250, 450, 150, 350, 120, 250); NEAR(b.lo, 120, 1e-12); NEAR(b.hi, 250, 1e-12);
      b = df_band_pick(true, true, 250, 450, 150, 350, 120, 250); NEAR(b.lo, 120, 1e-12); NEAR(b.hi, 250, 1e-12);   // fast wins over big
      b = df_band_pick(false, false, 250, 450, 150, 350, 120, 250); NEAR(b.lo, 150, 1e-12); NEAR(b.hi, 350, 1e-12);
      b = df_band_pick(true, false, 250, 450, 150, 350, 120, 250); NEAR(b.lo, 250, 1e-12); NEAR(b.hi, 450, 1e-12); }
    // the fast band drives the throttle: 300 m forward, 130 m holds, 100 m reverses
    CHECK(df_range_thr(300, 120, 250, 10) > 0); CHECK(df_range_thr(130, 120, 250, 10) == 0); CHECK(df_range_thr(100, 120, 250, 10) < 0);
    // reach
    NEAR(df_reach_for(true, 300), 300, 1e-12); NEAR(df_reach_for(false, 300), 700, 1e-12); NEAR(df_reach_for(true), 600, 1e-12); NEAR(df_reach_for(true, 150), 150, 1e-12);
    // fast fire gate: raw only, no widening; hysteresis; reach
    CHECK(df_fire_decide_fast(true, false, 5.0, 200, 5.0, 300)); CHECK(!df_fire_decide_fast(true, false, 5.1, 200, 5.0, 300));
    CHECK(!df_fire_decide_fast(true, false, 7.0, 200, 5.0, 300));   // 1.5*gate would have opened it before
    CHECK(df_fire_decide_fast(true, true, 9.0, 200, 5.0, 300)); CHECK(!df_fire_decide_fast(true, true, 10.0, 200, 5.0, 300));
    CHECK(!df_fire_decide_fast(true, false, 1.0, 301, 5.0, 300)); CHECK(df_fire_decide_fast(true, false, 1.0, 300, 5.0, 300));
    CHECK(!df_fire_decide_fast(false, true, 1.0, 100, 5.0, 300));
    // slow decide still opens on the lead error alone
    CHECK(df_fire_decide(true, false, 1.0, 30.0, 50, false, 300, 4.0, 5.0, 700, false));
    // turn rate
    NEAR(df_turn_dps(CbV3{1, 0, 0}, CbV3{0, 1, 0}, 0.25), 360.0, 1e-6); NEAR(df_turn_dps(CbV3{1, 0, 0}, CbV3{1, 0, 0}, 0.25), 0.0, 1e-6); NEAR(df_turn_dps(Z, CbV3{1, 0, 0}, 0.25), 0.0, 1e-12); NEAR(df_turn_dps(CbV3{1, 0, 0}, CbV3{0, 1, 0}, 0.0), 0.0, 1e-12);
    // toy fight: dasher 178 / 283 m/s (2.5 s cycle each), direction re-drawn every 0.24 s (the logged dasher turns fully every sample; with a 1 s hold the lead would win, 9 vs 18 deg), escort at rest, target kept within 400 m; raw aim error <= lead aim error
    { const double dt = 0.02; const int N = 3000; std::vector<CbV3> pos, vel; unsigned rs = 12345u; CbV3 p{300, 0, 0}, v{};
      for (int i = 0; i < N; ++i)
      {
          const double t = i * dt;
          if (i % 12 == 0) { const double a = fa_rng(rs) * 6.283185307, e = (fa_rng(rs) - 0.5) * 1.0; const double sp = std::fmod(t, 5.0) < 2.5 ? 178.0 : 283.0; v = CbV3{sp * std::cos(e) * std::cos(a), sp * std::cos(e) * std::sin(a), sp * std::sin(e)}; }
          p = cb_add(p, cb_mul(v, dt)); if (cb_len(p) > 400.0) p = cb_mul(cb_unit(p), 400.0); pos.push_back(p); vel.push_back(v);
      }
      double eraw = 0, elead = 0; int n = 0;
      for (int i = 0; i + 100 < N; i += 10)
      {
          const CbV3 rel = pos[i];
          eraw += fa_err(rel, rel, pos, i * dt, dt); elead += fa_err(rel, lead_point(rel, vel[i], Z, 400, false, 0.7), pos, i * dt, dt); ++n;
      }
      eraw /= n; elead /= n; std::printf("toy dasher: mean aim error raw %.1f deg, lead %.1f deg\n", eraw, elead);
      CHECK(n > 100); CHECK(eraw <= elead); }
    // toy slow target: 40 m/s, direction changes every 6 s, inside the 280 m cap: lead error < raw error
    { const double dt = 0.02; const int N = 3000; std::vector<CbV3> pos, vel; CbV3 p{150, 0, 0}, v{0, 40, 0};
      for (int i = 0; i < N; ++i) { if (i % 300 == 0) v = CbV3{40 * std::cos(i * 0.01), 40 * std::sin(i * 0.01), 0}; p = cb_add(p, cb_mul(v, dt)); if (cb_len(p) > 270.0) p = cb_mul(cb_unit(p), 270.0); pos.push_back(p); vel.push_back(v); }
      double eraw = 0, elead = 0; int n = 0;
      for (int i = 0; i + 100 < N; i += 10)
      {
          const CbV3 rel = pos[i]; double dd = 0;
          const CbV3 a = df_aim_point(rel, vel[i], Z, 400, false, 0.7, 100, df_fast(cb_len(vel[i]), false, 100), &dd);
          eraw += fa_err(rel, rel, pos, i * dt, dt); elead += fa_err(rel, a, pos, i * dt, dt); ++n;
      }
      eraw /= n; elead /= n;
      std::printf("toy slow: mean aim error raw %.2f deg, lead %.2f deg\n", eraw, elead);
      CHECK(n > 100); CHECK(elead < eraw); }
}

// ---- pass 14: approach at any angle, distance-scaled fire gate, anti-circle strafe, validated velocity, frozen escalation, front-first pick ----
static void t_pass14()
{
    const double lo = 200, hi = 300;
    // thrust: forward at any nose angle beyond 1.1*hi (never 0), scaled by distance, >= 4 beyond 0.9*reach
    const double angs[] = {0, 22, 45, 90, 180};
    for (double a : angs) { CHECK(df_fight_thr2(400, a, lo, hi, 10, 300, true) == 10); CHECK(df_fight_thr2(331, a, lo, hi, 10, 300, true) >= 4); }
    CHECK(df_fight_thr2(310, 90, lo, hi, 10, 300, true) >= 4);    // pass 15: past the fire reach (300) the nose is not required (was 0 inside the 10% margin)
    CHECK(df_fight_thr2(310, 10, lo, hi, 10, 300, true) > 0);
    CHECK(df_fight_thr2(500, 180, 250, 450, 10, 700, false) == df_range_thr(500, 250, 450, 10));   // slow, 50 m over, below 0.9*reach: pure scaling
    CHECK(df_fight_thr2(640, 90, 250, 450, 10, 700, false) >= 4);
    CHECK(df_fight_thr2(460, 90, 250, 450, 10, 700, false) == 0);   // 10 m over hi: still inside the margin, nose off
    CHECK(df_fight_thr2(250, 0, lo, hi, 10, 300, true) == 0);      // in band
    // reverse: capped at -2, none vs a fast target at d >= 60
    CHECK(df_fight_thr2(100, 0, 250, 450, 10, 700, false) == -2);
    CHECK(df_fight_thr2(240, 0, 250, 450, 10, 700, false) == -1);
    CHECK(df_fight_thr2(150, 0, lo, hi, 10, 300, true) < 0);   // pass 16: the no-reverse-vs-fast exception is gone
    CHECK(df_fight_thr2(60, 0, lo, hi, 10, 300, true) < 0);    // pass 16: same
    CHECK(df_fight_thr2(40, 0, lo, hi, 10, 300, true) == -2);
    // line-of-fire hold: throttle from the approach point; stuck after 3 s at ~0 speed with the nose off it
    CHECK(df_los_thr(50, 0, 10) == 0);             // inside LOS_ARRIVE_M
    CHECK(df_los_thr(400, 60, 10) == 0);           // nose 60 deg off the point: turn first
    CHECK(df_los_thr(400, 0, 10) == 5);            // 1 + 400/100
    CHECK(df_los_thr(2000, 10, 10) == 10);         // cap
    double acc = 0.0;
    for (int i = 0; i < 6; ++i) CHECK(!df_los_stuck(acc, 0.0, 90, 0.5));   // 3.0 s: not yet
    CHECK(df_los_stuck(acc, 0.0, 90, 0.5));        // 3.5 s: stuck, acc reset
    CHECK(acc == 0.0);
    acc = 2.0; CHECK(!df_los_stuck(acc, 5.0, 90, 0.5) && acc == 0.0);   // moving: reset
    acc = 2.0; CHECK(!df_los_stuck(acc, 0.0, 10, 0.5) && acc == 0.0);   // nose on the point: reset
    // fire gate by distance
    NEAR(df_fire_gate_dist(60, true, 4, 10, 12), 11.31, 0.05);     // fast, 60 m: 10..12 deg
    CHECK(df_fire_gate_dist(60, true, 4, 10, 12) >= 10.0 && df_fire_gate_dist(60, true, 4, 10, 12) <= 12.0);
    NEAR(df_fire_gate_dist(400, false, 4, 10, 12), 4.0, 1e-9);     // slow far: the base gate
    NEAR(df_fire_gate_dist(150, false, 4, 10, 12), 10.0, 1e-9);    // close: spray
    NEAR(df_fire_gate_dist(400, true, 4, 10, 12), 10.0, 1e-9);     // fast far: spray
    NEAR(df_fire_gate_dist(250, false, 4, 10, 12), 4.0, 1e-9);
    NEAR(df_fire_gate_dist(300, false, 4, 10, 60), 11.31, 0.05);   // big target radius widens the far gate
    NEAR(df_fire_gate_dist(10, false, 4, 10, 12), 12.0, 1e-9);     // radius term capped at 12
    // fire decision: lead error only (never the raw angle)
    CHECK(!df_fire_decide2(true, false, 50, 3, 400, 4, 700, false));   // raw small, lead large (stale velocity): no fire
    CHECK(df_fire_decide2(true, false, 3, 50, 400, 4, 700, false));   // lead small, raw large: fires
    CHECK(!df_fire_decide2(true, false, 50, 50, 400, 4, 700, false));
    CHECK(!df_fire_decide2(true, false, 50, 5.5, 400, 4, 700, false));   // raw 1.5 * gate does not open it
    CHECK(df_fire_decide2(true, true, 4.8, 50, 400, 4, 700, false));    // hysteresis: firing, lead 1.2 * gate < 1.3 * gate (was 2x)
    CHECK(!df_fire_decide2(true, true, 5.6, 0, 400, 4, 700, false));    // lead 1.4 * gate >= 1.3 * gate: drops even on a dead-on raw
    CHECK(df_fire_decide2(true, false, 3, 5, 250, 4, 300, true));   // fast: raw gate 1.0, lead 3 <= 4 opens
    CHECK(!df_fire_decide2(true, false, 50, 5, 250, 4, 300, true));
    CHECK(!df_fire_decide2(true, false, 1, 1, 350, 4, 300, true));       // beyond reach
    CHECK(!df_fire_decide2(false, false, 1, 1, 100, 4, 700, false));
    // strafe against the tangential velocity
    const CbV3 R{0, 1, 0}, U{0, 0, 1}, rel{1000, 0, 0};
    CHECK(df_strafe_against(rel, CbV3{0, 10, 0}, R, U).r == -1);
    CHECK(df_strafe_against(rel, CbV3{0, -10, 0}, R, U).r == 1);
    CHECK(df_strafe_against(rel, CbV3{0, 0, 5}, R, U).u == -1);
    CHECK(df_strafe_against(rel, CbV3{0, 0, -5}, R, U).u == 1);
    CHECK(df_strafe_against(rel, CbV3{80, 0, 0}, R, U).r == 0);     // radial velocity is not tangential
    CHECK(df_strafe_against(rel, CbV3{0, 0.5, 0}, R, U).r == 0);
    CHECK(df_strafe_against(CbV3{}, CbV3{0, 10, 0}, R, U).r == 0);
    CHECK(df_strafe_against(rel, CbV3{80, 10, 0}, R, U).r == -1);
    // velocity validation
    { const DfVelV v = df_vel_validate(CbV3{33, 0, 0}, true, CbV3{0.5, 0, 0}, true); CHECK(v.src == 2 && !v.agree && cb_len(v.v) == 0.0); }   // parked: stale 33 m/s
    { const DfVelV v = df_vel_validate(CbV3{30, 0, 0}, true, CbV3{28, 0, 0}, true); CHECK(v.src == 0 && v.agree && v.v.x == 30); }
    { const DfVelV v = df_vel_validate(CbV3{33, 0, 0}, true, CbV3{0, 40, 0}, true); CHECK(v.src == 1 && !v.agree && v.v.y == 40); }
    { const DfVelV v = df_vel_validate(CbV3{33, 0, 0}, true, CbV3{}, false); CHECK(v.src == 0 && v.v.x == 33); }   // no measurement yet
    { const DfVelV v = df_vel_validate(CbV3{}, false, CbV3{0, 50, 0}, true); CHECK(v.src == 1 && v.v.y == 50); }
    { const DfVelV v = df_vel_validate(CbV3{12, 0, 0}, true, CbV3{5, 0, 0}, true); CHECK(v.src == 1 && !v.agree && v.v.x == 5); }   // was src 0 (within 10 m/s); now 7 m/s > 35% of 12: measured
    { const DfVelV v = df_vel_validate(CbV3{139, 0, 0}, true, CbV3{60, 0, 0}, true); CHECK(v.src == 1 && !v.agree && v.v.x == 60); }   // NEW: cached 139 vs measured 60 -> measured
    // probe helpers
    NEAR(df_ang_rate_dps(CbV3{100, 0, 0}, CbV3{100, 10, 0}, 0.5), 11.42, 0.05);
    CHECK(df_ang_rate_dps(CbV3{100, 0, 0}, CbV3{100, 10, 0}, 0.0) == 0.0);
    CHECK(df_ang_rate_dps(CbV3{}, CbV3{100, 10, 0}, 0.5) == 0.0);
    CHECK(df_outpaced(61, 60) && !df_outpaced(60, 60) && !df_outpaced(10, 60));
    // frozen escalation: restart, restart, blacklist (3rd within 20 s); no lead-off step
    CHECK(df_frozen_escalate(1, 0) == DFZ_RESTART);
    CHECK(df_frozen_escalate(2, 5) == DFZ_RESTART);
    CHECK(df_frozen_escalate(2, 11) == DFZ_RESTART);
    CHECK(df_frozen_escalate(3, 15) == DFZ_BLACKLIST);
    CHECK(df_frozen_escalate(3, 25) == DFZ_RESTART);
    { double b = 1e9, t = 0; CHECK(!df_stuck_update(b, t, 30, true, 1.0, 2.0, 3.0)); CHECK(!df_stuck_update(b, t, 30, true, 1.0, 2.0, 3.0)); CHECK(!df_stuck_update(b, t, 30, true, 1.0, 2.0, 3.0)); CHECK(!df_stuck_update(b, t, 30, true, 1.0, 2.0, 3.0)); CHECK(df_stuck_update(b, t, 30, true, 1.0, 2.0, 3.0)); }   // 3 s limit (rotating but not improving)
    { double b = 1e9, t = 0; for (int i = 0; i < 10; ++i) CHECK(!df_stuck_update(b, t, 30 - 3 * i, true, 1.0, 2.0, 3.0)); }   // improving: never
    // front-first pick: within 20% of the nearest, the one nearest the nose; ang 0 = ignore; current kept; blacklist respected
    {
        std::vector<DfThreat> th{DfThreat{1, 100, 100, CbV3{}, 30, true, false, 60}, DfThreat{2, 115, 115, CbV3{}, 30, true, false, 5}, DfThreat{3, 130, 130, CbV3{}, 30, true, false, 1}};
        CHECK(df_pick_nearest(th, -1, {}, 1e9) == 2);              // 3 is beyond 120 m
        CHECK(df_pick_nearest(th, 1, {}, 1e9) == 1);               // current kept
        CHECK(df_pick_nearest(th, -1, {2}, 1e9) == 1);
        th[0].ang_deg = 0; th[1].ang_deg = 0; th[2].ang_deg = 0;
        CHECK(df_pick_nearest(th, -1, {}, 1e9) == 1);              // no angles: nearest
    }
    CHECK(DF_FAST_LO_M == 100.0 && DF_FAST_HI_M == 400.0);   // pass 16: fast band default 250/350 (too close and the enemy flies away)
}

// pass 15: damage-based hit estimate, closing thrust, strafe pause, bullet radius, no velocity inheritance
static void t_pass15()
{
    // hull drops: positive only, no previous = 0
    CHECK(df_hull_drop(true, 30, 28) == 2); CHECK(df_hull_drop(true, 28, 30) == 0); CHECK(df_hull_drop(true, 30, 30) == 0);
    CHECK(df_hull_drop(false, 30, 10) == 0); CHECK(df_hull_drop(true, 4, 0) == 4);   // kill drop to 0 counts
    { double dmg = 0; int h[] = {30, 28, 28, 30, 26, 0}; for (int i = 1; i < 6; ++i) dmg += df_hull_drop(true, h[i - 1], h[i]); NEAR(dmg, 2 + 4 + 26, 1e-9); }   // increases ignored
    { double dmg = 0; int h = 30; while (h > 0) { const int n = std::max(0, h - 2); dmg += df_hull_drop(true, h, n); h = n; } NEAR(df_est_hits(dmg, 2), 15.0, 1e-9); }   // 30-hull kill = 15 hits
    NEAR(df_est_hits(50, 2), 25.0, 1e-9); NEAR(df_est_hits(10, 0), 0.0, 1e-9); NEAR(df_est_hits(9, 3), 3.0, 1e-9);
    NEAR(df_est_shots(1.0, 7), 31.36, 1e-9); NEAR(df_est_shots(10.0, 1), 44.8, 1e-9); NEAR(df_est_shots(2.0, 0), 8.96, 1e-9); NEAR(df_est_shots(0.0, 7), 0.0, 1e-9);
    NEAR(df_acc_pct(15, 120), 12.5, 1e-9); NEAR(df_acc_pct(1, 0.5), 0.0, 1e-9); NEAR(df_acc_pct(30, 60), 50.0, 1e-9);
    // thrust while closing
    const double lo = 200, hi = 300;
    CHECK(df_fight_thr2(305, 90, lo, hi, 10, 300, true) >= 4);               // just past reach, nose 90 off: thrust anyway
    CHECK(df_fight_thr2(301, 180, lo, hi, 10, 300, true) >= 4);
    CHECK(df_fight_thr2(400, 120, lo, hi, 10, 300, true) == 10);             // reach + 100: cap
    CHECK(df_fight_thr2(500, 0, lo, hi, 10, 300, true) == 10);
    CHECK(df_fight_thr2(350, 90, lo, hi, 10, 300, true) > df_fight_thr2(310, 90, lo, hi, 10, 300, true));   // grows with (d - reach)
    CHECK(df_fight_thr2(330, 90, lo, hi, 10, 300, true) <= 10);
    CHECK(df_fight_thr2(800, 90, 250, 450, 10, 700, false) >= 4 && df_fight_thr2(800, 90, 250, 450, 10, 700, false) <= 10);
    CHECK(df_fight_thr2(800, 90, 250, 450, 10, 700, false) == 10);           // reach + 100
    CHECK(df_fight_thr2(710, 90, 250, 450, 10, 700, false) >= 4);
    CHECK(df_fight_thr2(660, 0, 250, 450, 10, 700, false) >= 4);             // > 0.9 reach: at least 4
    CHECK(df_fight_thr2(300, 0, lo, hi, 10, 300, true) == 0);                // at reach, in band
    CHECK(df_fight_thr2(305, 90, lo, hi, 3, 300, true) <= 3);                // never above the cap
    // strafe paused while closing
    CHECK(df_strafe_paused(301, 300)); CHECK(!df_strafe_paused(300, 300)); CHECK(!df_strafe_paused(100, 300)); CHECK(df_strafe_paused(701, 700));
    // bullet radius in the gate
    NEAR(df_eff_radius(12, 2), 14.0, 1e-9); NEAR(df_eff_radius(12, 0), 12.0, 1e-9);
    CHECK(df_fire_gate_dist(150, false, 4, 5, df_eff_radius(12, 2)) >= df_fire_gate_dist(150, false, 4, 5, 12));
    CHECK(df_fire_gate_dist(500, false, 4, 10, df_eff_radius(60, 10)) > df_fire_gate_dist(500, false, 4, 10, 60));
    NEAR(df_fire_gate_dist(300, false, 4, 10, df_eff_radius(56, 4)), df_fire_gate_dist(300, false, 4, 10, 60), 1e-9);
    NEAR(df_fire_gate_dist(400, false, 4, 10, df_eff_radius(12, 2)), 4.0, 1e-9);
    // game fact: bullets do not inherit ship velocity. inherit=0: lead independent of the own velocity; inherit=1: it differs
    {
        const CbV3 rel{300, 0, 0}, vt{0, 20, 0}, v0{0, 0, 0}, v100{0, 100, 0};
        const CbV3 a = df_aim_point(rel, vt, v0, 400, false, 2.0, 500, false), b = df_aim_point(rel, vt, v100, 400, false, 2.0, 500, false);
        NEAR(a.x, b.x, 1e-12); NEAR(a.y, b.y, 1e-12); NEAR(a.z, b.z, 1e-12);
        CHECK(a.y > 0.0);                                                    // still leads the target velocity
        const CbV3 c = df_aim_point(rel, vt, v0, 400, true, 2.0, 500, false), d = df_aim_point(rel, vt, v100, 400, true, 2.0, 500, false);
        CHECK(std::fabs(c.y - d.y) > 1e-6);
        const CbV3 e = lead_point(rel, vt, v0, 400, false), f = lead_point(rel, vt, v100, 400, false);
        NEAR(e.y, f.y, 1e-12);
    }
}

// pass 16: enemy motion model, lead on dashers, head-on, aim error, min distance, fire independent of movement
static void t_pass16()
{
    const CbV3 Z{0, 0, 0};
    // ---- enemy_predict ----
    {   // attack straight at its target: model direction * speed (measured agrees)
        DfMotion mo; mo.have = true; mo.task = 4; mo.attack_mps = 179; mo.fatigue = 0; mo.fatigue_frames = 210; mo.loc_ok = true; mo.loc_rel = Z;
        const CbV3 rel{300, 0, 0};
        DfPred p = enemy_predict(rel, CbV3{-150, 5, 0}, true, CbV3{-160, 0, 0}, true, &mo);
        CHECK(p.src == DFPS_MODEL); CHECK(p.straight); NEAR(p.v.x, -std::sqrt(22525.0), 1e-6); NEAR(p.v.y, 0.0, 1e-9); NEAR(p.v.z, 0.0, 1e-9); NEAR(p.cap_s, DF_LEAD_T_MAX_S, 1e-12);   // was -160 (max of measured/cached): measured speed |(-150,5,0)| wins
        { DfMotion m3 = mo; m3.attack_mps = 87; p = enemy_predict(rel, CbV3{-60, 0, 0}, true, CbV3{-139, 0, 0}, true, &m3); CHECK(p.src == DFPS_MODEL); NEAR(cb_len(p.v), 60.0, 1e-9); }   // NEW: measured 60, cached 139, attack 87 -> 60 (was 87)
        p = enemy_predict(rel, CbV3{-300, 0, 0}, true, CbV3{-300, 0, 0}, true, &mo);   // speed capped at the attack speed
        CHECK(p.src == DFPS_MODEL); NEAR(cb_len(p.v), 179.0, 1e-9);
        p = enemy_predict(rel, CbV3{0, 100, 0}, true, CbV3{-160, 0, 0}, true, &mo);    // measured flies sideways: disagrees, measured wins
        CHECK(p.src == DFPS_MEAS); NEAR(p.v.y, 100.0, 1e-9); NEAR(p.v.x, 0.0, 1e-9);
        p = enemy_predict(rel, CbV3{-100, 90, 0}, true, CbV3{-100, 90, 0}, true, &mo); // 42 deg off the model direction: measured
        CHECK(p.src != DFPS_MODEL); NEAR(p.v.y, 90.0, 1e-9);
        p = enemy_predict(rel, CbV3{-20, 0, 0}, true, CbV3{-20, 0, 0}, true, &mo);     // slower than 25 m/s: no model
        CHECK(p.src != DFPS_MODEL);
        p = enemy_predict(rel, Z, false, CbV3{-150, 0, 0}, true, &mo);                 // no measurement yet: model from the cached speed
        CHECK(p.src == DFPS_MODEL); NEAR(p.v.x, -150.0, 1e-9);
        p = enemy_predict(rel, Z, false, Z, false, &mo);                               // nothing known
        CHECK(p.src != DFPS_MODEL); NEAR(cb_len(p.v), 0.0, 1e-12);
        p = enemy_predict(rel, CbV3{-150, 0, 0}, true, CbV3{-150, 0, 0}, true, &mo, 0.2);   // cap knob below 0.3 stays
        CHECK(p.straight); NEAR(p.cap_s, 0.2, 1e-12);
        DfMotion m2 = mo; m2.task = 2; p = enemy_predict(rel, CbV3{-150, 0, 0}, true, CbV3{-150, 0, 0}, true, &m2);   // task 2: no model
        CHECK(p.src == DFPS_CACHED && p.straight);
        m2 = mo; m2.loc_ok = false; p = enemy_predict(rel, CbV3{-150, 0, 0}, true, CbV3{-150, 0, 0}, true, &m2);   // no target location: no model
        CHECK(p.src == DFPS_CACHED);
        m2 = mo; m2.attack_mps = 0; p = enemy_predict(rel, CbV3{-150, 0, 0}, true, CbV3{-150, 0, 0}, true, &m2);
        CHECK(p.src == DFPS_CACHED);
        m2 = mo; m2.loc_rel = rel; p = enemy_predict(rel, CbV3{-150, 0, 0}, true, CbV3{-150, 0, 0}, true, &m2);   // already at its target: no direction
        CHECK(p.src != DFPS_MODEL);
    }
    {   // fatigue / fly-away / avoid: not straight, short lead cap, no model
        DfMotion mo; mo.have = true; mo.task = 4; mo.attack_mps = 179; mo.fatigue = 210; mo.fatigue_frames = 210; mo.loc_ok = true; mo.loc_rel = Z;
        const CbV3 rel{300, 0, 0}, vm{-150, 0, 0};
        DfPred p = enemy_predict(rel, vm, true, vm, true, &mo);
        CHECK(!p.straight); NEAR(p.cap_s, DF_LEAD_T_MAX_S, 1e-12); CHECK(p.src != DFPS_MODEL); CHECK(df_motion_turning(mo));
        p = enemy_predict(rel, vm, true, vm, true, &mo, 3.0); NEAR(p.cap_s, 3.0, 1e-12);
        mo.fatigue = 100; p = enemy_predict(rel, vm, true, vm, true, &mo);
        CHECK(p.straight && p.src == DFPS_MODEL); CHECK(!df_motion_turning(mo));
        mo.flyaway = 30; p = enemy_predict(rel, vm, true, vm, true, &mo); CHECK(!p.straight && p.src != DFPS_MODEL);
        mo.flyaway = 0; mo.avoid = 5; p = enemy_predict(rel, vm, true, vm, true, &mo); CHECK(!p.straight); NEAR(p.cap_s, 0.0, 1e-12);
        mo.avoid = 0; mo.fatigue = 300; p = enemy_predict(rel, vm, true, vm, true, &mo); CHECK(!p.straight);   // over the limit counts
        p = enemy_predict(rel, vm, true, vm, true, &mo, 0.2); NEAR(p.cap_s, 0.2, 1e-12);
        p = enemy_predict(rel, CbV3{0.5, 0, 0}, true, CbV3{-150, 0, 0}, true, &mo);   // parked (stale cached): predictable, zero
        CHECK(p.straight && p.src == DFPS_ZERO); NEAR(cb_len(p.v), 0.0, 1e-12);
        mo.fatigue_frames = 0; mo.fatigue = 0; p = enemy_predict(rel, vm, true, vm, true, &mo); CHECK(p.straight);   // limit unknown: not fatigued
    }
    {   // parked / no motion data: the measured-velocity model as before
        const CbV3 rel{300, 0, 0};
        DfPred p = enemy_predict(rel, CbV3{1, 0, 0}, true, CbV3{33, 0, 0}, true, nullptr);
        CHECK(p.src == DFPS_ZERO && cb_len(p.v) == 0.0 && p.straight);
        p = enemy_predict(rel, CbV3{0, 40, 0}, true, CbV3{0, 42, 0}, true, nullptr); CHECK(p.src == DFPS_CACHED && p.v.y == 42 && p.straight);
        p = enemy_predict(rel, CbV3{0, 40, 0}, true, CbV3{33, 0, 0}, true, nullptr); CHECK(p.src == DFPS_MEAS && p.v.y == 40);
        DfMotion none; p = enemy_predict(rel, CbV3{0, 40, 0}, true, CbV3{0, 42, 0}, true, &none); CHECK(p.src == DFPS_CACHED && p.straight);
    }
    // ---- lead solver on a dasher ----
    {   // constant-velocity dasher 179 m/s crossing at 200 m: the aim point is the analytic intercept
        const CbV3 rel{200, 0, 0}, v{0, 179, 0};
        const double b = 400.0, tA = 200.0 / std::sqrt(b * b - 179.0 * 179.0);
        double t = 0; const CbV3 a = df_aim_point(rel, v, Z, 400, false, 0.7, 100, true, &t);
        NEAR(a.x, 200.0, 1e-6); NEAR(a.y, 179.0 * tA, 1.0); NEAR(t, tA, 0.005); CHECK(a.y > 50.0);
        NEAR(cb_len(cb_sub(a, cb_add(rel, cb_mul(v, t)))), 0.0, 1e-6);
        NEAR(cb_len(a) / 400.0, t, 0.003);   // the bullet reaches the intercept at t
    }
    {   // through the model: the dasher flies at its target at (200, 1000, 0)
        DfMotion mo; mo.have = true; mo.task = 4; mo.attack_mps = 179; mo.fatigue_frames = 210; mo.loc_ok = true; mo.loc_rel = CbV3{200, 1000, 0};
        const CbV3 rel{200, 0, 0};
        const DfPred p = enemy_predict(rel, CbV3{2, 170, 0}, true, CbV3{0, 175, 0}, true, &mo);
        const double vy = std::sqrt(28904.0);   // measured |(2,170,0)| wins over cached 175 (was 175)
        CHECK(p.src == DFPS_MODEL); NEAR(p.v.y, vy, 1e-9); NEAR(p.v.x, 0.0, 1e-9);
        double t = 0; const CbV3 a = df_aim_point(rel, p.v, Z, 400, false, p.cap_s, 100, true, &t);
        const double tA = 200.0 / std::sqrt(400.0 * 400.0 - vy * vy);
        NEAR(a.y, vy * tA, 1.0); NEAR(t, tA, 0.005);
    }
    {   // no raw policy: fast, over vmax and beyond the cap all lead (flight time clamped to the cap)
        double t = 0; CbV3 a = df_aim_point(CbV3{250, 30, -20}, CbV3{0, 283, 0}, Z, 400, false, 0.7, 100, true, &t);
        CHECK(a.y > 30.0 + 100.0); CHECK(t > 0.5 && t <= 0.7 + 1e-12);
        a = df_aim_point(CbV3{200, 0, 0}, CbV3{0, 150, 0}, Z, 400, false, 0.7, 100, false); CHECK(a.y > 40.0);   // |v| over vmax
        a = df_aim_point(CbV3{400, 0, 0}, CbV3{0, 40, 0}, Z, 400, false, 0.7, 100, false, &t); NEAR(a.y, 28.0, 1e-9); NEAR(t, 0.7, 1e-12);   // beyond the cap: partial lead
        a = df_aim_point(CbV3{200, 0, 0}, CbV3{0, 60, 0}, Z, 400, false, 0.7, 100, true); CHECK(a.y > 10.0);   // fast flag with a slow speed: led
        a = df_aim_point(CbV3{200, 0, 0}, CbV3{0, 179, 0}, Z, 400, false, 0.3, 100, true, &t); NEAR(t, 0.3, 1e-12); NEAR(a.y, 179 * 0.3, 1e-9);   // turning cap 0.3 s
        a = df_aim_point(Z, CbV3{0, 179, 0}, Z, 400, false, 0.7, 100, true); NEAR(cb_len(a), 0.0, 1e-12);
    }
    // ---- head-on ----
    CHECK(df_headon(CbV3{300, 0, 0}, CbV3{-150, 0, 0}));
    CHECK(df_headon(CbV3{300, 0, 0}, CbV3{-150, 20, 0}));        // 7.6 deg
    CHECK(!df_headon(CbV3{300, 0, 0}, CbV3{-150, 40, 0}));       // 14.9 deg
    CHECK(!df_headon(CbV3{300, 0, 0}, CbV3{-20, 0, 0}));         // too slow
    CHECK(!df_headon(CbV3{300, 0, 0}, CbV3{150, 0, 0}));         // flying away
    CHECK(!df_headon(CbV3{300, 0, 0}, CbV3{0, 150, 0}));         // crossing
    CHECK(!df_headon(Z, CbV3{-150, 0, 0}));
    CHECK(df_headon(CbV3{0, 0, -500}, CbV3{0, 5, 150}));         // any axis
    {   // head-on: the lead point stays on the line of sight
        const CbV3 a = df_aim_point(CbV3{300, 0, 0}, CbV3{-150, 0, 0}, Z, 400, false, 0.7, 100, true);
        NEAR(a.y, 0.0, 1e-9); NEAR(a.z, 0.0, 1e-9); CHECK(a.x < 300.0 && a.x > 100.0);
    }
    // ---- no burst hold (removed): gate passes => fire, weave gate ----
    {
        const double fg = df_fire_gate_dist(310, false, 4.0, 10.0, 14.0);
        CHECK(df_fire_decide2(true, false, 2.0, 3.0, 310, fg, 700, false));   // nothing else (enemy task / fatigue / fly-away / avoid) enters the decision
        CHECK(!df_weave_active(true, 1e9, 4)); CHECK(df_weave_active(true, 2, 4)); CHECK(!df_weave_active(true, 5, 4)); CHECK(df_weave_active(false, 1e9, 4));
        CHECK(df_idle_guard(false, 0, 0, 0, false, 300, 250, 450, false) == DFI_FACE);                   // nothing to do, no recent hit: re-aim, never weave
        CHECK(df_idle_guard(false, 0, 0, 0, false, 500, 250, 450, false) == DFI_FORWARD);
        CHECK(df_idle_guard(false, 0, 0, 0, false, 200, 250, 450, false) == DFI_REVERSE);
        CHECK(df_idle_guard(false, 0, 0, 0, false, 300, 250, 450, true) == DFI_WEAVE);
    }
    // ---- fire never depends on movement / rung ----
    {
        int n = 0, bad = 0;
        for (int rung = 0; rung <= 3; ++rung) for (int thr = -10; thr <= 10; ++thr) for (int st = -1; st <= 1; ++st)
        {
            (void)rung; (void)thr; (void)st;   // df_fire_decide2 has no such inputs: the table proves the call is the same for every state
            const bool in_gate = df_fire_decide2(true, false, 2.0, 3.0, 250, 4.0, 300, false), dead = df_fire_decide2(false, true, 0.0, 0.0, 250, 4.0, 300, false);
            const bool out_gate = df_fire_decide2(true, false, 40.0, 40.0, 250, 4.0, 300, false), far = df_fire_decide2(true, false, 0.0, 0.0, 301, 4.0, 300, false);
            ++n; if (!in_gate || dead || out_gate || far) ++bad;
        }
        CHECK(n == 4 * 21 * 3); CHECK(bad == 0);
    }
    {   // structural: the fire edge and the ladder paths carry no rung / throttle / strafe term
        auto slurp = [](const char* p) { std::string s; FILE* f = std::fopen(p, "rb"); if (!f) return s; char b[4096]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) s.append(b, k); std::fclose(f); return s; };
        const std::string fight = slurp("mods/MSFleet/mb_fight.hpp"), esc = slurp("mods/MSFleet/mb_escort.hpp");
        CHECK(!fight.empty() && !esc.empty());
        const size_t i = fight.find("const bool tok ="); CHECK(i != std::string::npos);
        const std::string line = fight.substr(i, fight.find("\n", i) - i), code = line.substr(0, line.find("//"));
        CHECK(code.find("target >= 0") != std::string::npos); CHECK(code.find("RUNG") == std::string::npos && code.find("pn_drop") == std::string::npos && code.find("rung") == std::string::npos);
        const size_t j = fight.find("const bool gate_yes = df_fire_decide2(");   CHECK(j != std::string::npos);   // the gate term alone, no hold term
        CHECK(fight.find("const bool want = gate_yes && !ffb && !s.los_blk;") != std::string::npos);   // friendly-fire hold and line-of-fire hold are the only terms added to the fire edge
        const std::string wl = fight.substr(j, fight.find("\n", j) - j);
        CHECK(wl.find("thr") == std::string::npos && wl.find("rung") == std::string::npos && wl.find("stf") == std::string::npos && wl.find("facing") == std::string::npos);
        CHECK(esc.find("EVADE: no fire") == std::string::npos); CHECK(esc.find("stop fire, cancel the move") == std::string::npos);
        const size_t k = esc.find("const bool engage_ok ="); CHECK(k != std::string::npos);
        CHECK(esc.substr(k, esc.find("\n", k) - k).find("RUNG_FIGHT") == std::string::npos || esc.substr(k, esc.find("\n", k) - k).find("RUNG_FIGHT") > esc.substr(k, esc.find("\n", k) - k).find("//"));
    }
    {   // structural: the removed burst hold must not come back (only the removal migration may name it)
        auto slurp = [](const char* p) { std::string s; FILE* f = std::fopen(p, "rb"); if (!f) return s; char b[4096]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) s.append(b, k); std::fclose(f); return s; };
        for (const char* f : {"mods/MSFleet/mb_fight.hpp", "mods/MSFleet/mb_defend.hpp", "mods/MSFleet/mb_logic.hpp", "mods/MSFleet/mb_config.hpp", "mods/FleetUI/Scripts/combat_settings.lua"})
        {
            const std::string t = slurp(f); CHECK(!t.empty());
            size_t ls = 0;
            while (ls < t.size())
            {
                size_t nl = t.find('\n', ls); if (nl == std::string::npos) nl = t.size();
                const std::string line = t.substr(ls, nl - ls); ls = nl + 1;
                if (line.find("burst_hold") == std::string::npos) continue;
                const bool ok = std::string(f) == "mods/MSFleet/mb_config.hpp" && line.find("{\"esc_burst_hold\", \"esc_lead_vmax_mps\"") != std::string::npos;   // whitelist: the one-time cleanup of retired keys (now in the userConfig store)
                if (!ok) std::fprintf(stderr, "burst_hold reappeared in %s: %s\n", f, line.c_str());
                CHECK(ok);
            }
        }
    }
    // ---- signed aim error ----
    {
        const CbV3 fw{1, 0, 0}, R{0, 1, 0}, U{0, 0, 1};
        DfAimErr e = df_aim_err(fw, R, U, CbV3{1, 0, 0}); NEAR(e.yaw, 0, 1e-9); NEAR(e.pit, 0, 1e-9);
        const double c10 = std::cos(10 * 3.14159265358979323846 / 180), s10 = std::sin(10 * 3.14159265358979323846 / 180);
        e = df_aim_err(fw, R, U, CbV3{c10, s10, 0}); NEAR(e.yaw, -10.0, 1e-9); NEAR(e.pit, 0, 1e-9);     // lead right of the nose = nose is LEFT of it
        e = df_aim_err(fw, R, U, CbV3{c10, -s10, 0}); NEAR(e.yaw, 10.0, 1e-9);                          // lead left = nose right
        e = df_aim_err(fw, R, U, CbV3{c10, 0, s10}); NEAR(e.pit, -10.0, 1e-9); NEAR(e.yaw, 0, 1e-9);     // lead above = nose below: bullets pass below
        e = df_aim_err(fw, R, U, CbV3{c10, 0, -s10}); NEAR(e.pit, 10.0, 1e-9);
        e = df_aim_err(fw, R, U, CbV3{2 * c10, 2 * s10, 2 * s10}); CHECK(e.yaw < 0 && e.pit < 0);          // length does not matter, both axes
        e = df_aim_err(fw, R, U, Z); NEAR(e.yaw, 0, 1e-12); NEAR(e.pit, 0, 1e-12);
        e = df_aim_err(CbV3{0, 1, 0}, CbV3{-1, 0, 0}, U, CbV3{0, 1, 0}); NEAR(e.yaw, 0, 1e-9);           // other nose axis
        // bias: first sample taken, then an EMA with tau 5 s
        double m = df_bias_ema(0.0, -3.0, 0.1, true); NEAR(m, -3.0, 1e-12);
        for (int i = 0; i < 200; ++i) m = df_bias_ema(m, -3.0, 0.05, false);
        NEAR(m, -3.0, 1e-9);
        m = df_bias_ema(0.0, 10.0, 0.25, false); NEAR(m, 0.5, 1e-12);
        m = df_bias_ema(1.0, 5.0, 9.0, false); NEAR(m, 5.0, 1e-12);                                     // dt past tau: the sample
        double mm = 0; bool first = true; for (int i = 0; i < 400; ++i) { mm = df_bias_ema(mm, i % 2 ? 4.0 : 2.0, 0.05, first); first = false; }
        NEAR(mm, 3.0, 0.2);   // a constant offset around 3 shows up
    }
    // ---- minimum distance ----
    {
        const double lo = 250, hi = 350;
        const double angs[] = {0, 20, 45, 90, 135, 180};
        for (double a : angs)
        {
            CHECK(df_fight_thr2(200, a, lo, hi, 10, 300, false, 250) < 0);
            CHECK(df_fight_thr2(200, a, lo, hi, 10, 300, true, 250) < 0);       // fast circler: reverse too (exception removed)
            CHECK(df_fight_thr2(60, a, lo, hi, 10, 300, true, 250) < 0);
            CHECK(df_fight_thr2(120, a, 150, 300, 10, 300, false, 250) < 0);    // min above the band low edge still wins
        }
        for (double d = 20; d < 250; d += 10) for (double a : angs) { CHECK(df_fight_thr2(d, a, lo, hi, 10, 300, false, 250) <= -1); CHECK(df_fight_thr2(d, a, lo, hi, 10, 300, false, 250) >= -FIGHT_THR_REV_CAP_MIN); }
        CHECK(df_fight_thr2(249, 0, lo, hi, 10, 300, false, 250) == -1);
        CHECK(df_fight_thr2(225, 0, lo, hi, 10, 300, false, 250) == -2);
        CHECK(df_fight_thr2(100, 0, lo, hi, 10, 300, false, 250) == -3);
        CHECK(df_fight_thr2(10, 0, lo, hi, 10, 300, false, 250) == -3);          // capped at -3
        const double ds[] = {250.0, 300.0, 350.0, 500.0, 700.0};
        for (double d : ds) for (double a : angs) CHECK(df_fight_thr2(d, a, lo, hi, 10, 700, false, 250) == df_fight_thr2(d, a, lo, hi, 10, 700, false, 0));   // d >= min unchanged
        CHECK(df_fight_thr2(300, 0, lo, hi, 10, 300, true, 250) == 0);           // in band, no thrust
        CHECK(df_fight_thr2(299, 0, lo, hi, 10, 300, true, 1000) < 0);           // min capped at the fire reach
        CHECK(df_fight_thr2(300, 0, lo, hi, 10, 300, true, 1000) == df_fight_thr2(300, 0, lo, hi, 10, 300, true, 0));
        CHECK(df_fight_thr2(40, 0, 250, 450, 10, 700, false, 0) == -2);          // min 0 = off: old behaviour
        CHECK(df_fight_thr2(150, 0, lo, hi, 10, 300, true, 0) < 0);              // exception gone even without a minimum
    }
    // ---- constants ----
    CHECK(DF_FAST_LO_M == 100.0 && DF_FAST_HI_M == 400.0 && DF_FAST_REACH_M == 600.0);
    CHECK(FIGHT_THR_REV_CAP_MIN == 3 && DF_MODEL_VMIN_MPS == 25.0 && DF_MODEL_ANG_DEG == 35.0 && DF_TURN_CAP_S == 1.5 && DF_HEADON_DEG == 10.0);
}

// captain-first pick (df_captain_list / df_pick_captain) and the df_step captain rule (Stay + Break)
static void t_captain()
{
    const double Z = 3000;
    auto T = [](int id, double dfol, double dself, bool cap, int hull = 1, bool mob = true) { DfThreat t{}; t.id = id; t.d_followed = dfol; t.d_self = dself; t.tgt_cap = cap; t.hull = hull; t.mobile = mob; return t; };
    // list order: d_followed asc, ties lowest id; out of zone / dead / immobile / no tgt_cap never listed
    std::vector<DfThreat> th = {T(5, 900, 0, 1), T(3, 400, 0, 1), T(7, 400, 0, 1), T(9, 100, 0, 0)};
    CHECK(df_captain_list(th, Z) == (std::vector<int>{3, 7, 5}));
    th.push_back(T(8, 3500, 0, 1)); th.push_back(T(6, 200, 0, 1, 0)); th.push_back(T(4, 200, 0, 1, 1, false));
    CHECK(df_captain_list(th, Z) == (std::vector<int>{3, 7, 5}));
    // pick: no current -> front, in list -> sticky, outside list -> preempt
    bool k = true;
    CHECK(df_pick_captain(th, -1, Z, &k) == 3 && !k);
    CHECK(df_pick_captain(th, 5, Z, &k) == 5 && k);
    CHECK(df_pick_captain(th, 9, Z, &k) == 3 && !k);   // 9 shoots something else: preempt
    // id 3 beyond the zone: dropped from the list, focus moves on
    std::vector<DfThreat> th2 = {T(3, 3100, 400, 1), T(7, 400, 0, 1), T(5, 900, 0, 1)};
    CHECK(df_captain_list(th2, Z) == (std::vector<int>{7, 5}));
    CHECK(df_pick_captain(th2, 3, Z, &k) == 7 && !k);
    // empty: no tgt_cap, or all beyond zone -> -1
    CHECK(df_captain_list({T(9, 100, 0, 0)}, Z).empty());
    CHECK(df_pick_captain({T(9, 100, 0, 0)}, -1, Z) == -1);
    CHECK(df_captain_list({T(3, 3100, 0, 1)}, Z).empty());
    CHECK(df_pick_captain({T(3, 3100, 0, 1)}, -1, Z) == -1);
    // df_step Break: current 1 (far, not shooting the captain) preempted by captain attacker 2
    DfIn in = mk({T(1, 2500, 100, 0), T(2, 500, 2000, 1)});
    in.engage_m = Z; in.giveup_m = Z; in.cur_target = 1; in.state = DF_ENGAGE;
    DfOut o = df_step(in);
    CHECK(is(o, DF_ENGAGE, 2, false) && !o.kept && std::strcmp(o.why, "captain_attacker") == 0);
    // df_step Stay: in slot, current 2 is the captain attacker -> kept
    in = mk({T(1, 2500, 100, 0), T(2, 500, 2000, 1)});
    in.engage_m = Z; in.giveup_m = Z; in.cur_target = 2; in.stance = DF_STAY; in.state = DF_INSLOT; in.weapon_range_m = 1000;
    o = df_step(in);
    CHECK(is(o, DF_INSLOT, 2, true) && o.kept);
    // unchanged path: no captain attacker -> nearest as before
    CHECK(is(df_step(mk({{7, 10000, 10000}})), DF_ENGAGE, 7, false));
}

static void t_captain_under_fire()
{
    const double Z = 3000;
    auto T = [](int id, double dfol, double dself, bool cap, int hull = 1, bool mob = true) { DfThreat t{}; t.id = id; t.d_followed = dfol; t.d_self = dself; t.tgt_cap = cap; t.hull = hull; t.mobile = mob; return t; };
    // (a) captain shooters only: alive, mobile, in zone, d_followed asc
    std::vector<DfThreat> a = {T(5, 900, 0, 1), T(3, 400, 0, 1), T(9, 100, 0, 0), T(7, 4000, 0, 1), T(8, 300, 0, 1, 0)};
    std::vector<DfThreat> ao = df_cap_only(a, Z);
    CHECK(ao.size() == 2 && ao[0].id == 3 && ao[1].id == 5);
    // (b) blacklist bypass: captain shooter 41575 on the give-up list stays in df_cap_only, the captain list is empty after the blacklist filter
    std::vector<DfThreat> b = {T(41575, 250, 250, 1, 2), T(77, 1200, 300, 0)};
    std::map<int, double> bl; bl[41575] = 180.0;
    CHECK(df_captain_list(df_black_filter(b, bl, 0.0), Z).empty());
    std::vector<DfThreat> bo = df_cap_only(b, Z);
    CHECK(bo.size() == 1 && bo[0].id == 41575);
    // (c) Break: captain shooter picked from the cap-only list, cur 191110 preempted
    DfIn in = mk(df_cap_only({T(41575, 250, 250, 1, 2)}, Z));
    in.engage_m = Z; in.giveup_m = Z; in.cur_target = 191110; in.state = DF_ENGAGE;
    DfOut o = df_step(in);
    CHECK(is(o, DF_ENGAGE, 41575, false) && std::strcmp(o.why, "captain_attacker") == 0);
    // (d) Break: empty list, cur 191110 in ENGAGE -> RETURN, no target
    in = mk({});
    in.engage_m = Z; in.giveup_m = Z; in.cur_target = 191110; in.state = DF_ENGAGE;
    o = df_step(in);
    CHECK(o.state == DF_RETURN && o.target == -1);
    // (e) Break leash 1200 from the captain: 2100 dropped, 800 kept
    std::vector<DfThreat> e = df_zone_filter({T(1, 2100, 0, 0), T(2, 800, 0, 0)}, 1200);
    CHECK(e.size() == 1 && e[0].id == 2);
}

static void t_lead_always()
{
    // the fire gate uses the lead error only; the lead is never dropped
    CHECK(!df_fire_decide2(true, false, 10, 0, 300, 4, 700, false));
    CHECK(df_fire_decide2(true, false, 3, 40, 300, 4, 700, false));
    CHECK(df_fire_decide2(true, true, 5, 40, 300, 4, 700, false));   // firing, lead 5 < 1.3 * 4 = 5.2
    CHECK(!df_fire_decide2(true, true, 9, 0, 300, 4, 700, false));
    CHECK(!df_fire_decide2(true, false, 3, 3, 701, 4, 700, false));
    CHECK(df_frozen_escalate(1, 0) == DFZ_RESTART);
    CHECK(df_frozen_escalate(2, 5) == DFZ_RESTART);
    CHECK(df_frozen_escalate(3, 15) == DFZ_BLACKLIST);
    CHECK(df_frozen_escalate(3, 25) == DFZ_RESTART);
}

// ---- S3: learned ballistics ladder, closed-form lead with lifetime, reach from speed x lifetime ----
static void t_s3_ballistics()
{
    const CbV3 Z{};
    {   // ladder: fresh measured rate -> LEARNED
        DfBalState st; const DfBallistics r = df_ballistics(true, 25.0, 1.0, true, 6.0, 100.0, 5.0, 148.0, true, st);
        NEAR(r.mps, 150.0, 1e-9); NEAR(r.life_s, 4.0, 1e-9); NEAR(r.range_m, 600.0, 1e-9); NEAR(r.tbs_s, 0.2, 1e-9); NEAR(r.tps, 25.0, 1e-9);
        CHECK(r.src == DFB_LEARNED); NEAR(st.tps_good, 25.0, 1e-12);
    }
    {   // stale measure (30 s > 20 s): last good rate, which is this one
        DfBalState st; const DfBallistics r = df_ballistics(true, 25.0, 30.0, true, 6.0, 100.0, 5.0, 148.0, true, st);
        NEAR(r.mps, 150.0, 1e-9); CHECK(r.src == DFB_LAST_GOOD);
    }
    {   // no measure now, a good rate kept before: last good
        DfBalState st; st.tps_good = 25.0; const DfBallistics r = df_ballistics(false, 0.0, 0.0, true, 6.0, 100.0, 5.0, 148.0, true, st);
        NEAR(r.mps, 150.0, 1e-9); CHECK(r.src == DFB_LAST_GOOD);
    }
    {   // nothing measured: INI rung, range still from speed x lifetime, no bound
        DfBalState st; const DfBallistics r = df_ballistics(false, 0.0, 0.0, true, 6.0, 100.0, 5.0, 148.0, true, st);
        NEAR(r.mps, 148.0, 1e-12); CHECK(r.src == DFB_INI); NEAR(r.life_s, 0.0, 1e-12); NEAR(r.range_m, 600.0, 1e-9); NEAR(r.tbs_s, 0.0, 1e-12);
    }
    {   // no gun: INI, range 0
        DfBalState st; const DfBallistics r = df_ballistics(true, 25.0, 1.0, false, 6.0, 100.0, 5.0, 148.0, true, st);
        NEAR(r.mps, 148.0, 1e-12); CHECK(r.src == DFB_INI); NEAR(r.range_m, 0.0, 1e-12);
    }
    {   // learn off: INI, range 0
        DfBalState st; const DfBallistics r = df_ballistics(true, 25.0, 1.0, true, 6.0, 100.0, 5.0, 148.0, false, st);
        NEAR(r.mps, 148.0, 1e-12); CHECK(r.src == DFB_INI); NEAR(r.range_m, 0.0, 1e-12);
    }
    {   // out-of-band measure (200 > 90): rejected, fresh state -> INI; with a good rate -> last good
        DfBalState st; const DfBallistics r = df_ballistics(true, 200.0, 1.0, true, 6.0, 100.0, 5.0, 148.0, true, st);
        NEAR(r.mps, 148.0, 1e-12); CHECK(r.src == DFB_INI); CHECK(st.tps_good == 0.0);
        DfBalState st2; st2.tps_good = 25.0; const DfBallistics r2 = df_ballistics(true, 200.0, 1.0, true, 6.0, 100.0, 5.0, 148.0, true, st2);
        NEAR(r2.mps, 150.0, 1e-9); CHECK(r2.src == DFB_LAST_GOOD);
    }
    {   // 22.4 tps, 6.6667 m/frame, 90 frames: 149.33 m/s, 4.0179 s lifetime, 600 m range
        DfBalState st; const DfBallistics r = df_ballistics(true, 22.4, 0.0, true, 6.6667, 90.0, 5.0, 148.0, true, st);
        NEAR(r.mps, 149.33, 0.05); NEAR(r.life_s, 4.0179, 1e-3); NEAR(r.range_m, 600.0, 0.01);
    }
    // reach: range + target and bullet radii; no range -> DF_REACH_M
    NEAR(df_reach_learned(600.0, 12.0, 2.0), 614.0, 1e-9); NEAR(df_reach_learned(0.0, 12.0, 2.0), 700.0, 1e-9);
    NEAR(df_reach_for(false, 300.0, 614.0), 614.0, 1e-9); NEAR(df_reach_for(true, 300.0, 614.0), 300.0, 1e-9); NEAR(df_reach_for(true, 700.0, 614.0), 614.0, 1e-9);
    NEAR(df_reach_for(false), 700.0, 1e-9); NEAR(df_reach_for(true), 600.0, 1e-9);
    // shot period: learned TimeBetweenShots, else fallback
    NEAR(df_shot_period_s(0.2), 0.2, 1e-12); NEAR(df_shot_period_s(0.0), 0.223214, 1e-5);
    NEAR(df_est_shots(1.0, 7, 0.2), 35.0, 1e-9);
    // lead solve (closed form, lifetime)
    {   // crossing 450 m at 20 m/s, bullet 150: t = sqrt(202500 / 22100)
        const DfLead L = lead_solve(CbV3{450, 0, 0}, CbV3{0, 20, 0}, Z, 150.0, false, 0.0, 4.0);
        NEAR(L.t, 3.02702, 1e-3); NEAR(L.aim.y, 60.540, 0.01); CHECK(L.ok && !L.beyond);
    }
    { const DfLead L = lead_solve(CbV3{300, 0, 0}, Z, Z, 150.0, false, 0.0, 4.0); NEAR(L.t, 2.0, 1e-9); NEAR(L.aim.x, 300.0, 1e-9); CHECK(L.ok); }
    { const DfLead L = lead_solve(CbV3{600, 0, 0}, Z, Z, 150.0, false, 0.0, 4.0); NEAR(L.t, 4.0, 1e-9); CHECK(L.ok && !L.beyond); }
    { const DfLead L = lead_solve(CbV3{700, 0, 0}, Z, Z, 150.0, false, 0.0, 4.0); NEAR(L.t, 4.0, 1e-9); NEAR(L.aim.x, 700.0, 1e-9); CHECK(!L.ok && L.beyond); }   // was t 700/150 = 4.667; stationary: aim = rel, t = life
    { const DfLead L = lead_solve(CbV3{300, 0, 0}, CbV3{100, 0, 0}, Z, 150.0, false, 0.0, 4.0); NEAR(L.t, 4.0, 1e-9); NEAR(L.aim.x, 700.0, 1e-9); CHECK(!L.ok && L.beyond); }   // was t 6.0: held at life 4 s, aim rel+v*4
    { const DfLead L = lead_solve(CbV3{300, 0, 0}, CbV3{100, 0, 0}, Z, 150.0, false, 0.0, 0.0); NEAR(L.t, 6.0, 1e-6); CHECK(L.ok && !L.beyond); }
    { const DfLead L = lead_solve(CbV3{300, 0, 0}, CbV3{200, 0, 0}, Z, 150.0, false, 0.0, 4.0); CHECK(!L.ok && L.beyond); NEAR(L.t, 2.0, 1e-9); NEAR(L.aim.x, 700.0, 1e-9); NEAR(L.aim.y, 0.0, 1e-9); }   // was aim = rel (300): held at d/bullet = 2 s
    { const DfLead L = lead_solve(CbV3{300, 0, 0}, CbV3{200, 0, 0}, Z, 150.0, false, 0.0, 0.0); CHECK(!L.ok && L.beyond); NEAR(L.t, 2.0, 1e-9); NEAR(L.aim.x, 700.0, 1e-9); }   // no solution, life unknown: same hold
    { const DfLead L = lead_solve(CbV3{300, 0, 0}, CbV3{135, 0, 0}, Z, 150.0, false, 0.0, 0.0); CHECK(L.ok && !L.beyond); NEAR(L.t, 6.0, 1e-9); }   // NEW: solution at 20 s, life unknown -> sanity max 6 s
    { const DfLead L = lead_solve(CbV3{450, 0, 0}, CbV3{0, 20, 0}, Z, 150.0, false, 1.0, 0.0); NEAR(L.t, 1.0, 1e-9); NEAR(L.aim.y, 20.0, 1e-9); CHECK(L.ok); }
    { const DfLead L = lead_solve(CbV3{450, 0, 0}, CbV3{0, 20, 0}, CbV3{0, 20, 0}, 150.0, true, 0.0, 4.0); NEAR(L.t, 3.0, 1e-9); NEAR(L.aim.x, 450.0, 1e-9); NEAR(L.aim.y, 0.0, 1e-9); CHECK(L.ok); }
    { const DfLead L = lead_solve(CbV3{450, 0, 0}, CbV3{0, 20, 0}, Z, 0.0, false, 0.0, 4.0); NEAR(L.t, 0.0, 1e-12); NEAR(L.aim.x, 450.0, 1e-9); CHECK(L.ok); }
    { const DfLead L = lead_solve(CbV3{600, 0, 0}, Z, Z, 150.0, false, 1.0, 4.0); NEAR(L.t, 1.0, 1e-9); CHECK(L.ok && !L.beyond); }   // capped aim (1 s), uncapped flight 4.0 = life: not beyond
    { const DfLead L = lead_solve(CbV3{700, 0, 0}, Z, Z, 150.0, false, 1.0, 4.0); CHECK(!L.ok && L.beyond); }   // uncapped flight 4.67 > life 4.0: beyond even with the cap
    {   // df_aim_point passes the lifetime through and reports beyond
        bool bey = false; double t = 9;
        const CbV3 a = df_aim_point(CbV3{700, 0, 0}, Z, Z, 150.0, false, 0.0, 100.0, false, &t, 4.0, &bey);
        CHECK(bey); NEAR(t, 4.0, 1e-9); NEAR(a.x, 700.0, 1e-9);   // was t 700/150 = 4.667 (life 4 s held)
        bey = true; t = 9; (void)df_aim_point(CbV3{600, 0, 0}, Z, Z, 150.0, false, 0.0, 100.0, false, &t, 4.0, &bey);
        CHECK(!bey); NEAR(t, 4.0, 1e-9);
        bey = true; (void)df_aim_point(CbV3{600, 0, 0}, Z, Z, 150.0, false, 0.0, 100.0, false, nullptr, 0.0, &bey);
        CHECK(!bey);
    }
    // fire reach parameter: default DF_REACH_M, learned value when passed
    { DfIn in{}; CHECK(in.reach_m == DF_REACH_M); }
    CHECK(df_fire_ok(7, 5, 614, 614) && !df_fire_ok(7, 5, 615, 614) && df_fire_ok(7, 5, 700));
    CHECK(!df_fire_ok(7, 5, 650, 614));
    {
        auto T = [](int id, double ds) { DfThreat t{}; t.id = id; t.d_followed = ds; t.d_self = ds; return t; };
        CHECK(df_pick_nearest({T(1, 650), T(2, 600)}, 1, {}, 1e9, nullptr, 800, 6.0, nullptr, 614) == 2);   // cur beyond 614 for > 5 s: the one inside
        CHECK(df_pick_nearest({T(1, 650), T(2, 600)}, 1, {}, 1e9, nullptr, 800, 4.0, nullptr, 614) == 1);   // not for long enough: kept
    }
}

// S7 lead includes the nose turn time. turn_ref = independent small copy of the damped loop (expectations are computed here, not pasted).
static CbV3 turn_ref(CbV3 rel, CbV3 vt, CbV3 vo, double bul, double life, CbV3 fw, double rate, double gate, double* tt_out)
{
    double tt = 0.0, used = 0.0; CbV3 aim = rel;
    for (int i = 0; i < 10; ++i)
    {
        const DfLead L = lead_solve(cb_add(rel, cb_mul(cb_sub(vt, vo), tt)), vt, vo, bul, false, 0.0, life);
        if (!L.ok) break;
        aim = L.aim; used = tt;
        const double tn = df_turn_time(cb_angle_deg(fw, L.aim), rate, gate);
        if (std::fabs(tn - tt) < 1e-3) break;
        tt = i == 0 ? tn : 0.5 * tt + 0.5 * tn;
    }
    if (tt_out) *tt_out = used;
    return aim;
}
// ---- Fleet aim lag / robust turn rate / lead sweep / fire hysteresis 1.3x (expectations computed by hand from the formulas) ----
static void t_aim_lag_sweep()
{
    // df_err_along: along = E.M (unit M), across = E.x*M.y - E.y*M.x
    double a = 0, c = 0;
    df_err_along(-3, 0, 1, 0, &a, &c); NEAR(a, -3, 1e-9); NEAR(c, 0, 1e-9);     // nose behind a lead moving right = lag
    df_err_along(2, 0, 1, 0, &a, &c); NEAR(a, 2, 1e-9); NEAR(c, 0, 1e-9);       // nose ahead = overshoot
    df_err_along(0, 4, 1, 0, &a, &c); NEAR(a, 0, 1e-9); NEAR(c, 0 * 0 - 4 * 1, 1e-9);   // perpendicular: across = -4
    df_err_along(-3, 0, 0, 1, &a, &c); NEAR(a, 0, 1e-9); NEAR(c, -3 * 1 - 0 * 0, 1e-9); // lead moving up, nose left of it: across -3
    df_err_along(3, 4, 0, 0, &a, &c); NEAR(a, 0, 1e-12); NEAR(c, 0, 1e-12);     // no lead motion -> 0, 0
    df_err_along(3, 4, 1e-9, 0, &a, &c); NEAR(a, 0, 1e-12); NEAR(c, 0, 1e-12);

    // DfTurnEst: windowed 75th percentile, capped at 1.3 x median, clamped
    DfTurnEst e;
    NEAR(df_turn_est_rate(e, 35.0), 35, 1e-9);                                  // empty -> init
    for (int i = 0; i < 4; ++i) df_turn_est_push(e, 50, 30);
    NEAR(df_turn_est_rate(e, 35.0), 35, 1e-9);                                  // 4 samples < 5 -> init
    df_turn_est_push(e, 50, 30);
    NEAR(df_turn_est_rate(e, 35.0), 50, 1e-9);                                  // 5 samples of 50 -> 50
    DfTurnEst f;
    for (int i = 0; i < 10; ++i) df_turn_est_push(f, 50, 30);
    NEAR(df_turn_est_rate(f, 35.0), 50, 1e-9);                                  // 10 samples all 50 -> 50
    DfTurnEst g;
    for (int i = 0; i < 12; ++i) df_turn_est_push(g, 40, 30);
    df_turn_est_push(g, 200, 30);
    NEAR(df_turn_est_rate(g, 35.0), 40, 1e-9);                                  // one spike ignored: p75 = 40
    DfTurnEst h;
    for (double v : {20.0, 20.0, 20.0, 100.0, 100.0}) df_turn_est_push(h, v, 30);
    NEAR(df_turn_est_rate(h, 35.0), 1.3 * 20.0, 1e-9);                          // p75 100 capped at 1.3 x median 20 = 26
    DfTurnEst k;
    for (int i = 0; i < 10; ++i) df_turn_est_push(k, 6, 30);
    NEAR(df_turn_est_rate(k, 35.0), 15, 1e-9);                                  // clamp low
    DfTurnEst m;
    for (int i = 0; i < 10; ++i) df_turn_est_push(m, 300, 30);
    NEAR(df_turn_est_rate(m, 35.0), 200, 1e-9);                                 // clamp high
    DfTurnEst n2;
    for (int i = 0; i < 10; ++i) df_turn_est_push(n2, 50, 20);                  // ang not > 20: not pushed
    for (int i = 0; i < 10; ++i) df_turn_est_push(n2, 5, 30);                   // rot not > 5: not pushed
    CHECK(n2.ring.empty());
    NEAR(df_turn_est_rate(n2, 35.0), 35, 1e-9);
    DfTurnEst r;
    for (int i = 0; i < 30; ++i) df_turn_est_push(r, 50, 30);
    CHECK(r.ring.size() == 24);                                                 // ring max 24

    // df_sweep_aim: rel 100, lead 110 (lead - rel = 10 on x), gate 4
    const CbV3 rel{100, 0, 0}, lead{110, 0, 0};
    CbV3 p = df_sweep_aim(rel, rel, 40, 4, 25); NEAR(p.x, 100, 1e-9);           // parked: lead == rel -> unchanged
    p = df_sweep_aim(rel, lead, 3, 4, 25); NEAR(p.x, 110, 1e-9);                // nose within gate: f = 0
    p = df_sweep_aim(rel, lead, 4 + 4 * 4, 4, 25); NEAR(p.x, 112.5, 1e-9);      // nose gate + 4 gate: f = 0.25
    p = df_sweep_aim(rel, lead, 4 + 4 * 4, 4, 0); NEAR(p.x, 110, 1e-9);         // k = 0 -> lead
    p = df_sweep_aim(rel, lead, 4 + 2 * 4, 4, 40); NEAR(p.x, 112, 1e-9);        // nose gate + 2 gate, k 40: f = 0.2
    p = df_sweep_aim(rel, lead, 90, 4, 25); NEAR(p.x, 112.5, 1e-9);             // f capped at k/100

    // df_fire_decide2 hysteresis 1.3 x gate (gate 4 -> 5.2)
    CHECK(df_fire_decide2(true, true, 4.8, 0, 400, 4, 700, false));             // firing, 1.2 x gate: keeps
    CHECK(!df_fire_decide2(true, true, 5.6, 0, 400, 4, 700, false));            // firing, 1.4 x gate: drops
    CHECK(!df_fire_decide2(true, false, 5.0, 0, 400, 4, 700, false));           // not firing: opens only <= gate
    CHECK(df_fire_decide2(true, false, 4.0, 0, 400, 4, 700, false));
}

static void t_turn_lead()
{
    const CbV3 Z{};
    const CbV3 rel{300, 0, 0}, vt{0, 50, 0}, up{0, 1, 0};
    // (a) huge turn rate: same as the plain lead
    { const DfTurnLead t = lead_solve_turn(rel, vt, Z, 150, false, 0, 4, up, true, 1e6, 2); const DfLead L = lead_solve(rel, vt, Z, 150, false, 0, 4);
      NEAR(t.aim.x, L.aim.x, 1e-6); NEAR(t.aim.y, L.aim.y, 1e-6); NEAR(t.aim.z, L.aim.z, 1e-6); NEAR(t.t_turn, 0, 1e-6); CHECK(t.ok); }
    // (b) nose already inside the gate on the plain lead: no turn time
    { const DfLead L = lead_solve(rel, vt, Z, 150, false, 0, 4); const DfTurnLead t = lead_solve_turn(rel, vt, Z, 150, false, 0, 4, L.aim, true, 30, 2);
      NEAR(t.t_turn, 0, 1e-9); NEAR(t.aim.x, L.aim.x, 1e-9); NEAR(t.aim.y, L.aim.y, 1e-9); CHECK(t.ok); }
    // (c) nose 90 deg off, target moving +y: turn time is about 90/30 s, aim leads further +y, consistent with the turn rule
    { double tr = 0; const CbV3 ar = turn_ref(rel, vt, Z, 150, 4, up, 30, 2, &tr);
      const DfTurnLead t = lead_solve_turn(rel, vt, Z, 150, false, 0, 4, up, true, 30, 2);
      const DfLead plain = lead_solve(rel, vt, Z, 150, false, 0, 4);
      CHECK(t.ok); CHECK(t.t_turn > 1.0 && t.t_turn < 4.0);
      CHECK(std::fabs(t.t_turn - df_turn_time(cb_angle_deg(up, t.aim), 30, 2)) < 5e-3);
      CHECK(t.aim.y > plain.aim.y);
      NEAR(t.aim.x, ar.x, 1e-6); NEAR(t.aim.y, ar.y, 1e-6); NEAR(t.t_turn, tr, 1e-6); }
    // (d) parked target and own ship: aim unchanged, turn time still reported
    { for (CbV3 fw : {up, CbV3{-1, 0, 0}, CbV3{0, 0, 1}}) {
        const DfTurnLead t = lead_solve_turn(rel, Z, Z, 150, false, 0, 4, fw, true, 30, 2);
        NEAR(t.aim.x, 300, 1e-9); NEAR(t.aim.y, 0, 1e-9); NEAR(t.aim.z, 0, 1e-9); CHECK(t.t_turn > 0); } }
    // (e) own ship moving, target static: the shot leaves t_turn later, so aim = rel - v_own * t_turn
    { const CbV3 vo{20, 0, 0};
      const DfTurnLead t = lead_solve_turn(rel, Z, vo, 150, false, 0, 4, up, true, 30, 2);
      const CbV3 want = cb_sub(rel, cb_mul(vo, t.t_turn));
      CHECK(t.t_turn > 0.5); NEAR(t.aim.x, want.x, 1e-6); NEAR(t.aim.y, want.y, 1e-6); NEAR(t.aim.z, want.z, 1e-6); }
    // (f) monotonic: bigger nose angle, bigger turn time (same rate)
    { const double c30 = std::cos(30.0 * 3.14159265358979323846 / 180.0), s30 = std::sin(30.0 * 3.14159265358979323846 / 180.0);
      const DfTurnLead a = lead_solve_turn(rel, vt, Z, 150, false, 0, 4, CbV3{c30, s30, 0}, true, 30, 2);
      const DfTurnLead b = lead_solve_turn(rel, vt, Z, 150, false, 0, 4, up, true, 30, 2);
      CHECK(a.t_turn > 0); CHECK(b.t_turn > a.t_turn); }
    // (g) 180 deg off: finite and ok
    { const DfTurnLead t = lead_solve_turn(rel, vt, Z, 150, false, 0, 4, CbV3{-1, 0, 0}, true, 30, 2);
      CHECK(std::isfinite(t.t_turn) && std::isfinite(t.aim.x) && std::isfinite(t.aim.y)); CHECK(t.ok); CHECK(t.t_turn > 4.0); }
    // (h) no nose data or no turn rate: plain lead
    { const DfLead L = lead_solve(rel, vt, Z, 150, false, 0, 4);
      DfTurnLead t = lead_solve_turn(rel, vt, Z, 150, false, 0, 4, up, false, 30, 2); NEAR(t.t_turn, 0, 1e-12); NEAR(t.aim.y, L.aim.y, 1e-9);
      t = lead_solve_turn(rel, vt, Z, 150, false, 0, 4, up, true, 0, 2); NEAR(t.t_turn, 0, 1e-12); NEAR(t.aim.y, L.aim.y, 1e-9); NEAR(t.t_flight, L.t, 1e-9); }
    // (i) turn time formula
    NEAR(df_turn_time(10, 30, 2), 0.26667, 1e-3);
    NEAR(df_turn_time(1, 30, 2), 0, 1e-12);
    NEAR(df_turn_time(10, 0, 2), 8.0, 1e-9);   // rate floor 1 deg/s
    // (j) learned turn capacity
    { DfTurnEst e; NEAR(df_turn_est_rate(e, DF_TURN_RATE_INIT_DPS), 35.0, 1e-12);   // Q2 windowed estimate (full cases in t_aim_lag_sweep)
      for (int i = 0; i < 20; ++i) df_turn_est_push(e, 45, 30);
      df_turn_est_push(e, 500, 30);   // one spike: no latch
      NEAR(df_turn_est_rate(e, 35.0), 45.0, 1e-9); }
}

// friendly-fire hold (df_friendly_block): nose +x, bullet 148 m/s, bullet r 2, margin 5, friend r 12 => lim = 19 + along * tan(2 deg)
static void t_friendly()
{
    auto F = [](int id, CbV3 rel, CbV3 v = CbV3{}) { DfFriend f; f.id = id; f.rel = rel; f.vel = v; return f; };
    auto fb = [](std::vector<DfFriend> fr, double path = 700.0, bool held = false, CbV3 n = CbV3{1, 0, 0}, double mps = 148.0) { return df_friendly_block(n, mps, path, fr, 2.0, 5.0, held); };
    DfFfRes r;
    r = fb({F(1, CbV3{300, 0, 0})}); CHECK(r.block && r.id == 1); NEAR(r.miss, 0, 1e-6);                  // 1 static, straight ahead
    r = fb({F(1, CbV3{300, 25, 0})}); CHECK(r.block); NEAR(r.miss, 25, 1e-6); NEAR(r.lim, 29.476, 1e-3);   // 2 static 25 m off the line
    CHECK(!fb({F(1, CbV3{300, 40, 0})}).block);                                                          // 3 static 40 m off
    r = fb({F(1, CbV3{-100, 0, 0})}); CHECK(!r.block); NEAR(r.miss, 100, 1e-6);                         // 4 behind the shooter
    r = fb({F(1, CbV3{5, 3, 0})}); CHECK(r.block); NEAR(r.miss, 3.0, 1e-6);                              // 5 muzzle zone: closest approach at t = 0.034 s (miss 3, not |rel|)
    r = fb({F(1, CbV3{296, -50, 0}, CbV3{0, 25, 0})}); CHECK(r.block); NEAR(r.miss, 0, 1e-6);           // 6 crossing, meets the shot at t = 2.000 s
    r = fb({F(1, CbV3{296, -50, 0}, CbV3{0, -25, 0})}); CHECK(!r.block); NEAR(r.miss, 98.6, 0.1);       // 7 same, moving away
    r = fb({F(1, CbV3{900, 0, 0})}); CHECK(!r.block); NEAR(r.miss, 200, 1e-6);                          // 8 beyond the path (700 m)
    r = fb({F(1, CbV3{450, 0, 0})}, 400.0); CHECK(!r.block); NEAR(r.miss, 50, 1e-6);                    // 9 target at 300 m: path 400, friend beyond it
    r = fb({F(1, CbV3{390, 0, 0})}, 400.0); CHECK(r.block);                                             //    friend inside the path
    CHECK(!fb({F(1, CbV3{300, 32, 0})}).block);                                                         // 10 32 m off: no block (lim 29.48)
    r = fb({F(1, CbV3{300, 32, 0})}, 700.0, true); CHECK(r.block); NEAR(r.lim, 33.476, 1e-3);          //    held: +4 m, block (lim 33.48)
    CHECK(!fb({F(1, CbV3{300, 0, 0})}, 700.0, false, CbV3{0, 0, 0}).block);                             // 11 no nose
    CHECK(!fb({F(1, CbV3{300, 0, 0})}, 700.0, false, CbV3{1, 0, 0}, 0.0).block);                        //    no bullet speed
    CHECK(!fb({F(1, CbV3{300, 0, 0})}, 0.0).block);                                                     //    no path
    CHECK(!fb({}).block);                                                                               //    no friends
    r = fb({F(1, CbV3{300, 25, 0}), F(2, CbV3{300, 0, 0})}); CHECK(r.block && r.id == 2);               //    two blockers: smallest (miss - lim)
}

static DfThreat sth(int id, double d_self, double d_followed = 0.0, int hull = 5000, double radius = 0.0)
{
    DfThreat t{id, d_followed, d_self}; t.hull = hull; t.station = true; t.radius = radius; return t;
}
static bool ids_eq(const std::vector<int>& a, std::vector<int> b) { return a == b; }
static void t_stations()
{
    // df_station_band
    { const DfBand b = df_station_band(0.0, 600.0); NEAR(b.lo, 380.0, 1e-9); NEAR(b.hi, 480.0, 1e-9); }
    { const DfBand b = df_station_band(100.0, 600.0); NEAR(b.lo, 480.0, 1e-9); NEAR(b.hi, 580.0, 1e-9); }
    CHECK(FF_STATION_R_M == 150.0);
    // df_prog_update: default cap unchanged, station (1e9) has none, no-progress stays
    {
        DfProg p; int r = 0;
        for (int i = 0; i < 61; ++i) r = df_prog_update(p, 7, true, 5000 - 10 * (i / 5), 1.0);
        CHECK(r == 2);   // default 60 s cap
        DfProg q; r = 0; bool all0 = true;
        for (int i = 0; i < 61; ++i) { r = df_prog_update(q, 7, true, 5000 - 10 * (i / 5), 1.0, 1e9); if (r != 0) all0 = false; }
        CHECK(all0);     // hull drops every 5 s: never given up, no 60 s cap
        DfProg z; r = 0;
        for (int i = 0; i < 16 && r == 0; ++i) r = df_prog_update(z, 7, true, 5000, 1.0, 1e9);
        CHECK(r == 1);   // 15 s constant hull: no-progress
    }
    // df_split_keepers: A=1 B=2 C=3 D=4 Z=26
    CHECK(ids_eq(df_split_keepers({{1, 100}}, {}), {1}));                                      // 1 lone attacker keeps the station
    CHECK(ids_eq(df_split_keepers({{1, 100}, {2, 300}}, {}), {1}));                            // 2
    CHECK(ids_eq(df_split_keepers({{1, 100}, {2, 300}}, {2}), {2}));                           // 3
    CHECK(ids_eq(df_split_keepers({{4, 50}, {1, 100}, {3, 200}, {2, 300}}, {}), {4, 1}));      // 4
    CHECK(ids_eq(df_split_keepers({{1, 50}, {2, 60}, {3, 70}, {4, 80}, {5, 90}}, {}), {1, 2})); // 5
    CHECK(ids_eq(df_split_keepers({{1, 50}, {2, 60}, {3, 70}}, {1, 2}), {1}));                 // 6
    CHECK(ids_eq(df_split_keepers({{1, 100}, {2, 300}}, {26}), {1}));                          // 7
    CHECK(ids_eq(df_split_keepers({{4, 50}, {1, 100}, {3, 200}, {2, 300}}, {4}), {4, 1}));     // 8
    CHECK(ids_eq(df_split_keepers({{1, 100}, {2, 100}}, {}), {1}));                            // 9 tie: lowest id
    {   // 10 stability: distances change, same n
        const std::vector<int> k = df_split_keepers({{4, 50}, {1, 100}, {3, 200}, {2, 300}}, {});
        CHECK(ids_eq(k, {4, 1}));
        CHECK(ids_eq(df_split_keepers({{4, 50}, {1, 999}, {3, 200}, {2, 300}}, k), {4, 1}));
    }
    // mixed roles (ids are role blind): attackers 1,2 + defender 3 + escort 4 on one station
    CHECK(ids_eq(df_split_keepers({{1, 400}, {2, 300}, {3, 200}, {4, 100}}, {}), {4, 3}));          // n=4 k=2, nearest two
    CHECK(ids_eq(df_split_keepers({{1, 400}, {2, 300}, {3, 200}}, {}), {3}));                       // n=3 k=1
    CHECK(ids_eq(df_split_keepers({{1, 400}, {2, 300}, {3, 200}, {4, 100}}, {1}), {1, 4}));         // previous keeper 1 stays, nearest non-kept 4 is added
    // df_station_finish
    CHECK(df_station_finish(50, 200, 25));      // 5000 <= 5000
    CHECK(!df_station_finish(51, 200, 25));
    CHECK(!df_station_finish(114, 200, 25));
    CHECK(!df_station_finish(50, 200, 0));      // 0 = off
    CHECK(!df_station_finish(0, 200, 25));      // dead
    CHECK(!df_station_finish(50, 0, 25));       // max hull unknown
    CHECK(df_station_finish(200, 200, 100));
    // df_pick_station_reach (reach 614, zone 3000)
    bool kp = false;
    CHECK(df_pick_station_reach({sth(1, 500), sth(2, 300)}, -1, 614.0, 3000.0, &kp) == 2 && !kp);   // 1
    CHECK(df_pick_station_reach({sth(1, 500)}, -1, 614.0, 3000.0) == 1);                              // 2
    CHECK(df_pick_station_reach({sth(1, 700)}, 1, 614.0, 3000.0, &kp) == 1 && kp);                    // 3 kept (700 <= 706.1)
    CHECK(df_pick_station_reach({sth(1, 720)}, 1, 614.0, 3000.0) == -1);                              // 4
    CHECK(df_pick_station_reach({sth(1, 500, 3500)}, -1, 614.0, 3000.0) == -1);                       // 5 outside zone
    CHECK(df_pick_station_reach({sth(1, 500, 0, 0)}, -1, 614.0, 3000.0) == -1);                       // 6 hull 0
    CHECK(df_pick_station_reach({sth(1, 700, 0, 5000, 100)}, -1, 614.0, 3000.0) == 1);               // radius 100: 600 <= 614
    CHECK(df_pick_station_reach({sth(1, 700)}, -1, 614.0, 3000.0) == -1);                             // new candidate needs <= reach
}

int main()
{
    t_friendly();
    t_lead_always();
    t_fire_why();
    t_pick_giveup();
    t_armed();
    t_gate();
    t_break();
    t_stay();
    t_merge();
    t_approach();
    t_range_fire();
    t_run();
    t_run2();
    t_lead();
    t_leash_gap_chg();
    t_strafe();
    t_range_thr();
    t_toy_fight();
    t_aim();
    t_toy_aim();
    t_tick();
    t_sticky();
    t_pause_watch();
    t_zone();
    t_gone_recall();
    t_fast();
    t_pass14();
    t_pass15();
    t_pass16();
    t_captain();
    t_captain_under_fire();
    t_s3_ballistics();
    t_turn_lead();
    t_aim_lag_sweep();
    t_stations();
    {   // park rule: float off an ore dock only when idle, no button, no error, no flee, no parking dock
        const std::vector<int> none, p5 = {5}, p6 = {6};
        CHECK(fl_float_off_dock(false, false, false, 5, none));
        CHECK(!fl_float_off_dock(true, false, false, 5, none));
        CHECK(!fl_float_off_dock(false, true, false, 5, none));
        CHECK(!fl_float_off_dock(false, false, true, 5, none));
        CHECK(!fl_float_off_dock(false, false, false, 0, none));
        CHECK(!fl_float_off_dock(false, false, false, 5, p5));
        CHECK(fl_float_off_dock(false, false, false, 5, p6));
    }
    {   // never hold a dock: idle role ship leaves a non-parking dock; busy/repairing/parking stay
        const std::vector<int> none, p5 = {5}, p6 = {6};
        CHECK(fl_must_leave_dock(true, false, false, 5, none));
        CHECK(!fl_must_leave_dock(false, false, false, 5, none));
        CHECK(!fl_must_leave_dock(true, true, false, 5, none));
        CHECK(!fl_must_leave_dock(true, false, true, 5, none));
        CHECK(!fl_must_leave_dock(true, false, false, 0, none));
        CHECK(!fl_must_leave_dock(true, false, false, 5, p5));
        CHECK(fl_must_leave_dock(true, false, false, 5, p6));
        CHECK(fl_leave_due(-1.0, 5.0));
        CHECK(!fl_leave_due(2.0, 5.0));
        CHECK(fl_leave_due(5.0, 5.0));
    }
    {   // never hold a dock: full truth table of fl_must_leave_dock (idle, busy, repairing, docked_at, parked)
        int n = 0, bad = 0;
        for (int m = 0; m < 8; ++m) for (int at : {0, 5}) for (int pk = 0; pk < 2; ++pk)
        {
            const std::vector<int> park = pk ? std::vector<int>{5} : std::vector<int>{};
            const bool idle = m & 1, busy = m & 2, rep = m & 4;
            const bool want = idle && !busy && !rep && at > 0 && !pk;
            ++n; if (fl_must_leave_dock(idle, busy, rep, at, park) != want) ++bad;
        }
        CHECK(n == 8 * 2 * 2); CHECK(bad == 0);
    }
    {   // structural: source text proves every role wired to the shared rule (reads files from repo root, like the block above)
        auto slurp = [](const char* p) { std::string s; FILE* f = std::fopen(p, "rb"); if (!f) return s; char b[4096]; size_t k; while ((k = std::fread(b, 1, sizeof b, f)) > 0) s.append(b, k); std::fclose(f); return s; };
        auto line_of = [](const std::string& t, const char* needle) { const size_t p = t.find(needle); if (p == std::string::npos) return std::string(); const size_t a = t.rfind('\n', p), b = t.find('\n', p); return t.substr(a == std::string::npos ? 0 : a, (b == std::string::npos ? t.size() : b) - (a == std::string::npos ? 0 : a)); };
        auto count_of = [](const std::string& t, const char* needle) { int c = 0; for (size_t p = t.find(needle); p != std::string::npos; p = t.find(needle, p + 1)) ++c; return c; };
        const std::string atk = slurp("mods/MSFleet/mb_attackrun.hpp"), esc = slurp("mods/MSFleet/mb_escort.hpp"), hau = slurp("mods/MSFleet/mb_haulrun.hpp"), act = slurp("mods/MSFleet/mb_actions.hpp");
        CHECK(!atk.empty() && !esc.empty() && !hau.empty() && !act.empty());
        // attack: the unconditional stay-docked return is gone; the leave check runs first
        CHECK(atk.find("if (docked && !has_pick") == std::string::npos);
        const size_t dl = atk.find("dock_leave_tick(sid, ship, dt, idle_now"), ds = atk.find("if (docked && idle_now)");
        CHECK(dl != std::string::npos && ds != std::string::npos && dl < ds);
        CHECK(line_of(atk, "const bool want_dock =").find("park_docks.empty()") != std::string::npos);   // no parking dock -> no dock wish
        CHECK(atk.find("act_dock(sid, \"dock_auto\"") == std::string::npos);   // return + idle option never send dock_auto any more
        CHECK(count_of(atk, "act_park(sid, -1)") >= 2);                           // return-to-dock + idle option (a third park site is the older park branch)
        CHECK(atk.find("return park -> ") != std::string::npos && atk.find("idle park -> ") != std::string::npos);
        CHECK(line_of(atk, "o.do_idle_action && (!want_dock || s.ms == AM_DONE)").find("park_docks.empty()") != std::string::npos);   // no parking dock -> float; F2: AM_DONE retries the park
        CHECK(line_of(atk, "const bool idle_now =").find("s.rung != RUNG_RETREAT") != std::string::npos);   // F1: latched retreat is never idle
        CHECK(atk.find("hp >= ESC_RESUME_HULL_PCT && s.rung == RUNG_RETREAT) { s.rung = RUNG_CALM") != std::string::npos);   // F1: latch released once repaired
        CHECK(atk.find("\"Floating at home\"") != std::string::npos);   // F2: honest text
        {   // BUG 6: docked in a return-to-dock RETURN skips the ready check; dock-job retry needs the real docked props
            const size_t sk = atk.find("atk_ready_skip(docked, mis, want_dock, s.ms)"), er = atk.find("job_ensure_ready(sid, ship, dt, rt)");
            CHECK(sk != std::string::npos && er != std::string::npos && sk < er);
            CHECK(slurp("mods/MSFleet/mb_dockjob.hpp").find("j.retries >= 2 && alive(get_obj_prop(ship, STR(\"Dock\"))) && dprop_id != 0 && net_docked_at") != std::string::npos);
            const std::vector<int> pk{79768, 79791};
            CHECK(fl_must_leave_dock(true, false, false, 63836, pk)); CHECK(!fl_must_leave_dock(true, false, false, 79768, pk));
        }
        CHECK(esc.find("if (dock_leave_tick(sid, ship, dt, true, L\"escort\", L\"idle\")) return; return;") == std::string::npos);   // F3: redundant return gone
        // escort / haul / actions call the shared leave check
        CHECK(count_of(esc, "dock_leave_tick(sid, ship") >= 1);
        CHECK(hau.find("dock_leave_tick(sid, ship, dt, true, L\"haul\"") != std::string::npos);
        CHECK(act.find("dock_leave_tick(sid, rsh, dt, true, L\"action\"") != std::string::npos);
        // the shared helper logs DOCKLEAVE
        const size_t dd = esc.find("bool dock_leave_tick("), de = esc.find("void esc_note(", dd);
        CHECK(dd != std::string::npos && de != std::string::npos && de > dd);
        CHECK(esc.substr(dd, de - dd).find("DOCKLEAVE") != std::string::npos);
    }
    std::printf("test_defend: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
