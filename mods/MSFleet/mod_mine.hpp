// FILE: mods/MSFleet/mod_mine.hpp
// WHAT: module "mine" (the Fleet mining engine): scan tick, command tick, init/unreal_init/shutdown bodies moved verbatim from dllmain.cpp.
// WHY: dllmain.cpp now only owns the UE4SS class, the single tick hook and the registry calls.
// DEPENDS ON: every mb_*.hpp included before it in dllmain.cpp, fleet_registry.hpp. Included once (single TU).
#pragma once
#include <psapi.h>
#include "fleet_registry.hpp"
#pragma comment(lib, "psapi.lib")

namespace
{
    // WHAT: re-checks every 2 s whether the standalone mining mod is loaded in this process (g_mine_blocked, declared in mb_common.hpp). Game thread only.
    // WHY: while it is online it owns mining; Fleet's Mine role is refused. Enumeration failure = blocked (fail closed).
    //      false->true: Fleet's own mining ships are halted and their ShipControl claims released (g_ships_extra stays). Writes FleetStatus.txt (own data folder) on change.
    double g_blk_acc = 1e9;
    bool g_blk_known = false;
    void blocked_refresh(double dt)
    {
        g_blk_acc += dt;
        if (g_blk_acc < 2.0) return;
        g_blk_acc = 0.0;
        bool blocked = true;
        HMODULE mods[1024];
        DWORD need = 0;
        if (EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &need))
        {
            blocked = false;
            const DWORD n = (std::min)(need, static_cast<DWORD>(sizeof(mods))) / sizeof(HMODULE);
            for (DWORD i = 0; i < n && !blocked; ++i)
            {
                wchar_t buf[MAX_PATH]{};
                if (GetModuleFileNameW(mods[i], buf, MAX_PATH) && mb_is_standalone_path(buf)) blocked = true;
            }
        }
        if (g_blk_known && blocked == g_mine_blocked) return;
        const bool was = g_mine_blocked;
        g_mine_blocked = blocked;
        if (blocked && (!g_blk_known || !was)) log_line(STR("[Fleet] Mining mod is handling mining"));
        if (!blocked && was) log_line(STR("[Fleet] Mining mod gone"));
        g_blk_known = true;
        if (blocked && !was)
        {
            const std::vector<int> ids = g_mine_ids;   // mine_forget_ship may touch the live list
            for (int sid : ids) mine_forget_ship(sid);
        }
        try { write_atomic(get_dll_dir() / "FleetStatus.txt", std::string("mine_blocked=") + (blocked ? "1" : "0") + "\n"); } catch (...) {}
    }

    // WHAT: player pins = store section "poolPins" of userConfig.json (rows, written by the FleetUI Lua). Re-read only when the text changes; absent = no pins; bad rows skipped.
    // WHY: pl_plan honours them (mb_pool); same pattern as fleet_tags_refresh (mb_fleettags).
    std::map<int, PlPin> g_pool_pins;   // ship id -> pin
    void pool_pins_refresh()
    {
        try
        {
            if (!uc_ready()) return;   // id-keyed data: wait until the save's key is known
            const std::string js = uc_section_json("poolPins");
            if (!uc_changed("poolPins", js)) return;
            if (js.empty()) { g_pool_pins.clear(); g_pin_primed = true; return; }   // no section = nothing loaded: later pins are new
            Rows rows;
            if (!rows_decode(js, rows)) rows.clear();
            pl_pins_from_rows(rows, g_pool_pins);
            if (!g_pin_primed) { for (const auto& kv : g_pool_pins) g_pin_seq[kv.first] = kv.second.seq; g_pin_primed = true; }   // first read after game load: pins already there are recorded, not switched
        }
        catch (...) {}
    }

    // WHAT: store section "ships" (the per-ship settings document, written by the FleetUI Lua) -> g_ss. Re-read only when its text changes; absent = empty doc; >1 MiB or bad = empty doc (all inherit). Never throws.
    void ss_refresh()
    {
        try
        {
            if (!uc_ready()) return;   // id-keyed data: wait until the save's key is known
            const std::string js = uc_section_json("ships");
            if (!uc_changed("ships", js)) return;
            ++g_ss_gen;
            if (js.empty()) { g_ss = SsDoc(); return; }
            const bool ok = js.size() <= 1048576 && ss_parse(js, g_ss);
            if (!ok) { g_ss = SsDoc(); log_line(STR("SHIPCFG corrupt: all ships inherit")); }
            else log_line(STR("SHIPCFG loaded ships=") + std::to_wstring(g_ss.ship.size()));
        }
        catch (...) { g_ss = SsDoc(); ++g_ss_gen; }
    }
    // WHAT: role name of sid for the FleetShips.json role layer; "" = none. Order: haul (first: haul convoys are also in g_esc_want), escort, attack, defend, clean, mine.
    std::string ss_role_of(int sid)
    {
        for (const auto& kv : g_hlr) for (int id : kv.second.g.ids) if (id == sid) return "haul";
        if (g_esc_want.count(sid)) return "escort";
        if (g_atk_want.count(sid)) return "attack";
        if (g_def_want.count(sid)) return "defend";
        if (clean_listed(sid) || g_clean_only.count(sid)) return "clean";
        if (std::find(g_mine_ids.begin(), g_mine_ids.end(), sid) != g_mine_ids.end()) return "mine";
        return "";
    }
    // WHAT: ores (bitmask over ORE_KEY order) ship sid may mine: role.ores csv in FleetShips.json ("" = none), absent = all (ORE_ALL).
    unsigned ss_ores_of(int sid) { return ss_set_mask(g_ss, sid, "", "", "role.ores", ORE_KEY, N_ORE, ORE_ALL); }
    // WHAT: group name of sid for the group layer = its escort/haul convoy target (EscGroup has no name); "" = none (group layer skipped).
    std::string ss_group_of(int sid) { const auto w = g_esc_want.find(sid); return w == g_esc_want.end() ? std::string() : w->second.first.target; }

    // WHAT: gives each Mine-role Fleet miner (g_ships_extra, alive) an ore + unload dock in g_fleet_assign. Ship names are display only (an ore tag in the name has no effect; an INI items= key does not exclude a ship).
    // WHY: slots = ore docks after the tag merge (ore order, list order); a misc fallback list is no slot.
    void fleet_assign_tick()
    {
        std::vector<int> ships;
        for (int sid : g_mine_ids)
        {
            if (g_clean_only.count(sid)) continue;   // cleaner (tractor only): no ore slot
            if (!fl_mine_considered(g_ships_extra.count(sid) != 0, false)) continue;   // ship names are display only (no tag exclusion); a leftover INI items= key does not exclude a Fleet Mine ship
            ships.push_back(sid);
        }
        {   // pool (Phase 1): rows from INI pool_rows. D1.1: no rate and no Auto anywhere = miners idle
            pl_load();
            pool_pins_refresh();
            ss_refresh();
            static bool s_pa_loaded = false;
            if (!s_pa_loaded) { s_pa_loaded = true; try { Rows rows; state_load(get_dll_dir(), "PoolAssign", rows, [](const std::string& t) { std::map<int,std::pair<std::string,int>> m; pl_assign_parse(t, m); return pl_assign_rows(m); }); pl_assign_from_rows(rows, g_pool_prev); } catch (...) {} }
            Config pc = g_cfg; apply_dock_tags(pc);
            std::vector<PlRow> live;
            for (const PlRow& r : pl_parse(g_cfg.pool_rows)) { const int oi = pl_ore_index(r.ore, ORE_KEY, N_ORE); if (oi >= 0 && std::find(pc.ore_docks[oi].begin(), pc.ore_docks[oi].end(), r.dock) != pc.ore_docks[oi].end()) live.push_back(r); }   // refuel rows and deleted dock rows are ignored
            for (int oi = 0; oi < N_ORE; ++oi)   // default Auto ON: every ore dock without a pool row (misc fallback list is no ore dock)
            {
                if (pc.ore_docks[oi] == pc.misc_docks) continue;
                for (int d : pc.ore_docks[oi]) { bool has = false; for (const PlRow& r : live) if (r.dock == d && pl_ore_index(r.ore, ORE_KEY, N_ORE) == oi) { has = true; break; } if (!has) live.push_back(pl_default_row(ORE_KEY[oi], d)); }
            }
            std::vector<int> det; for (const PlRow& r : live) { auto k = g_dock_kind.find(r.dock); det.push_back(k == g_dock_kind.end() ? -1 : k->second); }
            std::vector<PlShip> ps;
            for (int sid : ships)
            {
                PlShip s; s.sid = sid; s.trips = g_pl_trips_done[sid]; s.jolly = eff_cfg(sid).jolly;
                for (const PlRow& r : live) s.y.push_back(pl_ship_estimate(g_pl_stats, sid, r.ore, r.dock, 0.0));
                const unsigned am = ss_ores_of(sid);   // allowed ores: ok[r] = this ship may serve row r (empty = all)
                if (am != ORE_ALL) { s.ok.assign(live.size(), false); for (size_t r = 0; r < live.size(); ++r) { const int oi = pl_ore_index(live[r].ore, ORE_KEY, N_ORE); if (oi >= 0 && ((am >> oi) & 1u)) s.ok[r] = true; } }
                const auto pa = g_pool_prev.find(sid);   // sticky: own store (kept across scans where the ship is absent, loaded from PoolAssign.txt), never rebuilt from g_fleet_assign
                if (pa != g_pool_prev.end()) for (size_t r = 0; r < live.size(); ++r) if (live[r].ore == pa->second.first && live[r].dock == pa->second.second) { s.prev = static_cast<int>(r); break; }
                ps.push_back(s);
            }
            {   // player pins: a pinned ship keeps its ore row; it moves only when not mid-trip (g_pl_trip). Pin = sticky (pl_plan never steals/releases it)
                std::vector<int> cnt(live.size(), 0);
                for (const PlShip& s : ps) if (s.prev >= 0) ++cnt[s.prev];
                for (PlShip& s : ps)
                {
                    const auto pit = g_pool_pins.find(s.sid);
                    if (pit == g_pool_pins.end() || pl_ore_index(pit->second.ore, ORE_KEY, N_ORE) < 0) continue;
                    if (s.prev >= 0) --cnt[s.prev];   // own slot not counted against itself (no flip-flop between docks of one ore)
                    int best = -1;
                    for (int r = 0; r < static_cast<int>(live.size()); ++r)
                        if (live[r].ore == pit->second.ore && pl_active(live[r]) && (s.ok.empty() || s.ok[r]) && (best < 0 || cnt[r] < cnt[best])) best = r;
                    if (best < 0) { if (pit->second.seq > 0) g_pin_seq[s.sid] = pit->second.seq; if (s.prev >= 0) ++cnt[s.prev]; continue; }   // no active row of that ore: pin ignored; its seq is recorded (no switch) so it does not fire late
                    s.pin = true;
                    bool sw = false;   // instant switch: a new seq on another ore (g_ore_switch, applied by mine_step) also applies mid-trip
                    if (pit->second.seq > 0)
                    {
                        const auto gs = g_pin_seq.find(s.sid);
                        const bool changed = gs == g_pin_seq.end() || gs->second != pit->second.seq;
                        if (changed) g_pin_seq[s.sid] = pit->second.seq;
                        sw = changed && g_pin_primed && (s.prev < 0 || live[s.prev].ore != pit->second.ore);   // same ore (dock only): no unload, the old rule applies
                        if (sw) { g_ore_switch.insert(s.sid); g_ore_switch_ft[s.sid] = { s.prev >= 0 ? live[s.prev].ore : std::string("?"), pit->second.ore }; }
                    }
                    if (s.prev != best && (sw || g_pl_trip.count(s.sid) == 0))
                    {
                        log_line(STR("[FLEET] pool pin ship=") + std::to_wstring(s.sid) + STR(" ore=") + widen(live[best].ore) + STR(" dock=") + std::to_wstring(live[best].dock));
                        s.prev = best;
                    }
                    if (s.prev >= 0) ++cnt[s.prev];
                }
            }
            {   // dock turn (dock_mode): a ship whose last unload leg ended picks its next dock of the same ore. Pinned, mid-trip and rate-row ships keep theirs (pl_next_row).
                for (auto it = g_dock_turn.begin(); it != g_dock_turn.end();)   // stale ids (ship not in the planned list this tick) are dropped
                {
                    bool here = false;
                    for (const PlShip& s : ps) if (s.sid == *it) { here = true; break; }
                    if (here) ++it; else it = g_dock_turn.erase(it);
                }
                for (PlShip& s : ps)
                {
                    if (g_dock_turn.erase(s.sid) == 0) continue;
                    if (s.prev < 0 || s.pin || g_pl_trip.count(s.sid) != 0) continue;
                    if (s.jolly)   // wildcard: best dock across all ores (pl_jolly_row); pool never moves it otherwise
                    {
                        const int next = pl_jolly_row(live, det, ps, s);
                        if (next < 0 || next == s.prev) continue;
                        double sup = 0;
                        for (const PlShip& o : ps) if (o.sid != s.sid && o.prev == next && next < static_cast<int>(o.y.size())) sup += o.y[next];
                        const int short_n = static_cast<int>((std::max)(0.0, pl_wanted(live[next], det[next]) - sup));
                        log_line(STR("[FLEET] pool jolly ship=") + std::to_wstring(s.sid) + STR(" from=") + widen(live[s.prev].ore) + STR(":") + std::to_wstring(live[s.prev].dock) + STR(" to=") + widen(live[next].ore) + STR(":") + std::to_wstring(live[next].dock) + STR(" short=") + std::to_wstring(short_n));
                        s.prev = next;
                        continue;
                    }
                    const int oi = pl_ore_index(live[s.prev].ore, ORE_KEY, N_ORE);
                    if (oi < 0) continue;
                    const Config ec = eff_cfg(s.sid);
                    const int mode = dock_mode_of(ec, oi);
                    int& cur = g_dock_cursor.emplace(ORE_KEY[oi], -1).first->second;
                    const int next = pl_next_row(mode, live, ps, s, cur, ec.manual_docks);
                    if (next < 0 || next == s.prev) continue;
                    log_line(STR("[FLEET] pool dock turn ship=") + std::to_wstring(s.sid) + STR(" from=") + std::to_wstring(live[s.prev].dock) + STR(" to=") + std::to_wstring(live[next].dock) + STR(" mode=") + std::to_wstring(mode));
                    s.prev = next;
                }
            }
            static long s_round = -1;   // rate-row grow/shrink moves one ship per finished trip (or on the very first plan)
            long round = 0; for (const auto& [sid, n] : g_pl_trips_done) round += n;
            PlOut out = pl_plan(live, det, ps, round != s_round || g_fleet_assign.empty());
            s_round = round;
            static std::string s_unserved;
            { std::string u; for (int r : out.unserved) u += live[r].ore + ":" + std::to_string(live[r].dock) + " "; if (u != s_unserved) { s_unserved = u; if (!u.empty()) log_line(STR("[FLEET] pool: not enough miners, unserved docks: ") + std::wstring(u.begin(), u.end())); } }
            const auto before = g_fleet_assign;
            std::vector<std::wstring> mv;   // move journal: only real moves (ship had a stored dock and now has another)
            for (size_t i = 0; i < ps.size(); ++i) {
                const int sid = ps[i].sid, row = out.row[sid];
                const auto o = g_pool_prev.find(sid);
                if (row < 0) { g_pool_prev.erase(sid); continue; }
                const std::pair<std::string,int> now{ live[row].ore, live[row].dock };
                if (o != g_pool_prev.end() && o->second != now) { const auto w = out.why.find(sid); mv.push_back(STR("[FLEET] pool move ship=") + std::to_wstring(sid) + STR(" from=") + widen(o->second.first) + STR(":") + std::to_wstring(o->second.second) + STR(" to=") + widen(now.first) + STR(":") + std::to_wstring(now.second) + STR(" reason=") + widen(w == out.why.end() ? "unknown" : w->second)); }
                g_pool_prev[sid] = now;
            }
            for (const auto& l : mv) log_line(l);
            if (!mv.empty()) log_line(STR("[FLEET] pool plan round: moves=") + std::to_wstring(mv.size()));
            { static std::string s_saved; const std::string at = rows_encode(pl_assign_rows(g_pool_prev)); if (at != s_saved) { s_saved = at; try { state_write(state_file(get_dll_dir(), "PoolAssign", ".json"), at); } catch (...) {} } }
            g_fleet_assign.clear(); g_pool_idle.clear(); g_pool_noore.clear();
            for (size_t i = 0; i < ps.size(); ++i)
            {
                int row = out.row[ps[i].sid];
                if (row < 0)
                {
                    g_pool_idle.insert(ps[i].sid);
                    if (!ps[i].ok.empty() && std::none_of(ps[i].ok.begin(), ps[i].ok.end(), [](bool b) { return b; })) g_pool_noore.insert(ps[i].sid);
                    continue;
                }
                g_fleet_assign[ps[i].sid] = { pl_ore_index(live[row].ore, ORE_KEY, N_ORE), live[row].dock };
            }
            for (const auto& [sid, a] : g_fleet_assign) { const auto b = before.find(sid); if (b == before.end() || b->second != a) log_line(STR("[FLEET] pool assign ship=") + std::to_wstring(sid) + STR(" ore=") + std::to_wstring(a.first) + STR(" dock=") + std::to_wstring(a.second)); }
            const std::string rt = pl_real_text(live, out.sum, g_fleet_assign, g_pl_stats, ORE_KEY, N_ORE);   // PoolReal.txt: ore|dock|sum_rate|nships|learned(samples)
            try { write_atomic(get_dll_dir() / "PoolReal.txt", rt); } catch (...) {}
            return;   // the pool replaces the old slot rotation below (not deleted)
        }
        Config c = g_cfg; apply_dock_tags(c);
        std::vector<std::pair<int, int>> slots;
        for (int i = 0; i < N_ORE; ++i) { if (c.ore_docks[i] == c.misc_docks) continue; for (int d : c.ore_docks[i]) slots.push_back({i, d}); }
        const auto before = g_fleet_assign;
        fleet_assign(slots, ships, g_fleet_assign);
        for (const auto& [sid, a] : g_fleet_assign)
        {
            const auto b = before.find(sid);
            if (b == before.end() || b->second != a) log_line(STR("[FLEET] assign ship=") + std::to_wstring(sid) + STR(" ore=") + std::to_wstring(a.first) + STR(" dock=") + std::to_wstring(a.second));
        }
    }

    // WHAT: one scan step, run from the tick hook every log_interval_seconds: config check, mining ship scan, lists, and skip records for disabled ships.
    // WHY: the heavy game queries (FindAllOf and friends) run here, not on every frame.
    void tick_work()
    {
        check_config();
        // WHY: check_config runs before this gate, so the mod can be re-enabled by editing the INI while it is disabled.
        if (!g_cfg.enabled) return;
        std::vector<std::pair<UObject*, int>> mining;
        std::vector<int> dead, lost_laser;
        fleet_assign_tick();   // before the scan: the FleetShips rows written there carry the current plan
        scan_and_log(mining, dead, lost_laser);
        if (g_mine_blocked) mining.clear();   // the standalone owns mining: no Fleet mining list, g_mine_ids ends up empty
        mine_set_ships(mining, dead, lost_laser);
        write_lists();
        dock_tags_refresh();
        fleet_tags_refresh();
        { const auto before = g_fleet_assign; fleet_assign_tick(); if (before != g_fleet_assign) fleet_file_refresh(); }   // tags may change the plan: rewrite the file now
        if (mining.empty()) return;
        for (auto& [ship, id] : mining)
        {
            (void)ship;
            if (id <= 0) continue;
            if (eff_cfg(id).enabled != 1) skip(id, STR("ship disabled (effective enabled != 1)"));
        }
    }

    // WHAT: the command tick as a plain function for compat_run: the self-test while it is pending, then cmd_tick. false = an exception (logged here).
    // WHY: compat_run needs a plain function (SEH frame, no C++ objects); the C++ catches stay here.
    bool thunk_cmd(double dt)
    {
        try { if (!g_compat.done) compat_selftest(); cmd_tick(dt); return true; }
        catch (const std::exception& e) { Output::send<LogLevel::Normal>(STR("[Fleet] EXCEPTION cmd {}\n"), widen(e.what())); }
        catch (...) { Output::send<LogLevel::Normal>(STR("[Fleet] EXCEPTION cmd unknown\n")); }
        return false;
    }

    // WHAT: the scan tick as a plain function for compat_run (tick_work). false = an exception (logged here). dt is unused.
    bool thunk_scan(double)
    {
        try { tick_work(); return true; }
        catch (const std::exception& e) { Output::send<LogLevel::Normal>(STR("[Fleet] EXCEPTION {}\n"), widen(e.what())); }
        catch (...) { Output::send<LogLevel::Normal>(STR("[Fleet] EXCEPTION unknown\n")); }
        return false;
    }

    // WHAT: reset callbacks run by uc_poll on every key / gen / ready change of the world: every reader drops what it cached and re-reads the new save's layer.
    //       (uc_changed tags are forgotten by uc_poll itself, so ini, tags, pins and ships reload on their next call.)
    void uc_register_resets()
    {
        uc_on_change([] {
            g_ss = SsDoc(); ++g_ss_gen;                  // per-ship document (ss_refresh re-reads it)
            g_pool_pins.clear(); g_pin_primed = false;    // pins: the next read records seq only
            ships_extra_load();
            g_atk_text.clear(); g_def_text.clear(); g_atk_ss_gen = 0xFFFFFFFFu; g_atk_file_acc = 1e9;   // attack / defend lines re-read at once
            g_esc_text = "\x01"; g_esc_file_acc = 1e9;   // escort text differs from any real text: groups rebuilt at the next read
            g_hl_acc = 1e9;                               // haul groups + routes re-read at once
            for (auto& kv : g_hl_routes) kv.second.text = "\x01";
            g_ini_mtime = {};                             // settings: check_config compares the ini text (forgotten by uc_poll)
            danger_cfg_read();
        });
    }

    // WHAT: ctor body statements after the ModName setup.
    void mine_init()
    {
        Output::send<LogLevel::Normal>(STR("[Fleet] loaded (mining loop)\n"));
        log_line(widen(std::string("Fleet v") + kVersion));
        std::wstring ms_err;
        ms_load(ms_err);   // logs MSCORE loaded / load failed once; each call site retries if it failed
        sc_load();         // logs SHIPCTL loaded / load failed once; Start retries (throttled)
        mb_wd::start(get_dll_dir().wstring());   // freeze watchdog thread (INI watchdog=0 idles it)
        mbuc::g_uc_legacy_rows = [](const std::string& sec, const std::string& txt, std::string& out) {   // same parsers state_load used for the legacy .txt
            Rows rows;
            if (sec == "tags") rows = fleet_tags_legacy_rows(txt);
            else if (sec == "poolPins") { std::map<int,PlPin> m; pl_pins_parse(txt, m); rows = pl_pins_rows(m); }
            else return false;
            out = rows_encode(rows); return true; };
        uc_import_at_init();   // legacy config files -> userConfig.json, backed up to the backup folder, then removed (once)
        uc_register_resets();
    }

    // WHAT: on_unreal_init body before hook registration.
    void mine_unreal_init()
    {
        uc_poll();   // world key first: the settings and id-keyed data below read this save's layer
        reload_config(true);
        ships_extra_load();
        cmd_init();
    }

    // WHAT: per-frame body (after the g_shutdown check in dllmain): Test-tab command poll every frame, heavy scan every log_interval_seconds.
    void mine_tick(double dtd)
    {
        float dt = static_cast<float>(dtd);
        // WHY: SAFE MODE (repeated faults) and kill_switch=1 both leave the game untouched; checked every frame.
        if (g_safe.load() || compat_killed()) return;
        blocked_refresh(dtd);
        g_now += dt; g_accum += dt;
        compat_run("cmd_tick", thunk_cmd, static_cast<double>(dt), g_sm_cmd);
        // WHY: g_accum counts seconds since the last scan; the scan waits until log_interval_seconds have passed.
        if (g_accum < static_cast<float>(g_cfg.log_interval_seconds)) return;
        g_accum = 0.0f;
        if (g_safe.load()) return;   // the command step may have just entered SAFE MODE
        compat_run("tick_work", thunk_scan, 0.0, g_sm_scan);
    }

    // WHAT: dtor releases that run AFTER the watchdog stop, g_shutdown and tick-callback unregister (those stay in dllmain to keep the original order).
    void mine_shutdown()
    {
        try { pin_hook_release(); } catch (...) {}
        try { rock_listener_release(); } catch (...) {}
        try { chunk_hold_release_all(); } catch (...) {}   // no chunk hold outlives the mod (failures are logged in mb_chunkhold.hpp)
        try { sc_host_clear(); } catch (...) {}            // no ShipControl callback into this mod outlives it
        try { sc_release_all(); } catch (...) {}           // no ShipControl claim outlives the mod
    }

    inline FleetModule kMineModule{"mine", mine_init, mine_unreal_init, mine_tick, mine_shutdown};
}
