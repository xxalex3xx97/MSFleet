// FILE: mods/MSFleet/mb_fleettags.hpp
// WHAT: g_fleet_tag = ore tags Fleet itself wrote into ship names. FleetTags.txt (next to the dll, written by the FleetUI Lua), line "<ship id>|<orekey>"; re-read only when the file mtime changes; bad lines skipped.
// WHY: lets fleet_assign_tick tell a Fleet-written tag from one the user typed (fleet_tag_user_owned in mb_logic).
// DEPENDS ON: mb_common (get_dll_dir), mb_logic (ORE_KEY, N_ORE, tag_norm).
// USED BY: mod_mine.hpp (fleet_assign_tick).
#pragma once

#include "mb_fleetlogic.hpp"

namespace
{
    std::map<int, int> g_fleet_tag;   // ship id -> ore index (ORE_KEY)

    void fleet_tags_refresh()
    {
        try
        {
            static std::filesystem::file_time_type last{};
            static bool seen = false;
            const auto p = get_dll_dir() / "FleetTags.txt";
            std::error_code ec;
            const auto mt = std::filesystem::last_write_time(p, ec);
            static int miss = 0;
            if (ec) { if (seen && !fl_keep_after_miss(++miss)) { g_fleet_tag.clear(); seen = false; } return; }
            miss = 0;
            if (seen && mt == last) return;
            seen = true; last = mt;
            g_fleet_tag.clear();
            std::ifstream f(p, std::ios::binary);
            std::string line;
            while (std::getline(f, line))
            {
                const size_t b = line.find('|');
                if (b == std::string::npos || b == 0) continue;
                const std::string ids = line.substr(0, b);
                if (ids.find_first_not_of("0123456789") != std::string::npos) continue;
                std::string key = line.substr(b + 1);
                while (!key.empty() && (key.back() == '\r' || key.back() == ' ')) key.pop_back();
                for (int i = 0; i < N_ORE; ++i)
                    if (tag_norm(key) == tag_norm(ORE_KEY[i])) { g_fleet_tag[std::atoi(ids.c_str())] = i; break; }
            }
        }
        catch (...) {}
    }
}
