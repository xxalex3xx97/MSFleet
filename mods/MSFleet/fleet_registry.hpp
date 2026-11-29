// FILE: mods/MSFleet/fleet_registry.hpp
// WHAT: thin module registry. A module = name + 4 optional fns; the *_all calls run them in order (shutdown reversed), each in try/catch so one throwing module does not stop the others.
// WHY: lets features (mine, later others) plug into one engine tick hook. No UE4SS includes so a test can include it.
#pragma once
#include <exception>
#include <vector>

struct FleetModule
{
    const char* name;
    void (*init)();
    void (*unreal_init)();
    void (*tick)(double dt);
    void (*shutdown)();
};

inline std::vector<FleetModule>& fleet_mods() { static std::vector<FleetModule> v; return v; }
inline void fleet_register(FleetModule m) { fleet_mods().push_back(m); }

inline void fleet_init_all()        { for (auto& m : fleet_mods()) if (m.init)        { try { m.init(); }        catch (...) {} } }
inline void fleet_unreal_init_all() { for (auto& m : fleet_mods()) if (m.unreal_init) { try { m.unreal_init(); } catch (...) {} } }
inline void fleet_tick_all(double dt) { for (auto& m : fleet_mods()) if (m.tick)      { try { m.tick(dt); }      catch (...) {} } }
inline void fleet_shutdown_all()
{
    auto& v = fleet_mods();
    for (size_t i = v.size(); i-- > 0;) if (v[i].shutdown) { try { v[i].shutdown(); } catch (...) {} }
}
