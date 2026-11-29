// FILE: tests/test_haul.cpp
// WHAT: unit checks for mb_haul.hpp (groups parser, route text parser, next step, leader pick).
// RUN: tests\run.ps1 (step test_haul). DEPENDS ON: mods/MSFleet/mb_haul.hpp (std headers only).
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "mb_haul.hpp"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main()
{
    // ---- groups ----
    {
        std::vector<HlGroup> g;
        hl_parse_groups("3|150|1|7,8,9\n4|0|0|5\n", g);
        CHECK(g.size() == 2);
        if (g.size() == 2) {
            CHECK(g[0].rid == 3); CHECK(std::fabs(g[0].spacing_m - 150) < 1e-9); CHECK(g[0].rep);
            CHECK(g[0].ids == (std::vector<int>{7, 8, 9}));
            CHECK(g[1].rid == 4); CHECK(g[1].spacing_m == 0); CHECK(!g[1].rep);
            CHECK(g[1].ids == (std::vector<int>{5}));
        }
    }
    {   // bad lines skipped, CRLF ok
        std::vector<HlGroup> g;
        hl_parse_groups("1|10|1\n2|10|2|3\nx|1|0|4\n5|1|0|\n6|1|0|a,2\n7|1|0|8\r\n", g);
        CHECK(g.size() == 1);
        if (g.size() == 1) { CHECK(g[0].rid == 7); CHECK(g[0].ids == (std::vector<int>{8})); }
    }
    {
        std::vector<HlGroup> g;
        hl_parse_groups("", g);
        CHECK(g.empty());
    }

    // ---- route: legacy S fields give the first condition ----
    {
        std::vector<HlStep> s; bool rep = true; std::vector<std::string> m;
        hl_parse_route("P|0\nS|dA|unload|iron|5|1|dock|iron|lt|10|wait\n", s, rep, &m);
        CHECK(!rep);
        CHECK(s.size() == 1);
        if (s.size() == 1) {
            CHECK(s[0].dock == "dA"); CHECK(s[0].act == "unload"); CHECK(s[0].item == "iron");
            CHECK(s[0].amt == 5); CHECK(s[0].has_cond);
            CHECK(s[0].cond.subj == "dock_stock"); CHECK(s[0].cond.item == "iron");
            CHECK(s[0].cond.op == "lt"); CHECK(s[0].cond.val == 10);
            CHECK(s[0].mode == "wait"); CHECK(s[0].minwait == 0);
        }
        CHECK(m.empty());
    }
    {   // P|1 -> rep; on=0 -> no condition
        std::vector<HlStep> s; bool rep = false;
        hl_parse_route("P|1\nS|d|wait||0|0|ship||gt|3|skip\n", s, rep);
        CHECK(rep); CHECK(s.size() == 1);
        if (s.size() == 1) { CHECK(!s[0].has_cond); CHECK(s[0].mode == "skip"); }
    }
    {   // ship scope, empty citem -> cargo_pct, pct clamped to 100
        std::vector<HlStep> s; bool rep;
        hl_parse_route("S|d|wait||0|1|ship||gt|150|wait\n", s, rep);
        CHECK(s.size() == 1);
        if (s.size() == 1) { CHECK(s[0].cond.subj == "cargo_pct"); CHECK(s[0].cond.val == 100); CHECK(s[0].cond.item.empty()); }
    }
    {   // ship scope with citem -> ship_item; floor of values; amt floor, negative amt -> 0
        std::vector<HlStep> s; bool rep;
        hl_parse_route("S|d|unload|iron|5.9|1|ship|gold|lt|7.8|wait\nS|d|wait||-3|1|ship||gt|12.7|wait\n", s, rep);
        CHECK(s.size() == 2);
        if (s.size() == 2) {
            CHECK(s[0].cond.subj == "ship_item"); CHECK(s[0].cond.item == "gold"); CHECK(s[0].cond.val == 7); CHECK(s[0].amt == 5);
            CHECK(s[1].amt == 0); CHECK(s[1].cond.subj == "cargo_pct"); CHECK(s[1].cond.val == 12);
        }
    }
    {   // C line replaces the legacy condition, item cleared for non-item subject, later C ignored
        std::vector<HlStep> s; bool rep;
        hl_parse_route("S|d|unload|iron|1|1|ship|gold|lt|7|wait\nC|hull_pct|iron|lt|50|and\nC|fuel_pct|x|gt|9|or\n", s, rep);
        CHECK(s.size() == 1);
        if (s.size() == 1) { CHECK(s[0].cond.subj == "hull_pct"); CHECK(s[0].cond.item.empty()); CHECK(s[0].cond.op == "lt"); CHECK(s[0].cond.val == 50); }
    }
    {   // C adds a condition to a step with on=0
        std::vector<HlStep> s; bool rep;
        hl_parse_route("S|d|park||0|0|dock||lt|0|wait\nC|waited_s||gt|30|and\n", s, rep);
        CHECK(s.size() == 1);
        if (s.size() == 1) { CHECK(s[0].has_cond); CHECK(s[0].cond.subj == "waited_s"); CHECK(s[0].cond.val == 30); }
    }
    {   // C before any step ignored
        std::vector<HlStep> s; bool rep;
        hl_parse_route("C|hull_pct||lt|50|and\nS|d|wait||0|0|ship||gt|1|wait\n", s, rep);
        CHECK(s.size() == 1);
        if (s.size() == 1) CHECK(!s[0].has_cond);
    }
    {   // E line sets mode + minwait; bad E ignored; negative minwait -> 0
        std::vector<HlStep> s; bool rep;
        hl_parse_route("S|d|wait||0|0|ship||gt|1|wait\nE|skip|30\nS|d|wait||0|0|ship||gt|1|wait\nE|bogus|5\nS|d|wait||0|0|ship||gt|1|wait\nE|skip|abc\nS|d|wait||0|0|ship||gt|1|wait\nE|skip|-4\n", s, rep);
        CHECK(s.size() == 4);
        if (s.size() == 4) {
            CHECK(s[0].mode == "skip"); CHECK(s[0].minwait == 30);
            CHECK(s[1].mode == "wait"); CHECK(s[1].minwait == 0);
            CHECK(s[2].mode == "wait");
            CHECK(s[3].mode == "skip"); CHECK(s[3].minwait == 0);
        }
    }
    {   // load skipped with message, following C not attached to it, park kept
        std::vector<HlStep> s; bool rep; std::vector<std::string> m;
        hl_parse_route("S|d|load|iron|1|0|dock||lt|0|wait\nC|hull_pct||lt|50|and\nS|d|park||0|0|dock||lt|0|wait\n", s, rep, &m);
        CHECK(s.size() == 1);
        if (s.size() == 1) { CHECK(s[0].act == "park"); CHECK(!s[0].has_cond); }
        CHECK(m.size() == 1);
        if (m.size() == 1) CHECK(m[0] == "Load not supported yet");
    }
    {   // invalid S (field count) -> dropped, C after it not attached
        std::vector<HlStep> s; bool rep;
        hl_parse_route("S|d|wait\nC|hull_pct||lt|50|and\n", s, rep);
        CHECK(s.empty());
    }
    {   // refuel / wait / unload kept in order
        std::vector<HlStep> s; bool rep;
        hl_parse_route("S|a|refuel||0|0|dock||lt|0|wait\nS|b|wait||3|0|dock||lt|0|wait\nS|c|unload|iron|1|0|dock||lt|0|wait\n", s, rep);
        CHECK(s.size() == 3);
        if (s.size() == 3) { CHECK(s[0].act == "refuel"); CHECK(s[1].amt == 3); CHECK(s[2].dock == "c"); }
    }
    {   // cap at HL_MAX_STEPS
        std::string t;
        for (int i = 0; i < 205; ++i) t += "S|d|wait||0|0|dock||lt|0|wait\n";
        std::vector<HlStep> s; bool rep;
        hl_parse_route(t, s, rep);
        CHECK(s.size() == HL_MAX_STEPS);
    }

    // ---- next step ----
    CHECK(hl_next(-1, 3, false) == 0);
    CHECK(hl_next(0, 3, false) == 1);
    CHECK(hl_next(1, 3, false) == 2);
    CHECK(hl_next(2, 3, false) == -1);
    CHECK(hl_next(2, 3, true) == 0);
    CHECK(hl_next(0, 0, true) == -1);

    // ---- leader ----
    CHECK(hl_leader({5, 2, 9}, {2, 9}) == 2);
    CHECK(hl_leader({5, 2, 9}, {9}) == 9);
    CHECK(hl_leader({5, 2, 9}, {}) == -1);
    CHECK(hl_leader({}, {1}) == -1);

    // ---- compare ----
    CHECK(hl_cmp("lt", 1, 2));
    CHECK(!hl_cmp("lt", 2, 2));
    CHECK(hl_cmp("ge", 2, 2));
    CHECK(hl_cmp("eq", 3, 3) && !hl_cmp("ne", 3, 3));
    CHECK(hl_cmp("gt", 5, 4) && hl_cmp("le", 4, 4));
    CHECK(!hl_cmp("zz", 1, 1));

    std::printf("test_haul: %d pass, %d fail\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
