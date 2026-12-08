// FILE: mods/MSFleet/mb_ships.hpp
// WHAT: mining-ship helpers: a log dedupe helper for skipped orders, the FleetShips writer, and the ship scan that feeds the mining list.
// WHY separate: ship-level maintenance and scanning form one unit, kept apart from the order, steering and command code.
// DEPENDS ON: mb_fleetlogic (fl_parse_ids, fl_encode_ids, pres_read_of_caps, fl_caps_of_mscore, fl_role_mask), mb_common (g_skip, trim, get_dll_dir, write_atomic, log_line, u8), mb_config (g_cfg), mb_mscore (ms_mining_caps, ms_presence_step, ms_ship_caps), mb_ue (read_struct_int, obj_id, obj_display).
// USED BY: mb_dockjob (skip), dllmain.cpp (scan_and_log).
// GAME FACTS: none here. The laser read and the debounce come from MSCore (API 15).
#pragma once
#include "mb_state.hpp"

namespace
{
    // ---------------- skipped-order log ----------------

    // WHAT: logs an "order skipped" line for a ship, but only when the reason differs from the last one logged for that ship (g_skip map).
    // WHY: the order path runs on every tick, so without this dedupe the same skip reason would repeat in the log every tick.
    void skip(int sid, const std::wstring& why)
    {
        auto& last = g_skip[sid];
        if (last == why) return;
        last = why;
        if (g_debug) Output::send<LogLevel::Normal>(STR("[Fleet] order skipped ship={} reason: {}\n"), sid, why);
    }

    // ---------------- ship list for the Lua window ----------------

    // WHAT: assign column for ship id from g_fleet_assign (read only) + dock name from g_dock_name_cache; "-" when none.
    std::string fleet_assign_text(int id)
    {
        const auto a = g_fleet_assign.find(id);
        if (a == g_fleet_assign.end()) return "-";
        const auto n = g_dock_name_cache.find(a->second.second);
        return fl_assign(a->second.first, a->second.second, n == g_dock_name_cache.end() ? std::string() : n->second);
    }

    // WHAT: writes FleetShips.txt (fl_row per player ship), only when the text changed. Same write-on-change pattern.
    void write_fleet_file(const std::string& txt)
    {
        static std::string sig = "\x01";
        if (txt == sig) return;
        try { write_atomic(get_dll_dir() / "FleetShips.txt", txt); sig = txt; log_line(STR("[FLEET] FleetShips.txt written: rows=") + std::to_wstring(std::count(txt.begin(), txt.end(), '\n'))); }
        catch (const std::exception& e) { log_line(STR("FleetShips.txt write failed: ") + widen(e.what())); }
        catch (...) { log_line(STR("FleetShips.txt write failed (unknown)")); }
    }

    // WHAT: row inputs of the last scan (everything but the assign column); fleet_file_refresh rewrites FleetShips.txt from it when the plan changes between scans.
    inline std::vector<FlRowIn> g_fleet_rows;
    void fleet_file_refresh() { write_fleet_file(fl_rows_text(g_fleet_rows, [](int id) { return fleet_assign_text(id); })); }

    // WHAT: writes RoleAvail.txt (id|role mask|raw caps per player ship), only when the text changed. Same write-on-change pattern.
    void write_role_file(const std::string& txt)
    {
        static std::string sig = "\x01";
        if (txt == sig) return;
        try { write_atomic(get_dll_dir() / "RoleAvail.txt", txt); sig = txt; }
        catch (const std::exception& e) { log_line(STR("RoleAvail.txt write failed: ") + widen(e.what())); }
        catch (...) { log_line(STR("RoleAvail.txt write failed (unknown)")); }
    }

    // WHAT: writes ShipChunk.txt (id|sys,chx,chy,chz per live player ship with a readable chunk), only when the text changed. Sector Selector distances read it.
    void write_chunk_file(const std::string& txt)
    {
        static std::string sig = "\x01";
        if (txt == sig) return;
        try { write_atomic(get_dll_dir() / "ShipChunk.txt", txt); sig = txt; }
        catch (const std::exception& e) { log_line(STR("ShipChunk.txt write failed: ") + widen(e.what())); }
        catch (...) { log_line(STR("ShipChunk.txt write failed (unknown)")); }
    }

