// FILE: mods/MSFleet/mb_mscore.hpp
// WHAT: loads the MSCore DLL (ue4ss/Mods/MSCore/dlls/main.dll) and resolves its exports (API 2). Command plumbing, orders, autopilot, filters, warp primitives, sector list, docks, items and the map pin forward to it. Game class names (asteroid, station, containers) come from MSCore_class by logical name (ms_cls).
// WHY: the stateless game calls moved into MSCore so every mod shares one copy. Mining keeps its state machines and only forwards the primitives.
// DEPENDS ON: mb_common (get_dll_dir, log_line, STR).
// USED BY: mb_orders (add_input, orders, autopilot), mb_steer (view_send), mb_warpreal (throttle), mb_filters, mb_docks, mb_warp, mb_belt, mb_pin, mb_dockjob, dllmain.
// NOTE: MsFilterRow and MsSector must match F:\MSCore\cpp\MSCore\msc_api.hpp (same layout, same sizes).
#pragma once

#include <algorithm>
#include <cmath>
#include <map>
#include <chrono>
#include <string>
#include <vector>
#include "mb_deadrows.hpp"   // dr_drop: corpse rows (hull <= 0) are dropped at ms_enemies_near
#include "sc_flight_abi.h"   // MsFlight, FL_*, FF_* (SC6-D3a copy of msc_api.hpp, build.ps1 copies it)

namespace
{
    // one logistic filter row: item (UObject*), amount, action (0 LIMIT, 1 BUFFER)
    struct MsFilterRow
    {
        void* item;
        int32_t amount;
        int32_t action;
    };

    // one sector: save id, solar system id, ore count, chunk, half extents, warp arrival distance (raw), ore items (UObject*, max 40), display name
    struct MsSector
    {
        int32_t id;
        int32_t sys;
        int32_t nores;
        int32_t pad;
        long long ch[3];
        long long he[3];
        long long warp_dist;
        void* ores[40];
        wchar_t name[96];
    };

    static_assert(sizeof(MsFilterRow) == 16, "MsFilterRow layout must match msc_api.hpp");
    static_assert(sizeof(MsSector) == 584, "MsSector layout must match msc_api.hpp");

    // one station: save id, in-game name
    struct MsStationName {int32_t id; int32_t pad; wchar_t name[96];};
    static_assert(sizeof(MsStationName)==200,"layout must match msc_stnames.hpp");

    // one scanned object (ship, asteroid, station), layout from MSCore msc_api.hpp
    struct MsScanRow
    {
        void* obj;              // off 0: save object (ship, station, asteroid save object), or the rock actor for loaded rows
        void* actor;            // off 8: rock actor or the object's Actor property, or null
        int32_t id;             // off 16: save object id (ObjectId for loaded rock rows)
        int32_t kind;           // off 20
        int32_t sys;            // off 24: solar system id
        int32_t loaded;         // off 28: rock actor exists in the world
        int32_t docked;         // off 32
        int32_t piloted;        // off 36: the player pilots this ship
        int32_t dock_id;        // off 40
        int32_t hull;           // off 44
        int32_t max_hull;       // off 48
        int32_t order_idx;      // off 52
        int32_t order_dock;     // off 56
        int32_t world_ok;       // off 60
        long long ch[3];        // off 64
        long long loc[3];       // off 88
        double world[3];        // off 112
        int32_t nores;          // off 136 (+4 pad)
        void* ores[8];          // off 144: ore item objects
        wchar_t name[64];       // off 208
        wchar_t type[64];       // off 336
        wchar_t oname[64];      // off 464
        wchar_t order[48];      // off 592
    };
    static_assert(sizeof(MsScanRow) == 688, "MsScanRow layout must match msc_api.hpp");


    // API 16 rock registry (layout from MSCore msc_api.hpp). Metres; frame = chunk * 2048 + loc_raw / 65536.
    struct MsRegRock { int32_t id, sys, flags, pad; double c[3]; double rad_m; };   // flags bit0 alive, bit1 radius known
    struct MsRegShip { int32_t sid, sys, has_seg, pad; double p[3]; double q[3]; };
    struct MsRegState { int32_t world_ok, world_wait, seeding, near_done; int64_t rocks, alive; uint64_t version; };
    static_assert(sizeof(MsRegRock) == 48, "MsRegRock layout must match msc_api.hpp");
    static_assert(sizeof(MsRegShip) == 64, "MsRegShip layout must match msc_api.hpp");
    static_assert(sizeof(MsRegState) == 40, "MsRegState layout must match msc_api.hpp");
    struct MsEnemy { int32_t id; int32_t sys; int32_t hull; int32_t pad; double d_m; double rel_m[3]; };
    // enemy AI state from MSCore_enemy_motion (API 24, optional). loc_ok = the enemy TargetLocation is known; loc_rel_m is relative to the ship the call named, same axes as MsEnemy.rel_m.
    struct EnemyMotion { int task = -1; double attack_speed_mps = 0, fatigue = 0, fatigue_frames = 0, flyaway_frames = 0, avoid_frames = 0; int target_id = -1; bool loc_ok = false; double loc_rel_m[3] = {0, 0, 0}; double rot_speed = 0, attack_distance_m = 0, avoid_dist_m = -1, avoid_speed_mps = -1; };
    static_assert(sizeof(MsEnemy) == 48, "MsEnemy mirrors MSCore C API");
    // API 26 MSCore_enemy_stations row (mirrors cpp/MSCore/msc_estation_logic.hpp). flags: bit0 alive, bit1 hull unreadable, bit2 radius known (radius_m = -1 otherwise). build_pct -1 unknown.
    struct MsEnemyStation { int32_t id; int32_t sys; int32_t hull; int32_t max_hull; int32_t flags; int32_t build_pct; double d_m; double rel_m[3]; double radius_m; };
    static_assert(sizeof(MsEnemyStation) == 64, "MsEnemyStation mirrors MSCore C API");
    // API 27 MSCore_floaters row (mirrors cpp/MSCore/msc_floaters_logic.hpp): sector with at least one floating ore, ch = sector centre chunk.
    struct MsFloaterSec { int32_t id; int32_t sys; int32_t count; int32_t pad; int64_t ch[3]; };
    static_assert(sizeof(MsFloaterSec) == 40, "MsFloaterSec mirrors MSCore C API");

