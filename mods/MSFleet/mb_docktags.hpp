// FILE: mods/MSFleet/mb_docktags.hpp
// WHAT: dock name tags ([TITANIUM], [MISC], [AUTO-FILTER], [PARKING], [REFUEL], [HYDROGEN], [DEUTERIUM], [WARP]) read from the dock walk. dock_tags_refresh fills g_dock_tags and writes DockTags.json and DockFilter.json (flat rows, mb_rows.hpp) next to the dll when their content changed.
//   DockTags.json row: {id, ores, misc, autof, park, refuel, fuel} (strings; 0/1 flags, fuel mask H=1 D=2 W=4, 0 = all; ores = comma keys; read by the Lua window)
//   DockFilter.json row: {id, item} (item = ITEM_xxx; read by FleetUI dock_filter.lua, which calls MSCore set_dock_filter)
// WHY separate: the tag walk is its own rule set; it stays out of write_lists (docks.txt).
// DEPENDS ON: mb_common (alive, log_line, get_dll_dir, write_atomic, u8, widen, STR), mb_ue (obj_id), mb_docks (dock_name), mb_logic (DockTag, dock_tag_parse, autofilter_pairs, g_cfg, g_ship_kv, apply_kv, ORE_KEY, ORE_ITEM).
// USED BY: dllmain.cpp (tick_work, after write_lists).
// PONYTAIL: one extra FindAllOf per 20 s; fold into write_lists later.
#pragma once

#include "mb_state.hpp"

namespace
{
    // WHAT: every tick_work (walk throttled to 20 s) walks the docks, fills g_dock_tags (alive docks only, no ship/NPC/abandoned docks); then writes DockTags.txt and DockFilter.txt next to the dll when their content changed.
    void dock_tags_refresh()
    {
        try
        {
            static ULONGLONG last_walk = 0;
            if (last_walk == 0 || GetTickCount64() - last_walk >= (g_dock_fast ? 2000ULL : 20000ULL))
            {
                last_walk = GetTickCount64();
                std::vector<UObject*> v;
                if (!find_all_seh(STR("Dock"), v)) v.clear();
                std::vector<DockTag> tags;
                int real = 0;
                for (UObject* o : v)
                {
                    if (!alive(o) || ms_dock_listed(o) == 0) continue;
                    auto* cls = o->GetClassPrivate();
                    const std::wstring cn = cls ? std::wstring(cls->GetName()) : std::wstring();
                    if (cn.find(STR("Abandoned")) != std::wstring::npos || cn.find(STR("NPC")) != std::wstring::npos || cn.find(STR("ShipBlockDock")) != std::wstring::npos) continue;
                    ++real;
                    DockTag t = dock_tag_parse(obj_id(o), u8(dock_name(o)));
                    if (t.id > 0 && (t.misc || t.autof || t.park || t.refuel || !t.ores.empty())) tags.push_back(t);
                }
                std::sort(tags.begin(), tags.end(), [](const DockTag& a, const DockTag& b) { return a.id < b.id; });
                // WHY: a failed or empty walk (world loading) must not wipe good tags; a second empty walk in a row is believed (docks really gone)
                static int empty_walks = 0;
                if (real == 0 && !g_dock_tags.empty() && ++empty_walks < 2) { /* keep old tags */ }
                else { empty_walks = 0; g_dock_tags = tags; }
                g_dock_seen_n = real; ++g_dock_walk_n;
            }
            Rows trows, frows;
            for (const DockTag& t : g_dock_tags)
            {
                std::string keys;
                if (!t.misc) for (int i : t.ores) keys += (keys.empty() ? "" : ",") + std::string(ORE_KEY[i]);
                trows.push_back(RowObj{ { "id", rv_str(std::to_string(t.id)) }, { "ores", rv_str(keys) }, { "misc", rv_str(t.misc ? "1" : "0") }, { "autof", rv_str(t.autof ? "1" : "0") },
                                        { "park", rv_str(t.park ? "1" : "0") }, { "refuel", rv_str(t.refuel ? "1" : "0") }, { "fuel", rv_str(std::to_string(t.refuel ? t.fuel : 0)) } });
            }
            std::vector<Config> cfgs{g_cfg};
            for (const auto& kv : g_ship_kv) { Config c = g_cfg; apply_kv(c, kv.second, true); cfgs.push_back(c); }
            for (const auto& pr : autofilter_pairs(g_dock_tags, cfgs)) frows.push_back(RowObj{ { "id", rv_str(std::to_string(pr.first)) }, { "item", rv_str(std::string(ORE_ITEM[pr.second])) } });
            const std::string tx = rows_encode(trows), fx = rows_encode(frows);
            static bool first = true;
            static std::string last_tx, last_fx;
            const auto dir = get_dll_dir();
            if (first || tx != last_tx) { try { state_write(state_file(dir, "DockTags", ".json"), tx); } catch (...) {} log_line(STR("DOCK TAGS: ") + std::to_wstring(g_dock_tags.size()) + STR(" tagged docks")); last_tx = tx; }
            if (first || fx != last_fx) { try { state_write(state_file(dir, "DockFilter", ".json"), fx); } catch (...) {} log_line(STR("AUTO-FILTER pairs: ") + std::to_wstring(frows.size())); last_fx = fx; }
            first = false;
        }
        catch (const std::exception& e) { log_line(STR("dock tags failed: ") + widen(e.what())); }
        catch (...) { log_line(STR("dock tags failed (unknown)")); }
    }

}
