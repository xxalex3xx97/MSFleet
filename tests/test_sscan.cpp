// FILE: tests/test_sscan.cpp
// WHAT: unit checks for mb_sscan.hpp (request accept/reject, step timeline, fail paths, state line).
// RUN: tests\run.ps1 (step test_sscan). DEPENDS ON: mods/MSFleet/mb_sscan.hpp (std headers only).
#include <cstdio>
#include <string>

#include "mb_sscan.hpp"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main()
{
    // accept when idle
    {
        SsSt st;
        CHECK(ss_request(st, 1, 7));
        CHECK(st.ph == SS_PLACE && st.sector == 7 && st.seq == 1);
    }

    // second request while busy rejected, seq consumed
    {
        SsSt st;
        CHECK(ss_request(st, 1, 7));
        CHECK(!ss_request(st, 2, 9));
        CHECK(st.sector == 7 && st.seq == 2);
        CHECK(!ss_request(st, 3, 9)); // seq 3 while busy: still rejected
        CHECK(st.seq == 3);
    }

    // old seq rejected
    {
        SsSt st;
        CHECK(ss_request(st, 5, 1));
        ss_step(st, 0, true, true);
        ss_step(st, 6000, true, true); // finish -> IDLE
        CHECK(st.ph == SS_IDLE);
        CHECK(!ss_request(st, 4, 2));
        CHECK(st.ph == SS_IDLE && st.seq == 5);
    }

    // no ref ship -> done + fail msg
    {
        SsSt st;
        ss_request(st, 1, 3);
        SsOut o = ss_step(st, 0, false, true);
        CHECK(o.act == SS_NONE && o.done && !o.ok);
        CHECK(std::string(o.msg) == "no fleet ship in that system");
        CHECK(st.ph == SS_IDLE);
    }

    // happy path: DO_PLACE, NONE before 6 s, DO_COUNT at 6 s ok + done, IDLE after
    {
        SsSt st;
        ss_request(st, 1, 3);
        SsOut o = ss_step(st, 1000, true, true);
        CHECK(o.act == SS_DO_PLACE && !o.done);
        o = ss_step(st, 1000 + 5999, true, true);
        CHECK(o.act == SS_NONE && !o.done);
        o = ss_step(st, 1000 + 6000, true, true);
        CHECK(o.act == SS_DO_COUNT && o.done && o.ok);
        CHECK(st.ph == SS_IDLE);
    }

    // place failure fails
    {
        SsSt st;
        ss_request(st, 1, 3);
        ss_step(st, 0, true, true);
        SsOut o = ss_step(st, 100, true, false);
        CHECK(o.done && !o.ok && o.act == SS_NONE);
        CHECK(std::string(o.msg) == "chunks not loaded");
        CHECK(st.ph == SS_IDLE);
    }

    // timeout fails and returns IDLE (timeout checked before settle)
    {
        SsSt st;
        ss_request(st, 1, 3);
        ss_step(st, 0, true, true);
        SsOut o = ss_step(st, 20000, true, true);
        CHECK(o.done && !o.ok && o.act == SS_NONE);
        CHECK(std::string(o.msg) == "scan timed out");
        CHECK(st.ph == SS_IDLE);
    }

    // ss_state_line strips '|' and newlines from msg
    {
        CHECK(ss_state_line("idle", 3, 2, "a|b\nc") == "idle|3|2|a b c\n");
        CHECK(ss_state_line("done", 0, -1, "") == "done|0|-1|\n");
    }

    std::printf("test_sscan: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
