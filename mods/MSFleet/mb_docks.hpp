// FILE: mods/MSFleet/mb_docks.hpp
// WHAT: finds docks in the world (by in-game name or numeric id) and writes docks.json and stations.txt for the Lua Mining window.
// WHY separate: dock and item lookup is shared by the orders, test-tab and dock-job code.
// DEPENDS ON: mb_common (widen, log_line, get_dll_dir, write_atomic, u8, g_sig_dock_file, g_lists_logged, g_probes), mb_mscore (ms_load, g_ms, ms_station_names), mb_ue (obj_id, obj_display, read_text_prop).
// USED BY: mb_rocks, mb_orders, mb_ships, mb_testcmd, dllmain.cpp.
// GAME FACTS:
//   VERIFIED (logs): a dock's in-game name is its DisplayName TextProperty ("text prop read ok" is logged by dock_name).
//   VERIFIED (logs): an Item's numeric id is an int32 property named ID.
//   VERIFIED (brief Update 9): game-made docks have an empty Name property, so DisplayName is the name the player sees.
//   ASSUMPTION: an Item's display name is DisplayName, with GetDisplayName as fallback (obj_display in mb_ue).
#pragma once
#include "mb_fleetlogic.hpp"

namespace
{
    // ---------------- item lookup ----------------

    // WHAT: resolves one Item from a resource string: exact object name or display name (case-insensitive), or a numeric ID.
    // WHY: the INI accepts names or ids (brief Update 5). Zero or several matches return nullptr with the reason in `why`, so the caller reports it instead of guessing an item.
    UObject* find_item(const std::string& res, std::wstring& why)
    {
        if (!ms_load(why)) return nullptr;
        wchar_t w[256]{};
        UObject* o = static_cast<UObject*>(g_ms.find_item(res.c_str(), w, 256));
        if (!o) why = w;
        return o;
    }

    // ---------------- dock names ----------------

    // WHAT: the in-game name of a dock: its DisplayName text property (empty when there is none).
    // WHY: game docks have an empty Name property, so DisplayName is the name the player sees (brief Update 9/10). Logs "text prop read ok" once, as proof the reflection read works in game.
    std::wstring dock_name(UObject* o)
    {
        static bool ok_logged = false;
        std::wstring r = read_text_prop(o, STR("DisplayName"));
        if (!r.empty() && !ok_logged)
        {
            ok_logged = true;
            log_line(STR("text prop read ok: dock name '") + r + STR("'"));
        }
        return r;
    }

    // WHAT: returns the id of the one dock whose in-game name matches. Pass 0 = exact match (case-insensitive), pass 1 = substring. Returns -1 when none, -2 when several match (`why` says which).
    // WHY: lets the INI and the Lua window pick a dock by the name the player sees instead of a raw id (brief Update 10). Exact is tried first, so a full name wins over a longer name that merely contains it.
    int find_dock_by_name(const std::string& want_s, std::wstring& why)
    {
        if (!ms_load(why)) return -1;
        wchar_t w[256]{};
        const int id = g_ms.find_dock(want_s.c_str(), w, 256);
        if (id <= 0) why = w;
        return id;
    }

    // ---------------- station names (fail-closed) ----------------
    // WHY: the station walk and every ParentID read run under SEH (seh_run). A hard fault (access violation) turns station names off for the session.
    bool g_station_off = false;                    // sticky after a station fault
    unsigned long long g_station_walk_ms = 0;      // last walk (0 = never walked)
    bool g_station_busy = false;                   // set by mine_cmd/trip_begin; the next scan skips the walk and reuses the cache
    std::map<int, std::wstring> g_station_names;   // last good walk: station id -> in-game name (MSCore_stations; empty = unknown)
    std::map<int, int> g_station_flags;            // last good walk: station id -> MSCore pad flags (bit0 player class, bit1 flag valid); missing = 0
    std::map<int, int> g_dock_station;             // dock id -> station id (docks.json column 6; -1 unknown)
    std::map<int, int> g_dock_kind;                // dock id -> 1 industrial, 0 normal, -1 unknown (last scan)

