// FILE: mods/MSFleet/dllmain.cpp
// WHAT: UE4SS C++ mod entry point. Includes the mb_*.hpp parts in order, hooks the engine tick, runs the ship scan every log_interval_seconds, and exports start_mod / uninstall_mod.
// WHY separate: UE4SS needs start_mod and uninstall_mod in the DLL entry file; everything else lives in headers so it can be read in pieces.
// DEPENDS ON (exact, include order matters): mb_version.hpp, mb_common.hpp, mb_pattern.hpp, mb_compat.hpp, mb_config.hpp, mb_ue.hpp, mb_mscore.hpp, mb_math.hpp, mb_docks.hpp, mb_ships.hpp, mb_weapons.hpp, mb_orders.hpp, mb_filters.hpp, mb_cmdstate.hpp, mb_rocks.hpp, mb_registry.hpp, mb_steer.hpp, mb_dockjob.hpp, mb_pin.hpp, mb_warp.hpp, mb_warpreal.hpp, mb_belt.hpp, mb_mining.hpp, mb_shipctl.hpp, mb_chunkhold.hpp, mb_devcmd.hpp, mb_testcmd.hpp, mb_compat_run.hpp
// USED BY: the UE4SS loader (mods.txt line "MSFleet : 1"), which calls start_mod and uninstall_mod.
// GAME FACTS: the engine tick hook (UE4SS RegisterEngineTickPostCallback) fires every frame with dt in seconds. Crash history (brief Update 21): a Lua reload (Ctrl+R) with this DLL loaded crashed inside the tick hook, so restart the game fully after any change.
#include "mb_version.hpp"
#include "mb_common.hpp"
#include "mb_wd_logic.hpp"
#include "mb_pattern.hpp"
#include "mb_compat.hpp"
#include "mb_config.hpp"
#include "mb_ue.hpp"
#include "mb_mscore.hpp"
#include "mb_math.hpp"
#include "mb_docks.hpp"
#include "mb_docktags.hpp"
#include "mb_fleettags.hpp"
#include "mb_fleetlogic.hpp"
#include "mb_ships.hpp"
#include "mb_weapons.hpp"
#include "mb_orders.hpp"
#include "mb_filters.hpp"
#include "mb_cmdstate.hpp"
#include "mb_rocks.hpp"
#include "mb_registry.hpp"
#include "mb_shipctl.hpp"
#include "mb_steer.hpp"
#include "mb_net.hpp"
#include "mb_dockjob.hpp"
#include "mb_pin.hpp"
#include "mb_warp.hpp"
#include "mb_warpreal.hpp"
#include "mb_belt.hpp"
#include "mb_pool.hpp"
#include "mb_poollearn.hpp"
#include "mb_attacked.hpp"
#include "mb_emergency.hpp"
#include "mb_mining.hpp"
#include "mb_bubble.hpp"
#include "mb_escort.hpp"
#include "mb_attackrun.hpp"
#include "mb_haulrun.hpp"
#include "mb_chunkhold.hpp"
#include "mb_devcmd.hpp"
#include "mb_testcmd.hpp"
#include "mb_actions.hpp"
#include "mb_watchdog.hpp"
#include "mb_compat_run.hpp"
#include "mod_mine.hpp"

class FleetMod : public RC::CppUserModBase
{
public:
    // WHAT: fills in the UE4SS mod metadata and logs the version.
    // WHY: UE4SS shows the name and version, and the load line in UE4SS.log proves the DLL loaded.
    FleetMod() : CppUserModBase()
    {
        ModName = STR("MSFleet");
        ModVersion = widen(kVersion);
        ModDescription = STR("Ship mining module (dev tool: Test tab)");
        ModAuthors = STR("local");
        fleet_register(kMineModule);
        fleet_init_all();
    }

    // WHAT: sets g_shutdown and unregisters the tick callback.
    // WHY: UE4SS can unload the mod while the engine keeps ticking; the callback must not run after this object is gone.
    ~FleetMod() override
    {
        mb_wd::stop();   // first: the watchdog must not write or suspend the game thread during teardown
        g_shutdown = true;
        if (g_tick_cb) { Hook::UnregisterCallback(g_tick_cb); g_tick_cb = 0; }
        g_hook_registered = false;
        fleet_shutdown_all();
    }

    // WHAT: runs once Unreal is up. Reloads the config, sets up the Test-tab command bus (cmd_init), and registers the engine tick hook once.
    // WHY: game objects and hooks do not exist before Unreal init. The hook is always registered and tick_work checks cfg.enabled, so the INI can switch the mod off without unloading it.
    auto on_unreal_init() -> void override
    {
        fleet_unreal_init_all();
        if (g_hook_registered) return;
        g_hook_registered = true;   // hook always registered; tick_work honours cfg.enabled (hot-reloaded)
        Hook::FCallbackOptions opts;
        opts.OwnerModName = STR("MSFleet");
        opts.HookName = STR("FleetTick");
        // WHAT: per-frame callback. Runs cheap work every frame (Test-tab command poll, trace timer) and the heavy scan only every log_interval_seconds.
        // WHY: exceptions are caught and logged, so one bad frame cannot take the engine tick down.
        g_tick_cb = Hook::RegisterEngineTickPostCallback(
                [](Hook::TCallbackIterationData<void>&, UEngine*, float dt, bool) {
                    if (g_shutdown.load()) return;
                    fleet_tick_all(static_cast<double>(dt));
                },
                opts);
    }
};

// Export marker: makes start_mod and uninstall_mod visible to the UE4SS loader by name.
#define MINING_MOD_API __declspec(dllexport)
extern "C"
{
    // WHAT: UE4SS entry point; creates the mod object and returns it.
    // WHY: UE4SS loads a C++ mod by calling this exported C symbol (extern "C" keeps the name unmangled).
    MINING_MOD_API RC::CppUserModBase* start_mod()
    {
        return new FleetMod();
    }

    // WHAT: UE4SS unload entry point; deletes the mod object.
    // WHY: the destructor runs first and stops the tick hook.
    MINING_MOD_API void uninstall_mod(RC::CppUserModBase* mod)
    {
        delete mod;
    }
}