    // defined later (mb_shipctl.hpp), included after this file
    std::wstring sc_owner_of(int sid);
bool get_chunk(UObject* o, int64_t c[3]);   // mb_warp.hpp (defined later)
int sys_id(UObject* o);   // mb_warp.hpp (defined later)
    int cargo_pct(UObject* ship, int& slots, int& fuel_s, int& other_s);   // mb_mining.hpp; ship-agnostic inventory walk

    std::wstring weapon_classes(UObject* ship);   // mb_weapons.hpp
    void fleet_detail_write();   // mb_mining.hpp; per-ship detail file
    inline int g_detail_sid = 0;   // ship shown in the Fleet Details panel (ship_detail command), 0 = off

    // WHAT: hull / shield / cargo fill % of any ship for FleetShips.txt, -1 when unreadable. One read each, never throws.
    inline int fleet_hull_pct(UObject* ship)
    {
        try { int c = -1, mx = -1; ms_hull(ship, c, mx); return fl_pct(c, mx); } catch (...) {}
        return -1;
    }
    inline int fleet_shield_pct(UObject* ship)
    {
        try { int c = -1, mx = -1; ms_shields(ship, c, mx); return fl_pct(c, mx); } catch (...) {}
        return -1;
    }
    inline int fleet_cargo_pct(UObject* ship)
    {
        try { int a = 0, b = 0, c = 0; return cargo_pct(ship, a, b, c); } catch (...) {}
        return -1;
    }

    // ---------------- ship scan ----------------

    // destroyed-ship debounce state (see dead_scan_next in mb_logic.hpp)
    // g_dead_n: ship id -> consecutive scans with the destroyed signal. g_mine_prev: ids in the mining list at the last scan (an id missing from the list stays until confirmed).
    std::map<int, int> g_dead_n;
    std::set<int> g_mine_prev;
    // laser gate state (debounce in MSCore_presence_step): g_laser_bad = absent count, g_laser_listed = accepted by the gate on the last scan
    std::map<int, int> g_laser_bad;
    std::set<int> g_laser_listed;

    // ids enabled for mining (ship_enable), persisted in the store section "shipsExtra" of userConfig.json (per save)
    std::set<int> g_ships_extra;
    std::set<int> g_clean_only;   // tractor-only ships (cleaners): kept in g_mine_ids for the sweep, never in the ore pool or a mining start (set by scan_and_log)
    void ships_extra_save(){ try{ Rows rows; for (int id : g_ships_extra) rows.push_back(RowObj{ {"id", rv_num(id)} }); if (!uc_set_section_json("shipsExtra", rows_encode(rows))) log_line(STR("userConfig shipsExtra write failed")); }catch(...){ log_line(STR("userConfig shipsExtra write failed")); } }
    void ships_extra_load(){ try{ Rows rows; const std::string js = uc_section_json("shipsExtra"); if (!js.empty() && !rows_decode(js, rows)) rows.clear(); g_ships_extra.clear(); for (const RowObj& r : rows) { double id = 0; if (rv_num_get(r, "id", id)) g_ships_extra.insert(static_cast<int>(id)); } }catch(...){} }

    // WHAT: Health read of one ship under SEH (ctx for seh_run). ok = the property was read.
    struct HpCtx { UObject* ship; int32_t hp; bool ok; };
    void read_hp_fn(void* p)
    {
        auto* c = static_cast<HpCtx*>(p);
        c->ok = get_int_prop(c->ship, STR("Health"), c->hp);
    }

    inline std::vector<int> g_scan_ids;   // live ship ids of the last scan (ShipDist.txt writer in mb_escort.hpp)