    // dock memory (write_lists): a dock not seen in a scan stays listed as stale (column 9 = 1) while its station is not loaded.
    std::map<int, RowObj> last_rows;             // dock id -> docks row without the stale column (kept from the last scan that saw the dock)
    std::map<int, int> last_station;               // dock id -> station id from ParentID (-1 unknown)
    struct StnMem { std::wstring name; int player = -1; };
    std::map<int, StnMem> g_station_mem;           // station id -> name and player flag from the last walk that saw it (stations.txt rows of stale docks)
    std::string g_sig_station_file = "\x01";       // stations.txt content last written (sentinel forces first write)

    // WHAT: one station fault: sticky off, one log line, cache dropped. From now on every dock writes station -1 with an empty name.
    void station_fault()
    {
        if (!g_station_off) { g_station_off = true; log_line(STR("[FLEET] station lookup fault, disabled")); }
        g_station_names.clear();
        g_station_flags.clear();
    }

    // WHAT: one station read into out (names) and flags via MSCore_stations (SEH inside ms_station_names). false = fault (the caller calls station_fault).
    bool station_walk(std::map<int, std::wstring>& out, std::map<int, int>& flags) { return ms_station_names(out, flags); }

    // WHAT: refreshes g_station_names. Walks only when enabled (fleet_station_names 1), not off, and fl_station_walk_due (60 s, not busy); otherwise keeps the cache. Consumes g_station_busy.
    void station_refresh()
    {
        const bool busy = g_station_busy;
        g_station_busy = false;
        if (g_cfg.fleet_station_names == 0 || g_station_off) { g_station_names.clear(); g_station_flags.clear(); return; }
        const unsigned long long now = GetTickCount64();
        if (!fl_station_walk_due(now, g_station_walk_ms, busy)) return;
        g_station_walk_ms = now;
        if (g_debug) log_line(STR("[FLEET] STEP station walk"));
        std::map<int, std::wstring> fresh;
        std::map<int, int> flags;
        if (!station_walk(fresh, flags)) { station_fault(); return; }
        static int s_empties = 0; s_empties = fresh.empty() ? s_empties + 1 : 0;
        if (fl_keep_stations(fresh.empty(), !g_station_names.empty(), s_empties)) return;   // walk while loading: keep the last good names (g_station_walk_ms already set)
        g_station_names = fresh;
        g_station_flags = flags;
        for (const auto& kv : fresh) g_station_mem[kv.first] = StnMem{ kv.second, fl_station_player(flags[kv.first]) };
        // STNDIAG: every walk, the stations with their MSCore flags (bit0 = class BP_StationObject_C). Probes only.
        if (g_probes)
        {
            std::wstring s = STR("STNDIAG n=") + std::to_wstring(fresh.size());
            for (const auto& kv : fresh) s += STR(" id=") + std::to_wstring(kv.first) + STR(" name='") + kv.second + STR("' flags=") + std::to_wstring(flags[kv.first]);
            log_line(s);
        }
    }

    // WHAT: ParentID of one dock under SEH. false = fault (caller calls station_fault). par = -1 when the property is missing.
    bool dock_parent(UObject* o, int32_t& par)
    {
        bool got = false;
        par = -1;
        if (!int_prop_seh(o, STR("ParentID"), par, got)) return false;
        if (!got) par = -1;
        return true;
    }

    // WHAT: one dock's raw reads (class, id, names, display, outer) in one fn run under seh_run. C++ objects live here, never in the __try frame.
    struct DockRead { UObject* o = nullptr; bool has_class = false; int id = 0; std::wstring dname, oname, cname, disp, outer; bool unreach = false, alive_ = false; };
    void dock_read_fn(void* p)
    {
        auto* d = static_cast<DockRead*>(p);
        UObject* o = d->o;
        auto* cls = o->GetClassPrivate();
        d->has_class = cls != nullptr;
        if (!cls) return;
        d->id = obj_id(o);
        d->dname = dock_name(o);
        d->oname = std::wstring(o->GetName());
        d->cname = std::wstring(cls->GetName());
        d->disp = obj_display(o);
        d->unreach = o->IsUnreachable();
        d->alive_ = alive(o);
        UObject* out = o->GetOuterPrivate();
        d->outer = out ? std::wstring(out->GetName()) : std::wstring(STR("(none)"));
    }
    // WHAT: reads one dock under SEH. false = fault. C++ exceptions inside the read count as a fault too (dock skipped).
    bool dock_read(UObject* o, DockRead& d)
    {
        d = DockRead{}; d.o = o;
        try { return seh_run(dock_read_fn, &d); }
        catch (...) { return false; }
    }
    bool g_dock_fault_logged = false;
    void dock_fault_log(const wchar_t* what)
    {
        if (fl_dock_fault_log_once(g_dock_fault_logged, true)) log_line(STR("[FLEET] dock walk fault (") + std::wstring(what) + STR(") ") + seh_describe(g_seh));
    }