    // WHAT: resolved MSCore entry points. h is the loaded module (nullptr = not loaded).
    struct MsApi
    {
        HMODULE h = nullptr;
        int (*api)() = nullptr;
        int (*add_input)(int, void*, wchar_t*, int) = nullptr;
        int (*view_send)(int, long long, long long, wchar_t*, int) = nullptr;
        int (*throttle)(int, int, wchar_t*, int) = nullptr;
        void* (*find_item)(const char*, wchar_t*, int) = nullptr;
        int (*find_dock)(const char*, wchar_t*, int) = nullptr;
        int (*new_order)(int, const wchar_t*, wchar_t*, int) = nullptr;
        int (*update_order)(int, int, void*, int, int, wchar_t*, int) = nullptr;
        int (*delete_order)(int, int, wchar_t*, int) = nullptr;
        int (*autopilot)(int, int, wchar_t*, int) = nullptr;
        int (*skip_to)(int, int, int*, int*, wchar_t*, int) = nullptr;
        int (*filter_send)(int, int, void*, int, int, int, wchar_t*, int) = nullptr;
        int (*filters_read)(void*, MsFilterRow*, int) = nullptr;
        int (*warp_send)(int, int, const long long*, const long long*, int, int, wchar_t*, int) = nullptr;
        int (*arrival)(void*, int, const long long*, long long, long long*, wchar_t*, int) = nullptr;
        int (*jump_cost)(void*, int, const long long*, int*, wchar_t*, int) = nullptr;
        int (*chunk_of)(void*, long long*) = nullptr;
        int (*axes_of)(void*, const wchar_t*, long long*) = nullptr;
        int (*sys_id)(void*) = nullptr;
        int (*sec_warp_dist)(void*, long long*) = nullptr;
        int (*sectors)(MsSector*, int) = nullptr;
        int (*pin_ensure)() = nullptr;
        int (*pinned)() = nullptr;
        int (*chunk_hold2)(int, int, const long long*, int, wchar_t*, int) = nullptr;
        int (*chunk_release)(int) = nullptr;
        int (*chunk_ready)(wchar_t*, int) = nullptr;
        int (*chunk_stats)(int*, int*) = nullptr;   // optional (MSCore 28+): missing = Combat counter shows '-'
        int (*cls)(const char*, char*, int) = nullptr;
        int (*ship_shields)(void*, int*, int*) = nullptr;
        int (*ship_hull)(void*, int*, int*) = nullptr;   // optional (MSCore 14+): missing = hull unreadable
        int (*ship_flight)(int, int, MsFlight*) = nullptr;
        int (*ship_set_throttle)(int, int, wchar_t*, int) = nullptr;
        int (*ship_zero)(int, wchar_t*, int) = nullptr;
        int (*ship_repair)(int, int, int, wchar_t*, int) = nullptr;
        int (*ship_repair_need)(int) = nullptr;
        int (*world_paused)() = nullptr;
        int (*world_key)(char*, int, int*, int*) = nullptr;   // optional (MSCore API 35): missing = world key unknown
        int (*stations)(MsStationName*, int) = nullptr;
        int (*scan)(int, long long, const char*, int, int, MsScanRow*, int) = nullptr;
        int (*ship_mining_caps)(void*) = nullptr;   // optional (MSCore 15+): missing = mining laser gate off
        int (*ship_caps)(void*) = nullptr;   // optional (MSCore 17+): missing = ship caps unknown (roles not greyed)
        int (*enemies_near)(int, double, MsEnemy*, int) = nullptr;   // optional (MSCore 18+): missing = no fight
        int (*enemy_stations)(int, double, MsEnemyStation*, int) = nullptr;   // optional (MSCore API 26): missing = no station targeting
        int (*floaters)(MsFloaterSec*, int) = nullptr;   // optional (MSCore API 27): missing = clutter unknown
        int (*ship_threat)(int, double, int*, int*, int*, double*) = nullptr;   // optional: missing = no signal 2
        int (*ship_strafe)(int, int, double, wchar_t*, int) = nullptr;   // optional (MSCore API 22): missing = no strafe
        int (*strafe_tick)() = nullptr;                                 // optional (MSCore_strafe_tick)
        int (*ship_strafe_zero)(int) = nullptr;                       // optional (MSCore API 22)
        int (*spawn_practice_enemy)(int, wchar_t*, int) = nullptr;   // optional: missing = no spawn
        int (*ship_fire)(int, int, wchar_t*, int) = nullptr;        // optional (MSCore 18+): missing = no fire
        int (*ship_weapon_range)(int) = nullptr;                     // optional (MSCore 18+): missing = range unknown
        int (*enemy_velocity)(int, double*, double*, wchar_t*, int) = nullptr;   // optional (MSCore API 23): missing = position-delta velocity
        int (*enemy_motion)(int, int, double*, wchar_t*, int) = nullptr;                          // optional (MSCore API 24): missing = measured-velocity model only
        int (*ship_guns)(int, double*, wchar_t*, int) = nullptr;                                 // optional (MSCore API 25): missing = bullet speed from INI
        int (*sim_rate)(double*, int*, double*, wchar_t*, int) = nullptr;                        // optional (MSCore API 25): missing = sim rate fallback 22.4
        int (*enemy_aim)(int, double*, wchar_t*, int) = nullptr;                                 // optional (MSCore API 23): missing = no enemy_aim calibration probe
        int (*dock_kind)(void*) = nullptr;   // optional (MSCore 18+): missing = docks count as Normal
        int (*dock_listed)(void*) = nullptr;   // optional (MSCore API 30): missing = no removed-dock filter
        int (*heal_ship_dock)(int, wchar_t*, int) = nullptr;   // optional (MSCore API 31): missing = no ghost-dock heal
        int (*jump_cancel)(int, wchar_t*, int) = nullptr;   // optional (MSCore API 32): missing = no jump-target cancel
        int (*presence_step)(int, int, int, int*) = nullptr;   // optional (MSCore 15+): missing = mining laser gate off
        int (*ship_inv_ids)(int, int*) = nullptr;   // optional (MSCore API 33): missing = self-test inventory steps SKIP
        int (*inv_slots)(int, wchar_t*, int) = nullptr;   // optional (MSCore API 33): missing = no slot list
        int (*inv_move_to)(int, int, int, int, int, wchar_t*, int) = nullptr;   // optional (MSCore API 33, 0.7.5): missing = no inventory move
        // optional (MSCore 16+, 0.8.15): rock registry. Any missing = registry unavailable (mb_registry.hpp logs it once)
        int (*rockreg_feed)(int, const MsRegShip*, int, const int*, int) = nullptr;
        int (*rockreg_state)(MsRegState*) = nullptr;
        int (*rockreg_get)(int, MsRegRock*) = nullptr;
        int (*rockreg_box)(int, const double*, const double*, MsRegRock*, int) = nullptr;
        int (*rockreg_seg)(int, const double*, const double*, double, MsRegRock*, int) = nullptr;
        int (*rockreg_nearest_n)(int, void*, const double*, const int*, int, double, int, MsRegRock*, double*) = nullptr;
        int (*rockreg_nearest_surface)(int, const double*, int, double, MsRegRock*, double*) = nullptr;
        int (*rockreg_area_ready)(int, const double*) = nullptr;
        int (*rockreg_report)(int, int, const double*, double, wchar_t*, int) = nullptr;
        int (*rockreg_count)(int, void*, const double*, double) = nullptr;   // optional (MSCore 34, 0.10.1): exact alive count, no cap; missing = nearest_n fallback capped at 64
    };
    MsApi g_ms;

