// FILE: mods/MSFleet/mb_belt.hpp
// WHAT: sector reading for the belt warp (PART 6d C1). sectors_read lists every SolarSystemSector with its system, chunk, half extents, name and ore list
//       (GenParams.ResourceRichness[].Item). belt_target picks the sector a ship should warp to for the needed ore: the same system only, the ore must be there,
//       score = squared chunk distance (the current sector and the belt setting "<id>" win). sectors_file_tick writes Sectors.json (rows id|name|ores) every 10 s.
// WHY separate: the belt choice is its own rule set (AUTO / none / sector id) and feeds the mining loop state machine, so it stays out of mb_mining.hpp.
// DEPENDS ON: mb_common.hpp (alive, log_line, write_atomic, get_dll_dir, u8), mb_ue.hpp (obj_id, obj_display, get_int_prop, get_obj_prop, call_text, type_text),
//             mb_warp.hpp (sec_axes, sys_id, get_chunk), mb_config.hpp (Config belt field, passed in as a string).
// USED BY: mb_mining.hpp (belt_target in the CHECK/SEEK states, sectors_file_tick from the status tick) - wired in the next slice.
// GAME FACTS (probes 2026-10-29): SolarSystemSector{ID, ParentID (solar system id), ChunkLocation, HalfExtents, GenParams}; GenParams is an OBJECT (data asset).
//   ResourceRichness elements {Item (object), Amount}. Item names: obj_display, else GetName (ITEM_CobaltOre). Unvisited sectors are readable (SECTOR-LIST probe).
#pragma once

#include "mb_state.hpp"

#include <fstream>
#include <set>
#include "mb_attack.hpp"   // atk_pad_alive, atk_pad_station (danger_tick reads enemy rows like the attack scan)
#include "mb_danger.hpp"   // dg_* table, settings, avoid rule
#include "mb_sscan.hpp"    // manual sector scan state machine

namespace
{
    // WHAT: one sector as read by sectors_read. he = half extents in chunks (default 2 when unreadable). ores = ore item objects of GenParams.ResourceRichness.
    struct SecInfo
    {
        int id = 0;
        int sys = 0;
        int64_t ch[3] = {0, 0, 0};
        int64_t he[3] = {2, 2, 2};
        std::wstring name;
        std::vector<UObject*> ores;
        std::wstring ores_txt;
    };


    // WHAT: display text of an ore item: obj_display, else the object name.
    // WHY: the display name is the readable one, but some ResourceRichness items return an empty display name (probe 2026-10-29).
    std::wstring ore_label(UObject* it)
    {
        if (!alive(it)) return STR("");
        std::wstring n = obj_display(it);
        return n.empty() ? it->GetName() : n;
    }

    // WHAT: every SolarSystemSector with its system, chunk, half extents, name and ores (from MSCore). Sectors without a readable chunk are skipped.
    // WHY: one MSCore walk per call (count, then fill with a small margin in case sectors appeared in between); belt_target and sectors_file_tick both use it.
    std::vector<SecInfo> sectors_read()
    {
        std::vector<SecInfo> out;
        std::wstring e;
        if (!ms_load(e)) return out;
        const int n = g_ms.sectors(nullptr, 0);
        if (n <= 0) return out;
        std::vector<MsSector> rows(static_cast<size_t>(n) + 16);
        const int got = std::min(g_ms.sectors(rows.data(), static_cast<int>(rows.size())), static_cast<int>(rows.size()));
        for (int i = 0; i < got; ++i)
        {
            const MsSector& r = rows[static_cast<size_t>(i)];
            SecInfo s;
            s.id = r.id;
            s.sys = r.sys;
            for (int k = 0; k < 3; ++k) { s.ch[k] = r.ch[k]; s.he[k] = r.he[k]; }
            s.name = r.name;
            for (int k = 0; k < r.nores && k < 40; ++k) s.ores.push_back(static_cast<UObject*>(r.ores[k]));
            for (size_t k = 0; k < s.ores.size(); ++k)
            {
                if (k) s.ores_txt += STR(", ");
                s.ores_txt += ore_label(s.ores[k]);
            }
            out.push_back(std::move(s));
        }
        return out;
    }