    // WHAT: scans all player ships. A Fleet mining ship = in g_ships_extra AND the MSCore laser gate accepts it. Each mining ship gets an entry in mine_ships.
    //       Destroyed ships go to dead_ids instead.
    //       Signals: A = hull Health reads 0 (SHIP_DEAD_SCANS scans in a row). B = the ship was in the mining list last scan and is missing from FindAllOf
    //       (SHIP_MISSING_SCANS scans in a row; skipped while the list is empty: save load).
    // WHY: a destroyed ship's UObject can still be listed and readable (log 2026-11-04: ships kept showing in the list), so the scan decides, not the object's alive().
    // WHY mine_prev: the scan is the only place that sees the list each time; the mining state is cleared by the caller (mine_set_ships -> mine_forget_ship).
    // It calls FindAllOf on every call, so the caller runs it on a timer, not every frame.
    //       lost_laser_ids = ships the laser gate dropped on this scan (accepted last scan, not now). The caller halts only those.
    void scan_and_log(std::vector<std::pair<UObject*, int>>& mine_ships, std::vector<int>& dead_ids, std::vector<int>& lost_laser_ids)
    {
        std::vector<UObject*> ships;
        if (!find_all_seh(STR("DMSPlayerShipObject"), ships)) ships.clear();
        std::vector<FlRowIn> frows;
        std::string rtxt, ctxt;
        std::set<int> seen, mine_now;
        std::vector<int> live_ids;
        for (UObject* ship : ships)
        {
            if (!ship) continue;
            int32_t id = obj_id(ship);
            const bool mine_or_extra = !g_mine_blocked && g_ships_extra.count(id) > 0;   // the mining candidate: enabled with ship_enable (never while the standalone handles mining: extras stay untouched)
            // a Health read that faults counts as signal A (a destroyed object can fault on read)
            HpCtx hc{ship, 0, false};
            const bool hp_fault = id > 0 && !seh_run(read_hp_fn, &hc);
            if (hp_fault && g_dead_n[id] == 0) log_line(STR("Health read faulted ship=") + std::to_wstring(id) + STR(" ") + seh_describe(g_seh));
            const bool hull0 = id > 0 && (hp_fault || (hc.ok && hc.hp <= 0));
            std::wstring name = obj_display(ship);
            if (name.empty()) name = ship->GetName();
            if (id > 0)
            {
                seen.insert(id);
                g_dead_n[id] = dead_scan_next(g_dead_n[id], hull0);
            }
            const bool dead = id > 0 && dead_confirmed(g_dead_n[id]);
            // one MSCore caps read per scan (-1 unknown): caps for the fleet row, laser presence for the gate
            const int mc = id > 0 && !dead ? ms_mining_caps(ship) : -1;
            const int caps = fl_caps_of_mscore(mc);
            if (id > 0 && mc >= 0) { if (clean_only_caps(mc)) g_clean_only.insert(id); else g_clean_only.erase(id); }
            bool has = false;
            if (id > 0 && !dead && mine_or_extra)
            {
                const bool listed = g_laser_listed.count(id) > 0;
                int bad_out = g_laser_bad[id];
                has = ms_presence_step(g_laser_bad[id], listed, pres_read_of_caps(mc), bad_out) != 0;
                g_laser_bad[id] = bad_out;
                if (has) g_laser_listed.insert(id); else g_laser_listed.erase(id);
                if (laser_dropped(listed, has))
                {
                    if (g_ships_extra.erase(id)) ships_extra_save();
                    lost_laser_ids.push_back(id);
                    log_line(STR("MINE ship=") + std::to_wstring(id) + STR(" no mining laser: removed from the mining list"));
                }
            }
            if (id > 0 && !dead)
            {
                const bool ext = g_ships_extra.count(id) > 0;
                live_ids.push_back(id);
                const int cargo = fleet_cargo_pct(ship);
                frows.push_back(FlRowIn{id, u8(name), caps, ext, u8(sc_owner_of(id)), fleet_hull_pct(ship), fleet_shield_pct(ship), cargo});   // block column: reserved, always 0; assign column added at write time
                const int rc = ms_ship_caps(ship);
                static std::map<int, int> caps_seen;
                const auto cs = caps_seen.find(id);
                if (cs == caps_seen.end() || cs->second != rc)
                {
                    if (rc < 0 && cs == caps_seen.end()) log_line(STR("caps unknown id=") + std::to_wstring(id) + STR(" raw=") + std::to_wstring(rc));
                    log_line(STR("PROBE ship_caps id=") + std::to_wstring(id) + STR(" raw=") + std::to_wstring(rc) + STR(" mask=") + std::to_wstring(fl_role_mask(rc)) + STR(" classes=") + weapon_classes(ship));
                    caps_seen[id] = rc;
                }
                rtxt += std::to_string(id) + "|" + std::to_string(fl_role_mask(rc)) + "|" + std::to_string(rc) + "\n";
                int64_t cch[3] = {0, 0, 0};
                const int csys = sys_id(ship);
                if (csys > 0 && get_chunk(ship, cch)) ctxt += std::to_string(id) + "|" + std::to_string(csys) + "," + std::to_string(cch[0]) + "," + std::to_string(cch[1]) + "," + std::to_string(cch[2]) + "\n";
            }
            if (dead)
            {
                if (g_dead_n[id] == SHIP_DEAD_SCANS) log_line(STR("DEAD signal ship=") + std::to_wstring(id) + STR(" hull Health 0 on ") + std::to_wstring(SHIP_DEAD_SCANS) + STR(" scans"));
                dead_ids.push_back(id);
                if (g_ships_extra.erase(id)) ships_extra_save();
                g_laser_listed.erase(id); g_laser_bad.erase(id);   // dead-confirmed: gate state dropped
                continue;
            }
            if (!has) continue;
            if (id > 0) mine_now.insert(id);
            int32_t dock = -1, beacon = -1;
            read_struct_int(ship, STR("AutoMiningData"), STR("DockID"), dock);
            read_struct_int(ship, STR("AutoMiningData"), STR("MiningBeaconID"), beacon);
            if (g_debug) Output::send<LogLevel::Normal>(
                    STR("[Fleet] ship id={} name={} class={} DockID={} MiningBeaconID={}\n"),
                    id, ship->GetName(), ship->GetClassPrivate() ? ship->GetClassPrivate()->GetName() : std::wstring(STR("?")), dock, beacon);
            mine_ships.emplace_back(ship, id);
        }
        // signal B: had a mining last scan, not in the list now
        for (int id : g_mine_prev)
        {
            if (seen.count(id)) continue;
            if (ships.empty()) { mine_now.insert(id); continue; }   // empty list = not filled yet (save load): no signal
            const int n = dead_scan_next(g_dead_n[id], true);
            g_dead_n[id] = n;
            if (dead_confirmed(n, SHIP_MISSING_SCANS))
            {
                if (n == SHIP_MISSING_SCANS) log_line(STR("DEAD signal ship=") + std::to_wstring(id) + STR(" missing from the ship list on ") + std::to_wstring(SHIP_MISSING_SCANS) + STR(" scans"));
                dead_ids.push_back(id);
                if (g_ships_extra.erase(id)) ships_extra_save();
                g_dead_n.erase(id);
            }
            else mine_now.insert(id);
        }
        g_mine_prev = mine_now;
        for (auto it = g_laser_bad.begin(); it != g_laser_bad.end();) it = seen.count(it->first) ? std::next(it) : g_laser_bad.erase(it);
        for (auto it = g_laser_listed.begin(); it != g_laser_listed.end();) it = seen.count(*it) ? std::next(it) : g_laser_listed.erase(it);
        for (auto it = g_clean_only.begin(); it != g_clean_only.end();) it = seen.count(*it) ? std::next(it) : g_clean_only.erase(it);
        g_scan_ids = live_ids;
        g_fleet_rows = frows;
        fleet_file_refresh();
        write_role_file(rtxt);
        write_chunk_file(ctxt);
        if (g_debug) Output::send<LogLevel::Normal>(STR("[Fleet] scan: ships={} with_mine={}\n"), ships.size(), mine_ships.size());
    }
}