    // WHAT: loads MSCore once and resolves the exports. true when ready. On failure err says why and the call is retried on the next use.
    // WHY: MSCore may be missing or older than this mod; the mod must report that instead of crashing. API 2 is needed for the order, warp and sector exports.
    bool ms_load(std::wstring& err)
    {
        if (g_ms.h) return true;
        static bool logged = false;
        auto path = (get_dll_dir() / L"../../MSCore/dlls/main.dll").lexically_normal();
        HMODULE h = LoadLibraryW(path.c_str());
        MsApi m;
        m.h = h;
        if (h)
        {
            m.api = reinterpret_cast<int (*)()>(GetProcAddress(h, "MSCore_api"));
            m.add_input = reinterpret_cast<int (*)(int, void*, wchar_t*, int)>(GetProcAddress(h, "MSCore_add_input"));
            m.view_send = reinterpret_cast<int (*)(int, long long, long long, wchar_t*, int)>(GetProcAddress(h, "MSCore_view_send"));
            m.throttle = reinterpret_cast<int (*)(int, int, wchar_t*, int)>(GetProcAddress(h, "MSCore_throttle"));
            m.find_item = reinterpret_cast<void* (*)(const char*, wchar_t*, int)>(GetProcAddress(h, "MSCore_find_item"));
            m.find_dock = reinterpret_cast<int (*)(const char*, wchar_t*, int)>(GetProcAddress(h, "MSCore_find_dock"));
            m.new_order = reinterpret_cast<int (*)(int, const wchar_t*, wchar_t*, int)>(GetProcAddress(h, "MSCore_new_order"));
            m.update_order = reinterpret_cast<int (*)(int, int, void*, int, int, wchar_t*, int)>(GetProcAddress(h, "MSCore_update_order"));
            m.delete_order = reinterpret_cast<int (*)(int, int, wchar_t*, int)>(GetProcAddress(h, "MSCore_delete_order"));
            m.autopilot = reinterpret_cast<int (*)(int, int, wchar_t*, int)>(GetProcAddress(h, "MSCore_autopilot"));
            m.skip_to = reinterpret_cast<int (*)(int, int, int*, int*, wchar_t*, int)>(GetProcAddress(h, "MSCore_skip_to"));
            m.filter_send = reinterpret_cast<int (*)(int, int, void*, int, int, int, wchar_t*, int)>(GetProcAddress(h, "MSCore_filter_send"));
            m.filters_read = reinterpret_cast<int (*)(void*, MsFilterRow*, int)>(GetProcAddress(h, "MSCore_filters_read"));
            m.warp_send = reinterpret_cast<int (*)(int, int, const long long*, const long long*, int, int, wchar_t*, int)>(GetProcAddress(h, "MSCore_warp_send"));
            m.arrival = reinterpret_cast<int (*)(void*, int, const long long*, long long, long long*, wchar_t*, int)>(GetProcAddress(h, "MSCore_arrival"));
            m.jump_cost = reinterpret_cast<int (*)(void*, int, const long long*, int*, wchar_t*, int)>(GetProcAddress(h, "MSCore_jump_cost"));
            m.chunk_of = reinterpret_cast<int (*)(void*, long long*)>(GetProcAddress(h, "MSCore_chunk_of"));
            m.axes_of = reinterpret_cast<int (*)(void*, const wchar_t*, long long*)>(GetProcAddress(h, "MSCore_axes_of"));
            m.sys_id = reinterpret_cast<int (*)(void*)>(GetProcAddress(h, "MSCore_sys_id"));
            m.sec_warp_dist = reinterpret_cast<int (*)(void*, long long*)>(GetProcAddress(h, "MSCore_sec_warp_dist"));
            m.sectors = reinterpret_cast<int (*)(MsSector*, int)>(GetProcAddress(h, "MSCore_sectors"));
            m.pin_ensure = reinterpret_cast<int (*)()>(GetProcAddress(h, "MSCore_pin_ensure"));
            m.pinned = reinterpret_cast<int (*)()>(GetProcAddress(h, "MSCore_pinned"));
            m.chunk_hold2 = reinterpret_cast<int (*)(int, int, const long long*, int, wchar_t*, int)>(GetProcAddress(h, "MSCore_chunk_hold2"));
            m.chunk_release = reinterpret_cast<int (*)(int)>(GetProcAddress(h, "MSCore_chunk_release"));
            m.chunk_ready = reinterpret_cast<int (*)(wchar_t*, int)>(GetProcAddress(h, "MSCore_chunk_ready"));
            m.chunk_stats = reinterpret_cast<int (*)(int*, int*)>(GetProcAddress(h, "MSCore_chunk_stats"));   // optional (28)
            m.cls = reinterpret_cast<int (*)(const char*, char*, int)>(GetProcAddress(h, "MSCore_class"));
            m.ship_shields = reinterpret_cast<int (*)(void*, int*, int*)>(GetProcAddress(h, "MSCore_ship_shields"));
            m.ship_hull = reinterpret_cast<int (*)(void*, int*, int*)>(GetProcAddress(h, "MSCore_ship_hull"));   // optional: missing = hull % off
            m.ship_flight = reinterpret_cast<int (*)(int, int, MsFlight*)>(GetProcAddress(h, "MSCore_ship_flight"));
            m.ship_set_throttle = reinterpret_cast<int (*)(int, int, wchar_t*, int)>(GetProcAddress(h, "MSCore_ship_set_throttle"));
            m.ship_repair = reinterpret_cast<int (*)(int, int, int, wchar_t*, int)>(GetProcAddress(h, "MSCore_ship_repair"));
            m.ship_repair_need = reinterpret_cast<int (*)(int)>(GetProcAddress(h, "MSCore_ship_repair_need"));
            m.ship_zero = reinterpret_cast<int (*)(int, wchar_t*, int)>(GetProcAddress(h, "MSCore_ship_zero"));
            m.world_paused = reinterpret_cast<int (*)()>(GetProcAddress(h, "MSCore_world_paused"));
            m.world_key = reinterpret_cast<int (*)(char*, int, int*, int*)>(GetProcAddress(h, "MSCore_world_key"));   // optional (35)
            m.stations = reinterpret_cast<int (*)(MsStationName*, int)>(GetProcAddress(h, "MSCore_stations"));   // optional: missing = station names off
            m.scan = reinterpret_cast<int (*)(int, long long, const char*, int, int, MsScanRow*, int)>(GetProcAddress(h, "MSCore_scan"));   // optional: missing = piloted ship unknown
            m.ship_mining_caps = reinterpret_cast<int (*)(void*)>(GetProcAddress(h, "MSCore_ship_mining_caps"));   // optional (15+): missing = mining laser gate off
            m.ship_caps = reinterpret_cast<int (*)(void*)>(GetProcAddress(h, "MSCore_ship_caps"));   // optional (17+)
            m.enemies_near = reinterpret_cast<int (*)(int, double, MsEnemy*, int)>(GetProcAddress(h, "MSCore_enemies_near"));   // optional (MSCore 18+)
            m.enemy_stations = reinterpret_cast<int (*)(int, double, MsEnemyStation*, int)>(GetProcAddress(h, "MSCore_enemy_stations"));   // optional (26)
            m.floaters = reinterpret_cast<int (*)(MsFloaterSec*, int)>(GetProcAddress(h, "MSCore_floaters"));   // optional (27)
            m.ship_threat = reinterpret_cast<int (*)(int, double, int*, int*, int*, double*)>(GetProcAddress(h, "MSCore_ship_threat"));   // optional
            m.ship_strafe = reinterpret_cast<int (*)(int, int, double, wchar_t*, int)>(GetProcAddress(h, "MSCore_ship_strafe"));   // optional (22)
            m.ship_strafe_zero = reinterpret_cast<int (*)(int)>(GetProcAddress(h, "MSCore_ship_strafe_zero"));   // optional (22)
            m.strafe_tick = reinterpret_cast<int (*)()>(GetProcAddress(h, "MSCore_strafe_tick"));   // optional
            m.spawn_practice_enemy =reinterpret_cast<int (*)(int, wchar_t*, int)>(GetProcAddress(h, "MSCore_spawn_practice_enemy"));   // optional
            m.ship_fire = reinterpret_cast<int (*)(int, int, wchar_t*, int)>(GetProcAddress(h, "MSCore_ship_fire"));   // optional (MSCore 18+)
            m.ship_weapon_range = reinterpret_cast<int (*)(int)>(GetProcAddress(h, "MSCore_ship_weapon_range"));   // optional (MSCore 18+)
            m.enemy_velocity = reinterpret_cast<int (*)(int, double*, double*, wchar_t*, int)>(GetProcAddress(h, "MSCore_enemy_velocity"));   // optional (23)
            m.enemy_aim = reinterpret_cast<int (*)(int, double*, wchar_t*, int)>(GetProcAddress(h, "MSCore_enemy_aim"));   // optional (23)
            m.enemy_motion = reinterpret_cast<int (*)(int, int, double*, wchar_t*, int)>(GetProcAddress(h, "MSCore_enemy_motion"));   // optional (24)
            m.ship_guns = reinterpret_cast<int (*)(int, double*, wchar_t*, int)>(GetProcAddress(h, "MSCore_ship_guns"));   // optional (25)
            m.sim_rate = reinterpret_cast<int (*)(double*, int*, double*, wchar_t*, int)>(GetProcAddress(h, "MSCore_sim_rate"));   // optional (25)
            m.dock_kind = reinterpret_cast<int (*)(void*)>(GetProcAddress(h, "MSCore_dock_kind"));   // optional (18+)
            m.dock_listed = reinterpret_cast<int (*)(void*)>(GetProcAddress(h, "MSCore_dock_listed"));   // optional (30+)
            m.heal_ship_dock = reinterpret_cast<int (*)(int, wchar_t*, int)>(GetProcAddress(h, "MSCore_heal_ship_dock"));   // optional (31)
            m.jump_cancel = reinterpret_cast<int (*)(int, wchar_t*, int)>(GetProcAddress(h, "MSCore_jump_cancel"));   // optional (32)
            m.presence_step = reinterpret_cast<int (*)(int, int, int, int*)>(GetProcAddress(h, "MSCore_presence_step"));   // optional (15+): missing = mining laser gate off
            m.ship_inv_ids = reinterpret_cast<int (*)(int, int*)>(GetProcAddress(h, "MSCore_ship_inv_ids"));   // optional (33)
            m.inv_slots = reinterpret_cast<int (*)(int, wchar_t*, int)>(GetProcAddress(h, "MSCore_inv_slots"));   // optional (33)
            m.inv_move_to = reinterpret_cast<int (*)(int, int, int, int, int, wchar_t*, int)>(GetProcAddress(h, "MSCore_inv_move_to"));   // optional (33)
            m.rockreg_feed = reinterpret_cast<int (*)(int, const MsRegShip*, int, const int*, int)>(GetProcAddress(h, "MSCore_rockreg_feed"));
            m.rockreg_state = reinterpret_cast<int (*)(MsRegState*)>(GetProcAddress(h, "MSCore_rockreg_state"));
            m.rockreg_get = reinterpret_cast<int (*)(int, MsRegRock*)>(GetProcAddress(h, "MSCore_rockreg_get"));
            m.rockreg_box = reinterpret_cast<int (*)(int, const double*, const double*, MsRegRock*, int)>(GetProcAddress(h, "MSCore_rockreg_box"));
            m.rockreg_seg = reinterpret_cast<int (*)(int, const double*, const double*, double, MsRegRock*, int)>(GetProcAddress(h, "MSCore_rockreg_seg"));
            m.rockreg_nearest_n = reinterpret_cast<int (*)(int, void*, const double*, const int*, int, double, int, MsRegRock*, double*)>(GetProcAddress(h, "MSCore_rockreg_nearest_n"));
            m.rockreg_nearest_surface = reinterpret_cast<int (*)(int, const double*, int, double, MsRegRock*, double*)>(GetProcAddress(h, "MSCore_rockreg_nearest_surface"));
            m.rockreg_area_ready = reinterpret_cast<int (*)(int, const double*)>(GetProcAddress(h, "MSCore_rockreg_area_ready"));
            m.rockreg_report = reinterpret_cast<int (*)(int, int, const double*, double, wchar_t*, int)>(GetProcAddress(h, "MSCore_rockreg_report"));
            m.rockreg_count = reinterpret_cast<int (*)(int, void*, const double*, double)>(GetProcAddress(h, "MSCore_rockreg_count"));   // optional (34)
        }
        const bool full = m.api && m.add_input && m.view_send && m.throttle && m.find_item && m.find_dock && m.new_order &&
                          m.update_order && m.delete_order && m.autopilot && m.skip_to && m.filter_send && m.filters_read &&
                          m.warp_send && m.arrival && m.jump_cost && m.chunk_of && m.axes_of && m.sys_id && m.sec_warp_dist &&
                          m.sectors && m.pin_ensure && m.pinned;
        if (!h || !full || m.api() < 2)
        {
            if (h) FreeLibrary(h);
            err = L"MSCore not installed or too old (needs API 2)";
            if (!logged) { logged = true; log_line(std::wstring(STR("MSCORE load failed: ")) + path.wstring()); }
            return false;
        }
        g_ms = m;
        if (!logged) { logged = true; log_line(std::wstring(STR("MSCORE loaded: ")) + path.wstring()); }
        return true;
    }

