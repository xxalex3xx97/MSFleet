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
#include "mb_selftest.hpp"
#include "mb_devcmd.hpp"
#include "mb_testcmd.hpp"
#include "mb_actions.hpp"
#include "mb_watchdog.hpp"
#include "mb_compat_run.hpp"
#include "mod_mine.hpp"
#include <LuaMadeSimple/LuaMadeSimple.hpp>

// WHAT: first start only. When Mods\MSFleet\config.json is missing, writes it from the old marker files. The marker files are left in place. Errors are logged and swallowed.
// WHY: the switches move to one file; a failed import must not stop the mod, because the markers still work on their own.
void fleet_cfg_migrate()
{
    try
    {
        const auto mod_dir = get_dll_dir().parent_path();
        const auto cfg = mod_dir / L"config.json";
        std::error_code ec;
        if (std::filesystem::exists(cfg, ec)) return;
        FcMarkers m;
        const auto ui_dir = mod_dir.parent_path() / L"FleetUI";   // tags/modal/subwin markers are read by the Lua UI from Mods/FleetUI/
        m.ui_tags_off = std::filesystem::exists(ui_dir / L"tags_off.txt", ec);
        m.ui_modal_off = std::filesystem::exists(ui_dir / L"modal_off.txt", ec);
        m.ui_hook_off = std::filesystem::exists(mod_dir / L"hook_off.txt", ec);
        m.ui_subwin_off = std::filesystem::exists(ui_dir / L"subwin_off.txt", ec);
        m.debug_probes = std::filesystem::exists(get_dll_dir() / L"debug_probes.txt", ec);
        for (const auto& e : std::filesystem::directory_iterator(ui_dir, ec))
        {
            std::string id;
            if (fc_subwin_id(e.path().filename().string(), id)) m.subwin_ids_off.push_back(id);
        }
        const std::string text = fc_migrate_text(m);
        try { write_atomic(cfg, text); }
        catch (...)
        {
            log_line(STR("[Fleet] config.json import failed: old marker files kept"));
            return;
        }
        if (!fc_config_matches(cfg, text))
        {
            log_line(STR("[Fleet] config.json read-back mismatch: old marker files kept"));
            return;
        }
        const int removed = fc_delete_imported(mod_dir, ui_dir, get_dll_dir(), fc_import_list(m));
        log_line(STR("[Fleet] config.json created from the old marker files; removed ") + std::to_wstring(removed) + STR(" marker file(s)"));
    }
    catch (...) { log_line(STR("[Fleet] config.json import skipped (error): old marker files kept")); }
}

// Lua: MSFleetNative_get(name) -> published text or nil. MSFleetNative_version(name) -> version (0 when never published). MSFleetNative_dump() -> path of the dump file, nil when the write fails.
int lua_fleet_get(const LuaMadeSimple::Lua& lua)
{
    const auto text = g_publish.get(std::string(lua.get_string(1)));
    if (text) lua.set_string(*text);
    else lua.set_nil();
    return 1;
}

int lua_fleet_version(const LuaMadeSimple::Lua& lua)
{
    lua.set_integer(static_cast<long long>(g_publish.version(std::string(lua.get_string(1)))));
    return 1;
}

// WHAT: writes every published name into Mods\MSFleet\logs\FleetDump.txt (one section per name) and returns its path. nil when the file cannot be written.
// WHY: memory-only telemetry is not on disk any more, so bug reports need this on-demand copy.
int lua_fleet_dump(const LuaMadeSimple::Lua& lua)
{
    try
    {
        const auto path = get_log_dir() / L"FleetDump.txt";
        std::filesystem::create_directories(path.parent_path());
        std::ofstream o(path, std::ios::binary | std::ios::trunc);
        if (!o) throw std::runtime_error("cannot write dump");
        o << g_publish.dump();
        o.close();
        lua.set_string(path.string());
    }
    catch (...) { lua.set_nil(); }
    return 1;
}

// WHAT: registers the MSFleetNative_* Lua globals once per lua_State (same guard as MSCore register_globals).
void register_fleet_globals(LuaMadeSimple::Lua& lua)
{
    g_state_warn = [](const std::string& s) { log_line(widen(s)); };   // legacy import warnings (mb_state.hpp), once per key
    static std::mutex mu;
    static std::set<void*> done;
    {
        std::lock_guard<std::mutex> g(mu);
        if (!done.insert(lua.get_lua_state()).second) return;
    }
    lua.register_function("MSFleetNative_get", lua_fleet_get);
    lua.register_function("MSFleetNative_version", lua_fleet_version);
    lua.register_function("MSFleetNative_dump", lua_fleet_dump);
}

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
        fleet_cfg_migrate();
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

    // WHAT: Lua state start. The unnamed override (MSCore only) and the named one (every started Lua mod) register the MSFleetNative_* globals, once per state.
    // WHY: same pattern as MSCore, so FleetUI's Lua can read the published files.
    auto on_lua_start(LuaMadeSimple::Lua& lua, LuaMadeSimple::Lua&, LuaMadeSimple::Lua&, LuaMadeSimple::Lua*) -> void override
    {
        register_fleet_globals(lua);
    }

    auto on_lua_start(RC::StringViewType, LuaMadeSimple::Lua& lua, LuaMadeSimple::Lua&, LuaMadeSimple::Lua&, LuaMadeSimple::Lua*) -> void override
    {
        register_fleet_globals(lua);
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
