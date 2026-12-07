// FILE: tests/test_logdir.cpp
// WHAT: unit checks for mb_logdir.hpp (logdir_from_dll: <dll dir>/../logs, created if missing).
// RUN: tests\run.ps1 (step test_logdir). DEPENDS ON: mods/MSFleet/mb_logdir.hpp (std headers only).
#include <cstdio>
#include <filesystem>
#include <system_error>

#include "mb_logdir.hpp"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main()
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path root = fs::temp_directory_path(ec) / "msf_logdir_test";
    fs::remove_all(root, ec);
    const fs::path dlls = root / "Mods" / "MSFleet" / "dlls";
    fs::create_directories(dlls, ec);
    const fs::path want = (root / "Mods" / "MSFleet" / "logs").lexically_normal();

    // a) sibling logs folder of dlls, created when missing
    CHECK(logdir_from_dll(dlls).lexically_normal() == want);
    CHECK(fs::is_directory(want, ec));
    // b) second call: folder exists already, same path
    CHECK(logdir_from_dll(dlls).lexically_normal() == want);
    // c) trailing separator on the dll dir gives the same folder
    CHECK(logdir_from_dll(dlls.string() + "\\").lexically_normal() == want);

    fs::remove_all(root, ec);
    std::printf("test_logdir: %d pass, %d fail\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
