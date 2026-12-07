// FILE: mods/MSFleet/mb_fleettags.hpp
// WHAT: g_fleet_tag = ore tags Fleet itself wrote into ship names. FleetTags.json (next to the dll, written by the FleetUI Lua), rows {id, ore}; legacy FleetTags.txt "<ship id>|<orekey>" imported once; re-read only when the file mtime changes; bad lines skipped.
// WHY: lets fleet_assign_tick tell a Fleet-written tag from one the user typed (fleet_tag_user_owned in mb_logic).
// DEPENDS ON: mb_common (get_dll_dir), mb_logic (ORE_KEY, N_ORE, tag_norm).
// USED BY: mod_mine.hpp (fleet_assign_tick).
#pragma once

#include "mb_fleetlogic.hpp"
#include "mb_state.hpp"

namespace
{
    std::map<int, int> g_fleet_tag;   // ship id -> ore index (ORE_KEY)

    void fleet_tags_refresh()
    {
        try
        {
            static std::filesystem::file_time_type last{};
            static bool seen = false;
            const auto p = state_src(get_dll_dir(), "FleetTags");
            std::error_code ec;
            const auto mt = std::filesystem::last_write_time(p, ec);
            static int miss = 0;
            if (ec) { if (seen && !fl_keep_after_miss(++miss)) { g_fleet_tag.clear(); seen = false; } return; }
            miss = 0;
            if (seen && mt == last) return;
            seen = true; last = mt;
            g_fleet_tag.clear();
            Rows rows;
            state_load(get_dll_dir(), "FleetTags", rows, [](const std::string& t) {
                Rows o;
                std::istringstream in(t);
                std::string line;
                while (std::getline(in, line))
                {
                    const size_t b = line.find('|');
                    if (b == std::string::npos || b == 0) continue;
                    const std::string ids = line.substr(0, b);
                    if (ids.find_first_not_of("0123456789") != std::string::npos) continue;
                    std::string key = line.substr(b + 1);
                    while (!key.empty() && (key.back() == '\r' || key.back() == ' ')) key.pop_back();
                    o.push_back(RowObj{ {"id", rv_num(std::atoi(ids.c_str()))}, {"ore", rv_str(key)} });
                }
                return o; });
            for (const RowObj& r : rows)
            {
                double id = 0;
                std::string key;
                if (!rv_num_get(r, "id", id) || !rv_str_get(r, "ore", key)) continue;
                for (int i = 0; i < N_ORE; ++i)
                    if (tag_norm(key) == tag_norm(ORE_KEY[i])) { g_fleet_tag[static_cast<int>(id)] = i; break; }
            }
        }
        catch (...) {}
    }
}
