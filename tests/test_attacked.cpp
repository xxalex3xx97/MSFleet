// FILE: tests/test_attacked.cpp
// WHAT: unit checks for mb_attacked.hpp (decay, attack sign, threat ladder, mining resume gate).
// RUN: tests\run.ps1 (step test_attacked). Or: cl /nologo /EHsc /std:c++17 /I mods\MSFleet tests\test_attacked.cpp
#include <cmath>
#include <cstdio>

#include "mb_attacked.hpp"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main()
{
    // decay
    CHECK(att_attacked(9.9));
    CHECK(!att_attacked(10.0));
    CHECK(!att_attacked(ATT_NEVER_S));
    CHECK(att_next(5.0, 0.1, true) == 0.0);
    CHECK(std::fabs(att_next(5.0, 0.1, false) - 5.1) < 1e-9);
    CHECK(att_attacked(att_next(ATT_NEVER_S, 0.1, true)));
    // sign
    CHECK(att_sign(100, 99, 50, 50, 0));
    CHECK(!att_sign(100, 100, 50, 50, 0));
    CHECK(att_sign(100, 100, 50, 49, 0));
    CHECK(att_sign(100, 100, 50, 50, 1));
    CHECK(!att_sign(-1, 10, -1, 0, 0));
    CHECK(!att_sign(100, 120, 50, 60, 0));
    CHECK(att_sign(0, -1, -1, 0, 0) == true); // hull 0 -> -1 drop counts
    // ladder boundaries from FIGHT/CALM
    CHECK(esc_ladder(49.9, true, 0, RUNG_FIGHT) == RUNG_EVADE);
    CHECK(esc_ladder(50, true, 0, RUNG_FIGHT) == RUNG_FIGHT);
    CHECK(esc_ladder(29.9, true, 0, RUNG_FIGHT) == RUNG_RETREAT);
    CHECK(esc_ladder(30, true, 0, RUNG_FIGHT) == RUNG_EVADE);
    CHECK(esc_ladder(100, false, 0, RUNG_CALM) == RUNG_CALM);
    CHECK(esc_ladder(100, true, 0, RUNG_CALM) == RUNG_FIGHT);
    CHECK(esc_ladder(60, false, 0, RUNG_FIGHT) == RUNG_CALM);
    // hysteresis at 50 (from EVADE)
    CHECK(esc_ladder(50, true, 0, RUNG_EVADE) == RUNG_EVADE);
    CHECK(esc_ladder(54.9, true, 0, RUNG_EVADE) == RUNG_EVADE);
    CHECK(esc_ladder(55, true, 0, RUNG_EVADE) == RUNG_FIGHT);
    CHECK(esc_ladder(55, false, 0, RUNG_EVADE) == RUNG_EVADE);
    // no flip-flop: 49 -> 51 -> 49
    EscRung r = esc_ladder(49, true, 0, RUNG_FIGHT);
    CHECK(r == RUNG_EVADE);
    r = esc_ladder(51, true, 0, r);
    CHECK(r == RUNG_EVADE);
    r = esc_ladder(49, true, 0, r);
    CHECK(r == RUNG_EVADE);
    // hysteresis at 30 (from RETREAT)
    CHECK(esc_ladder(30, true, 0, RUNG_RETREAT) == RUNG_RETREAT);
    CHECK(esc_ladder(34.9, true, 0, RUNG_RETREAT) == RUNG_RETREAT);
    CHECK(esc_ladder(35, true, 0, RUNG_RETREAT) == RUNG_EVADE);
    // resume gate needs 80% and 30 s calm
    CHECK(esc_ladder(80, false, 30, RUNG_EVADE) == RUNG_CALM);
    CHECK(esc_ladder(80, false, 29.9, RUNG_EVADE) == RUNG_EVADE);
    CHECK(esc_ladder(79.9, false, 99, RUNG_EVADE) == RUNG_EVADE);
    CHECK(esc_ladder(90, false, 30, RUNG_RETREAT) == RUNG_CALM);
    CHECK(esc_ladder(90, false, 5, RUNG_RETREAT) == RUNG_EVADE);
    // unknown hull -> healthy
    CHECK(esc_ladder(-1, false, 0, RUNG_CALM) == RUNG_CALM);
    CHECK(esc_ladder(-1, true, 0, RUNG_CALM) == RUNG_FIGHT);
    // mine_resume_ok
    CHECK(mine_resume_ok(80, 120, true));
    CHECK(!mine_resume_ok(79.9, 120, true));
    CHECK(!mine_resume_ok(80, 119.9, true));
    CHECK(!mine_resume_ok(100, 500, false));
    CHECK(mine_resume_ok(80, 60, true, 60.0));       // custom calm_s
    CHECK(!mine_resume_ok(80, 59.9, true, 60.0));
    // mine_wait_why: 0 ok, 1 hull, 2 calm
    CHECK(mine_wait_why(80, 120, true) == 0);
    CHECK(mine_wait_why(79, 500, true) == 1);
    CHECK(mine_wait_why(-1, 500, false) == 1);       // unknown hull = not repaired
    CHECK(mine_wait_why(100, 500, false) == 1);
    CHECK(mine_wait_why(100, 80, true) == 2);
    CHECK(mine_wait_why(100, 59, true, 60.0) == 2);
    CHECK(mine_wait_why(100, 60, true, 60.0) == 0);
    // calm timer: reset by a sign, grows otherwise (att_next reused)
    CHECK(att_next(ATT_NEVER_S, 1.0, true) == 0.0 && mine_wait_why(100, att_next(0.0, 119.0, false), true) == 2 && mine_wait_why(100, att_next(119.0, 1.0, false), true) == 0);

    // fight gate
    CHECK(esc_fight_allowed(true, false, false, true));
    CHECK(!esc_fight_allowed(true, false, false, false));
    CHECK(!esc_fight_allowed(false, false, false, true));
    CHECK(!esc_fight_allowed(true, true, false, true));
    CHECK(!esc_fight_allowed(true, false, true, true));

    // evade goal: straight away from the threat, never less than 600 m from the escort, never zero
    {
        const double K = ESC_EVADE_FLEE_M, B = 20.0;
        for (double d : {100.0, 700.0, 1500.0, 3000.0})
        {
            const CbV3 g = esc_evade_goal(CbV3{d, 0, 0}, K, B);
            CHECK(cb_len(g) >= 600.0 - 1e-6 && g.x < 0 && std::fabs(g.y) < 1e-9 && std::fabs(g.z) < 1e-9);
        }
        const CbV3 r{1000, 0, 0};
        CHECK(std::fabs(cb_len(cb_sub(esc_evade_goal(r, K, B), r)) - K) < 1e-6);   // goal keep_m from the threat
        const CbV3 z = esc_evade_goal(CbV3{}, K, B);                              // zero rel: fallback +x
        CHECK(z.x > 0 && cb_len(z) >= 600.0 - 1e-6);
        CHECK(cb_len(esc_evade_goal(CbV3{2000, 0, 0}, 1500, B)) >= 600.0 - 1e-6);  // threat beyond keep: still a real step away
        const CbV3 g5 = esc_evade_goal(CbV3{0, 5000, 0}, K, B);
        CHECK(g5.y < 0);
        bool ok = true;
        unsigned s = 12345;
        auto rnd = [&]() { s = s * 1664525u + 1013904223u; return ((s >> 8) & 0xFFFF) / 65535.0 * 6000.0 - 3000.0; };
        for (int i = 0; i < 200; ++i) {
            const CbV3 rt{rnd() * (i % 4 ? 1 : 0.0), rnd() * (i % 4 ? 1 : 0.0), rnd() * (i % 4 ? 1 : 0.0)};
            const CbV3 o = esc_evade_goal(rt, K, B);
            if (cb_len(o) < 600.0 - 1e-6) ok = false;
        }
        CHECK(ok);
    }

    // shield awareness
    CHECK(esc_ladder(90, true, 0, RUNG_FIGHT, 24, true) == RUNG_EVADE);       // shield-only damage -> EVADE
    CHECK(esc_ladder(90, true, 0, RUNG_FIGHT, 25, true) == RUNG_FIGHT);       // 25 is not below 25
    CHECK(esc_ladder(100, true, 0, RUNG_FIGHT, 10, true) == RUNG_FIGHT);      // hull 100: shield rule off
    CHECK(esc_ladder(55, true, 0, RUNG_FIGHT, 0, true) == RUNG_RETREAT);      // shield zero + hull 55
    CHECK(esc_ladder(60, true, 0, RUNG_FIGHT, 0, true) == RUNG_EVADE);        // 60 not below 60; shield 0 < 25 -> EVADE
    CHECK(esc_ladder(55, true, 0, RUNG_FIGHT, 40, true) == RUNG_FIGHT);       // shield up, hull 55: unchanged
    CHECK(esc_ladder(55, true, 0, RUNG_FIGHT, 0, false) == RUNG_FIGHT);       // no shields (max unknown): old behaviour
    CHECK(esc_ladder(55, true, 0, RUNG_FIGHT, -1, true) == RUNG_FIGHT);       // shield unreadable: old behaviour
    CHECK(esc_ladder(49, true, 0, RUNG_FIGHT, -1, false) == RUNG_EVADE);      // no shields, hull rule as before
    CHECK(esc_ladder(29, true, 0, RUNG_FIGHT, 100, true) == RUNG_RETREAT);    // hull rule still wins with full shield
    CHECK(esc_ladder(90, true, 0, RUNG_EVADE, 29, true) == RUNG_EVADE);       // hysteresis: shield 29 < 25+5
    CHECK(esc_ladder(90, true, 0, RUNG_EVADE, 30, true) == RUNG_FIGHT);       // left EVADE
    CHECK(esc_ladder(62, true, 0, RUNG_RETREAT, 0, true) == RUNG_RETREAT);    // hysteresis on no-shield retreat (60+5)
    CHECK(esc_ladder(65, true, 0, RUNG_RETREAT, 0, true) == RUNG_EVADE);
    CHECK(esc_ladder(85, false, 30, RUNG_EVADE, 49, true) == RUNG_EVADE);     // resume needs shield >= 50
    CHECK(esc_ladder(85, false, 30, RUNG_EVADE, 50, true) == RUNG_CALM);
    CHECK(esc_ladder(85, false, 30, RUNG_EVADE, 0, false) == RUNG_CALM);      // no shields: resume on hull only
    CHECK(esc_ladder(70, true, 0, RUNG_FIGHT, 100, true, 75, 25, 30, 60) == RUNG_EVADE);   // custom evade_hull 75
    CHECK(esc_ladder(70, true, 0, RUNG_FIGHT, 0, true, 50, 25, 30, 80) == RUNG_RETREAT);   // custom no-shield retreat 80

    // ---- fleet-integration pass 5: threat-gated EVADE, leash, dwell, unknown shield ----
    {
        const int EH = 50, ES = 25, RH = 30, RN = 60, SH = ESC_EVADE_SHIELD_HULL_PCT;
        auto L = [&](double hull, bool atk, EscRung prev, double sp, bool shm, bool thr, double tcalm, double age) {
            return esc_ladder(hull, atk, 0, prev, sp, shm, EH, ES, RH, RN, thr, tcalm, age, SH);
        };
        // EVADE -> CALM after 4 s without a threat, whatever the shield / hull
        CHECK(L(99, false, RUNG_EVADE, 0, true, false, 4.0, 10) == RUNG_CALM);
        CHECK(L(65, false, RUNG_EVADE, 0, true, false, 4.0, 10) == RUNG_CALM);
        CHECK(L(40, false, RUNG_EVADE, 5, true, false, 4.0, 10) == RUNG_CALM);
        CHECK(L(60, true, RUNG_EVADE, 10, true, false, 5.0, 10) == RUNG_CALM);
        CHECK(L(99, false, RUNG_EVADE, 0, true, false, 3.9, 10) == RUNG_EVADE);   // not yet 4 s
        CHECK(L(40, false, RUNG_EVADE, 10, true, true, 0.0, 10) == RUNG_EVADE);    // threat near: stays
        // no EVADE for a low shield with healthy hull
        CHECK(L(99, true, RUNG_CALM, 0, true, true, 0, 10) == RUNG_FIGHT);
        CHECK(L(99, true, RUNG_FIGHT, 0, true, true, 0, 10) == RUNG_FIGHT);
        CHECK(L(70, true, RUNG_FIGHT, 0, true, true, 0, 10) == RUNG_FIGHT);       // hull 70 is not below 70
        CHECK(L(75, true, RUNG_FIGHT, 3, true, true, 0, 10) == RUNG_FIGHT);
        // EVADE for a low shield with hull 65
        CHECK(L(65, true, RUNG_FIGHT, 10, true, true, 0, 10) == RUNG_EVADE);
        CHECK(L(65, true, RUNG_FIGHT, 40, true, true, 0, 10) == RUNG_FIGHT);      // shield ok
        CHECK(L(65, true, RUNG_FIGHT, 0, false, true, 0, 10) == RUNG_FIGHT);      // shield unknown: no shield evade
        CHECK(L(72, true, RUNG_EVADE, 10, true, true, 0, 10) == RUNG_EVADE);      // hysteresis 70+5
        CHECK(L(76, true, RUNG_EVADE, 10, true, true, 0, 10) == RUNG_FIGHT);
        // EVADE needs a threat even for a hull evade
        CHECK(L(40, true, RUNG_CALM, 100, true, false, 9.0, 10) == RUNG_FIGHT);
        // RETREAT rules unchanged
        CHECK(L(29, true, RUNG_FIGHT, 100, true, false, 99, 10) == RUNG_RETREAT);
        CHECK(L(55, true, RUNG_FIGHT, 0, true, true, 0, 10) == RUNG_RETREAT);
        CHECK(L(62, true, RUNG_RETREAT, 0, true, true, 0, 10) == RUNG_RETREAT);
        CHECK(L(90, false, RUNG_RETREAT, 100, true, false, 5, 10) == RUNG_EVADE); // resume rule: 30 s calm needed for CALM
        CHECK(esc_ladder(90, false, 30, RUNG_RETREAT, 100, true, EH, ES, RH, RN, false, 9, 10, SH) == RUNG_CALM);
        // dwell: less severe waits 3 s; escalation immediate
        CHECK(L(99, false, RUNG_FIGHT, 100, true, false, 9, 2.9) == RUNG_FIGHT);
        CHECK(L(99, false, RUNG_FIGHT, 100, true, false, 9, 3.0) == RUNG_CALM);
        CHECK(L(20, true, RUNG_CALM, 100, true, true, 0, 0.1) == RUNG_RETREAT);
        // unknown shield keeps the previous value
        double last = -1.0;
        CHECK(esc_shield_pct(15, 30, last) == 50.0 && last == 50.0);
        CHECK(esc_shield_pct(-1, 30, last) == 50.0);
        CHECK(esc_shield_pct(0, 30, last) == 0.0);
        CHECK(esc_shield_pct(-1, 30, last) == 0.0);
        CHECK(esc_shield_pct(-1, 0, last) == -1.0 && last == -1.0);
        last = -1.0;
        CHECK(esc_shield_pct(-1, 30, last) == -1.0);   // never read: no shields
        // 60 s sim, shield alternating 0 / -1: never flickers, hull 99 then 65
        for (int pass = 0; pass < 2; ++pass)
        {
            const double hull = pass ? 65 : 99;
            EscRung r = RUNG_CALM; double age = 0, lastp = -1; int changes = 0;
            for (int t = 0; t < 60; ++t)
            {
                const double sp = esc_shield_pct(t % 2 ? -1 : 0, 30, lastp);
                const EscRung n = esc_ladder(hull, true, 0, r, sp, true, EH, ES, RH, RN, true, 0, age, SH);
                age += 1.0;
                if (n != r) { ++changes; r = n; age = 0; }
            }
            CHECK(changes <= 1);
            CHECK(r == (pass ? RUNG_EVADE : RUNG_FIGHT));
        }
        // evade goal: always within the leash of the captain
        {
            bool ok = true; unsigned s = 777;
            auto rnd = [&]() { s = s * 1664525u + 1013904223u; return ((s >> 8) & 0xFFFF) / 65535.0 * 4000.0 - 2000.0; };
            for (int i = 0; i < 500; ++i)
            {
                const CbV3 cap{rnd() * 0.3, rnd() * 0.3, rnd() * 0.3};   // captain within ~600 m of the escort
                const CbV3 rt{rnd() * 0.5, rnd() * 0.5, rnd() * 0.5};    // threat within ~1 km
                const CbV3 o = esc_evade_goal(rt, ESC_EVADE_FLEE_M, 20.0, cap, ESC_EVADE_LEASH_M);
                if (cb_len(cb_sub(o, cap)) > ESC_EVADE_LEASH_M + 30.0 + 1e-6) ok = false;   // +step of 1.5*band when the goal would be ~zero
            }
            CHECK(ok);
            const CbV3 o = esc_evade_goal(CbV3{400, 0, 0}, ESC_EVADE_FLEE_M, 20.0, CbV3{-3000, 0, 0}, ESC_EVADE_LEASH_M);   // captain 3 km behind: goal pulled back to it
            CHECK(cb_len(cb_sub(o, CbV3{-3000, 0, 0})) <= ESC_EVADE_LEASH_M + 1e-6);
        }
    }

    std::printf("test_attacked: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