    // WHAT: true when the sector lists the ore item (same object, or same object name).
    // WHY: the name test covers a second item object with the same name.
    bool sec_has_ore(const SecInfo& s, UObject* item)
    {
        for (UObject* o : s.ores)
            if (alive(o) && (o == item || o->GetName() == item->GetName())) return true;
        return false;
    }

    // WHAT: system id and chunk of a ship. false when either is unreadable.
    bool ship_pos(UObject* ship, int& sys, int64_t ch[3])
    {
        sys = sys_id(ship);
        return sys > 0 && get_chunk(ship, ch);
    }


    // WHAT: the sector of system sys that contains chunk ch (|diff| <= half extents on all axes). Smallest squared distance wins. nullptr when none.
    const SecInfo* sector_of(const std::vector<SecInfo>& v, int sys, const int64_t ch[3])
    {
        const SecInfo* best = nullptr;
        double bd = 0;
        for (const SecInfo& s : v)
        {
            if (s.sys != sys) continue;
            if (!sector_contains(s.ch, s.he, ch)) continue;
            const double d = csq(s.ch, ch);
            if (!best || d < bd) { best = &s; bd = d; }
        }
        return best;
    }

    // WHAT: id of the sector the ship is in, 0 when none or unreadable.
    int cur_sector_id(UObject* ship)
    {
        int sys = 0;
        int64_t ch[3] = {0, 0, 0};
        if (!ship_pos(ship, sys, ch)) return 0;
        const std::vector<SecInfo> secs = sectors_read();
        const SecInfo* s = sector_of(secs, sys, ch);
        return s ? s->id : 0;
    }

    // WHAT: round-trip fuel check for a belt sector. Same system: need = 2 * ceil(dist_km / 50) warp fuel items (1 item = 50 km); have = warp fuel on board = drive stock (GetAvailableJumpFuel, max 100) + warp fuel in cargo (warp_drive). Other system: 2 * GetJumpCost <= have.
    bool belt_fuel_ok(UObject* ship, const SecInfo& s, std::wstring& why)
    {
        int32_t cost = 0, drive = 0;
        std::wstring err;
        if (!ship_warp_allowed(obj_id(ship), ship)) { why = STR("warp not allowed for this ship"); return false; }
        if (!jump_cost(ship, s.sys, s.ch, cost, err)) { why = err; return false; }
        int32_t getter = -1;
        drive = warp_drive(ship, &getter);
        if (drive < 0) { why = STR("GetAvailableJumpFuel unreadable"); return false; }
        int sys = 0;
        int64_t ch[3] = {0, 0, 0};
        const bool same = ship_pos(ship, sys, ch) && sys == s.sys;
        const double dist = same ? std::sqrt(csq(ch, s.ch)) : 0.0;
        double km = 0;
        long long need = 0;
        if (same) { km = dist * 2.048; need = warp_fuel_need(dist); }
        const bool ok = warp_fuel_ok(same, dist, cost, drive);
        std::wstring cw;
        UObject* wi = item_c(FUEL_ITEM[1], cw);
        const int64_t cargo = alive(wi) ? inv_total(ship, wi) : -1;
        log_line(STR("FUELCHK sector=") + std::to_wstring(s.id) + STR(" rule=") + (same ? STR("km") : STR("jumpcost")) +
                 STR(" dist_km=") + std::to_wstring(static_cast<long long>(km)) + STR(" need=") + std::to_wstring(need) +
                 STR(" drive=") + std::to_wstring(drive) + STR(" jump_cost=") + std::to_wstring(cost) +
                 STR(" round_trip_ok=") + (ok ? STR("yes") : STR("no")) + STR(" tank=") + std::to_wstring(getter) + STR(" cargo=") + i64w(cargo));
        if (!ok) why = STR("not enough warp fuel for round trip");
        return ok;
    }

