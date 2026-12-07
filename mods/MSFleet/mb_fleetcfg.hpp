// FILE: mods/MSFleet/mb_fleetcfg.hpp
// WHAT: Fleet config.json reader (flat key scan) and the pure part of the one-time import of the old *_off.txt / debug_probes.txt markers.
// WHY: one file for the Fleet switches instead of many marker files. Old markers keep working: a feature is off when config says false OR its marker exists.
// DEPENDS ON (exact): std headers only (cctype, cstddef, filesystem, fstream, sstream, string, vector). No UE4SS, no Windows.h, so tests/test_fleetcfg.cpp builds alone.
// USED BY: mb_common.hpp (probes_refresh), dllmain.cpp (fleet_cfg_migrate), tests/test_fleetcfg.cpp.
// FILE FORMAT: flat JSON object, dotted keys, bool or string-array values, e.g. {"ui.tags": true, "subwin_ids_off": ["12"]}. Not a general JSON parser: keys are looked up by their quoted name.
#pragma once

#include <cctype>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// WHAT: value of the boolean key in a flat JSON text, or def when the key is missing or its value is not true/false.
// WHY: the file is written by us (or by hand) in a fixed flat shape, so a scan is enough and avoids a JSON library.
inline bool fc_flag(const std::string& text, const std::string& key, bool def)
{
    const std::string needle = "\"" + key + "\"";
    std::size_t p = 0;
    while ((p = text.find(needle, p)) != std::string::npos)
    {
        std::size_t q = p + needle.size();
        while (q < text.size() && std::isspace(static_cast<unsigned char>(text[q]))) ++q;
        if (q < text.size() && text[q] == ':')
        {
            ++q;
            while (q < text.size() && std::isspace(static_cast<unsigned char>(text[q]))) ++q;
            if (text.compare(q, 4, "true") == 0) return true;
            if (text.compare(q, 5, "false") == 0) return false;
            return def;
        }
        p = q;
    }
    return def;
}

// WHAT: whole file as text; empty string when the file is missing or unreadable.
// WHY: a missing config.json is normal (not shipped); callers then use the defaults.
inline std::string fc_load(const std::filesystem::path& p)
{
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::string();
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// WHAT: id from a marker file name subwin_<id>_off.txt. False for any other name, or when the id is empty or has a char outside [A-Za-z0-9_-].
// WHY: the id goes straight into the JSON text, so only safe characters are accepted.
inline bool fc_subwin_id(const std::string& fname, std::string& id)
{
    const std::string pre = "subwin_";
    const std::string suf = "_off.txt";
    if (fname.size() <= pre.size() + suf.size()) return false;
    if (fname.compare(0, pre.size(), pre) != 0) return false;
    if (fname.compare(fname.size() - suf.size(), suf.size(), suf) != 0) return false;
    id = fname.substr(pre.size(), fname.size() - pre.size() - suf.size());
    for (const char c : id)
    {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-')) return false;
    }
    return true;
}

// WHAT: what the old marker files say. Filled by dllmain.cpp from the files that exist.
struct FcMarkers
{
    bool ui_tags_off = false;      // Mods/MSFleet/tags_off.txt
    bool ui_modal_off = false;     // Mods/MSFleet/modal_off.txt
    bool ui_hook_off = false;      // Mods/MSFleet/hook_off.txt
    bool ui_subwin_off = false;    // Mods/MSFleet/subwin_off.txt
    bool debug_probes = false;     // Mods/MSFleet/dlls/debug_probes.txt
    std::vector<std::string> subwin_ids_off;   // Mods/MSFleet/subwin_<id>_off.txt
};

// WHAT: config.json text for the given markers: every switch written with its value, subwin_ids_off as a string array.
// WHY: written once, on first start, when config.json does not exist yet. Marker files stay in place (old switches still count).
inline std::string fc_migrate_text(const FcMarkers& m)
{
    std::ostringstream o;
    o << "{\n"
      << "  \"ui.tags\": " << (m.ui_tags_off ? "false" : "true") << ",\n"
      << "  \"ui.modal\": " << (m.ui_modal_off ? "false" : "true") << ",\n"
      << "  \"ui.hook\": " << (m.ui_hook_off ? "false" : "true") << ",\n"
      << "  \"ui.subwin\": " << (m.ui_subwin_off ? "false" : "true") << ",\n"
      << "  \"debug_probes\": " << (m.debug_probes ? "true" : "false") << ",\n"
      << "  \"subwin_ids_off\": [";
    for (std::size_t i = 0; i < m.subwin_ids_off.size(); ++i)
    {
        if (i) o << ", ";
        o << "\"" << m.subwin_ids_off[i] << "\"";
    }
    o << "]\n}\n";
    return o.str();
}

// WHAT: where an imported marker lives: FC_MOD = Mods\MSFleet\, FC_UI = Mods\FleetUI\ (tags, modal, subwin markers, read by the Lua UI), FC_DLLS = Mods\MSFleet\dlls\ (debug_probes).
enum FcWhere { FC_MOD = 0, FC_UI = 1, FC_DLLS = 2 };

struct FcDel
{
    FcWhere where;
    std::string name;
};

// WHAT: the marker files to delete after a successful import: exactly the markers that were set in m (dllmain fills m only from files that exist).
// WHY: the list is built from the same flags that went into config.json, so a file is removed only when its value is in the config.
inline std::vector<FcDel> fc_import_list(const FcMarkers& m)
{
    std::vector<FcDel> v;
    if (m.ui_tags_off) v.push_back({FC_UI, "tags_off.txt"});
    if (m.ui_modal_off) v.push_back({FC_UI, "modal_off.txt"});
    if (m.ui_hook_off) v.push_back({FC_MOD, "hook_off.txt"});
    if (m.ui_subwin_off) v.push_back({FC_UI, "subwin_off.txt"});
    for (const auto& id : m.subwin_ids_off) v.push_back({FC_UI, "subwin_" + id + "_off.txt"});
    if (m.debug_probes) v.push_back({FC_DLLS, "debug_probes.txt"});
    return v;
}

// WHAT: deletes the listed files (ignores ones already gone or that cannot be removed). Returns how many were removed.
// WHY: runs only after config.json was verified; a file that cannot be removed stays and still counts as an old marker.
inline int fc_delete_imported(const std::filesystem::path& mod_dir, const std::filesystem::path& ui_dir, const std::filesystem::path& dlls_dir, const std::vector<FcDel>& list)
{
    int removed = 0;
    for (const auto& d : list)
    {
        std::error_code ec;
        const auto& dir = d.where == FC_UI ? ui_dir : (d.where == FC_DLLS ? dlls_dir : mod_dir);
        if (std::filesystem::remove(dir / d.name, ec)) ++removed;
    }
    return removed;
}

// WHAT: true when the file at cfg holds exactly the expected text (read back after writing).
// WHY: the marker files are removed only when config.json on disk is the text we just wrote.
inline bool fc_config_matches(const std::filesystem::path& cfg, const std::string& expected)
{
    return fc_load(cfg) == expected;
}
