// FILE: mods/MSFleet/mb_fleettags.hpp
// WHAT: g_fleet_tag = ore tags Fleet itself wrote into ship names. the store section "tags" of userConfig.json (written by the FleetUI Lua), rows {id, ore}; re-read only when its text changes (uc_changed); bad rows skipped.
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
            if (!uc_ready()) return;   // id-keyed data: wait until the save's key is known
            const std::string js = uc_section_json("tags");   // store section "tags" (rows {id, ore}); "" = absent
            if (!uc_changed("tags", js)) return;
            g_fleet_tag.clear();
            Rows rows;
            if (!js.empty() && !rows_decode(js, rows)) rows.clear();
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