    // WHAT: exact count of live registry rocks of ore item within rad_m of p (m) in system sys. -1 = registry not usable (not seeded / module off): caller uses the static list.
    //       nearest_m gets the nearest rock distance (m) or -1. capped = the count is the nearest_n fallback (max 64), not MSCore_rockreg_count.
    // WHY: the belt needs live rocks and the Miners tab shows the count. MSCore_rockreg_count (API 34) is exact; without it only nearest_n (64) is there.
    int reg_ore_count(int sys, UObject* item, const double p[3], double rad_m, long long& nearest_m, bool& capped)
    {
        nearest_m = -1;
        capped = false;
        if (!reg_ok()) return -1;
        const RegState st = reg_state();
        if (!st.world_ok || st.world_wait || st.seeding) return -1;
        const double rad = rad_m > 0.0 ? rad_m : MINE_BELT_NEAR_M;
        const bool exact = g_ms.rockreg_count != nullptr;
        std::vector<std::pair<double, RegRock>> rows;
        if (!reg_nearest_n(sys, item, p, nullptr, rad, exact ? 1 : 64, rows)) return -1;
        if (!rows.empty()) nearest_m = static_cast<long long>(rows[0].first);
        if (!exact) { capped = rows.size() >= 64; return static_cast<int>(rows.size()); }
        const int n = g_ms.rockreg_count(sys, static_cast<void*>(item), p, rad);
        return reg_res_ok(n) ? n : -1;
    }
    int loaded_rocks(UObject* ship, UObject* item, double rad_m);   // defined in mb_mining.hpp (same TU)
    // WHAT: SEARCH text last logged per ore|sector. Written on change only; search_wipe clears it so every search pass logs again.
    std::map<std::wstring, std::wstring> g_belt_search_last;
    void belt_search_log_reset() { g_belt_search_last.clear(); }
    // WHAT: one SEARCH line for a candidate sector: registry count, loaded count (current sector only, else -), nearest rock, verdict.
    // WHY: the log shows what was searched and what was found (user 2026-12-08); DISAGREE marks registry vs loaded rocks mismatch.
    void belt_search_log(UObject* ship, UObject* item, const SecInfo& s, int rn, bool capped, long long near_m, bool ok, int cur, double rad)
    {
        const int loaded = s.id == cur ? loaded_rocks(ship, item, rad) : -1;
        const std::wstring ore = ore_label(item);
        const std::wstring verdict = ok ? STR("candidate") : rn >= 0 ? STR("skip (no live rocks)") : STR("skip (no ore in sector list)");
        const std::wstring txt = search_line(ore, s.id, s.name, rn, loaded, near_m, verdict, capped);
        std::wstring& last = g_belt_search_last[ore + STR("|") + std::to_wstring(s.id)];
        if (last == txt) return;
        last = txt;
        log_line(txt);
    }