    // WHAT: true when MSCore has the chunk hold exports (0.8.7+). Not part of ms_load's API 2 check: an older MSCore keeps the mod running with chunk hold off.
    bool ms_chunk_ok(std::wstring& why)
    {
        if (!ms_load(why)) return false;
        if (!g_ms.chunk_hold2 || !g_ms.chunk_release || !g_ms.chunk_ready)
        {
            why = L"MSCore too old for chunk hold (needs 0.8.7 or newer)";
            return false;
        }
        return true;
    }

    // WHAT: game class name for a logical name from MSCore (MSCore_class, 0.8.10+). Empty = MSCore missing/too old/unknown: caller turns its feature off. Cached once found. Game thread only.
    std::wstring ms_cls(const char* logical) {
        static std::map<std::string, std::wstring> cache;
        auto it = cache.find(logical); if (it != cache.end()) return it->second;
        std::wstring err; if (!ms_load(err)) return std::wstring();
        if (!g_ms.cls) { static bool warned = false; if (!warned) { warned = true; log_line(STR("MSCore too old (needs 0.8.10): asteroid, station and container features are off")); } return std::wstring(); }
        char buf[96] = {}; if (!g_ms.cls(logical, buf, static_cast<int>(sizeof(buf)))) return std::wstring();
        std::wstring w(buf, buf + strlen(buf)); cache[logical] = w; return w; }

