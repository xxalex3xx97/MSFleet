// Standalone test for fleet_registry.hpp. Build: cl /EHsc /std:c++17 /I mods\MSFleet tests\test_fleet_registry.cpp
#include "fleet_registry.hpp"
#include <cstdio>
#include <string>

static std::string trace;
static double last_dt = 0;
static int pass = 0, fail = 0;
static void check(bool ok, const char* what) { if (ok) ++pass; else { ++fail; std::printf("FAIL %s\n", what); } }

static void ta(double dt) { trace += 'A'; last_dt = dt; }
static void tb(double) { trace += 'B'; }
static void tthrow(double) { trace += 'T'; throw 1; }
static void sa() { trace += 'a'; }
static void sb() { trace += 'b'; }

int main()
{
    fleet_register({"a", nullptr, nullptr, ta, sa});
    fleet_register({"t", nullptr, nullptr, tthrow, nullptr});   // throws, null shutdown
    fleet_register({"b", nullptr, nullptr, tb, sb});
    fleet_init_all(); fleet_unreal_init_all();                  // all-null: must not crash
    check(trace.empty(), "null init skipped");
    fleet_tick_all(0.5);
    check(trace == "ATB", "throwing module does not stop others");
    check(last_dt == 0.5, "dt passed");
    trace.clear(); fleet_shutdown_all();
    check(trace == "ba", "shutdown reverse order, null skipped");
    std::printf("test_fleet_registry: %d passed, %d failed\n", pass, fail);
    return fail ? 1 : 0;
}