    // WHAT: the sector a ship should warp to for ore item (nullptr = any ore). Returns the sector id (>0).
    //       0 = fuel-blocked (why set), -2 = no sector has the ore (why set), -1 = unreadable.
    //       cur gets the ship's current sector id (0 = unknown). tname gets the chosen sector name.
    //       Candidates: same system as the ship, not in tried, has the ore. Score: the belt-setting sector (digits) wins, then the current sector, then squared chunk distance.
    // WHY: AUTO = closest sector with the needed ore. tried lets the caller skip sectors that already failed.
    bool danger_avoid(int role, int sector_id, int sid = 0);   // defined below
    int belt_target(UObject* ship, const std::string& belt, UObject* item, const std::set<int>& tried, int& cur, std::wstring& tname, std::wstring& why, int sid = 0)
    {
        cur = 0;
        int sys = 0;
        int64_t ch[3] = {0, 0, 0};
        const std::vector<SecInfo> secs = sectors_read();
        if (!ship_pos(ship, sys, ch) || secs.empty())
        {
            log_line(STR("SECTOR target unreadable: ship position or sector list (sectors=") + std::to_wstring(secs.size()) + STR(" sys=") + std::to_wstring(sys) + STR(" chunk=") + trio_text(ch) + STR(")"));
            return -1;
        }
        if (const SecInfo* here = sector_of(secs, sys, ch)) cur = here->id;
        const int want = belt_want(belt);
        struct Cand { const SecInfo* s; double d; };
        std::vector<Cand> cands;
        int dg_skipped = 0;   // candidates skipped only because of danger (the ship's own sector is never skipped: it is not forced out)
        const double rad = sid > 0 ? mine_radius_m(eff_cfg(sid)) : MINE_BELT_NEAR_M;
        std::vector<SecCount> evid;   // registry rock counts of the candidate sectors (no_ore_text)
        for (const SecInfo& s : secs)
        {
            if (s.sys != sys || tried.count(s.id)) continue;
            // candidate = a live registry rock of the ore (static ore list when the registry is not usable)
            long long near_m = -1;
            bool capped = false;
            const double cp[3] = { s.ch[0] * 2048.0, s.ch[1] * 2048.0, s.ch[2] * 2048.0 };   // sector centre, same frame as the registry
            const int rn = item ? reg_ore_count(sys, item, cp, rad, near_m, capped) : -1;
            const bool ok = !item || belt_cand_ok(sec_has_ore(s, item), rn >= 0, rn);
            if (item && rn >= 0) evid.push_back({ s.id, s.name, rn, capped });
            if (item) belt_search_log(ship, item, s, rn, capped, near_m, ok, cur, rad);
            if (!ok) continue;
            if (s.id != cur && danger_avoid(0, s.id, sid)) { ++dg_skipped; continue; }
            cands.push_back({&s, belt_score(s.id, want, cur, csq(s.ch, ch))});
        }
        static std::map<UObject*, int> dg_last;   // ship -> last logged skip count (log on change only)
        {
            int& last = dg_last[ship];
            if (last != dg_skipped)
            {
                last = dg_skipped;
                if (dg_skipped > 0) log_line(STR("DANGER skip ship=") + ship->GetName() + STR(" sec=") + std::to_wstring(cur) + STR(" n=") + std::to_wstring(dg_skipped) + STR(" role=miner"));
            }
        }
        // best first; the fuel check (a JUMPCOST log line + 2 game calls) runs only until one candidate passes
        std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d < b.d; });
        const SecInfo* best = nullptr;
        bool fuel_blocked = false;
        std::wstring fuel_why;
        for (const Cand& k : cands)
        {
            // FUEL-FILTER: a sector we would warp to must pass the round-trip check; the sector the ship is in needs no warp
            if (k.s->id != cur)
            {
                std::wstring fw;
                if (!belt_fuel_ok(ship, *k.s, fw)) { fuel_blocked = true; fuel_why = fw; continue; }
            }
            best = k.s;
            break;
        }
        if (!best)
        {
            if (fuel_blocked) { why = fuel_why; return 0; }
            if (dg_skipped > 0) { why = STR("avoiding danger"); return -3; }
            why = evid.empty() ? STR("no sector has ") + (item ? ore_label(item) : std::wstring(STR("the ore"))) + STR(" left to mine") : no_ore_text(evid, 4, static_cast<int>(NR_RETRY_PAUSE_S));
            return -2;
        }
        tname = best->name;
        return best->id;
    }

    // WHAT: writes Sectors.json (one row per sector: id, name, ores, ids, at="<sys>,<chx>,<chy>,<chz>"; | in names replaced by a space) every 10 s, only when the text changed.
    //       5th field = system id and chunk of the sector (Lua computes the distance to the ship). Logs one BELT line on each change (sector count, first sector, its ores).
    // WHY: the Lua window reads the list for the belt selector; the log shows what the game reports for ore names.
    void sectors_file_tick(double dt)
    {
        static double acc = 60.0;   // first call writes at once; sectors do not change, so then once a minute (the walk is a full object scan)
        acc += dt;
        if (acc < 60.0) return;
        acc = 0.0;
        const std::vector<SecInfo> secs = sectors_read();
        Rows srows;
        for (const SecInfo& e : secs)
        {
            std::wstring nm = e.name, ores = e.ores_txt;
            std::replace(nm.begin(), nm.end(), L'|', L' ');
            std::replace(ores.begin(), ores.end(), L'|', L' ');
            std::string ids;  // 4th field: ore item ids (object names, same as items.txt), comma separated
            for (UObject* o : e.ores)
            {
                if (!alive(o)) continue;
                if (!ids.empty()) ids += ",";
                ids += u8(o->GetName());
            }
            const std::string where = std::to_string(e.sys) + "," + std::to_string(e.ch[0]) + "," + std::to_string(e.ch[1]) + "," + std::to_string(e.ch[2]);
            std::string rocks;   // 6th field: ore item=count of live registry rocks within the global mine radius of the sector centre ("+" = nearest_n fallback cap 64), ores with count > 0 only; "-" = registry not usable
            {
                const double R = mine_radius_m(g_cfg);
                const double cp[3] = { e.ch[0] * 2048.0, e.ch[1] * 2048.0, e.ch[2] * 2048.0 };
                bool usable = false;
                for (int i = 0; i < N_ORE; ++i)
                {
                    std::wstring w;
                    UObject* it = item_c(ORE_ITEM[i], w);
                    long long nm = -1;
                    bool capped = false;
                    const int n = alive(it) ? reg_ore_count(e.sys, it, cp, R, nm, capped) : -1;
                    if (n >= 0) usable = true;
                    if (n > 0) rocks += (rocks.empty() ? "" : ",") + std::string(ORE_ITEM[i]) + "=" + std::to_string(n) + (capped ? "+" : "");
                }
                if (!usable) rocks = "-";
            }
            srows.push_back(RowObj{ { "id", rv_str(std::to_string(e.id)) }, { "name", rv_str(u8(nm)) }, { "ores", rv_str(u8(ores)) }, { "ids", rv_str(ids) }, { "at", rv_str(where) }, { "rocks", rv_str(rocks) } });
        }
        const std::string s = rows_encode(srows);
        static std::string last = "\x01";
        if (s == last) return;
        last = s;
        try { state_write(state_file(get_dll_dir(), "Sectors", ".json"), s); } catch (...) {}
        if (!secs.empty())
            log_line(STR("SECTOR sectors=") + std::to_wstring(secs.size()) + STR(" first: ") + secs[0].name + STR(" ores: ") + secs[0].ores_txt);
    }

    // WHAT: shared sector danger table (sector id -> estimate). Filled by danger_tick, read by danger_avoid. g_dg_cfg = FleetDanger.txt settings.
    std::map<int, DgSec> g_dg;
    DgCfg g_dg_cfg;
    void dock_add_m(const int64_t ch0[3], const double loc0[3], const double off_m[3], int64_t ch[3], double loc[3]);   // defined in mb_mining.hpp (same TU)
    bool ch_scan_place(int sys, const int64_t C[3], const int64_t he[3]);   // defined in mb_chunkhold.hpp (same TU)
    void ch_scan_release();
    bool ch_scan_held();

    // WHAT: re-read the danger settings (store section "danger": this save's override else global) into g_dg_cfg through dg_parse. Missing keys = defaults. One log line when the values change.
    void danger_cfg_read()
    {
        uc_poll();
        std::string text;
        for (const char* k : {"level", "miner", "haul", "clean", "escort"}) { const std::string v = uc_get_str("danger", k, ""); if (!v.empty()) text += std::string(k) + "=" + v + "\n"; }
        const DgCfg n = dg_parse(text);
        static bool first = true;
        if (first || n.level != g_dg_cfg.level || n.miner != g_dg_cfg.miner || n.haul != g_dg_cfg.haul || n.clean != g_dg_cfg.clean || n.escort != g_dg_cfg.escort)
            log_line(STR("DANGER cfg miner=") + std::to_wstring(n.miner ? 1 : 0) + STR(" haul=") + std::to_wstring(n.haul ? 1 : 0) + STR(" clean=") + std::to_wstring(n.clean ? 1 : 0) + STR(" escort=") + std::to_wstring(n.escort ? 1 : 0) + STR(" level=") + std::to_wstring(n.level));
        first = false;
        g_dg_cfg = n;
    }

    // WHAT: true when a role (0 miner, 1 haul, 2 clean, 3 escort) must skip sector sector_id now. Never-scanned sector = false.
    bool danger_avoid(int role, int sector_id, int sid)
    {
        const auto it = g_dg.find(sector_id);
        if (it == g_dg.end()) return false;
        DgCfg c = g_dg_cfg;
        if (sid > 0 && !ss_empty(g_ss))
        {   // per-ship overrides (FleetShips.json): role flag of this call + level
            const bool on = ss_bool(g_ss, sid, "", "", "combat.dg_avoid", role == 0 ? c.miner : role == 1 ? c.haul : role == 2 ? c.clean : c.escort);
            (role == 0 ? c.miner : role == 1 ? c.haul : role == 2 ? c.clean : c.escort) = on;
            const std::string lv = ss_str(g_ss, sid, "", "", "combat.dg_level", "");
            if (lv == "1" || lv == "2" || lv == "3") c.level = lv[0] - '0';
        }
        return dg_avoid(c, role, it->second.count);
    }

    // WHAT: reads the enemies around ship sid (flight pose fe, system sys) and counts alive non-station ones per sector id into counts. Returns the raw row count n (negative = scan unavailable); trunc = n > 512.
    int danger_counts(int sid, int sys, const MsFlight& fe, const std::vector<SecInfo>& secs, std::map<int, int>& counts, bool& trunc)
    {
        static MsEnemy buf[512];
        const int n = ms_enemies_near(sid, 1e7, buf, 512);
        trunc = n > 512;
        if (n < 0) return n;
        const int rows = std::min(n, 512);
        for (int i = 0; i < rows; ++i)
        {
            const MsEnemy& r = buf[i];
            if (!atk_pad_alive(r.pad, r.hull) || atk_pad_station(r.pad)) continue;
            const double rel[3] = {r.rel_m[0], r.rel_m[1], r.rel_m[2]};
            PtTarget ep; dock_add_m(fe.ch, fe.loc_raw, rel, ep.ch, ep.loc); ep.sys = r.sys > 0 ? r.sys : sys;
            if (const SecInfo* es = sector_of(secs, ep.sys, ep.ch)) counts[es->id]++;
        }
        return n;
    }

    // WHAT: writes SectorDanger.txt (id|name|count|level|age_s per sector) only when the text changed.
    void danger_write(const std::vector<SecInfo>& secs, unsigned long long now)
    {
        std::string s;
        for (const SecInfo& e : secs)
        {
            std::wstring nm = e.name;
            std::replace(nm.begin(), nm.end(), L'|', L' ');
            const auto it = g_dg.find(e.id);
            const int c = it != g_dg.end() ? it->second.count : -1;
            const unsigned long long t = it != g_dg.end() ? it->second.t_ms : 0;
            const std::string age = t == 0 ? std::string("-1") : std::to_string(now > t ? (now - t) / 1000 : 0);
            s += std::to_string(e.id) + "|" + u8(nm) + "|" + std::to_string(c) + "|" + dg_name(dg_level(c)) + "|" + age + "\n";
        }
        static std::string last = "\x01";
        if (s == last) return;
        last = s;
        try { write_atomic(get_dll_dir() / "SectorDanger.txt", s); } catch (...) {}
    }

    // WHAT: manual sector scan driver (SectorScanReq.txt "seq|id" -> hold chunks of that sector, wait, count enemies, release; status in SectorScan.txt). Polls the file every 0.5 s. Called every tick.
    void sscan_tick(double dt)
    {
        static SsSt st;
        static double acc = 0.5;
        static bool init = false;
        static int ref_sid = 0;
        static bool place_ok = false;
        static std::string last_txt = "\x01";
        auto write_state = [&](const char* state, int sector, long long seq, const std::string& msg)
        {
            const std::string t = ss_state_line(state, sector, seq, msg);
            if (t == last_txt) return;
            last_txt = t;
            try { write_atomic(get_dll_dir() / "SectorScan.txt", t); } catch (...) {}
        };
        acc += dt;
        if (acc >= 0.5)
        {
            acc = 0.0;
            std::string text;
            try { std::ifstream f(get_dll_dir() / "SectorScanReq.txt", std::ios::binary); if (f) text.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()); } catch (...) {}
            long long seq = 0; int id = 0;
            const size_t bar = text.find('|');
            bool parsed = false;
            if (bar != std::string::npos) { try { seq = std::stoll(text.substr(0, bar)); id = std::stoi(text.substr(bar + 1)); parsed = true; } catch (...) {} }
            if (!init) { init = true; st.seq = seq; }   // first poll ever (seq 0 when file absent/unparsed): a leftover request is never run, a later click is accepted
            else if (parsed)
            {
                if (ss_request(st, seq, id))
                {
                    place_ok = false;
                    write_state("scanning", id, seq, "");
                    log_line(STR("SSCAN start sec=") + std::to_wstring(id) + STR(" seq=") + std::to_wstring(seq));
                }
            }
        }
        if (st.ph == SS_IDLE)
        {
            if (ch_scan_held()) ch_scan_release();
            return;
        }
        const unsigned long long now = GetTickCount64();
        const std::vector<SecInfo> secs = sectors_read();
        const SecInfo* sec = nullptr;
        for (const SecInfo& s : secs) if (s.id == st.sector) { sec = &s; break; }
        const int sector = st.sector;
        std::string fail;
        bool done = false, ok = false;
        if (!sec) { fail = "unknown sector"; done = true; st.ph = SS_IDLE; }
        else
        {
            MsFlight fe;
            bool ref_ok = false;
            for (int sid : g_scan_ids)
            {
                MsFlight f;
                if (ms_flight_read(sid, FL_POSE, f) != 1 || !(f.flags & FF_ALIVE) || !(f.flags & FF_OBJ_POSE) || f.sys != sec->sys) continue;
                ref_ok = true; ref_sid = sid; fe = f; break;
            }
            const SsOut o = ss_step(st, now, ref_ok, place_ok);
            done = o.done; ok = o.ok;
            if (!o.ok && o.done) fail = o.msg;
            if (o.act == SS_DO_PLACE) place_ok = ch_scan_place(sec->sys, sec->ch, sec->he);
            else if (o.act == SS_DO_COUNT)
            {
                std::map<int, int> counts;
                bool trunc = false;
                const int n = danger_counts(ref_sid, sec->sys, fe, secs, counts, trunc);
                if (n < 0) { ok = false; fail = "scan unavailable"; }
                else
                {
                    dg_apply(g_dg, {sec->id}, counts, trunc, now);
                    danger_write(secs, now);
                    const auto it = counts.find(sec->id);
                    log_line(STR("SSCAN done sec=") + std::to_wstring(sec->id) + STR(" n=") + std::to_wstring(it != counts.end() ? it->second : 0));
                }
            }
        }
        if (done)
        {
            ch_scan_release();
            write_state(ok ? "done" : "fail", sector, st.seq, fail);
            if (!ok) log_line(STR("SSCAN fail sec=") + std::to_wstring(sector) + STR(" msg=") + widen(fail));
        }
    }

    // WHAT: every 10 s (first call at once): one alive fleet ship per system scans the enemies of its system (ms_enemies_near), counts alive non-station enemy ships per sector, updates g_dg (dg_apply) and writes SectorDanger.txt when the text changed.
    //       FleetDanger.txt is re-read every 2 s. Logs DANGER on each count change and DANGER scan once a minute per system.
    // WHY: the fleet shares one estimate; ships only see enemies of their own system, so a system is scanned through any of its ships.
    void danger_tick(double dt)
    {
        sscan_tick(dt);
        static double acc_cfg = 2.0;
        acc_cfg += dt;
        if (acc_cfg >= 2.0) { acc_cfg = 0.0; danger_cfg_read(); }

        static double acc = 10.0;
        acc += dt;
        if (acc < 10.0) return;
        acc = 0.0;
        static bool warned = false;
        static std::map<int, unsigned long long> last_log;
        const std::vector<SecInfo> secs = sectors_read();
        const unsigned long long now = GetTickCount64();
        std::map<int, std::pair<int, MsFlight>> sys_ship;   // system -> {ship id, its flight pose}, first alive ship wins
        for (int sid : g_scan_ids)
        {
            MsFlight fe;
            if (ms_flight_read(sid, FL_POSE, fe) != 1 || !(fe.flags & FF_ALIVE) || !(fe.flags & FF_OBJ_POSE) || fe.sys <= 0) continue;
            sys_ship.emplace(fe.sys, std::make_pair(sid, fe));
        }
        for (const auto& kv : sys_ship)
        {
            const int sys = kv.first;
            const int sid = kv.second.first;
            const MsFlight& fe = kv.second.second;
            std::map<int, int> counts;
            bool trunc = false;
            const int n = danger_counts(sid, sys, fe, secs, counts, trunc);
            if (n < 0)
            {
                if (!warned) { warned = true; log_line(STR("DANGER scan unavailable rc=") + std::to_wstring(n)); }
                continue;
            }
            std::vector<int> ids;
            std::map<int, int> before;
            for (const SecInfo& s : secs) if (s.sys == sys) ids.push_back(s.id);
            for (int id : ids) { const auto it = g_dg.find(id); before[id] = it != g_dg.end() ? it->second.count : -1; }
            dg_apply(g_dg, ids, counts, trunc, now);
            for (int id : ids)
            {
                const int c = g_dg[id].count;
                if (c != before[id]) log_line(STR("DANGER sec=") + std::to_wstring(id) + STR(" n=") + std::to_wstring(c) + STR(" lvl=") + widen(dg_name(dg_level(c))));
            }
            const auto ll = last_log.find(sys);
            if (ll == last_log.end() || now - ll->second >= 60000)
            {
                last_log[sys] = now;
                log_line(STR("DANGER scan sys=") + std::to_wstring(sys) + STR(" rc=") + std::to_wstring(n) + STR(" sectors=") + std::to_wstring(ids.size()));
            }
        }
        danger_write(secs, now);
    }

    // WHAT: floating ore per sector (MSCore_floaters), refreshed by clutter_file_tick. g_clutter_known = the last read worked (false = MSCore too old / module off).
    std::vector<ClutterRow> g_clutter;
    bool g_clutter_known = false;

    // WHAT: every 30 s (first call at once): read MSCore_floaters into g_clutter and write Clutter.json (rows id, count, at="sys,chx,chy,chz" per sector; row id "!off" when unavailable), only when the text changed.
    void clutter_file_tick(double dt)
    {
        static double acc = 60.0;
        acc += dt;
        if (acc < 30.0) return;
        acc = 0.0;
        std::vector<MsFloaterSec> rows;
        const int n = ms_floaters(rows);
        Rows crows;
        if (n < 0) { g_clutter.clear(); g_clutter_known = false; crows.push_back(RowObj{ {"id", rv_str("!off")} }); }
        else
        {
            g_clutter.clear();
            for (const MsFloaterSec& r : rows) { ClutterRow c; c.id = r.id; c.count = r.count; c.sys = r.sys; for (int k = 0; k < 3; ++k) c.ch[k] = r.ch[k]; g_clutter.push_back(c); }
            g_clutter_known = true;
            crows = clutter_rows(g_clutter);
        }
        const std::string s = rows_encode(crows);
        static std::string last = "\x01";
        if (s == last) return;
        last = s;
        try { state_write(state_file(get_dll_dir(), "Clutter", ".json"), s); } catch (...) {}
        log_line(STR("CLUTTER sectors=") + std::to_wstring(g_clutter.size()) + STR(" known=") + (g_clutter_known ? STR("1") : STR("0")));
    }

    // WHAT: clean line of ship sid from the store (section "clean", read on every call, only used at a clean / Start command). Not listed: id 0. Not ready (save loading) = not listed.
    CleanLine clean_line_of(int sid)
    {
        if (!uc_ready()) return CleanLine();
        const std::string text = uc_section_text("clean");
        for (const CleanLine& l : clean_parse(text)) if (l.id == sid) return l;
        return CleanLine();
    }
    bool clean_listed(int sid) { return clean_line_of(sid).id == sid; }
    bool clean_grouped(int sid) { const CleanLine l = clean_line_of(sid); return l.id == sid && l.grp > 0; }
    // WHAT: kinds bitmask a cleaner may collect (1 ores, 2 shards, 4 cores): role.clean_kinds in FleetShips.json, else the FleetClean mask, else 7.
    unsigned clean_kinds_of(int sid)
    {
        const CleanLine l = clean_line_of(sid);
        return ss_set_mask(g_ss, sid, "", "", "role.clean_kinds", CLEAN_KIND, 3, l.id == sid ? static_cast<unsigned>(l.kinds) : 7u);
    }
}