    // WHAT: true when MSCore has the ship exports (0.8.12+: MSCore_class and MSCore_ship_shields). Not part of ms_load's API 2 check: an older MSCore keeps the mod running with ship features off.
    bool ms_ships_ok(std::wstring& why)
    {
        if (!ms_load(why)) return false;
        if (!g_ms.cls || !g_ms.ship_shields)
        {
            why = L"MSCore too old for ship shields (needs 0.8.12)";
            return false;
        }
        return true;
    }

    // WHAT: game class name of the player ship (logical 'ship'). Empty = MSCore missing or too old: callers skip their ship work (logged once here). Cached once found. Game thread only.
    // WHY: the class name is game-fragile; the mod never holds it.
    std::wstring ms_ship_cls()
    {
        static std::wstring cached;
        if (!cached.empty()) return cached;
        static bool warned = false;
        std::wstring why;
        if (ms_ships_ok(why)) cached = ms_cls("ship");
        if (cached.empty() && !warned) { warned = true; log_line(STR("MSCore ship class unavailable (needs 0.8.12): ship features are off")); }
        return cached;
    }

    // WHAT: mining caps of a ship from MSCore_ship_mining_caps (15+): bit0 MiningLaser, bit1 ItemScooper. -1 unknown, -2 MSCore module off, or export / MSCore missing or null ship.
    // WHY: the Fleet laser gate reads the weapons through MSCore; the mod holds no weapon class names.
    // WHAT: laser gate availability, resolved once on first use: 1 ready, 2 MSCore not loaded, 3 export missing (MSCore too old). The cause is logged once here.
    // WHY: the gate runs per ship per scan; the lookup and the log line must not repeat.
    int g_laser_gate = 0;
    int ms_laser_gate()
    {
        if (g_laser_gate != 0) return g_laser_gate;
        std::wstring why;
        if (!ms_load(why)) { g_laser_gate = 2; log_line(STR("MSCore not loaded: mining laser gate off")); }
        else if (!g_ms.ship_mining_caps || !g_ms.presence_step) { g_laser_gate = 3; log_line(STR("MSCore too old (needs 0.8.15): mining laser gate off")); }
        else g_laser_gate = 1;
        return g_laser_gate;
    }

    int ms_mining_caps(UObject* ship)
    {
        if (!ship || ms_laser_gate() != 1) return -1;
        const int r = g_ms.ship_mining_caps(static_cast<void*>(ship));
        static bool off_logged = false;
        if (r == -2 && !off_logged) { off_logged = true; log_line(STR("MSCore ships module is off: mining laser gate cannot decide")); }
        return r;
    }

    // WHAT: ship caps from MSCore_ship_caps (17+): bit1 mining laser, 2 scooper, 4 attack weapon, 8 auto defence, 16 tractor, 32 reserved. -1 unknown, -2 ships module off, or export / MSCore missing or null ship.
    // WHY: role availability reads capabilities through MSCore; the mod holds no weapon class names.
    int ms_ship_caps(UObject* ship)
    {
        if (!ship || ms_laser_gate() != 1) return -1;
        static bool old_logged = false;
        if (!g_ms.ship_caps) { if (!old_logged) { old_logged = true; log_line(STR("MSCore too old (needs 0.9.x): role availability not checked")); } return -1; }
        return g_ms.ship_caps(static_cast<void*>(ship));
    }

    // WHAT: enemies near a ship from MSCore_enemies_near (18+). Returns rows written, -1 missing export / fault, -2 combat module off.
    // WHY: the escort fight reads threats through MSCore; without the export it sees none (fail closed).
    int ms_enemies_near(int sid, double r, MsEnemy* out, int max)
    {
        if (ms_laser_gate() != 1 || !g_ms.enemies_near) return -1;
        const int n = g_ms.enemies_near(sid, r, out, max);
        return n > 0 && out ? dr_drop(out, n < max ? n : max, g_dr_dead) : n;   // corpses (hull <= 0 / alive bit clear) are GONE for every caller (belt and braces with MSCore 1b2e792)
    }

    // WHAT: enemy STATIONS near a ship as MsEnemy rows (pad bit4 = station) via MSCore_enemy_stations (API 26). Returns rows written, -1 export missing / fault, -2 module off, 0 none. Corpses dropped (ids into g_dr_dead).
    int ms_stations_as_enemies(int sid, double r, MsEnemy* out, int max)
    {
        if (ms_laser_gate() != 1 || !g_ms.enemy_stations || !out || max <= 0) return -1;
        MsEnemyStation tmp[16];
        const int cap = max < 16 ? max : 16;
        const int n = g_ms.enemy_stations(sid, r, tmp, cap);
        if (n <= 0) return n;
        return dr_stations(tmp, n < cap ? n : cap, out, max, g_dr_dead, g_st_info);
    }

    // WHAT: floating ore per sector from MSCore_floaters (API 27). Returns the row count, -1 export missing / MSCore not loaded, -2 module off (or a fault: the export returns -1 itself).
    int ms_floaters(std::vector<MsFloaterSec>& out)
    {
        out.clear();
        std::wstring e;
        if (!ms_load(e) || !g_ms.floaters) return -1;
        const int n = g_ms.floaters(nullptr, 0);
        if (n <= 0) return n;
        out.resize(static_cast<size_t>(n) + 16);
        const int got = g_ms.floaters(out.data(), static_cast<int>(out.size()));
        if (got < 0) { out.clear(); return got; }
        out.resize(static_cast<size_t>(std::min(got, static_cast<int>(out.size()))));
        return got;
    }

    // WHAT: ms_enemies_near (max_en rows) + station rows appended (max_st rows) when st_on. Negative = ms_enemies_near result unchanged. A station failure (-1/-2) just adds no rows.
    int ms_enemies_st(int sid, double r, MsEnemy* out, int max_en, int max_st, bool st_on)
    {
        int n = ms_enemies_near(sid, r, out, max_en);
        if (n < 0) return n;
        if (n > max_en) n = max_en;
        if (!st_on || max_st <= 0) return n;
        const int k = ms_stations_as_enemies(sid, r, out + n, max_st);
        return k > 0 ? n + k : n;
    }

    // WHAT: threat around a ship from MSCore_ship_threat: hostile / far counts, in_combat flag, nearest hostile distance (m). False = gate or export missing, or it returned 0.
    bool ms_threat(int sid, double range_m, int& hostile, int& far_n, int& in_combat, double& nearest)
    {
        hostile = far_n = in_combat = 0; nearest = -1.0;
        if (ms_laser_gate() != 1 || !g_ms.ship_threat) return false;
        return g_ms.ship_threat(sid, range_m, &hostile, &far_n, &in_combat, &nearest) != 0;
    }

