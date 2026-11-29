// FILE: tests/test_combat.cpp
// WHAT: unit checks for the pure combat blocks in mb_combat.hpp (target pick, lead aim, orbit geometry, fire control).
// WHY: these decide which enemy is shot, where the gun leads and how the ship orbits; the checks keep those rules fixed. No game needed.
// RUN: tests\run.ps1 (step test_combat). Or by hand: cl /nologo /EHsc /std:c++17 /I mods\MSFleet tests\test_combat.cpp
// DEPENDS ON: mods/MSFleet/mb_combat.hpp (std headers only).
// NOTE: CHECK counts failures and keeps going; the summary line prints the pass and fail counts.
#include <cmath>
#include <cstdio>
#include <vector>

#include "mb_combat.hpp"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b, e) CHECK(std::fabs((double)(a) - (double)(b)) <= (e))

static void t_pick()
{
    std::vector<CbCand> c = {{1, 500, 80, false}, {2, 900, 20, true}, {3, 2000, 50, false}, {4, 300, 95, false}};
    CHECK(cb_pick(CB_CLOSEST, c, 1000) == 4);
    CHECK(cb_pick(CB_FARTHEST, c, 1000) == 2);
    CHECK(cb_pick(CB_ATTACKER, c, 1000) == 2);
    CHECK(cb_pick(CB_LOWHULL, c, 1000) == 2);
    CHECK(cb_pick(CB_HIGHHULL, c, 1000) == 4);
    CHECK(cb_pick(CB_CLOSEST, c, 100) == -1);
    CHECK(cb_pick(CB_FARTHEST, c, 100) == -1);
    CHECK(cb_pick(CB_ATTACKER, c, 100) == -1);
    CHECK(cb_pick(CB_LOWHULL, c, 100) == -1);
    CHECK(cb_pick(CB_HIGHHULL, c, 100) == -1);
    CHECK(cb_pick(CB_CLOSEST, std::vector<CbCand>{}, 1000) == -1);
    std::vector<CbCand> tie = {{6, 100, 50, false}, {5, 100, 50, false}};
    CHECK(cb_pick(CB_CLOSEST, tie, 1000) == 5);
    std::vector<CbCand> noatk = {{1, 500, 80, false}};
    CHECK(cb_pick(CB_ATTACKER, noatk, 1000) == -1);
}

static void t_aim()
{
    const CbV3 z{}, tgt{1000, 0, 0};
    CbAim a = cb_aim(z, z, tgt, z, 500);
    CHECK(a.ok);
    NEAR(a.t, 2.0, 1e-4);
    NEAR(a.point.x, 1000, 1e-2); NEAR(a.point.y, 0, 1e-2); NEAR(a.point.z, 0, 1e-2);

    a = cb_aim(z, z, tgt, CbV3{0, 100, 0}, 500);
    CHECK(a.ok);
    NEAR(a.t, 2.04124, 1e-4);
    NEAR(a.point.x, 1000, 1e-2); NEAR(a.point.y, 204.124, 1e-2); NEAR(a.point.z, 0, 1e-2);

    a = cb_aim(z, z, tgt, CbV3{-500, 0, 0}, 500);
    CHECK(a.ok);
    NEAR(a.t, 1.0, 1e-4);
    NEAR(a.point.x, 500, 1e-2); NEAR(a.point.y, 0, 1e-2); NEAR(a.point.z, 0, 1e-2);

    CHECK(!cb_aim(z, z, tgt, CbV3{500, 0, 0}, 500).ok);
    CHECK(!cb_aim(z, z, tgt, CbV3{600, 0, 0}, 500).ok);
    CHECK(!cb_aim(z, z, tgt, z, 0).ok);

    a = cb_aim(z, z, z, z, 500);
    CHECK(a.ok);
    NEAR(a.t, 0.0, 1e-9);

    a = cb_aim(z, CbV3{0, 100, 0}, tgt, CbV3{0, 100, 0}, 500);
    CHECK(a.ok);
    NEAR(a.t, 2.0, 1e-4);
    NEAR(a.point.x, 1000, 1e-2); NEAR(a.point.y, 0, 1e-2); NEAR(a.point.z, 0, 1e-2);
}

static void t_orbit()
{
    const CbV3 z{}, up{0, 0, 1};
    NEAR(cb_orbit_radius(100), 70, 1e-9);
    NEAR(cb_orbit_radius(100, 0.5), 50, 1e-9);
    NEAR(cb_orbit_radius(0), 0, 1e-9);

    CbOrbit o = cb_orbit(z, CbV3{200, 0, 0}, up, 70, 1, 50, 1);
    NEAR(o.point.x, 70, 1e-6); NEAR(o.point.y, 0, 1e-6); NEAR(o.point.z, 0, 1e-6);
    NEAR(o.vel.x, -130, 1e-6); NEAR(o.vel.y, 50, 1e-6); NEAR(o.vel.z, 0, 1e-6);
    NEAR(o.face.x, -1, 1e-6); NEAR(o.face.y, 0, 1e-6); NEAR(o.face.z, 0, 1e-6);
    NEAR(o.heading.x, -0.70711, 1e-4); NEAR(o.heading.y, 0.70711, 1e-4); NEAR(o.heading.z, 0, 1e-4);

    o = cb_orbit(z, CbV3{70, 0, 0}, up, 70, 1, 50, 1);
    NEAR(o.vel.x, 0, 1e-6); NEAR(o.vel.y, 50, 1e-6);
    NEAR(o.heading.x, 0, 1e-4); NEAR(o.heading.y, 1, 1e-4);

    o = cb_orbit(z, CbV3{70, 0, 0}, up, 70, -1, 50, 1);
    NEAR(o.vel.x, 0, 1e-6); NEAR(o.vel.y, -50, 1e-6);

    o = cb_orbit(z, CbV3{0, 70, 0}, up, 70, 1, 50, 1);
    NEAR(o.point.x, 0, 1e-6); NEAR(o.point.y, 70, 1e-6);
    NEAR(o.vel.x, -50, 1e-6); NEAR(o.vel.y, 0, 1e-6);

    o = cb_orbit(z, z, up, 70, 1, 50, 1);
    NEAR(o.point.x, 70, 1e-6); NEAR(o.point.y, 0, 1e-6);
    CHECK(o.vel.x == o.vel.x);

    o = cb_orbit(z, CbV3{70, 0, 30}, up, 70, 1, 50, 1);
    NEAR(o.point.x, 70, 1e-6); NEAR(o.point.y, 0, 1e-6); NEAR(o.point.z, 0, 1e-6);
}

static void t_fire()
{
    const CbV3 z{}, x{1, 0, 0}, y{0, 1, 0};
    NEAR(cb_angle_deg(x, y), 90, 1e-6);
    NEAR(cb_angle_deg(x, x), 0, 1e-6);
    NEAR(cb_angle_deg(z, x), 180, 1e-6);

    CHECK(cb_fire_ok(3, 500, 700));
    CHECK(!cb_fire_ok(6, 500, 700));
    CHECK(!cb_fire_ok(3, 701, 700));
    CHECK(cb_fire_ok(5, 700, 700));
    CHECK(!cb_fire_ok(0, 10, 0));
    CHECK(!cb_fire_ok(3, 500, 700, 2.0));
}

int main()
{
    t_pick();
    t_aim();
    t_orbit();
    t_fire();
    std::printf("test_combat: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
