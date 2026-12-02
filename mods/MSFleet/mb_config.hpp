// FILE: mods/MSFleet/mb_config.hpp
// WHAT: Config struct, MiningBench.ini create/parse/hot reload, per-ship [ship.<id>] overrides, and the config change log.
// WHY separate: config is the input to every feature, so it is loaded first and makes no UObject calls.
// DEPENDS ON (exact): mb_common.hpp
// USED BY: the later mb_*.hpp feature headers and dllmain.cpp (reload_config, check_config, eff_cfg, g_cfg, g_raw_per_m)
// GAME FACTS: ASSUMPTION: raw PNum = meters * 65536 (raw_per_meter). Checked only by rock radii of 8.0 and 70.0 m and by integer dock grid cells (see g_raw_per_m). The earlier guess of 21845 was wrong (3x too many metres).
#pragma once
#include <map>
#include <sstream>
#include <vector>

namespace
{




    // WHAT: raw fixed-point units per meter as a compile-time constant (65536 = 2^16). Units: raw/m.
    // WHY: used by dump_struct_div for readable logs. g_raw_per_m is the value the mod math actually uses.
    constexpr double RAW_PER_METER = 65536.0;   // Hypothesis B, UNCALIBRATED: raw = meters * 65536

    // WHAT: raw per meter used by the mod math (double). Units: raw/m. Set by the raw_per_meter INI key.
    // WHY: a runtime calibration knob; 65536 is the default.
    double g_raw_per_m = 65536.0;               // raw per meter. 65536 verified: rock radii are exactly 8.0 / 70.0 m and dock grid cells are integers at this scale (21845 was a wrong guess, 3x too many metres)

    // WHAT: ordered list of (INI key, printed value) text pairs.
    // WHY: one list drives both the startup log and the change diff, which matches entries by index.
    using Fields = std::vector<std::pair<std::wstring, std::wstring>>;

    // WHAT: dock id list as quoted text "1,2,".
    std::wstring ids_text(const std::vector<int>& v)
    {
        std::wstring s;
        for (int d : v) s += std::to_wstring(d) + STR(",");
        return STR("'") + s + STR("'");
    }

    // WHAT: every config key with its value as text, in a fixed order.
    // WHY: reload_config diffs old and new config by index and logs only what changed.
    Fields config_fields(const Config& c)
    {
        Fields f = {
            {STR("enabled"), std::to_wstring(c.enabled)},
            {STR("resource"), STR("'") + widen(c.resource) + STR("'")},
            {STR("amount"), std::to_wstring(c.amount)},
            {STR("dock_id"), std::to_wstring(c.dock_id)},
            {STR("dock_id_name"), STR("'") + widen(c.dock_id_name) + STR("'")},
            {STR("dock_name_filter"), STR("'") + widen(c.dock_name_filter) + STR("'")},
            {STR("range_raw"), std::to_wstring(c.range_raw)},
            {STR("max_radius"), STR("'") + widen(c.max_radius) + STR("'")},
            {STR("radius"), STR("'") + widen(c.radius) + STR("'")},
            {STR("idle_seconds"), std::to_wstring(c.idle_seconds)},
            {STR("dock_hold_limit"), std::to_wstring(c.dock_hold_limit)},
            {STR("warp_trip_km"), std::to_wstring(c.warp_trip_km)},
            {STR("log_interval_seconds"), std::to_wstring(c.log_interval_seconds)},
            {STR("order_retry_seconds"), std::to_wstring(c.order_retry_seconds)},
            {STR("max_attempts"), std::to_wstring(c.max_attempts)},
            {STR("repeat"), std::to_wstring(c.repeat)},
            {STR("record"), std::to_wstring(c.record)},
            {STR("record_interval_seconds"), std::to_wstring(c.record_interval_seconds)},
            {STR("kill_switch"), std::to_wstring(c.kill_switch ? 1 : 0)},
            {STR("flee_on_target"), std::to_wstring(c.flee_on_target)},
            {STR("path_clearance_m"), std::to_wstring(c.path_clearance_m)},
            {STR("bubble_clearance_m"), std::to_wstring(c.bubble_clearance_m)},
            {STR("flee_target_range_km"), std::to_wstring(c.flee_target_range_km)},
            {STR("flee_resume"), std::to_wstring(c.flee_resume)},
            {STR("flee_resume_calm_s"), std::to_wstring(c.flee_resume_calm_s)},
            {STR("low_power_return"), std::to_wstring(c.low_power_return)},
            {STR("reactor_auto_input"), std::to_wstring(c.reactor_auto_input)},
            {STR("fleet_repair_on_refuel"), std::to_wstring(c.fleet_repair_on_refuel ? 1 : 0)},
            {STR("fleet_station_names"), std::to_wstring(c.fleet_station_names)},
            {STR("escort_on"), std::to_wstring(c.escort_on)},
            {STR("auto_start_on_load"), std::to_wstring(c.auto_start_on_load)},
            {STR("escort_band_m"), std::to_wstring(c.escort_band_m)},
            {STR("escort_gap_s"), std::to_wstring(c.escort_gap_s)},
            {STR("escort_fight_leash_m"), std::to_wstring(c.escort_fight_leash_m)},
            {STR("escort_follow"), std::to_wstring(c.escort_follow)},
            {STR("escort_warp_gap_s"), std::to_wstring(c.escort_warp_gap_s)},
            {STR("escort_defend"), std::to_wstring(c.escort_defend)},
            {STR("escort_fight"), std::to_wstring(c.escort_fight)},
            {STR("escort_fight_range_m"), std::to_wstring(c.escort_fight_range_m)},
            {STR("esc_quick_drive"), std::to_wstring(c.esc_quick_drive)},
            {STR("esc_brake_factor_pct"), std::to_wstring(c.esc_brake_factor_pct)},
            {STR("esc_turn_rate_pct"), std::to_wstring(c.esc_turn_rate_pct)},
            {STR("esc_fight_strafe"), std::to_wstring(c.esc_fight_strafe)},
            {STR("esc_friendly_hold"), std::to_wstring(c.esc_friendly_hold)},
            {STR("fight_los_hold"), std::to_wstring(c.fight_los_hold)},
            {STR("fight_los_timeout_s"), std::to_wstring(c.fight_los_timeout_s)},
            {STR("esc_fight_range_lo_m"), std::to_wstring(c.esc_fight_range_lo_m)},
            {STR("esc_fight_range_hi_m"), std::to_wstring(c.esc_fight_range_hi_m)},
            {STR("esc_bullet_mps"), std::to_wstring(c.esc_bullet_mps)},
            {STR("esc_bullet_learn"), std::to_wstring(c.esc_bullet_learn)},
            {STR("esc_lead_sweep_pct"), std::to_wstring(c.esc_lead_sweep_pct)},
            {STR("esc_lead_on"), std::to_wstring(c.esc_lead_on)},
            {STR("esc_fire_gate_deg"), std::to_wstring(c.esc_fire_gate_deg)},
            {STR("esc_target_sticky_m"), std::to_wstring(c.esc_target_sticky_m)},
            {STR("esc_defend_zone_m"), std::to_wstring(c.esc_defend_zone_m)},
            {STR("esc_zone_blacklist_s"), std::to_wstring(c.esc_zone_blacklist_s)},
            {STR("esc_recall_mult_x10"), std::to_wstring(c.esc_recall_mult_x10)},
            {STR("esc_lead_t_max_s"), std::to_wstring(c.esc_lead_t_max_s)},
            {STR("esc_fast_v_mps"), std::to_wstring(c.esc_fast_v_mps)},
            {STR("esc_fight_range_fast_lo_m"), std::to_wstring(c.esc_fight_range_fast_lo_m)},
            {STR("esc_fight_range_fast_hi_m"), std::to_wstring(c.esc_fight_range_fast_hi_m)},
            {STR("esc_fast_reach_m"), std::to_wstring(c.esc_fast_reach_m)},
            {STR("esc_fight_dist_m"), std::to_wstring(c.esc_fight_dist_m)},
            {STR("esc_min_dist_m"), std::to_wstring(c.esc_min_dist_m)},
            {STR("esc_dodge_when_hit"), std::to_wstring(c.esc_dodge_when_hit)},
            {STR("esc_weave_after_hit_s"), std::to_wstring(c.esc_weave_after_hit_s)},
            {STR("esc_target_radius_m"), std::to_wstring(c.esc_target_radius_m)},
            {STR("esc_bullet_radius_m"), std::to_wstring(c.esc_bullet_radius_m)},
            {STR("esc_spray_gate_deg"), std::to_wstring(c.esc_spray_gate_deg)},
            {STR("esc_fight_range_small_lo_m"), std::to_wstring(c.esc_fight_range_small_lo_m)},
            {STR("esc_fight_range_small_hi_m"), std::to_wstring(c.esc_fight_range_small_hi_m)},
            {STR("esc_strafe_aim_hold"), std::to_wstring(c.esc_strafe_aim_hold)},
            {STR("esc_dodge_gate_deg"), std::to_wstring(c.esc_dodge_gate_deg)},
            {STR("esc_dodge_accel_mps2"), std::to_wstring(c.esc_dodge_accel_mps2)},
            {STR("esc_fight_face_quick"), std::to_wstring(c.esc_fight_face_quick)},
            {STR("esc_overshoot_m"), std::to_wstring(c.esc_overshoot_m)},
            {STR("atk_on"), std::to_wstring(c.atk_on)},
            {STR("atk_engage_m"), std::to_wstring(c.atk_engage_m)},
            {STR("atk_stations"), std::to_wstring(c.atk_stations)},
            {STR("atk_station_finish_pct"), std::to_wstring(c.atk_station_finish_pct)},
            {STR("atk_protect_m"), std::to_wstring(c.atk_protect_m)},
            {STR("atk_warp_min_m"), std::to_wstring(c.atk_warp_min_m)},
            {STR("atk_big_ratio_pct"), std::to_wstring(c.atk_big_ratio_pct)},
            {STR("atk_big_avoid_m"), std::to_wstring(c.atk_big_avoid_m)},
            {STR("atk_big_enable"), std::to_wstring(c.atk_big_enable)},
            {STR("ship_zone_m"), std::to_wstring(c.ship_zone_m)},
            {STR("noy_skip_visits"), std::to_wstring(c.noy_skip_visits)},
            {STR("deplete_s"), std::to_wstring(c.deplete_s)},
            {STR("path_skip_ttl_s"), std::to_wstring(c.path_skip_ttl_s)},
            {STR("rock_check_s"), std::to_wstring(c.rock_check_s)},
            {STR("belt_empty_s"), std::to_wstring(c.belt_empty_s)},
            {STR("sos_clear_quiet_s"), std::to_wstring(c.sos_clear_quiet_s)},
            {STR("sos_timeout_s"), std::to_wstring(c.sos_timeout_s)},
            {STR("esc_evade_hull_pct"), std::to_wstring(c.esc_evade_hull_pct)},
            {STR("esc_evade_shield_pct"), std::to_wstring(c.esc_evade_shield_pct)},
            {STR("esc_evade_shield_hull_pct"), std::to_wstring(c.esc_evade_shield_hull_pct)},
            {STR("esc_retreat_hull_pct"), std::to_wstring(c.esc_retreat_hull_pct)},
            {STR("esc_retreat_hull_noshield_pct"), std::to_wstring(c.esc_retreat_hull_noshield_pct)},
            {STR("mining_distance"), STR("'") + widen(c.mining_distance) + STR("'")},
            {STR("fuel_margin"), std::to_wstring(c.fuel_margin)},
            {STR("fuel_amount"), std::to_wstring(c.fuel_amount)},
            {STR("raw_per_meter"), std::to_wstring(c.raw_per_meter)},
            {STR("steer_probe_speed_k"), std::to_wstring(c.steer_probe_speed_k)},
            {STR("refuel_dock_id"), std::to_wstring(c.refuel_dock_id)},
            {STR("refuel_dock_name"), STR("'") + widen(c.refuel_dock_name) + STR("'")},
            {STR("dock_retry_seconds"), std::to_wstring(c.dock_retry_seconds)},
            {STR("refuel_stall_seconds"), std::to_wstring(c.refuel_stall_seconds)},
            {STR("pool_rows"), STR("'") + widen(c.pool_rows) + STR("'")}};
        // WHAT: the wait, fuel and ore keys, appended in the same order that reload_config parses them.
        // WHY: the change diff matches entries by index, so every config must list them in one fixed order.
        {
            std::wstring s;
            for (auto& [r, a] : c.items) s += widen(r) + STR(":") + std::to_wstring(a) + STR(",");
            f.push_back({STR("items"), STR("'") + s + STR("'")});
        }
        f.push_back({STR("wait_seconds"), std::to_wstring(c.wait_seconds)});
        for (int i = 0; i < N_FUEL; ++i)
        {
            const std::string base = std::string("fuel_") + FUEL_KEY[i];
            f.push_back({widen(base + "_on"), std::to_wstring(c.fuel[i].on)});
            f.push_back({widen(base + "_threshold"), std::to_wstring(c.fuel[i].threshold)});
            f.push_back({widen(base + "_amount"), std::to_wstring(c.fuel[i].amount)});
        }
        // WHAT: dock lists (unload per ore, refuel) appended last, as "id,id,".
        for (int i = 0; i < N_ORE; ++i)
            f.push_back({widen(std::string("unload_docks_") + ORE_KEY[i]), ids_text(c.ore_docks[i])});
        f.push_back({STR("unload_docks_misc"), ids_text(c.misc_docks)});
        f.push_back({STR("parking_docks"), ids_text(c.park_docks)});
        f.push_back({STR("refuel_docks"), ids_text(c.refuel_docks)});
        f.push_back({STR("dock_mode"), std::to_wstring(c.dock_mode)});
        for (int i = 0; i < N_ORE; ++i) f.push_back({widen(std::string("dock_mode_") + ORE_KEY[i]), std::to_wstring(c.dock_mode_ore[i])});
        return f;
    }