    // WHAT: side / vertical thrust of a ship through MSCore_ship_strafe (22+): axis 0 = right, 1 = up, value -1..1. False = gate or export missing ("MSCore too old") or refused (err set).
    bool ms_strafe(int sid, int axis, double value, std::wstring& err)
    {
        if (ms_laser_gate() != 1 || !g_ms.ship_strafe) { err = STR("MSCore too old"); return false; }
        wchar_t buf[128] = {0};
        const int r = g_ms.ship_strafe(sid, axis, value, buf, 128);
        if (r != 1) err = buf[0] ? std::wstring(buf) : std::wstring(STR("strafe refused"));
        return r == 1;
    }

    // WHAT: stop the strafe of a ship (MSCore_ship_strafe_zero). False = export missing or it returned 0.
    bool ms_strafe_zero(int sid) { return ms_laser_gate() == 1 && g_ms.ship_strafe_zero && g_ms.ship_strafe_zero(sid) != 0; }

    // WHAT: MSCore_strafe_tick (keeps a strafe alive / applies it). Returns its result, -1 when the export is missing.
    int ms_strafe_tick() { return (ms_laser_gate() == 1 && g_ms.strafe_tick) ? g_ms.strafe_tick() : -1; }

    // WHAT: spawn a practice enemy near a ship via MSCore_spawn_practice_enemy. False = missing export, combat off or refused (err set).
    bool ms_spawn_enemy(int sid, std::wstring& err)
    {
        if (ms_laser_gate() != 1 || !g_ms.spawn_practice_enemy) { err = STR("MSCore too old or combat off"); return false; }
        wchar_t e[128] = {0};
        const int r = g_ms.spawn_practice_enemy(sid, e, 128);
        err = e;
        return r == 1;
    }

    // WHAT: fire on/off for a ship from MSCore_ship_fire (18+). False = missing export or refused.
    bool ms_ship_fire(int sid, bool on) { if (ms_laser_gate() != 1 || !g_ms.ship_fire) return false; wchar_t e[128] = {0}; return g_ms.ship_fire(sid, on ? 1 : 0, e, 128) == 1; }

    // WHAT: enemy velocity (m/s, 3) from MSCore_enemy_velocity (API 23, optional). False = gate or export missing, or it failed.
    bool ms_enemy_velocity(int id, double v[3])
    {
        if (ms_laser_gate() != 1 || !g_ms.enemy_velocity) return false;
        wchar_t e[128] = {0}; double o[3] = {0, 0, 0}, pf[3] = {0, 0, 0};
        if (g_ms.enemy_velocity(id, o, pf, e, 128) != 1) return false;
        v[0] = o[0]; v[1] = o[1]; v[2] = o[2];
        return true;
    }
    // WHAT: enemy AI state from MSCore_enemy_motion(sid, enemy_id, out[14]) (API 24, optional). out: [0] task, [1] attack speed m/s, [2] fatigue, [3] fatigue frames, [4] flyaway, [5] avoid, [6] target id (-1 none), [7..9] target location m relative to ship sid (1e30 = unavailable), [10] pathfinding rot speed (units UNVERIFIED), [11] attack distance m, [12] avoidance distance m, [13] avoidance speed m/s (-1 = not reported). False = export missing / gate / failed.
    bool ms_enemy_motion(int sid, int enemy_id, EnemyMotion& m)
    {
        if (ms_laser_gate() != 1 || !g_ms.enemy_motion) return false;
        wchar_t e[128] = {0}; double o[14]; for (double& x : o) x = 0.0; o[12] = o[13] = -1.0;
        if (g_ms.enemy_motion(sid, enemy_id, o, e, 128) != 1) return false;
        m.task = static_cast<int>(o[0]); m.attack_speed_mps = o[1]; m.fatigue = o[2]; m.fatigue_frames = o[3]; m.flyaway_frames = o[4]; m.avoid_frames = o[5]; m.target_id = static_cast<int>(o[6]);
        m.loc_ok = std::fabs(o[7]) < 1e29 && std::fabs(o[8]) < 1e29 && std::fabs(o[9]) < 1e29; m.loc_rel_m[0] = o[7]; m.loc_rel_m[1] = o[8]; m.loc_rel_m[2] = o[9];
        m.rot_speed = o[10]; m.attack_distance_m = o[11]; m.avoid_dist_m = o[12]; m.avoid_speed_mps = o[13];
        return true;
    }
    // WHAT: enemy aim calibration from MSCore_enemy_aim (optional): out = AlignmentToTarget, RequiredAlignmentToFire, AttackDistance, ReleaseTargetDistance. False = export missing / failed.
    bool ms_enemy_aim(int id, double out[4])
    {
        if (ms_laser_gate() != 1 || !g_ms.enemy_aim) return false;
        wchar_t e[128] = {0};
        return g_ms.enemy_aim(id, out, e, 128) == 1;
    }
    // WHAT: weapon range (m) of a ship from MSCore_ship_weapon_range (18+). -1 unknown.
    double ms_weapon_range(int sid)
    {
        if (ms_laser_gate() != 1) return -1.0;
        static bool oldLogged = false;
        if (!g_ms.ship_weapon_range) { if (!oldLogged) { oldLogged = true; log_line(STR("MSCore too old: weapon range unknown")); } return -1.0; }
        const int r = g_ms.ship_weapon_range(sid);
        if (r <= 0)
        {
            static std::map<int, int> last;   // log only on change, per ship
            auto it = last.find(sid);
            if (it == last.end() || it->second != r) { last[sid] = r; log_line(std::wstring(STR("PROBE range ship=")) + std::to_wstring(sid) + STR(" msc=") + std::to_wstring(r)); }
            return -1.0;
        }
        return r;
    }

