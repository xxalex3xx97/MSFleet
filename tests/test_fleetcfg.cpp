// FILE: tests/test_fleetcfg.cpp
// WHAT: unit checks for mb_fleetcfg.hpp (flat flag scan, subwin marker id, migration text round trip).
// RUN: tests\run.ps1 (step test_fleetcfg). DEPENDS ON: mods/MSFleet/mb_fleetcfg.hpp (std headers only).
#include <cstdio>
#include <string>
#include <vector>

#include "mb_fleetcfg.hpp"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

int main()
{
    // a) fc_flag: true / false / missing / not a bool / spacing / key inside a value
    CHECK(fc_flag("{\"ui.tags\": true}", "ui.tags", false) == true);
    CHECK(fc_flag("{\"ui.tags\":false}", "ui.tags", true) == false);
    CHECK(fc_flag("{\n  \"ui.tags\"  :   false\n}", "ui.tags", true) == false);
    CHECK(fc_flag("{\"ui.tags\": true}", "ui.modal", false) == false);
    CHECK(fc_flag("{\"ui.modal\": true}", "ui.modal", false) == true);
    CHECK(fc_flag("{\"ui.tags\": 1}", "ui.tags", true) == true);      // not true/false -> default
    CHECK(fc_flag("{\"ui.tags\": 1}", "ui.tags", false) == false);
    CHECK(fc_flag("", "debug_probes", true) == true);
    CHECK(fc_flag("{\"note\": \"debug_probes\", \"debug_probes\": true}", "debug_probes", false) == true);
    CHECK(fc_flag("{\"debug_probes\": false}", "debug_probes", true) == false);

    // b) fc_subwin_id: accepted names and rejected names
    std::string id;
    CHECK(fc_subwin_id("subwin_12_off.txt", id) && id == "12");
    CHECK(fc_subwin_id("subwin_ab-c_9_off.txt", id) && id == "ab-c_9");
    CHECK(!fc_subwin_id("subwin_off.txt", id));
    CHECK(!fc_subwin_id("subwin__off.txt", id));
    CHECK(!fc_subwin_id("subwin_a b_off.txt", id));
    CHECK(!fc_subwin_id("subwin_a\"b_off.txt", id));
    CHECK(!fc_subwin_id("subwin_1_off.log", id));
    CHECK(!fc_subwin_id("hook_off.txt", id));

    // c) fc_migrate_text with no markers: every switch true, probes false, empty id list
    {
        FcMarkers m;
        const std::string t = fc_migrate_text(m);
        CHECK(fc_flag(t, "ui.tags", false) && fc_flag(t, "ui.modal", false));
        CHECK(fc_flag(t, "ui.hook", false) && fc_flag(t, "ui.subwin", false));
        CHECK(!fc_flag(t, "debug_probes", true));
        CHECK(t.find("\"subwin_ids_off\": []") != std::string::npos);
    }

    // d) fc_migrate_text with markers: each old marker becomes false / probes true / ids listed; round trip through fc_flag
    {
        FcMarkers m;
        m.ui_tags_off = true;
        m.ui_modal_off = true;
        m.ui_hook_off = true;
        m.ui_subwin_off = true;
        m.debug_probes = true;
        m.subwin_ids_off = {"12", "ab-c"};
        const std::string t = fc_migrate_text(m);
        CHECK(!fc_flag(t, "ui.tags", true));
        CHECK(!fc_flag(t, "ui.modal", true));
        CHECK(!fc_flag(t, "ui.hook", true));
        CHECK(!fc_flag(t, "ui.subwin", true));
        CHECK(fc_flag(t, "debug_probes", false));
        CHECK(t.find("\"subwin_ids_off\": [\"12\", \"ab-c\"]") != std::string::npos);
    }

    // e) one marker only: the others stay true
    {
        FcMarkers m;
        m.ui_hook_off = true;
        const std::string t = fc_migrate_text(m);
        CHECK(!fc_flag(t, "ui.hook", true));
        CHECK(fc_flag(t, "ui.tags", false));
        CHECK(fc_flag(t, "ui.subwin", false));
    }

    // f) fc_import_list: only the imported markers, each in its folder (tags/subwin in FleetUI, hook in MSFleet, probes in dlls)
    {
        FcMarkers m;
        m.ui_tags_off = true;
        m.subwin_ids_off = {"12"};
        m.debug_probes = true;
        const auto v = fc_import_list(m);
        CHECK(v.size() == 3);
        CHECK(v.size() == 3 && v[0].where == FC_UI && v[0].name == "tags_off.txt");
        CHECK(v.size() == 3 && v[1].where == FC_UI && v[1].name == "subwin_12_off.txt");
        CHECK(v.size() == 3 && v[2].where == FC_DLLS && v[2].name == "debug_probes.txt");
        CHECK(fc_import_list(FcMarkers()).empty());
        FcMarkers h;
        h.ui_hook_off = true;
        CHECK(fc_import_list(h).size() == 1 && fc_import_list(h)[0].where == FC_MOD);
    }

    // g) fc_delete_imported + fc_config_matches on temp files: listed files go (each from its folder), others stay, config must match
    {
        namespace fs = std::filesystem;
        const fs::path root = fs::temp_directory_path() / "fleetcfg_test_g";
        const fs::path mod = root / "MSFleet";
        const fs::path ui = root / "FleetUI";
        const fs::path dlls = mod / "dlls";
        std::error_code ec;
        fs::remove_all(root, ec);
        fs::create_directories(dlls);
        fs::create_directories(ui);
        auto touch = [](const fs::path& p) { std::ofstream(p) << "x"; };
        touch(ui / "tags_off.txt");
        touch(ui / "subwin_12_off.txt");
        touch(ui / "modal_off.txt");          // not imported: must stay
        touch(mod / "hook_off.txt");          // not imported: must stay
        touch(dlls / "debug_probes.txt");
        FcMarkers m;
        m.ui_tags_off = true;
        m.subwin_ids_off = {"12"};
        m.debug_probes = true;
        const std::string text = fc_migrate_text(m);
        {
            std::ofstream(mod / "config.json", std::ios::binary) << text;
        }
        CHECK(fc_config_matches(mod / "config.json", text));
        CHECK(!fc_config_matches(mod / "config.json", text + "x"));
        CHECK(!fc_config_matches(mod / "missing.json", text));
        const int removed = fc_delete_imported(mod, ui, dlls, fc_import_list(m));
        CHECK(removed == 3);
        CHECK(!fs::exists(ui / "tags_off.txt"));
        CHECK(!fs::exists(ui / "subwin_12_off.txt"));
        CHECK(!fs::exists(dlls / "debug_probes.txt"));
        CHECK(fs::exists(ui / "modal_off.txt"));
        CHECK(fs::exists(mod / "hook_off.txt"));
        CHECK(fs::exists(mod / "config.json"));
        CHECK(fc_delete_imported(mod, ui, dlls, fc_import_list(m)) == 0);   // already gone: no error
        fs::remove_all(root, ec);
    }

    std::printf("test_fleetcfg: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
