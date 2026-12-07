// FILE: tests/test_selftest.cpp
// WHAT: unit checks for mb_selftest_logic.hpp (probe text with seq line, st:log token, st:mark argument, bounded log ring, token filter, narrowing).
// RUN: tests\run.ps1 (step test_selftest). DEPENDS ON: mods/MSFleet/mb_selftest_logic.hpp (std headers only).
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

#include "mb_selftest_logic.hpp"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main()
{
    // a) probe text: seq line first, then one line per entry
    const std::string t = st_text(7, {"sid=65281", "ghost=0"});
    CHECK(t == "seq=7\nsid=65281\nghost=0\n");
    CHECK(st_text(1, {}) == "seq=1\n");

    // b) st:log token
    CHECK(st_log_token("st:log:CHUNK") == "CHUNK");
    CHECK(st_log_token("st:log:") == "");
    CHECK(st_log_token("st:snap") == "");
    CHECK(st_log_token("xst:log:A") == "");

    // c) st:mark argument
    CHECK(st_mark_arg("st:mark:begin") == 1);
    CHECK(st_mark_arg("st:mark:end") == 0);
    CHECK(st_mark_arg("st:mark:middle") == -1);
    CHECK(st_mark_arg("st:mark:") == -1);

    // d) ring keeps the newest cap lines
    std::deque<std::string> r;
    for (int i = 0; i < 5; ++i) st_ring_push(r, "line " + std::to_string(i), 3);
    CHECK(r.size() == 3);
    CHECK(r.front() == "line 2" && r.back() == "line 4");

    // e) filter by token, empty token = all lines, oldest first
    std::deque<std::string> q;
    st_ring_push(q, "CHUNK a", 10);
    st_ring_push(q, "DOCK b", 10);
    st_ring_push(q, "CHUNK c", 10);
    const auto f1 = st_filter(q, "CHUNK");
    CHECK(f1.size() == 2 && f1[0] == "CHUNK a" && f1[1] == "CHUNK c");
    CHECK(st_filter(q, "").size() == 3);
    CHECK(st_filter(q, "NOPE").empty());

    // f) narrowing keeps ASCII, replaces the rest
    CHECK(st_narrow(L"ship 65281 ok") == "ship 65281 ok");
    CHECK(st_narrow(L"a\x00e9z") == "a?z");

    // g) flag line for caps (kill_switch=<0|1>)
    CHECK(st_kv_flag("kill_switch", true) == "kill_switch=1");
    CHECK(st_kv_flag("kill_switch", false) == "kill_switch=0");
    CHECK(st_text(2, {st_kv_flag("kill_switch", true)}) == "seq=2\nkill_switch=1\n");

    std::printf("test_selftest: %d checks, %d failed\n", g_pass + g_fail, g_fail);
    return g_fail == 0 ? 0 : 1;
}
