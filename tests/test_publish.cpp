// FILE: tests/test_publish.cpp
// WHAT: unit checks for mb_publish.hpp (publish, version bump, unknown name, two threads, dump text, LIVE name list).
// RUN: tests\run.ps1 (step test_publish). DEPENDS ON: mods/MSFleet/mb_publish.hpp (std headers only).
#include <cstdio>
#include <string>
#include <thread>

#include "mb_publish.hpp"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main()
{
    MbPublish p;

    // a) unknown name
    CHECK(!p.get("X.txt").has_value());
    CHECK(p.version("X.txt") == 0);

    // b) publish, get, version 1
    p.publish("A.txt", "one\n");
    CHECK(p.get("A.txt").has_value() && *p.get("A.txt") == "one\n");
    CHECK(p.version("A.txt") == 1);

    // c) republish replaces the text and bumps the version
    p.publish("A.txt", "two\n");
    CHECK(*p.get("A.txt") == "two\n");
    CHECK(p.version("A.txt") == 2);

    // d) names are sorted and unique
    p.publish("B.txt", "b");
    const auto n = p.names();
    CHECK(n.size() == 2 && n[0] == "A.txt" && n[1] == "B.txt");

    // e) dump text: header per name, newline added when the text lacks one
    CHECK(p.dump() == "=== A.txt (version 2) ===\ntwo\n=== B.txt (version 1) ===\nb\n");

    // f) two threads on their own names, then two threads on one shared name
    MbPublish q;
    std::thread t1([&q] { for (int i = 0; i < 1000; ++i) q.publish("T1.txt", std::to_string(i)); });
    std::thread t2([&q] { for (int i = 0; i < 1000; ++i) q.publish("T2.txt", std::to_string(i)); });
    t1.join();
    t2.join();
    CHECK(q.version("T1.txt") == 1000 && *q.get("T1.txt") == "999");
    CHECK(q.version("T2.txt") == 1000 && *q.get("T2.txt") == "999");

    std::thread t3([&q] { for (int i = 0; i < 1000; ++i) q.publish("S.txt", "x"); });
    std::thread t4([&q] { for (int i = 0; i < 1000; ++i) q.publish("S.txt", "y"); });
    t3.join();
    t4.join();
    CHECK(q.version("S.txt") == 2000);

    // g) LIVE name list: telemetry in, IPC and state out
    CHECK(is_live_only("MiningStatus.txt"));
    CHECK(is_live_only("DockTags.json"));
    CHECK(!is_live_only("MiningCmd.txt"));
    CHECK(!is_live_only("SectorScanReq.txt"));
    CHECK(!is_live_only("FleetShips.json"));

    std::printf("test_publish: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
