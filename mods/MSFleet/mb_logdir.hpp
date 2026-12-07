// FILE: mods/MSFleet/mb_logdir.hpp
// WHAT: Fleet log folder = <dll dir>/../logs (Mods/MSFleet/logs in the game). Created if missing.
// WHY: logs and dev dumps leave the dlls folder; state and config stay there.
// DEPENDS ON (exact): std headers only (filesystem, system_error). No UE4SS, no Windows.h, so tests/test_logdir.cpp builds alone.
// USED BY: mb_common.hpp (get_log_dir), mb_watchdog.hpp (MiningFreeze.txt), tests/test_logdir.cpp.
#pragma once

#include <filesystem>
#include <system_error>

// WHAT: log folder for a dll folder: <dll dir>/../logs, normalised. Created if missing; a create failure is ignored (the writers catch their own errors).
// WHY: one place for the path, so every log writer and the Lua readers agree on <mod>/logs.
inline std::filesystem::path logdir_from_dll(const std::filesystem::path& dll_dir)
{
    const auto p = (dll_dir / L"../logs").lexically_normal();
    std::error_code ec;
    std::filesystem::create_directories(p, ec);
    return p;
}