    struct MsGuns{double speed_mpf=0,life_frames=0,range_m=0,tbs_frames=0,smin=0,smax=0;int n=0,distinct=0;};
    // WHAT: aim gun group of a ship from MSCore_ship_guns (API 25). Also feeds MSCore's sim-rate sampler: call every fight tick. False = unknown (use INI).
    bool ms_ship_guns(int sid,MsGuns& g)
    {
        if(ms_laser_gate()!=1) return false;
        if(!g_ms.ship_guns) { static bool logged=false; if(!logged){ logged=true; log_line(STR("MSCore too old (needs API 25): bullet speed from INI")); } return false; }
        wchar_t e[128]={0}; double o[8]; for(double& x:o)x=0.0;
        if(g_ms.ship_guns(sid,o,e,128)!=1) return false;
        g.speed_mpf=o[0];g.life_frames=o[1];g.range_m=o[2];g.tbs_frames=o[3];g.n=(int)o[4];g.distinct=(int)o[5];g.smin=o[6];g.smax=o[7];
        return true;
    }
    // WHAT: measured sim ticks per wall second from MSCore_sim_rate (API 25). False = not measured yet or export missing.
    bool ms_sim_rate(double& tps,int& samples,double& age_s)
    {
        if(ms_laser_gate()!=1||!g_ms.sim_rate) return false;
        wchar_t e[128]={0}; double t=0,a=0; int n=0;
        if(g_ms.sim_rate(&t,&n,&a,e,128)!=1) return false;
        tps=t;samples=n;age_s=a;
        return true;
    }
    // WHAT: dock kind from MSCore_dock_kind (18+): 1 industrial, 0 normal, -1 unknown. Missing MSCore/export, null dock, module off = -1; logs once "docks count as Normal".
    int ms_dock_kind(UObject* dock)
    {
        static bool logged = false;
        std::wstring why;
        if (!ms_load(why) || !g_ms.dock_kind) { if (!logged) { logged = true; log_line(STR("MSCore has no dock kind (needs 18): docks count as Normal")); } return -1; }
        const int r = g_ms.dock_kind(static_cast<void*>(dock));
        return r >= 0 ? r : -1;
    }
    // WHAT: MSCore_dock_listed (30+): 1 listed, 0 parent station loaded and lacks it (removed dock lingering in memory), -1 unknown. Missing MSCore/export, null dock, module off = -1 (no filter).
    int ms_dock_listed(UObject* dock)
    { std::wstring why; if (!dock || !ms_load(why) || !g_ms.dock_listed) return -1; const int r = g_ms.dock_listed(static_cast<void*>(dock)); return r == 0 || r == 1 ? r : -1; }

    // WHAT: one debounce step of the mining laser gate (MSCore_presence_step, 15+). Returns the accepted flag; bad_out gets the absent count.
    // WHY: the debounce lives in MSCore; without the export the gate accepts nothing (mining off), and the count is kept.
    int ms_presence_step(int bad_n, bool listed, int read, int& bad_out)
    {
        if (ms_laser_gate() != 1) { bad_out = bad_n; return 0; }
        return g_ms.presence_step(bad_n, listed ? 1 : 0, read, &bad_out);
    }

    // WHAT: shields of a ship from MSCore_ship_shields, whole units: cur / mx = -1 when unreadable. Returns the export's bitmask (1 = cur ok, 2 = max ok), 0 = none readable, -2 module off, -1 exception or MSCore missing / too old.
    int ms_shields(UObject* ship, int& cur, int& mx)
    {
        cur = mx = -1;
        std::wstring why;
        if (!ms_ships_ok(why)) return -1;
        int c = -1, m = -1;
        const int r = g_ms.ship_shields(static_cast<void*>(ship), &c, &m);
        if (r > 0 && (r & 1)) cur = c;
        if (r > 0 && (r & 2)) mx = m;
        return r;
    }

    // WHAT: hull of a ship from MSCore_ship_hull, whole units: cur / mx = -1 when unreadable. Same bitmask as ms_shields (1 = cur ok, 2 = max ok, <0 = module off / exception / missing).
    // WHY: hull is read through MSCore, not game property names (mods hold no game-fragile names).
    int ms_hull(UObject* ship, int& cur, int& mx)
    {
        cur = mx = -1;
        std::wstring why;
        if (!ms_ships_ok(why) || !g_ms.ship_hull || !ship) return -1;
        int c = -1, m = -1;
        const int r = g_ms.ship_hull(static_cast<void*>(ship), &c, &m);
        if (r > 0 && (r & 1)) cur = c;
        if (r > 0 && (r & 2)) mx = m;
        return r;
    }

    // WHAT: MSCore_ship_flight of ship sid for the FL_* groups in mask, into f (f zeroed, f.size set here). Returns the export's code:
    //       1 ok (read f.flags for what worked), 0 ship gone, -1 fault, -2 flight module off, -3 bad size, -9 export missing or exception.
    // WHY: the one read of a ship's flight state (MSCore API 10). Mining reads no game property names for these values. Exceptions never leave.
    int ms_flight_read(int sid, int mask, MsFlight& f)
    {
        f = MsFlight{};
        f.size = static_cast<int32_t>(sizeof(MsFlight));
        std::wstring why;
        if (!ms_load(why) || !g_ms.ship_flight) return -9;
        try { return g_ms.ship_flight(sid, mask, &f); }
        catch (...) { return -9; }
    }

    // WHAT: MSCore_ship_zero for ship sid (Throttle 0, rotation 0). true = zeroed. Missing export or exception = false (caller uses the legacy write).
    // WHY: a missing export must not make Stop ineffective, so the caller falls back to the property writes.
    bool ms_zero_ship(int sid)
    {
        std::wstring why;
        if (!ms_load(why) || !g_ms.ship_zero) return false;
        wchar_t buf[256] = {0};
        try { return g_ms.ship_zero(sid, buf, 256) == 1; }
        catch (...) { return false; }
    }

    // WHAT: MSCore_world_paused. true only when MSCore says paused (1). Missing export, -1, -2 or exception = false.
    // WHY: fail closed: unknown keeps the old real-time timeout. Pause query is game-fragile and lives in MSCore.
    bool ms_paused()
    {
        std::wstring why;
        if (!ms_load(why) || !g_ms.world_paused) return false;
        try { return g_ms.world_paused() == 1; }
        catch (...) { return false; }
    }

    // WHAT: MSCore_world_key (API 35): key length (UTF-8 into buf), gen and ready (1/0). -1 = unknown yet OR export missing / MSCore not loaded, -2 = MSCore module off. Never throws.
    // WHY: per-save settings (mb_userconfig.hpp). Game-fragile slot reading lives in MSCore.
    int ms_world_key(char* buf, int cap, int* gen, int* ready)
    {
        std::wstring why;
        if (!ms_load(why) || !g_ms.world_key) return -1;
        try { return g_ms.world_key(buf, cap, gen, ready); }
        catch (...) { return -1; }
    }

    // WHAT: id of the ship the player pilots (MSCore_scan ships, piloted flag, cached 1000 ms in MSCore). 0 = none, scan missing, or fault.
    int ms_piloted_ship(){ std::wstring why; if(!ms_load(why)||!g_ms.scan) return 0; static std::vector<MsScanRow> buf(128); try{ const int n=g_ms.scan(0,1000,nullptr,0,0,buf.data(),128); for(int i=0;i<n&&i<128;++i) if(buf[i].piloted&&buf[i].id>0) return buf[i].id; }catch(...){} return 0; }

    struct StationsCtx { std::vector<MsStationName>* rows; int cap; int ret; };

    // WHAT: station id -> in-game name from MSCore_stations (API 12), and id -> pad flags (bit0 player class, bit1 flag valid; old MSCore = 0). out/flags empty + true when MSCore/export missing, module off (-2) or fault inside MSCore (-1). false only when the call itself faulted (SEH).
    bool ms_station_names(std::map<int, std::wstring>& out, std::map<int, int>& flags)
    {
        out.clear(); flags.clear();
        std::wstring why;
        if (!ms_load(why) || !g_ms.stations) return true;
        std::vector<MsStationName> rows(256);
        try
        {
            StationsCtx c{&rows, 256, -1};
            if (!seh_run([](void* p) { auto* x = static_cast<StationsCtx*>(p); x->ret = g_ms.stations(x->rows->data(), x->cap); }, &c)) return false;
            for (int i = 0; i < c.ret && i < 256; ++i)
            {
                rows[i].name[95] = 0;
                out[rows[i].id] = rows[i].name;
                flags[rows[i].id] = rows[i].pad;
            }
        }
        catch (...) { out.clear(); flags.clear(); }
        return true;
    }

