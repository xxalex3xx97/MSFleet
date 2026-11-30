// FILE: tests/test_danger.cpp
// WHAT: unit checks for mb_danger.hpp (level table, per-sector apply, settings parse, per-role avoid, age text).
// RUN: tests\run.ps1 (step test_danger). DEPENDS ON: mods/MSFleet/mb_danger.hpp (std headers only).
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "mb_danger.hpp"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main()
{
    // level boundaries
    CHECK(dg_level(-1) == -1);
    CHECK(dg_level(0) == 0);
    CHECK(dg_level(1) == 1);
    CHECK(dg_level(4) == 1);
    CHECK(dg_level(5) == 2);
    CHECK(dg_level(14) == 2);
    CHECK(dg_level(15) == 3);
    CHECK(dg_level(500) == 3);
    CHECK(DG_LOW_MIN == 1 && DG_MED_MIN == 5 && DG_HIGH_MIN == 15);
    CHECK(std::string(dg_name(0)) == "None");
    CHECK(std::string(dg_name(1)) == "Low");
    CHECK(std::string(dg_name(2)) == "Medium");
    CHECK(std::string(dg_name(3)) == "High");
    CHECK(std::string(dg_name(-1)) == "?");
    CHECK(std::string(dg_name(7)) == "?");

    // settings parse
    {
        DgCfg c = dg_parse("");
        CHECK(c.level == 2 && c.miner && c.haul && c.clean && c.escort);
        c = dg_parse("garbage\n\n# comment\nfoo=bar\n");
        CHECK(c.level == 2 && c.miner && c.haul && c.clean && c.escort);
        c = dg_parse("level=3\n");
        CHECK(c.level == 3 && c.miner && c.haul && c.clean && c.escort);
        c = dg_parse("level=9");
        CHECK(c.level == 3);
        c = dg_parse("level=0");
        CHECK(c.level == 1);
        c = dg_parse("level=abc");
        CHECK(c.level == 2);
        c = dg_parse("miner=0\r\nhaul=1\r\nclean=x\r\nescort=0\r\n");
        CHECK(!c.miner && c.haul && c.clean && !c.escort);
        CHECK(dg_parse("  level = 1  \n").level == 1);
    }

    // avoid per role, each flag off
    {
        DgCfg c; c.level = 2;
        CHECK(dg_avoid(c, 0, 5) && dg_avoid(c, 1, 5) && dg_avoid(c, 2, 5) && dg_avoid(c, 3, 5));
        CHECK(!dg_avoid(c, 0, 4) && !dg_avoid(c, 3, 4));
        c.miner = false; CHECK(!dg_avoid(c, 0, 50) && dg_avoid(c, 1, 50));
        c.miner = true; c.haul = false; CHECK(!dg_avoid(c, 1, 50) && dg_avoid(c, 2, 50));
        c.haul = true; c.clean = false; CHECK(!dg_avoid(c, 2, 50) && dg_avoid(c, 3, 50));
        c.clean = true; c.escort = false; CHECK(!dg_avoid(c, 3, 50) && dg_avoid(c, 0, 50));
        CHECK(!dg_avoid(c, 9, 50) && !dg_avoid(c, -1, 50));   // unknown role
        // unknown count never avoided
        DgCfg l; l.level = 1;
        CHECK(!dg_avoid(l, 0, -1));
        CHECK(!dg_avoid(l, 0, 0) && dg_avoid(l, 0, 1));
        DgCfg h; h.level = 3;
        CHECK(!dg_avoid(h, 1, 14) && dg_avoid(h, 1, 15));
    }

    // dg_apply
    {
        std::map<int, DgSec> m;
        const std::vector<int> sys{1, 2, 3};
        std::map<int, int> counts{{1, 7}, {2, 0}};
        dg_apply(m, sys, counts, false, 1000);
        CHECK(m.size() == 3);
        CHECK(m[1].count == 7 && m[1].t_ms == 1000 && !m[1].trunc);
        CHECK(m[2].count == 0);
        CHECK(m[3].count == 0 && m[3].t_ms == 1000);   // absent = 0
        // other ids untouched
        m[9] = DgSec{9, 4, 5, false};
        dg_apply(m, sys, {{1, 2}}, false, 2000);
        CHECK(m[1].count == 2 && m[1].t_ms == 2000);
        CHECK(m[9].count == 4 && m[9].t_ms == 5);
        // truncated: no row keeps old count, listed row only raises
        dg_apply(m, sys, {{1, 1}}, true, 3000);
        CHECK(m[1].count == 2 && m[1].trunc && m[1].t_ms == 3000);   // max(2,1)
        CHECK(m[2].count == 0 && m[2].trunc);                         // absent, old exists: kept
        dg_apply(m, sys, {{1, 10}}, true, 4000);
        CHECK(m[1].count == 10);                                      // raised
        // truncated with no old row: absent gets 0 (nothing to keep), listed taken as is
        std::map<int, DgSec> fresh;
        dg_apply(fresh, {5, 6}, {{5, 3}}, true, 100);
        CHECK(fresh[5].count == 3 && fresh[6].count == 0 && fresh[5].trunc);
        // truncated old -1 (never scanned) with listed row: takes listed
        std::map<int, DgSec> unk; unk[4] = DgSec{4, -1, 0, false};
        dg_apply(unk, {4}, {{4, 2}}, true, 50);
        CHECK(unk[4].count == 2);
        dg_apply(unk, {4}, {}, true, 60);
        CHECK(unk[4].count == 2);                                     // absent, old 2 kept
    }

    // age text
    CHECK(dg_age_text(100000, 0) == "-");
    CHECK(dg_age_text(10000, 5000) == "5s");
    CHECK(dg_age_text(59999, 0 + 1) == "59s");
    CHECK(dg_age_text(60001, 1) == "1m");
    CHECK(dg_age_text(3599999 + 1, 1) == "59m");
    CHECK(dg_age_text(3600000 + 1, 1) == "1h");
    CHECK(dg_age_text(10 * 3600000ULL, 1) == "9h");

    std::printf("test_danger: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
