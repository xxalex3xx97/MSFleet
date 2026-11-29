// FILE: mods/MSFleet/mb_deadrows.hpp
// WHAT: pure helpers for corpse rows: MSCore (or an old MSCore) can list an enemy whose CURRENT Health is 0 (live finding 2026-11-22: a Crescent with Health 0 stays in the
//       EnemyShipObject list). Such a row is GONE: never picked, targeted, counted as a threat or used for max_hull_seen. No game headers.
// USED BY: mb_mscore.hpp (ms_enemies_near, the single point where rows are read), mb_fight.hpp (kill text, hull0 reason), tests/test_attack.cpp.
#pragma once
#include <map>
#include <set>
#include <string>

namespace
{
    std::set<int> g_dr_dead;   // enemy ids seen as corpses (hull <= 0 / alive bit clear); lets a vanished target read as hull0 (kill) instead of absent

    // WHAT: row is a corpse: hull <= 0, or the alive bit (pad bit0) clear while pad is non-zero (pad == 0 = an old MSCore that sends no flags: judged by hull only).
    template <class Row> inline bool dr_dead(const Row& r) { return r.hull <= 0 || (r.pad != 0 && (r.pad & 1) == 0); }

    // WHAT: drop corpse rows in place (order kept), remember their ids in dead (cleared past 512). Returns the new row count.
    template <class Row> inline int dr_drop(Row* rows, int n, std::set<int>& dead)
    {
        if (!rows || n <= 0) return n < 0 ? 0 : n;
        int w = 0;
        for (int i = 0; i < n; ++i)
        {
            if (dr_dead(rows[i])) { if (dead.size() > 512) dead.clear(); dead.insert(rows[i].id); continue; }
            if (w != i) rows[w] = rows[i];
            ++w;
        }
        return w;
    }

    // WHAT: `PROBE fight kill? tgt=<id> d=<m> after_s=<s>`: the target we fired at vanished / hull reached 0.
    inline std::wstring dr_kill_line(int tgt, int d_m, int after_s)
    {
        return L"PROBE fight kill? tgt=" + std::to_wstring(tgt) + L" d=" + std::to_wstring(d_m) + L" after_s=" + std::to_wstring(after_s);
    }

    // ---- enemy stations (MSCore_enemy_stations, API 26) ----
    constexpr int DR_PAD_STATION = 16;   // MsEnemy.pad bit4: the row is an enemy STATION. Set only by dr_stations below, MSCore never sets it.
    struct StInfo { double radius_m = 0.0; int max_hull = 0; int build_pct = -1; };   // radius_m 0 = unknown
    std::map<int, StInfo> g_st_info;   // station id -> last seen info (radius for the fire gate / band, max hull)

    // WHAT: MsEnemyStation rows -> MsEnemy rows (pad = alive | DR_PAD_STATION, big bit clear). SRow fields: id sys hull max_hull flags(bit0 alive, bit1 hull unreadable, bit2 radius known) build_pct d_m rel_m[3] radius_m.
    //       Unreadable hull: row skipped (not targetable, not marked dead). Corpse (not alive or hull <= 0): skipped and id remembered in dead. Fills info[id]. Returns rows written (<= max).
    template <class SRow, class ERow> inline int dr_stations(const SRow* in, int n, ERow* out, int max, std::set<int>& dead, std::map<int, StInfo>& info)
    {
        if (!in || !out || n <= 0 || max <= 0) return 0;
        int w = 0;
        for (int i = 0; i < n && w < max; ++i)
        {
            const SRow& r = in[i];
            if (r.flags & 2) continue;
            if (!(r.flags & 1) || r.hull <= 0) { if (dead.size() > 512) dead.clear(); dead.insert(r.id); continue; }
            ERow e{};
            e.id = r.id; e.sys = r.sys; e.hull = r.hull; e.pad = 1 | DR_PAD_STATION; e.d_m = r.d_m;
            e.rel_m[0] = r.rel_m[0]; e.rel_m[1] = r.rel_m[1]; e.rel_m[2] = r.rel_m[2];
            out[w++] = e;
            if (info.size() > 256) info.clear();
            StInfo si; si.radius_m = ((r.flags & 4) && r.radius_m > 0.0) ? r.radius_m : 0.0; si.max_hull = r.max_hull; si.build_pct = r.build_pct;
            info[r.id] = si;
        }
        return w;
    }
}