    // ---------------- lists for the Lua window ----------------

    // WHAT: writes docks.json (id|in-game name|object name|class|display name|station id|station name|kind|stale) and stations.txt (id|name|live_dock_count|stale|player) next to the dll. Each is rewritten when its content changes (always on the first call).
    // WHY: the Lua Mining window reads these files, so it can list docks and stations with their names without doing its own reflection (brief Update 9).
    //      The dock walk only sees loaded objects, so a dock of an unloaded station vanishes from it: such a dock is kept with stale=1 and its station stays listed.
    //      A dock whose station is loaded and which is not seen is really removed. Errors are logged and never thrown into the engine tick.
    void write_lists()
    {
        try
        {
            auto dir = get_dll_dir();
            static ULONGLONG last_walk = 0;   // dock walk (full object scan) at most every 20 s; renames show within that
            if (last_walk != 0 && GetTickCount64() - last_walk < 20000) return;
            last_walk = GetTickCount64();
            std::vector<UObject*> v;
            if (g_debug) log_line(STR("[FLEET] DBG dock walk begin"));
            if (fl_dock_scan_keep_prev(!find_all_seh(STR("Dock"), v)))
            {
                dock_fault_log(STR("FindAllOf"));   // WHY: keep docks.json and the memory of the last good scan
                return;
            }
            if (g_debug) log_line(STR("[FLEET] DBG dock walk end n=") + std::to_wstring(v.size()));
            int dock_rows = 0;
            // station names for the extra docks.json columns: at most one walk per 60 s, never in a trip tick (see station_refresh)
            if (g_debug) log_line(STR("[FLEET] DBG station walk begin"));
            station_refresh();
            if (g_debug) log_line(STR("[FLEET] DBG station walk end n=") + std::to_wstring(g_station_names.size()));
            if (g_debug && !g_station_off && g_cfg.fleet_station_names != 0) log_line(STR("[FLEET] STEP station parent"));
            std::set<int> seen;   // dock ids read in this scan
            for (UObject* o : v)
            {
                if (!o) continue;
                DockRead d;
                const bool rd_ok = dock_read(o, d);
                if (!rd_ok) dock_fault_log(STR("dock read"));
                if (!fl_dock_row_ok(d.has_class, !rd_ok)) continue;   // faulting dock: skipped, not written
                const int listed = d.alive_ ? ms_dock_listed(o) : -1;   // MSCore 30+: 0 = parent station loaded and lacks this dock (removed, object lingers)
                if (!fl_dock_row_ok(d.has_class, !rd_ok, d.alive_, listed)) { last_rows.erase(d.id); last_station.erase(d.id); g_dock_station.erase(d.id); g_dock_kind.erase(d.id); g_dock_name_cache.erase(d.id); continue; }   // dead or unlisted dock (removed, object lingers): gone
                const int id = d.id;
                g_dock_name_cache[id] = u8(d.dname);
                const int dk_kind = ms_dock_kind(o); g_dock_kind[id] = dk_kind;
                int32_t par = -1;
                if (g_cfg.fleet_station_names != 0 && !g_station_off && !dock_parent(o, par)) { station_fault(); par = -1; }
                auto sit = g_station_names.find(par);
                const bool known = sit != g_station_names.end();
                g_dock_station[id] = known ? par : -1;
                last_station[id] = par > 0 ? par : -1;
                last_rows[id] = fl_dock_row(id, u8(d.dname), u8(d.oname), u8(d.cname), u8(d.disp),
                                            known ? par : -1, known ? u8(sit->second) : std::string(), dk_kind);
                seen.insert(id);
                ++dock_rows;
            }
            // memory: a dock not seen now is really gone only when its station is loaded (the walk shows the station); otherwise it stays as stale
            for (auto it = last_rows.begin(); it != last_rows.end();)
            {
                const int id = it->first;
                if (fl_dock_gone(g_station_names.count(last_station[id]) != 0, seen.count(id) != 0))
                {
                    g_dock_station.erase(id); g_dock_kind.erase(id); g_dock_name_cache.erase(id); last_station.erase(id);
                    it = last_rows.erase(it);
                }
                else ++it;
            }
            { static int s_dk_empties = 0; s_dk_empties = seen.empty() ? s_dk_empties + 1 : 0;
              g_dock_known_valid = fl_dock_known_valid(g_dock_known_valid, !seen.empty(), s_dk_empties); g_dock_known = fl_dock_known(last_rows); }
            Rows dkr;   // one row per remembered dock; stale 0 = seen by this scan, 1 = kept from memory
            for (const auto& kv : last_rows) { RowObj r = kv.second; r.push_back({ "stale", rv_str(seen.count(kv.first) ? "0" : "1") }); dkr.push_back(r); }
            const std::string dk = rows_encode(dkr);
            // DOCKDIAG: when the dock list changes, log what each dock object looks like (alive, reachable, outer), so a removed dock that
            // lingers in the F4 list shows which flag tells it apart. Diagnostic only: docks.json is unchanged.
            if (dk != g_sig_dock_file)
            {
                for (UObject* o : v)
                {
                    if (!o) continue;
                    DockRead d;
                    if (!dock_read(o, d) || !d.has_class) continue;
                    int32_t dpar = -1;
                    if (g_cfg.fleet_station_names != 0 && !g_station_off && !dock_parent(o, dpar)) { dpar = -1; station_fault(); }
                    log_line(STR("DOCKDIAG id=") + std::to_wstring(d.id) + STR(" name='") + d.dname + STR("' obj=") + d.oname +
                             STR(" alive=") + std::to_wstring(d.alive_ ? 1 : 0) + STR(" unreachable=") + std::to_wstring(d.unreach ? 1 : 0) +
                             STR(" outer=") + d.outer + STR(" parent=") + std::to_wstring(dpar) + STR(" listed=") + std::to_wstring(ms_dock_listed(o)));
                }
            }
            if (dk != g_sig_dock_file)
            {
                state_write(state_file(dir, "docks", ".json"), dk);
                g_sig_dock_file = dk;
                if (!g_lists_logged)
                {
                    g_lists_logged = true;
                    log_line(STR("lists written: docks=") + std::to_wstring(dock_rows) + STR(" (docks.json)"));
                }
            }
            // stations.txt: one row per loaded station, plus one per station that only a kept stale dock points at
            std::map<int, int> live_n;   // station id -> live dock rows this scan
            for (int id : seen) { const int s = last_station[id]; if (s > 0) ++live_n[s]; }
            Rows stn;
            for (const auto& kv : g_station_names)
            {
                auto fl = g_station_flags.find(kv.first);
                auto ln = live_n.find(kv.first);
                stn.push_back(fl_station_row(kv.first, u8(kv.second), ln == live_n.end() ? 0 : ln->second, false,
                                      fl_station_player(fl == g_station_flags.end() ? 0 : fl->second)));
            }
            std::set<int> gone_st;   // stations not loaded, pointed at by a kept stale dock
            for (const auto& kv : last_rows)
            {
                const int s = last_station[kv.first];
                if (!seen.count(kv.first) && s > 0 && !g_station_names.count(s)) gone_st.insert(s);
            }
            for (int s : gone_st)
            {
                auto m = g_station_mem.find(s);
                auto ln = live_n.find(s);
                stn.push_back(fl_station_row(s, m == g_station_mem.end() ? std::string() : u8(m->second.name),
                                      ln == live_n.end() ? 0 : ln->second, true, m == g_station_mem.end() ? -1 : m->second.player));
            }
            const std::string stn_json = rows_encode(stn);
            if (stn_json != g_sig_station_file)
            {
                state_write(dir / "stations.json", stn_json);
                g_sig_station_file = stn_json;
            }
        }
        catch (const std::exception& e) { log_line(STR("lists write failed: ") + widen(e.what())); }
        catch (...) { log_line(STR("lists write failed (unknown)")); }
    }
}