    // WHAT: joins the pairs into one "key=value " line.
    // WHY: the startup log line.
    std::wstring join_fields(const Fields& f)
    {
        std::wstring s;
        for (auto& [k, v] : f) s += k + STR("=") + v + STR(" ");
        return s;
    }





    // WHAT: reads MiningBench.ini. first=true also creates it with documented defaults when missing, and appends keys that older INI files lack (ensure_key). Later calls parse only.
    // On any failure the previous config is kept and the error is logged.
    // WHY: a typo in the INI must not disable the mod or crash the tick.
    void reload_config(bool first)
    {
        auto path = get_dll_dir() / "FleetSettings.ini";   // Fleet's own file; MiningBench.ini belongs to the standalone mod and is never written
        try
        {
            if (first && !std::filesystem::exists(path))   // one-time migration of the old file's values
            {
                std::error_code mec;
                std::filesystem::copy_file(get_dll_dir() / "MiningBench.ini", path, mec);
            }
            // The default file text below documents every key for the user. Its lines are data, not comments of this file.
            if (first && !std::filesystem::exists(path))
            {
                std::ofstream o(path);
                o << "# MiningBench.ini - set your own values. Lines starting with # are comments.\n"
                     "# enabled: 1 = mod active, 0 = off\n"
                     "enabled=1\n"
                     "# resource: item name (object name or display name) or numeric item id to mine\n"
                     "resource=\n"
                     "# amount: ore amount to mine on this row (ore gained); 0 = unlimited (mine until cargo full)\n"
                     "amount=0\n"
                     "# dock_id: numeric dock ID (see docks.txt / Mining tab) OR the dock's in-game name (case-insensitive exact match first, then contains; must match exactly one dock)\n"
                     "dock_id=0\n"
                     "# dock_name_filter: optional. If non-empty, the dock whose in-game name equals (else contains) this text is used and dock_id is ignored\n"
                     "dock_name_filter=\n"
                     "# range_raw: raw PNum Value passed to MiningBeacon::SetRange once per dock (scale unknown, see 'Range raw' log lines). 0 = leave unchanged\n"
                     "range_raw=0\n"
                     "# max_radius: legacy, ignored (kept so old INIs parse)\n"
                     "max_radius=50km\n"
                     "# radius: mining radius, e.g. 5km, 2500m or plain meters; replaces range_raw when set. UNCALIBRATED scale\n"
                     "radius=\n"
                     "# per-ship overrides: add sections [ship.<id>] at the END of the file with keys enabled, repeat, resource, amount, items, dock_id, dock_name_filter, radius, idle_seconds; missing key = global value\n"
                     "# items: per-ship ordered queue ITEM_Cobalt:500,ITEM_Graphite:500; replaces resource/amount\n"
                     "# idle_seconds: mining loop idle limit: go home after this many idle seconds (no rock in range / no ore gained); refuel stall halt after wait_seconds. 0 = off\n"
                     "idle_seconds=0\n"
                     "# log_interval_seconds: how often the ship scan / discovery runs\n"
                     "log_interval_seconds=10\n"
                     "# order_retry_seconds: min seconds between order attempts per ship\n"
                     "order_retry_seconds=30\n"
                     "# max_attempts: max order attempts per ship per game session\n"
                     "max_attempts=3\n"
                     "# repeat: 1 = after unloading undock and mine again, 0 = stop and wait (per-ship key allowed). Not acted on yet in M3a\n"
                     "repeat=0\n"
                     "# record: no effect since 0.0.1 (recorder removed)\n"
                     "record=0\n"
                     "# record_interval_seconds: seconds between recorder lines (global only)\n"
                     "record_interval_seconds=2\n"
                     "# flee_on_target: 1 = a ship targeted by a hostile (2 samples in a row) or in combat flees to a dock like after a hull hit (global only)\n"
                     "flee_on_target=1\n"
                     "# path_clearance_m: clear-path check, metres kept from a rock beyond its block radius (0-100, global only)\n"
                     "path_clearance_m=4\n"
                     "# bubble_clearance_m: bubble reflex, metres beyond ship radius + rock block radius (0-100, global only)\n"
                     "bubble_clearance_m=6\n"
                     "# flee_target_range_km: a hostile targeter farther than this many km does not trigger the flee (1-100, global only)\n"
                     "flee_target_range_km=5\n"
                     "# flee_resume: 1 = a pool miner that fled and docked resumes mining once its hull is back to 80% and it was calm, 0 = stays stopped (global only)\n"
                     "flee_resume=1\n"
                     "# flee_resume_calm_s: seconds without a hostile sign before the flee resume (1-3600, global only)\n"
                     "flee_resume_calm_s=120\n"
                     "# low_power_return: 1 = a ship in low power for 10 s while flying or mining goes to dock to refuel like fuel low, 0 = off (global only)\n"
                     "low_power_return=1\n"
                     "# reactor_auto_input: 1 = reactors of active mining ships get bAutoInputFuel on (at task start and every 60 s), 0 = off (global only)\n"
                     "reactor_auto_input=1\n"
                     "# refuel_dock_id: numeric dock id OR in-game dock name of the refuel dock (empty = none; per-ship key allowed)\n"
                     "refuel_dock_id=\n";
                Output::send<LogLevel::Normal>(STR("[Fleet] created default {}\n"), path.wstring());
            }
            // kv: global keys as text. skv: per-ship sections keyed by ship ID..
            std::map<std::string, std::string> kv;
            std::map<int, std::map<std::string, std::string>> skv;
            {
                std::ifstream f(path);
                if (!f) throw std::runtime_error("cannot open FleetSettings.ini");
                std::map<std::string, std::string>* cur = &kv;
                std::string line;
                while (std::getline(f, line))
                {
                    line = trim(line);
                    if (line.empty() || line[0] == '#') continue;
                    if (line[0] == '[')
                    {
                        auto rb = line.find(']');
                        std::string name = trim(line.substr(1, rb == std::string::npos ? std::string::npos : rb - 1));
                        cur = nullptr;
                        if (name.rfind("ship.", 0) == 0)
                        {
                            std::string num = trim(name.substr(5));
                            if (!num.empty() && num.find_first_not_of("0123456789") == std::string::npos) cur = &skv[to_int(num, -1)];
                        }
                        continue;
                    }
                    auto eq = line.find('=');
                    if (eq == std::string::npos || !cur) continue;
                    (*cur)[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
                }
            }
            // WHAT: first-load migration of old defaults: a stored old default becomes the new default in kv AND in the INI file (ini_replace_value), once.
            // WHY: a later reload (settings UI, hand edit) must keep whatever the user typed, even the old number, so no remap runs after the first load.
            if (first)
            {
                struct Mig { const char* key; const char* old; const char* now; };
                static const Mig MIGS[] = {
                    {"escort_gap_s", "4", "1"}, {"esc_turn_rate_pct", "150", "300"}, {"esc_turn_rate_pct", "200", "300"},
                    {"esc_lead_t_max_s", "0.7", "0"}, {"esc_lead_t_max_s", "1.2", "0"}, {"esc_lead_t_max_s", "1.5", "0"}, {"esc_lead_t_max_s", "2.5", "0"}, {"esc_bullet_mps", "400", "138"}, {"esc_fire_gate_deg", "2.5", "2.0"},
                    {"esc_fight_range_fast_lo_m", "120", "100"}, {"esc_fight_range_fast_lo_m", "200", "100"}, {"esc_fight_range_fast_hi_m", "250", "400"}, {"esc_fight_range_fast_hi_m", "300", "400"},
                    {"esc_fight_range_small_lo_m", "150", "50"},
                };
                try
                {
                    std::string text; bool any = false;
                    { std::ifstream in(path, std::ios::binary); std::ostringstream ss; ss << in.rdbuf(); text = ss.str(); }
                    for (const Mig& m : MIGS)
                    {
                        auto it = kv.find(m.key);
                        if (it == kv.end() || it->second.empty() || std::strtod(it->second.c_str(), nullptr) != std::strtod(m.old, nullptr)) continue;
                        const std::string was = it->second;
                        bool ch = false;
                        text = ini_replace_value(text, m.key, was, m.now, ch);
                        it->second = m.now;
                        if (ch) { any = true; log_line(STR("PROBE INI migrate ") + widen(m.key) + STR(" ") + widen(was) + STR("->") + widen(m.now)); }
                    }
                    { bool rch = false; text = ini_remove_key(text, "esc_burst_hold", rch); kv.erase("esc_burst_hold"); if (rch) { any = true; log_line(STR("PROBE INI removed key esc_burst_hold")); } }   // removed feature: drop the stored line once
                    for (const char* rk : {"esc_lead_vmax_mps", "esc_bullet_dmg", "esc_bullet_inherit", "trace_interval_seconds", "escort_lookahead_ds", "escort_fight_orbit_dps", "escort_fight_standoff_m"}) { bool rch = false; text = ini_remove_key(text, rk, rch); kv.erase(rk); if (rch) { any = true; log_line(STR("PROBE INI removed key ") + widen(rk)); } }   // retired keys: drop the stored lines once
                    if (any) write_atomic(path, text);
                }
                catch (const std::exception& e) { log_line(STR("PROBE INI migrate failed: ") + widen(e.what())); }
            }
            // WHAT: on first load only, appends the comment and "key=value" when the key is missing.
            // WHY: older INI files gain new keys without losing the user's edits. Missing keys are collected in add_block and written once by ini_splice (before the first [ship.<id>] section).
            std::string add_block; int add_n = 0;
            auto ensure_key = [&](const char* k, const char* v, const char* comment) {
                if (!first || kv.count(k)) return;
                add_block += std::string("\n# ") + comment + "\n" + k + "=" + v + "\n";
                ++add_n;
                kv[k] = v;
            };
            ensure_key("order_retry_seconds", "30", "order_retry_seconds: min seconds between order attempts per ship");
            ensure_key("max_attempts", "3", "max_attempts: max order attempts per ship per game session");
            ensure_key("repeat", "0", "repeat: 1 = after unloading undock and mine again, 0 = stop and wait (per-ship key allowed)");
            ensure_key("dock_mode", "2", "dock_mode: ore dock pick at each trip end, 1 = queue (list order), 2 = rotation, 3 = least supplied, 4 = manual (mine.docks per ship), 1-4 (global only)");
            for (int i = 0; i < N_ORE; ++i) ensure_key((std::string("dock_mode_") + ORE_KEY[i]).c_str(), "0", "dock_mode_<orekey>: per-ore dock_mode override, 0 = use dock_mode, 1-4 as dock_mode (global only)");
            ensure_key("record", "0", "record: no effect since 0.0.1 (recorder removed)");
            ensure_key("record_interval_seconds", "2", "record_interval_seconds: seconds between recorder lines (global only)");
            ensure_key("kill_switch", "0", "kill_switch: 1 = the mod stops touching the game completely (hot reload, global only)");
            ensure_key("watchdog", "1", "watchdog: 1 = freeze watchdog: if the game thread does not tick for 10 s, MiningFreeze.txt gets its stack (max 20 lines); 0 = off (global only)");
            ensure_key("flee_on_target", "1", "flee_on_target: 1 = a ship targeted by a hostile or in combat flees to a dock like after a hull hit (global only)");
            ensure_key("path_clearance_m", "4", "path_clearance_m: clear-path check clearance in m beyond the rock block radius, 0-100 (global only)");
            ensure_key("bubble_clearance_m", "6", "bubble_clearance_m: bubble reflex clearance in m beyond ship radius + rock block radius, 0-100 (global only)");
            ensure_key("flee_target_range_km", "2", "flee_target_range_km: flee trigger range in km for hostile targeters, 1-100 (global only)");
            ensure_key("flee_resume", "1", "flee_resume: 1 = a pool miner that fled and docked resumes once repaired and calm, 0 = stays stopped (global only)");
            ensure_key("flee_resume_calm_s", "60", "flee_resume_calm_s: seconds calm before the flee resume, 1-3600 (global only)");
            ensure_key("low_power_return", "1", "low_power_return: 1 = low power for 10 s while flying or mining sends the ship to dock like fuel low, 0 = off (global only)");
            ensure_key("reactor_auto_input", "1", "reactor_auto_input: 1 = reactors of active mining ships get bAutoInputFuel on, 0 = off (global only)");
            ensure_key("fleet_station_names", "1", "fleet_station_names: 1 = docks.txt gets the station id and name (station walk at most every 60 s), 0 = never walk stations (global only)");
            ensure_key("escort_on", "1", "escort_on: 1 = ships in a FleetEscort group keep their distance from the target, 0 = off (global only)");
            ensure_key("auto_start_on_load", "1", "auto_start_on_load: 1 = on game/save load every ship of every role starts once as if Start was pressed, 0 = off (global only)");
            ensure_key("escort_band_m", "50", "escort_band_m: metres of slack around the keep distance before an escort moves, 10-500 (global only)");
            ensure_key("escort_gap_s", "1", "escort_gap_s: minimum seconds between escort move restarts, 1-30 (global only)");
            ensure_key("escort_fight_leash_m", "1200", "escort_fight_leash_m: fight leash, max metres from the captain, 100-5000 (global only)");
            ensure_key("escort_follow", "1", "escort_follow: 1 = escorts warp after a target in another system or sector, 0 = off (global only)");
            ensure_key("escort_warp_gap_s", "10", "escort_warp_gap_s: minimum seconds between follow warps of one escort, 5-120 (global only)");
            ensure_key("escort_defend", "1", "escort_defend: 1 = escorts defend (hold at) the dock while their target is docked, 0 = off (global only)");
            ensure_key("escort_fight", "1", "escort_fight: 1 = on, 0 = off (global only). 1 = escorts fight hostiles, 0 = off (global only)");
            ensure_key("esc_evade_hull_pct", "50", "esc_evade_hull_pct: escort EVADE when hull % is below this, 1-99 (global only)");
            ensure_key("esc_evade_shield_hull_pct", "70", "esc_evade_shield_hull_pct: a low shield alone triggers EVADE only when hull % is below this, 1-99 (global only)");
            ensure_key("esc_evade_shield_pct", "25", "esc_evade_shield_pct: escort EVADE when shield % is below this and hull < 100, 1-99 (global only)");
            ensure_key("esc_retreat_hull_pct", "30", "esc_retreat_hull_pct: escort RETREAT when hull % is below this, 1-99 (global only)");
            ensure_key("esc_retreat_hull_noshield_pct", "60", "esc_retreat_hull_noshield_pct: escort RETREAT when shields are 0 and hull % is below this, 1-99 (global only)");
            ensure_key("esc_quick_drive", "1", "esc_quick_drive: escorts use the quick drive profile (throttle jumps, hard braking, hard turns; needs ShipControl API 6), 0-1 (global only)");
            ensure_key("esc_brake_factor_pct", "100", "esc_brake_factor_pct: quick drive braking strength %, 50-300 (global only)");
            ensure_key("esc_turn_rate_pct", "300", "esc_turn_rate_pct: quick drive aim offset cap, % of 20 deg, 100-400 (global only)");
            ensure_key("esc_fight_strafe", "1", "esc_fight_strafe: escorts strafe sideways/up/down while fighting to dodge, 0-1 (global only)");
            ensure_key("esc_friendly_hold", "1", "esc_friendly_hold: ships do not fire while a friendly ship is in the line of fire, 0-1 (global only)");
            ensure_key("fight_los_hold", "1", "fight_los_hold: ships do not fire while a rock blocks the line to the target; they turn to another approach angle until clear, 0-1 (global only)");
            ensure_key("fight_los_timeout_s", "45", "fight_los_timeout_s: a line-of-fire block lasting this many seconds with every approach angle tried blacklists the target (enemy inside a rock), 0 = never (global only)");
            ensure_key("esc_fight_range_lo_m", "50", "esc_fight_range_lo_m: fight range band low edge in metres (reverse below), 50-2000 (global only)");
            ensure_key("esc_fight_range_hi_m", "300", "esc_fight_range_hi_m: fight range band high edge in metres (forward above), 50-2000, at least lo+50 (global only)");
            ensure_key("esc_bullet_mps", "138", "esc_bullet_mps: FALLBACK bullet speed m/s (learned live otherwise: weapon speed per frame x measured sim ticks/s), 100-2000 (global only)");
            ensure_key("esc_bullet_learn", "1", "esc_bullet_learn: 1 = bullet speed learned live (weapon speed x measured sim rate), 0 = always use esc_bullet_mps");
            ensure_key("esc_lead_sweep_pct", "15", "esc_lead_sweep_pct: aim past the true lead by this % of the lead offset while the nose is off target (sweep), 0 = off, 0-100 (global only)");
            ensure_key("esc_lead_on", "1", "esc_lead_on: 1 = aim at the lead point (target position + velocity * flight time), 0 = raw target, 0-1 (global only)");
            ensure_key("esc_fire_gate_deg", "2.0", "esc_fire_gate_deg: fire only with the nose within this many degrees of the lead point (keeps firing below 2x this), 0.5-10, constant for every target size (global only)");
            ensure_key("esc_target_sticky_m", "800", "esc_target_sticky_m: the current fight target is kept until it dies, is blacklisted or is farther than this many metres, 300-3000 (global only)");
            ensure_key("esc_defend_zone_m", "3000", "esc_defend_zone_m: HARD defend zone in metres around the ESCORTED ship: the escort only fights targets inside it and breaks off (flies back to its slot) when it gets farther than this from the escorted ship, 500-20000 (global only)");
            ensure_key("esc_recall_mult_x10", "12", "esc_recall_mult_x10: HARD recall in tenths of the defend zone: an escort farther than this from the escorted ship (20 = 2.0 x esc_defend_zone_m = 6 km at the default zone) drops the attack and flies straight back; it stays in follow mode until back within 1.0 x the zone, 12-50 (global; a FleetEscort.txt group field can override)");
            ensure_key("esc_zone_blacklist_s", "30", "esc_zone_blacklist_s: seconds a target is ignored after the escort broke off because of the zone, 5-300 (global only)");
            ensure_key("esc_lead_t_max_s", "0", "esc_lead_t_max_s: optional manual cap on the lead flight time in seconds, 0 = off (the lead looks ahead the full bullet flight time, limited by the bullet lifetime), 0-10 (global only)");
            ensure_key("esc_fast_v_mps", "100", "esc_fast_v_mps: target speed (m/s) above this (or dodging) = fast target: raw aim, fast range band and reach, 30-400 (global only)");
            ensure_key("esc_fight_range_fast_lo_m", "100", "esc_fight_range_fast_lo_m: fight range band low edge vs fast targets in metres, 50-2000; default 100/400 (global only)");
            ensure_key("esc_fight_range_fast_hi_m", "400", "esc_fight_range_fast_hi_m: fight range band high edge vs fast targets in metres, 50-2000, at least lo+50 (global only)");
            ensure_key("esc_fight_dist_m", "300", "esc_fight_dist_m: preferred fight distance in metres, centre of the small and fast bands (pref-50..pref+50 unless those keys are overridden), 150-1500 (global only)");
            ensure_key("esc_min_dist_m", "100", "esc_min_dist_m: never approach a living target closer than this (m): closer = reverse, no forward thrust, 100-1000 (global only)");
            ensure_key("esc_dodge_when_hit", "1", "esc_dodge_when_hit: 1 = strafe weave only after this ship or its group lost hull / shield, 0 = always weave, 0-1 (global only)");
            ensure_key("esc_weave_after_hit_s", "4", "esc_weave_after_hit_s: seconds the weave stays on after the last hull / shield drop, 1-30 (global only)");
            ensure_key("esc_fast_reach_m", "600", "esc_fast_reach_m: fire reach vs fast targets in metres, 100-700 (global only)");
            ensure_key("esc_target_radius_m", "3", "esc_target_radius_m: assumed target radius in metres for the distance-scaled fire gate atan(radius/d), 3-60 (global only)");
            ensure_key("esc_bullet_radius_m", "2", "esc_bullet_radius_m: bullet radius in metres added to the target radius in the fire gate atan((target+bullet)/d), 0-10 (global only)");
            ensure_key("esc_spray_gate_deg", "5.0", "esc_spray_gate_deg: wide fire gate in degrees when the target is closer than 200 m or fast, 2-20 (global only)");
            ensure_key("esc_dodge_gate_deg", "2.0", "esc_dodge_gate_deg: fire gate in degrees while the target dodges, 0.5-20 (global only)");
            ensure_key("esc_dodge_accel_mps2", "15", "esc_dodge_accel_mps2: target acceleration in m/s^2 above which it counts as dodging, 1-200 (global only)");
            ensure_key("esc_fight_face_quick", "1", "esc_fight_face_quick: 1 = the fight face job uses the quick profile (esc_turn_rate_pct applies), 0-1 (global only)");
            ensure_key("esc_fight_range_small_lo_m", "50", "esc_fight_range_small_lo_m: fight range band low edge vs small targets in metres, 50-2000 (global only)");
            ensure_key("esc_fight_range_small_hi_m", "300", "esc_fight_range_small_hi_m: fight range band high edge vs small targets in metres, 50-2000, at least lo+50 (global only)");
            ensure_key("esc_strafe_aim_hold", "1", "esc_strafe_aim_hold: 1 = start no new strafe phase while the lead error is above 2x the fire gate, 0-1 (global only)");
            ensure_key("esc_overshoot_m", "10", "esc_overshoot_m: quick drive metres past the goal tolerated, 0-100 (global only)");
            ensure_key("atk_on", "1", "atk_on: 1 = attack engine on, 0 = off (global only)");
            ensure_key("atk_engage_m", "1500", "atk_engage_m: attack engage distance in metres, 200-20000 (global only)");
            ensure_key("atk_stations", "1", "atk_stations: ships attack enemy stations (attackers hunt them; defenders and escorts only shoot one already in weapon reach), 0-1 (global only)");
            ensure_key("atk_station_finish_pct", "50", "atk_station_finish_pct: a station at or below this percent of its max hull is shot by all ships in reach, ships ignored, 0 = off, 0-100 (global only)");
            ensure_key("atk_protect_m", "1500", "atk_protect_m: attack protect radius in metres, 200-20000 (global only)");
            ensure_key("atk_warp_min_m", "6000", "atk_warp_min_m: attack warps only beyond this distance in metres, 1000-100000 (global only)");
            ensure_key("atk_big_ratio_pct", "150", "atk_big_ratio_pct: a target counts as big above this % of our strength, 50-1000 (global only)");
            ensure_key("atk_big_avoid_m", "1500", "atk_big_avoid_m: avoid distance to a big target in metres, 200-20000 (global only)");
            ensure_key("atk_big_enable", "1", "atk_big_enable: 1 = avoid big targets, 0 = off (global only)");
            ensure_key("ship_zone_m", "50", "ship_zone_m: mining ship zone radius in metres, 10-1000 (global only)");
            ensure_key("noy_skip_visits", "3", "noy_skip_visits: no-yield visits before a rock is skipped, 1-20 (global only)");
            ensure_key("deplete_s", "5", "deplete_s: depleted rock after this many seconds without ore, 1-60 (global only)");
            ensure_key("path_skip_ttl_s", "300", "path_skip_ttl_s: path skip expiry in seconds, 30-3600 (global only)");
            ensure_key("rock_check_s", "5", "rock_check_s: rock scan period in seconds, 1-60 (global only)");
            ensure_key("belt_empty_s", "10", "belt_empty_s: seconds with no rock in range before a belt hop, 1-120 (global only)");
            ensure_key("sos_clear_quiet_s", "15", "sos_clear_quiet_s: quiet seconds in the sector before an SOS is cleared, 3-300 (global only)");
            ensure_key("sos_timeout_s", "600", "sos_timeout_s: seconds before a responding group gives up an SOS, 60-3600 (global only)");
            ensure_key("escort_fight_range_m", "0", "escort_fight_range_m: manual weapon range test knob; 0 = use MSCore (global only)");
            ensure_key("dock_retry_seconds", "10", "dock_retry_seconds: seconds before a refused refuel/undock is sent again, 1-300 (global only)");
            ensure_key("refuel_stall_seconds", "60", "refuel_stall_seconds: seconds without fuel change at a refuel dock before it counts as stalled, 10-600 (global only)");
            ensure_key("pool_rows", "", "pool_rows: miner pool rows ore:dock:rate:auto:kind:ports:belt separated by ; (written by the Fleet window, global only)");
            ensure_key("fleet_repair_on_refuel", "0", "fleet_repair_on_refuel: (global only) Fleet cheat: repair ships to full hull after a refuel dock");
            ensure_key("warp_range", "50km", "warp_range: belt mode: a rock farther than this from the ship is not flown to, the ship warps to the next sector instead; also caps radius (m/km, empty/0 = 50km; per-ship key allowed)");
            ensure_key("mining_distance", "50m", "mining_distance: distance from the rock in m/km, e.g. 200m (empty = 50m; per-ship key allowed)");
            ensure_key("fuel_margin", "0", "fuel_margin: int fuel margin, 0 = unset (per-ship key allowed)");
            ensure_key("fuel_amount", "0", "fuel_amount: int fuel amount, 0 = unset (per-ship key allowed)");
            ensure_key("raw_per_meter", "65536", "raw_per_meter: raw PNum units per meter (calibration; global only)");
            ensure_key("steer_probe_speed_k", "60", "steer_probe_speed_k: speed limit = MaxSpeed * k, raw per second (global only)");
            ensure_key("refuel_dock_id", "", "refuel_dock_id: numeric dock id or in-game dock name; empty = none (per-ship key allowed)");
            ensure_key("range_raw", "0", "range_raw: raw PNum Value passed to MiningBeacon::SetRange once per dock (scale unknown, see 'Range raw' log lines). 0 = leave unchanged");
            ensure_key("dock_name_filter", "", "dock_name_filter: optional dock in-game name (equals, else contains); overrides dock_id when non-empty");
            {
                // WHAT: first-load defaults for the wait, fuel and ore keys, taken from the Config struct defaults.
                // WHY: the key and comment strings are locals, so the const char* given to ensure_key stay valid during the call.
                const Config def{};
                ensure_key("wait_seconds", std::to_string(def.wait_seconds).c_str(), "wait_seconds: seconds to wait at the dock after the order list (global only)");
                ensure_key("dock_hold_limit", std::to_string(def.dock_hold_limit).c_str(), "dock_hold_limit: max seconds at the dock for unload/refuel with items left before the ship undocks, waits 30 s and docks again (10 rounds, then undocks and goes idle; not an error; 0 = no limit; per-ship override ok)");
                ensure_key("warp_trip_km", std::to_string(def.warp_trip_km).c_str(), "warp_trip_km: a dock trip (unload/refuel/dock) longer than this many km warps if the ship has warp fuel, else it flies; per-ship override ok");
                for (int i = 0; i < N_FUEL; ++i)
                {
                    const std::string base = std::string("fuel_") + FUEL_KEY[i];
                    const std::string name = FUEL_KEY[i];
                    const std::string on = base + "_on", thr = base + "_threshold", amt = base + "_amount";
                    const std::string c_on = on + ": 1 = refuel with " + name + " (global only)";
                    const std::string c_thr = thr + ": refuel when " + name + " is below this (global only)";
                    const std::string c_amt = amt + ": amount to wait for / filter for " + name + " (global only)";
                    ensure_key(on.c_str(), std::to_string(def.fuel[i].on).c_str(), c_on.c_str());
                    ensure_key(thr.c_str(), std::to_string(def.fuel[i].threshold).c_str(), c_thr.c_str());
                    ensure_key(amt.c_str(), std::to_string(def.fuel[i].amount).c_str(), c_amt.c_str());
                }
            }
            if (first && !add_block.empty())
            {
                try
                {
                    std::string text;
                    { std::ifstream in(path, std::ios::binary); std::ostringstream ss; ss << in.rdbuf(); text = ss.str(); }
                    write_atomic(path, ini_splice(text, add_block));
                    log_line(STR("PROBE INI add keys: ") + std::to_wstring(add_n));
                }
                catch (const std::exception& e) { log_line(STR("PROBE INI add failed: ") + widen(e.what())); }
            }

            // WHAT: bounds table (SETTING_BOUNDS, mb_logic.hpp) applied to the global section and to every [ship.<id>] section; one log line per clamped key, once per load.
            // WHY: the mod never runs with an out-of-range value; the INI file itself is left as the user wrote it.
            {
                std::vector<std::string> clamps;
                clamp_kv(kv, clamps);
                for (const auto& c : clamps) log_line(STR("config clamped: ") + widen(c));
                for (auto& [sid_, m_] : skv)
                {
                    std::vector<std::string> sc;
                    clamp_kv(m_, sc);
                    for (const auto& c : sc) log_line(STR("config clamped ship.") + std::to_wstring(sid_) + STR(": ") + widen(c));
                }
            }
            // WHAT: builds the new global config nc from kv.
            // WHY: parse into a fresh struct; g_cfg is swapped only at the end, so a failure leaves the old config in place.
            Config nc; apply_kv(nc, kv, false);
            if (kv.count("range_raw")) nc.range_raw = to_int(kv["range_raw"], 0);
            if (kv.count("max_radius")) nc.max_radius = kv["max_radius"];
            if (kv.count("log_interval_seconds")) nc.log_interval_seconds = to_int(kv["log_interval_seconds"], 10);
            if (kv.count("order_retry_seconds")) nc.order_retry_seconds = to_int(kv["order_retry_seconds"], 30);
            if (kv.count("max_attempts")) nc.max_attempts = to_int(kv["max_attempts"], 3);
            // WHY: a 0 or negative interval would make the tick run every frame, so every timer gets a 1 s minimum (the other interval clamps below work the same way).
            if (kv.count("record")) nc.record = to_int(kv["record"], 0);
            if (kv.count("record_interval_seconds")) nc.record_interval_seconds = to_int(kv["record_interval_seconds"], 2);
            if (nc.record_interval_seconds < 1) nc.record_interval_seconds = 1;
            if (kv.count("kill_switch")) nc.kill_switch = to_int(kv["kill_switch"], 0) != 0;
            if (kv.count("watchdog")) nc.watchdog = to_int(kv["watchdog"], 1) != 0;
            if (kv.count("flee_on_target")) nc.flee_on_target = to_int(kv["flee_on_target"], 1) != 0 ? 1 : 0;
            if (kv.count("path_clearance_m")) nc.path_clearance_m = std::clamp(to_int(kv["path_clearance_m"], 4), 0, 100);
            if (kv.count("bubble_clearance_m")) nc.bubble_clearance_m = std::clamp(to_int(kv["bubble_clearance_m"], 6), 0, 100);
            if (kv.count("flee_target_range_km")) nc.flee_target_range_km = std::clamp(to_int(kv["flee_target_range_km"], 2), 1, 100);
            if (kv.count("flee_resume")) nc.flee_resume = std::clamp(to_int(kv["flee_resume"], 1), 0, 1);
            if (kv.count("flee_resume_calm_s")) nc.flee_resume_calm_s = std::clamp(to_int(kv["flee_resume_calm_s"], 60), 1, 3600);
            if (kv.count("low_power_return"))nc.low_power_return = std::clamp(to_int(kv["low_power_return"], 1), 0, 1);
            if (kv.count("reactor_auto_input")) nc.reactor_auto_input = std::clamp(to_int(kv["reactor_auto_input"], 1), 0, 1);
            if (kv.count("fleet_station_names")) nc.fleet_station_names = std::clamp(to_int(kv["fleet_station_names"], 1), 0, 1);
            if (kv.count("escort_on")) nc.escort_on = std::clamp(to_int(kv["escort_on"], 1), 0, 1);
            if (kv.count("auto_start_on_load")) nc.auto_start_on_load = std::clamp(to_int(kv["auto_start_on_load"], 1), 0, 1);
            if (kv.count("escort_band_m")) nc.escort_band_m = std::clamp(to_int(kv["escort_band_m"], 50), 10, 500);
            if (kv.count("escort_gap_s")) { nc.escort_gap_s = std::clamp(to_int(kv["escort_gap_s"], 1), 1, 30); }
            if (kv.count("escort_fight_leash_m")) nc.escort_fight_leash_m = std::clamp(to_int(kv["escort_fight_leash_m"], 1200), 100, 5000);
            if (kv.count("escort_follow")) nc.escort_follow = std::clamp(to_int(kv["escort_follow"], 1), 0, 1);
            if (kv.count("escort_warp_gap_s")) nc.escort_warp_gap_s = std::clamp(to_int(kv["escort_warp_gap_s"], 10), 5, 120);
            if (kv.count("escort_defend")) nc.escort_defend = std::clamp(to_int(kv["escort_defend"], 1), 0, 1);
            if (kv.count("escort_fight")) nc.escort_fight = std::clamp(to_int(kv["escort_fight"], 1), 0, 1);
            if (kv.count("esc_evade_hull_pct")) nc.esc_evade_hull_pct = std::clamp(to_int(kv["esc_evade_hull_pct"], 50), 1, 99);
            if (kv.count("esc_evade_shield_hull_pct")) nc.esc_evade_shield_hull_pct = std::clamp(to_int(kv["esc_evade_shield_hull_pct"], 70), 1, 99);
            if (kv.count("esc_evade_shield_pct")) nc.esc_evade_shield_pct = std::clamp(to_int(kv["esc_evade_shield_pct"], 25), 1, 99);
            if (kv.count("esc_retreat_hull_pct")) nc.esc_retreat_hull_pct = std::clamp(to_int(kv["esc_retreat_hull_pct"], 30), 1, 99);
            if (kv.count("esc_retreat_hull_noshield_pct")) nc.esc_retreat_hull_noshield_pct = std::clamp(to_int(kv["esc_retreat_hull_noshield_pct"], 60), 1, 99);
            if (kv.count("esc_quick_drive")) nc.esc_quick_drive = std::clamp(to_int(kv["esc_quick_drive"], 1), 0, 1);
            if (kv.count("esc_brake_factor_pct")) nc.esc_brake_factor_pct = std::clamp(to_int(kv["esc_brake_factor_pct"], 100), 50, 300);
            if (kv.count("esc_fight_strafe")) nc.esc_fight_strafe = std::clamp(to_int(kv["esc_fight_strafe"], 1), 0, 1);
            if (kv.count("esc_friendly_hold")) nc.esc_friendly_hold = std::clamp(to_int(kv["esc_friendly_hold"], 1), 0, 1);
            if (kv.count("fight_los_hold")) nc.fight_los_hold = std::clamp(to_int(kv["fight_los_hold"], 1), 0, 1);
            if (kv.count("fight_los_timeout_s")) nc.fight_los_timeout_s = std::clamp(to_int(kv["fight_los_timeout_s"], 45), 0, 3600);
            if (kv.count("esc_fight_range_lo_m")) nc.esc_fight_range_lo_m = std::clamp(to_int(kv["esc_fight_range_lo_m"], 50), 50, 2000);
            if (kv.count("esc_fight_range_hi_m")) nc.esc_fight_range_hi_m = std::clamp(to_int(kv["esc_fight_range_hi_m"], 300), 50, 2000);
            if (nc.esc_fight_range_hi_m < nc.esc_fight_range_lo_m + 50) nc.esc_fight_range_hi_m = nc.esc_fight_range_lo_m + 50;
            if (kv.count("esc_turn_rate_pct")) { nc.esc_turn_rate_pct = std::clamp(to_int(kv["esc_turn_rate_pct"], 300), 100, 400); }
            if (kv.count("esc_bullet_mps")) nc.esc_bullet_mps = std::clamp(to_int(kv["esc_bullet_mps"], 138), 100, 2000);
            if (kv.count("esc_bullet_learn")) nc.esc_bullet_learn = std::clamp(to_int(kv["esc_bullet_learn"], 1), 0, 1);
            if (kv.count("esc_lead_sweep_pct")) nc.esc_lead_sweep_pct = std::clamp(to_int(kv["esc_lead_sweep_pct"], 15), 0, 100);
            if (kv.count("esc_target_sticky_m")) nc.esc_target_sticky_m = std::clamp(to_int(kv["esc_target_sticky_m"], 800), 300, 3000);
            if (kv.count("esc_defend_zone_m")) nc.esc_defend_zone_m = std::clamp(to_int(kv["esc_defend_zone_m"], 3000), 500, 20000);
            if (kv.count("esc_recall_mult_x10")) nc.esc_recall_mult_x10 = std::clamp(to_int(kv["esc_recall_mult_x10"], 12), 12, 50);
            if (kv.count("esc_zone_blacklist_s")) nc.esc_zone_blacklist_s = std::clamp(to_int(kv["esc_zone_blacklist_s"], 30), 5, 300);
            if (kv.count("esc_fast_v_mps")) nc.esc_fast_v_mps = std::clamp(to_int(kv["esc_fast_v_mps"], 100), 30, 400);
            if (kv.count("esc_fight_dist_m")) nc.esc_fight_dist_m = std::clamp(to_int(kv["esc_fight_dist_m"], 300), 150, 1500);
            if (kv.count("esc_min_dist_m")) nc.esc_min_dist_m = std::clamp(to_int(kv["esc_min_dist_m"], 100), 100, 1000);
            if (kv.count("esc_dodge_when_hit")) nc.esc_dodge_when_hit = std::clamp(to_int(kv["esc_dodge_when_hit"], 1), 0, 1);
            if (kv.count("esc_weave_after_hit_s")) nc.esc_weave_after_hit_s = std::clamp(to_int(kv["esc_weave_after_hit_s"], 4), 1, 30);
            if (kv.count("esc_fast_reach_m")) nc.esc_fast_reach_m = std::clamp(to_int(kv["esc_fast_reach_m"], 600), 100, 700);
            if (kv.count("esc_target_radius_m")) nc.esc_target_radius_m = std::clamp(to_int(kv["esc_target_radius_m"], 3), 3, 60);
            if (kv.count("esc_bullet_radius_m")) nc.esc_bullet_radius_m = std::clamp(to_int(kv["esc_bullet_radius_m"], 2), 0, 10);
            if (kv.count("esc_spray_gate_deg")) { char* e = nullptr; const double g = std::strtod(kv["esc_spray_gate_deg"].c_str(), &e); nc.esc_spray_gate_deg = std::clamp(e != kv["esc_spray_gate_deg"].c_str() ? g : 5.0, 2.0, 20.0); }
            if (kv.count("esc_fight_range_fast_lo_m")) nc.esc_fight_range_fast_lo_m = std::clamp(to_int(kv["esc_fight_range_fast_lo_m"], 100), 50, 2000);
            if (kv.count("esc_fight_range_fast_hi_m")) nc.esc_fight_range_fast_hi_m = std::clamp(to_int(kv["esc_fight_range_fast_hi_m"], 400), 50, 2000);
            if (nc.esc_fight_range_fast_hi_m < nc.esc_fight_range_fast_lo_m + 50) nc.esc_fight_range_fast_hi_m = nc.esc_fight_range_fast_lo_m + 50;
            if (kv.count("esc_lead_t_max_s")) { char* e = nullptr; const double g = std::strtod(kv["esc_lead_t_max_s"].c_str(), &e); nc.esc_lead_t_max_s = std::clamp(e != kv["esc_lead_t_max_s"].c_str() ? g : 0.0, 0.0, 10.0); }
            if (kv.count("esc_lead_on")) nc.esc_lead_on = std::clamp(to_int(kv["esc_lead_on"], 1), 0, 1);
            if (kv.count("esc_fire_gate_deg")) { char* e = nullptr; const double g = std::strtod(kv["esc_fire_gate_deg"].c_str(), &e); nc.esc_fire_gate_deg = std::clamp(e != kv["esc_fire_gate_deg"].c_str() ? g : 2.0, 0.5, 10.0); }
            if (kv.count("esc_dodge_gate_deg")) { char* e = nullptr; const double g = std::strtod(kv["esc_dodge_gate_deg"].c_str(), &e); nc.esc_dodge_gate_deg = std::clamp(e != kv["esc_dodge_gate_deg"].c_str() ? g : 2.0, 0.5, 20.0); }
            if (kv.count("esc_dodge_accel_mps2")) nc.esc_dodge_accel_mps2 = std::clamp(to_int(kv["esc_dodge_accel_mps2"], 15), 1, 200);
            if (kv.count("esc_fight_face_quick")) nc.esc_fight_face_quick = std::clamp(to_int(kv["esc_fight_face_quick"], 1), 0, 1);
            if (kv.count("esc_fight_range_small_lo_m")) nc.esc_fight_range_small_lo_m = std::clamp(to_int(kv["esc_fight_range_small_lo_m"], 50), 50, 2000);
            if (kv.count("esc_fight_range_small_hi_m")) nc.esc_fight_range_small_hi_m = std::clamp(to_int(kv["esc_fight_range_small_hi_m"], 300), 50, 2000);
            if (nc.esc_fight_range_small_hi_m < nc.esc_fight_range_small_lo_m + 50) nc.esc_fight_range_small_hi_m = nc.esc_fight_range_small_lo_m + 50;
            band_from_pref(nc.esc_fight_dist_m, nc.esc_fight_range_small_lo_m, nc.esc_fight_range_small_hi_m); band_from_pref(nc.esc_fight_dist_m, nc.esc_fight_range_fast_lo_m, nc.esc_fight_range_fast_hi_m);   // default 250/350 pairs follow the preferred distance
            if (kv.count("esc_strafe_aim_hold")) nc.esc_strafe_aim_hold = std::clamp(to_int(kv["esc_strafe_aim_hold"], 1), 0, 1);
            if (kv.count("esc_overshoot_m")) nc.esc_overshoot_m = std::clamp(to_int(kv["esc_overshoot_m"], 10), 0, 100);
            if (kv.count("atk_on")) nc.atk_on = std::clamp(to_int(kv["atk_on"], 1), 0, 1);
            if (kv.count("atk_engage_m")) nc.atk_engage_m = std::clamp(to_int(kv["atk_engage_m"], 1500), 200, 20000);
            if (kv.count("atk_stations")) nc.atk_stations = std::clamp(to_int(kv["atk_stations"], 1), 0, 1);
            if (kv.count("atk_station_finish_pct")) nc.atk_station_finish_pct = std::clamp(to_int(kv["atk_station_finish_pct"], 50), 0, 100);
            if (kv.count("atk_protect_m")) nc.atk_protect_m = std::clamp(to_int(kv["atk_protect_m"], 1500), 200, 20000);
            if (kv.count("atk_warp_min_m")) nc.atk_warp_min_m = std::clamp(to_int(kv["atk_warp_min_m"], 6000), 1000, 100000);
            if (kv.count("atk_big_ratio_pct")) nc.atk_big_ratio_pct = std::clamp(to_int(kv["atk_big_ratio_pct"], 150), 50, 1000);
            if (kv.count("atk_big_avoid_m")) nc.atk_big_avoid_m = std::clamp(to_int(kv["atk_big_avoid_m"], 1500), 200, 20000);
            if (kv.count("atk_big_enable")) nc.atk_big_enable = std::clamp(to_int(kv["atk_big_enable"], 1), 0, 1);
            if (kv.count("ship_zone_m")) nc.ship_zone_m = std::clamp(to_int(kv["ship_zone_m"], 50), 10, 1000);
            if (kv.count("noy_skip_visits")) nc.noy_skip_visits = std::clamp(to_int(kv["noy_skip_visits"], 3), 1, 20);
            if (kv.count("deplete_s")) nc.deplete_s = std::clamp(to_int(kv["deplete_s"], 5), 1, 60);
            if (kv.count("path_skip_ttl_s")) nc.path_skip_ttl_s = std::clamp(to_int(kv["path_skip_ttl_s"], 300), 30, 3600);
            if (kv.count("rock_check_s")) nc.rock_check_s = std::clamp(to_int(kv["rock_check_s"], 5), 1, 60);
            if (kv.count("belt_empty_s")) nc.belt_empty_s = std::clamp(to_int(kv["belt_empty_s"], 10), 1, 120);
            if (kv.count("sos_clear_quiet_s")) nc.sos_clear_quiet_s = std::clamp(to_int(kv["sos_clear_quiet_s"], 15), 3, 300);
            if (kv.count("sos_timeout_s")) nc.sos_timeout_s = std::clamp(to_int(kv["sos_timeout_s"], 600), 60, 3600);
            if (kv.count("escort_fight_range_m")) nc.escort_fight_range_m = std::clamp(to_int(kv["escort_fight_range_m"], 0), 0, 20000);
            if (kv.count("dock_retry_seconds")) nc.dock_retry_seconds = std::clamp(to_int(kv["dock_retry_seconds"], 10), 1, 300);
            if (kv.count("refuel_stall_seconds")) nc.refuel_stall_seconds = std::clamp(to_int(kv["refuel_stall_seconds"], 60), 10, 600);
            if (kv.count("pool_rows")) nc.pool_rows = trim(kv["pool_rows"]);
            if (kv.count("fleet_repair_on_refuel")) nc.fleet_repair_on_refuel = to_int(kv["fleet_repair_on_refuel"], 0) != 0;
            if (nc.log_interval_seconds < 1) nc.log_interval_seconds = 1;
            // WHAT: wait and per-fuel keys (global only). An empty or non-number value falls back to the struct default (to_int).
            // WHY: the INI may predate these keys; ensure_key below adds them on first load.
            if (kv.count("wait_seconds")) nc.wait_seconds = to_int(kv["wait_seconds"], 10);
            for (int i = 0; i < N_FUEL; ++i)
            {
                const std::string base = std::string("fuel_") + FUEL_KEY[i];
                if (kv.count(base + "_on")) nc.fuel[i].on = to_int(kv[base + "_on"], nc.fuel[i].on);
                if (kv.count(base + "_threshold")) nc.fuel[i].threshold = to_int(kv[base + "_threshold"], nc.fuel[i].threshold);
                if (kv.count(base + "_amount")) nc.fuel[i].amount = to_int(kv[base + "_amount"], nc.fuel[i].amount);
                // WHAT: refuel amount raised to its threshold when lower (logged once per load). Per-ship sections have no fuel threshold of their own, so they use this one.
                const int fl = fuel_amount_floor(nc.fuel[i].amount, nc.fuel[i].threshold);
                if (fl != nc.fuel[i].amount) log_line(STR("config clamped: ") + widen(base) + STR("_amount ") + std::to_wstring(nc.fuel[i].amount) + STR(" -> ") + std::to_wstring(fl));
                nc.fuel[i].amount = fl;
            }
            // raw per meter must be positive. The value also replaces g_raw_per_m, which the mod math uses.
            if (kv.count("raw_per_meter"))
            {
                int r = to_int(kv["raw_per_meter"], 0);
                if (r > 0) { nc.raw_per_meter = r; g_raw_per_m = static_cast<double>(r); }
            }
            if (kv.count("steer_probe_speed_k")) nc.steer_probe_speed_k = to_int(kv["steer_probe_speed_k"], 60);

            // WHAT: old and new key lists, diffed after the swap below.
            // WHY: g_cfg and g_ship_kv are replaced before the logs run, so the logs show the new values.
            Fields old_f = config_fields(g_cfg);
            Fields new_f = config_fields(nc);
            g_cfg = nc;
            g_tun.ship_zone_m = nc.ship_zone_m;
            g_tun.noy_skip_visits = nc.noy_skip_visits;
            g_tun.deplete_s = nc.deplete_s;
            g_tun.path_skip_ttl_s = nc.path_skip_ttl_s;
            g_tun.rock_check_s = nc.rock_check_s;
            g_tun.belt_empty_s = nc.belt_empty_s;
            g_tun.sos_clear_quiet_s = nc.sos_clear_quiet_s;
            g_tun.sos_timeout_s = nc.sos_timeout_s;
            g_wd_enabled.store(nc.watchdog);
            g_ship_kv = skv;
            // WHAT: logs each [ship.<id>] section and its effective values.
            // WHY: so the user can check what the mod read.
            for (auto& [sid_, m_] : skv)
            {
                std::wstring ss;
                for (auto& [k_, v_] : m_) ss += widen(k_) + STR("=") + widen(v_) + STR(" ");
                Config ec = eff_cfg(sid_);
                log_line(STR("ship config id=") + std::to_wstring(sid_) + STR(" ") + ss + STR("| effective enabled=") + std::to_wstring(ec.enabled) + STR(" repeat=") + std::to_wstring(ec.repeat) + STR(" radius='") + widen(ec.radius) + STR("' (UNCALIBRATED, raw=meters*65536) mining_distance='") + widen(ec.mining_distance) + STR("'") +STR(" fuel_margin=") + std::to_wstring(ec.fuel_margin) + STR(" fuel_amount=") + std::to_wstring(ec.fuel_amount) + STR(" refuel_dock_id=") + std::to_wstring(ec.refuel_dock_id) + STR(" refuel_dock_name='") + widen(ec.refuel_dock_name) + STR("'"));
            }
            // WHY: startup logs the whole config once; later reloads log only the keys whose value changed.
            if (first)
            {
                log_line(STR("config ") + join_fields(new_f));
            }
            else
            {
                for (size_t i = 0; i < new_f.size(); ++i)
                    if (old_f[i].second != new_f[i].second)
                        log_line(STR("config changed ") + new_f[i].first + STR(": ") + old_f[i].second + STR(" -> ") + new_f[i].second);
                g_skip.clear();
                log_line(STR("config reloaded: ") + join_fields(new_f));
            }
            // remember the file time, so check_config() does not reload until the file changes.
            g_ini_mtime = std::filesystem::last_write_time(path);
        }
        catch (const std::exception& e)
        {
            // WHY: read or parse error: the previous config stays (g_cfg unchanged) and the reason is logged. A half-edited INI must not stop the mod.
            log_line(STR("config read failed, keeping previous config: ") + widen(e.what()));
            std::error_code ec;
            // also remember the new file time: a broken file is then not re-parsed on every tick.
            auto t = std::filesystem::last_write_time(path, ec);
            if (!ec) g_ini_mtime = t;
        }
    }

    // WHAT: reloads MiningBench.ini if its file time changed since the last load.
    // WHY: lets the user edit the INI without restarting the game. (A DLL change still needs a full restart.) Called from tick_work on every scan.
    void check_config()
    {
        std::error_code ec;
        auto t = std::filesystem::last_write_time(get_dll_dir() / "FleetSettings.ini", ec);
        if (!ec && t != g_ini_mtime) reload_config(false);
    }
}
