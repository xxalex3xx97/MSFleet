// FILE: mods/MSFleet/mb_registry_logic.hpp
// WHAT: pure helpers for the rock registry client (mb_registry.hpp). The registry itself (table, seed, cache, queries) lives in MSCore
//       (API 16, msc_rockreg*.hpp); this file keeps only what Fleet consumers still need: the metre frame helpers, the RegRock row a
//       query returns, the blocking radius rule and the mining world gate.
// WHY separate: no UE / Windows calls, so tests/test_logic.cpp runs it alone.
// DEPENDS ON (exact): mb_logic.hpp (REG_RAD_UNKNOWN_M), std headers.
// UNITS: all positions and radii in METRES, absolute frame = chunk * REG_CHUNK_M + loc_raw / raw_per_m (REG_CHUNK_M = 2048 m = 134217728 raw
//        per chunk; raw_per_m = g_raw_per_m, 65536 by default). Same frame as DOCK_CHUNK_M in mb_mining.hpp and the MSCore registry.
// USED BY: mb_registry.hpp (client), mb_mining.hpp, mb_bubble.hpp, mb_steer.hpp, mb_escort.hpp, tests/test_logic.cpp.
#pragma once
#include "mb_logic.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace
{
    // WHAT: save chunk edge (m). 134217728 raw per chunk at 65536 raw per m.
    constexpr double REG_CHUNK_M = 2048.0;

    // WHAT: one rock row from the MSCore registry: id = save object id, sys = solar system, centre (m, absolute), rad_m valid when rad_known.
    struct RegRock
    {
        int id = 0;
        int sys = 0;
        bool alive = true;
        bool rad_known = false;
        double c[3] = {0, 0, 0};
        double rad_m = 0.0;
    };

    // WHAT: blocking/surface radius (m) of a registry rock: its read radius, or REG_RAD_UNKNOWN_M until the radius is read.
    // WHY: an unread rock counts as big as the conservative default, so the path check never misses it.
    inline double reg_eff_rad(const RegRock& r) { return r.rad_known ? std::max(0.0, r.rad_m) : REG_RAD_UNKNOWN_M; }

    // WHAT: absolute metres of a save object position: chunk (3 ints) * REG_CHUNK_M + loc_raw / raw_per_m.
    inline void reg_abs_m(const int64_t ch[3], const double loc_raw[3], double raw_per_m, double out[3])
    {
        for (int i = 0; i < 3; ++i) out[i] = static_cast<double>(ch[i]) * REG_CHUNK_M + loc_raw[i] / raw_per_m;
    }

    // WHAT: chunk of a metre position (floor(m / REG_CHUNK_M) per axis).
    inline void reg_chunk_of_m(const double p[3], int64_t c[3])
    {
        for (int i = 0; i < 3; ++i) c[i] = static_cast<int64_t>(std::floor(p[i] / REG_CHUNK_M));
    }

    // WHAT: true when the mining tick may run: a game world is loaded (world_ok) and no world change is pending (world_wait).
    // WHY: mining steps read ship and rock objects; while a save loads or the world is lost they are freed (fault freeze in mine_sample).
    inline bool mining_world_ready(bool world_ok, bool world_wait)
    {
        return world_ok && !world_wait;
    }
}