    // WHAT: MSCore_ship_set_throttle (Throttle = absolute step). true = written. Missing export or exception = false, err says why.
    bool ms_set_throttle(int sid, int step, std::wstring& err)
    {
        std::wstring why;
        if (!ms_load(why) || !g_ms.ship_set_throttle) { err = L"MSCore flight unavailable"; return false; }
        wchar_t buf[256] = {0};
        try
        {
            const bool ok = g_ms.ship_set_throttle(sid, step, buf, 256) == 1;
            if (!ok) err = buf;
            return ok;
        }
        catch (...) { err = L"exception: MSCore_ship_set_throttle"; return false; }
    }

    // WHAT: true when both repair exports exist (older MSCore lacks them: the repair-on-refuel feature stays off).
    bool ms_repair_ok()
    {
        std::wstring why;
        return ms_load(why) && g_ms.ship_repair && g_ms.ship_repair_need;
    }

    // WHAT: arguments and result of one MSCore_ship_repair call under SEH (POD, so the SEH frame has no C++ objects).
    struct RepairCtx { int sid; int count; int creative; wchar_t* buf; int ret; };
    struct NeedCtx { int sid; int ret; };

    // WHAT: MSCore_ship_repair (RepairFrameInputCommand, creative = free). true = command sent. Missing export or exception = false, err says why.
    bool ms_ship_repair(int sid, int count, bool creative, std::wstring& err)
    {
        std::wstring why;
        if (!ms_load(why) || !g_ms.ship_repair) { err = L"MSCore too old: no ship_repair"; return false; }
        wchar_t buf[256] = {0};
        try
        {
            RepairCtx c{sid, count, creative ? 1 : 0, buf, 0};
            if (!seh_run([](void* p) { auto* x = static_cast<RepairCtx*>(p); x->ret = g_ms.ship_repair(x->sid, x->count, x->creative, x->buf, 256); }, &c))
            {
                err = L"fault: MSCore_ship_repair";
                return false;
            }
            const bool ok = c.ret != 0;
            if (!ok) err = buf;
            return ok;
        }
        catch (...) { err = L"exception: MSCore_ship_repair"; return false; }
    }

    // WHAT: MSCore_ship_repair_need = repair items still needed (0 = full hull, -1 = unreadable or export missing / exception).
    int ms_ship_repair_need(int sid)
    {
        std::wstring why;
        if (!ms_load(why) || !g_ms.ship_repair_need) return -1;
        try
        {
            NeedCtx c{sid, -1};
            if (!seh_run([](void* p) { auto* x = static_cast<NeedCtx*>(p); x->ret = g_ms.ship_repair_need(x->sid); }, &c)) return -1;
            return c.ret;
        }
        catch (...) { return -1; }
    }

    struct HealCtx { int sid; wchar_t* buf; int ret; };
    // WHAT: MSCore_heal_ship_dock (31+, optional): 1 healed, 0 clean/export missing, <0 error. Logs a PROBE line when r != 0.
    int ms_heal_ship_dock(int sid, const wchar_t* why)
    {
        std::wstring lw;
        if (sid <= 0 || !ms_load(lw) || !g_ms.heal_ship_dock) return 0;
        static std::map<int, std::chrono::steady_clock::time_point> s_heal_last;   // one heal call per ship per 5 s (ms_load + SEH + export each time)
        const auto now = std::chrono::steady_clock::now();
        const auto li = s_heal_last.find(sid);
        if (li != s_heal_last.end() && now - li->second < std::chrono::seconds(5)) return 0;
        s_heal_last[sid] = now;
        wchar_t buf[256] = {0};
        try
        {
            HealCtx c{sid, buf, 0};
            if (!seh_run([](void* p) { auto* x = static_cast<HealCtx*>(p); x->ret = g_ms.heal_ship_dock(x->sid, x->buf, 256); }, &c))
            {
                log_line(std::wstring(STR("PROBE ghost-heal fail ship=")) + std::to_wstring(sid) + STR(" at=") + why + STR(" fault"));
                return -1;
            }
            if (c.ret != 0) log_line(std::wstring(c.ret < 0 ? STR("PROBE ghost-heal fail ship=") : STR("PROBE ghost-heal ship=")) + std::to_wstring(sid) + STR(" at=") + why + STR(" r=") + std::to_wstring(c.ret) + STR(" ") + buf);
            return c.ret;
        }
        catch (...) { return -1; }
    }

    struct JcCtx { int sid; wchar_t* buf; int ret; };
    // WHAT: MSCore_jump_cancel (32+, optional): clears the armed jump target of ship sid. true = command sent. Missing MSCore / export (older MSCore), module off (-2) or fault = false, err says why.
    bool ms_jump_cancel(int sid, std::wstring& err)
    {
        std::wstring lw;
        if (sid <= 0 || !ms_load(lw)) { err = L"MSCore not loaded"; return false; }
        if (!g_ms.jump_cancel) { err = L"MSCore too old: no jump_cancel (needs API 32)"; return false; }
        wchar_t buf[256] = {0};
        try
        {
            JcCtx c{sid, buf, 0};
            if (!seh_run([](void* p) { auto* x = static_cast<JcCtx*>(p); x->ret = g_ms.jump_cancel(x->sid, x->buf, 256); }, &c)) { err = L"fault: MSCore_jump_cancel"; return false; }
            if (c.ret == 1) return true;
            err = c.ret == -2 ? std::wstring(L"jump_cancel module off: ") + buf : std::wstring(buf);
            return false;
        }
        catch (...) { err = L"exception: MSCore_jump_cancel"; return false; }
    }

    // WHAT: log text of one FL_STATE flag bit: "1" / "0" when the state read worked (r == 1), "n/a" otherwise. A bool flag bit is set only when true.
    std::wstring ms_flag_text(int r, const MsFlight& f, int bit)
    {
        if (r != 1) return std::wstring(STR("n/a"));
        return (f.flags & bit) ? std::wstring(STR("1")) : std::wstring(STR("0"));
    }

    // WHAT: log text of Throttle: the value when the read gave it (FF_THROTTLE), "n/a" otherwise.
    std::wstring ms_throttle_text(int r, const MsFlight& f)
    {
        return (r == 1 && (f.flags & FF_THROTTLE)) ? std::to_wstring(f.throttle) : std::wstring(STR("n/a"));
    }

    // WHAT: copies the export's error text into err when it failed; returns the export's ok flag.
    // WHY: every forwarder reads its error the same way (wchar_t e[256] filled by the DLL).
    bool ms_err(int ok, const wchar_t* e, std::wstring& err)
    {
        if (!ok) err = e;
        return ok != 0;
    }
}
