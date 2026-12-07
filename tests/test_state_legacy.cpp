// FILE: tests/test_state_legacy.cpp
// WHAT: checks for mb_state.hpp state_load legacy import: json written and read back, then the txt removed; mismatch, failed write and LIVE name keep the txt.
// RUN: tests\run.ps1 (step test_state_legacy). DEPENDS ON: mods/MSFleet/mb_state.hpp (std headers, mb_rows.hpp, mb_publish.hpp only).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "mb_state.hpp"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

namespace fs = std::filesystem;

static void put(const fs::path& p, const std::string& text)
{
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << text;
}

// legacy parse: "<id>|<ore>" lines
static Rows import_ids(const std::string& t)
{
    Rows o;
    std::istringstream in(t);
    std::string line;
    while (std::getline(in, line))
    {
        const size_t b = line.find('|');
        if (b == std::string::npos) continue;
        o.push_back(RowObj{ {"id", rv_num(std::atof(line.substr(0, b).c_str()))}, {"ore", rv_str(line.substr(b + 1))} });
    }
    return o;
}

int main()
{
    const fs::path base = fs::temp_directory_path() / "msf_state_legacy_test";
    std::error_code ec;
    fs::remove_all(base, ec);
    fs::create_directories(base);

    // a) verified import: json written and read back, txt removed, rows = legacy parse
    put(base / "FleetTags.txt", "12|waterice\n13|nickel\n");
    Rows rows;
    CHECK(state_load(base, "FleetTags", rows, import_ids));
    CHECK(rows.size() == 2);
    CHECK(fs::exists(base / "FleetTags.json"));
    CHECK(!fs::exists(base / "FleetTags.txt"));
    Rows back;
    CHECK(rows_decode(state_read(base / "FleetTags.json"), back) && rows_encode(back) == rows_encode(rows));

    // b) json wins: rows from json, the txt is not imported again
    put(base / "FleetTags.txt", "99|cobalt\n");
    CHECK(state_load(base, "FleetTags", rows, import_ids));
    CHECK(rows.size() == 2);

    // c) mismatch: NaN is not valid json, read back differs -> txt kept, rows still returned
    put(base / "Nan.txt", "x\n");
    CHECK(state_load(base, "Nan", rows, [](const std::string&) { return Rows{ RowObj{ {"v", rv_num(std::nan(""))} } }; }));
    CHECK(rows.size() == 1);
    CHECK(fs::exists(base / "Nan.txt"));

    // d) failed write: the temp path is a dir, the temp file cannot be written -> txt kept
    fs::create_directories(base / "Dir.json.tmp");
    put(base / "Dir.txt", "5|a\n");
    CHECK(state_load(base, "Dir", rows, import_ids));
    CHECK(rows.size() == 1);
    CHECK(fs::exists(base / "Dir.txt"));

    // e) LIVE name (Sectors in kLiveOnly): legacy read, no json on disk, txt kept
    put(base / "Sectors.txt", "3|x\n");
    CHECK(state_load(base, "Sectors", rows, import_ids));
    CHECK(rows.size() == 1);
    CHECK(fs::exists(base / "Sectors.txt"));
    CHECK(!fs::exists(base / "Sectors.json"));

    // f) no files: false, rows empty
    CHECK(!state_load(base, "Nothing", rows, import_ids) && rows.empty());

    // g) remove of a missing legacy file: false, no throw
    CHECK(!state_legacy_remove(base / "Gone.txt"));

    fs::remove_all(base, ec);
    std::printf("test_state_legacy: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
