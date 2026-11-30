// FILE: mods/MSFleet/mb_chunkhold.hpp
// WHAT: chunk hold policy. While an AI mining ship mines far from the player (more than CH_NEAR_CH chunks, or another system), the 3x3x3 cube
//       of chunks around its chunk stays loaded. The cube itself is set, moved and cleared by MSCore (MSCore_chunk_hold2 / _release): the mod
//       owns no native calls and no ChunkMap code.
//       chunk_hold_update(sid, ship)  set or move the cube of the ship's chunk (MSCore does the set, the move and the clear)
//       chunk_hold_release(sid)       drop the mining reason (cube goes when no reason is left)
//       chunk_hold_drop(sid, bit)     drop one reason (CHR_MINE / CHR_ATK / CHR_TRAVEL); the cube goes with the last one
//       chunk_hold_sweep(dt)          1 s: travel holds of real warps, safety release of reasonless holds (mb_testcmd.hpp per cmd tick)
//       chunk_hold_tick(sid)        forced rock fallback passes at +1 s and +3 s after a set
//       chunk_hold_settling(sid)      true while the ship's cube was set less than 4 s ago (belt counters wait)
//       chunk_hold_keep_only(sids)    release the holds of ships that are no longer mining ships
//       chunk_hold_release_all()      every hold (Dev Menu "Release all chunk holds", game exit / mod unload)
//       chunk_hold_refresh()          Combat page "Refresh chunks": release every MSCore cube, keep the reasons; the next tick re-sets them
//       chunk_stats_write()           ChunkStats.txt "chunks|owners|ships" (Combat counter), from the 1 s sweep, only when changed
// WHY: LoadChunks() streams only the player's surroundings (ChunkLoadingDistance 2 = 5^3 around PlayerCachedChunkLocation). Far belt
//      rocks exist only where their chunks are loaded, so the AI ship asks for its own cube (findings part9, tasks/2026-10-29-part9-findings.md).
// RULES (mod side): never for the ship the player flies; no hold while the ship is within CH_PLAYER_ZONE chunks of the player (same system:
//        the player's own streaming covers it); a ship up to CH_NEAR_CH chunks out holds only its own chunk (own_only).
// MSCORE SIDE: the owner id is CH_OWNER_BASE + ship id. MSCore keeps the player's zone, the chunk cap, the native checks, the SEH guards and
//        the canary, and logs the CHUNKHOLD set line. Results: 0 fail (MSCore's err text decides: "cap:" releases the ship's cube,
//        "disabled for this session" or "native" turns the feature off, anything else is logged throttled), 1 set, 2 unchanged.
// COMPAT: MSCore older than 0.8.7 (no chunk hold exports): ms_chunk_ok false, one CHUNKHOLD off line, feature off, mining runs.
// Log keyword: 'chunkhold' (every line starts with CHUNKHOLD).
// DEPENDS ON: mb_common.hpp (log_line, alive, STR), mb_mscore.hpp (g_ms, ms_chunk_ok), mb_compat.hpp (g_compat), mb_ue.hpp (first_of,
//             get_obj_prop, get_int_prop, obj_id, cached_ok), mb_warp.hpp (sec_axes, sys_id), mb_belt.hpp (ship_pos),
//             mb_rocks.hpp (rock_fallback_request, rock_list_ensure, g_rock_fb_pass_ms), mb_mining.hpp (the forward-declared chunk_hold_* API).
// USED BY: mb_mining.hpp (mine_step, mine_halt, mine_set_ships, belt arrival, CHECK), mb_testcmd.hpp (chunkhold:release_all),
//          dllmain.cpp (destructor -> chunk_hold_release_all). dllmain includes it after mb_mining.hpp.
#pragma once

namespace
{
    constexpr int64_t CH_NEAR_CH = 5;                   // ship this many chunks or less from the player (outside CH_PLAYER_ZONE): hold only its own chunk, beyond: the cube
    constexpr int64_t CH_PLAYER_ZONE = 2;               // the player's own loaded set: PlayerCachedChunkLocation +- this (ChunkLoadingDistance)
    constexpr ULONGLONG CH_SETTLE_MS = 4000;            // belt counters wait this long after a set (ms)
    constexpr ULONGLONG CH_FORCE_MS[2] = {1000, 3000};  // forced rock fallback passes after a set (ms)
    constexpr ULONGLONG CH_LOG_EVERY_MS = 10000;        // refusal lines that repeat every tick are logged at most this often (ms)
    constexpr int CH_OWNER_BASE = 1000000000;           // MSCore owner id of a ship's cube = CH_OWNER_BASE + ship id

    // one ship's cube: the chunk it is centred on, its system, when it was set (GetTickCount64), forced passes done, own chunk only
    struct ChRec
    {
        int sys = 0;
        int32_t c[3] = {0, 0, 0};
        ULONGLONG set_ms = 0;
        ULONGLONG cube_ms = 0;   // when the 27-chunk cube was set (a grow from own-only); a shrink keeps it
        bool forced[2] = {false, false};
        bool one = false;   // only the ship's own chunk (actor read), not the 27-chunk cube
    };

    struct ChState
    {
        bool disabled = false;        // MSCore refused for the rest of the session: no holds
        bool warned = false;          // the "MSCore too old" line was logged
        std::map<int, ChRec> ships;   // ship id -> its cube (as set by MSCore)
        ULONGLONG log_ms = 0;         // last throttled log line
    };
    ChState g_ch;
    std::map<int, unsigned> g_ch_why;   // ship id -> reasons its hold stands (CHR_MINE | CHR_ATK | CHR_TRAVEL); the cube goes when the mask is 0
    double g_ch_sweep_acc = 0.0;        // chunk_hold_sweep accumulator (1 s)

    // ---- helpers ----

    // WHAT: "0x<hex>".
    std::wstring ch_hex(uint64_t v) { wchar_t b[32]; swprintf(b, 32, L"0x%llx", static_cast<unsigned long long>(v)); return b; }

    // WHAT: "(x,y,z)" of a chunk key.
    std::wstring ch_key_text(const int32_t k[3])
    {
        return STR("(") + std::to_wstring(k[0]) + STR(",") + std::to_wstring(k[1]) + STR(",") + std::to_wstring(k[2]) + STR(")");
    }

    // WHAT: largest per-axis chunk distance (Chebyshev).
    int64_t chunk_cheb(const int64_t a[3], const int64_t b[3])
    {
        return std::max({std::llabs(a[0] - b[0]), std::llabs(a[1] - b[1]), std::llabs(a[2] - b[2])});
    }

    // WHAT: the player controller. Cached: first_of is a full UObject walk and this runs every tick of a seeking ship.
    // WHY: the cache is checked with cached_ok (SEH), so a freed controller is looked up again.
    UObject* ch_ctrl()
    {
        static UObject* c = nullptr;
        static int cid = 0;
        if (c && cached_ok(c, cid)) return c;
        c = first_of(STR("DMSPlayerController"));
        cid = alive(c) ? obj_id(c) : 0;
        return c;
    }

    // WHAT: true when the player pilots the ship (same test as player_flies, with the cached controller).
    bool ch_player_flies(UObject* ship)
    {
        UObject* ctrl = ch_ctrl();
        int32_t p = -1;
        return alive(ctrl) && get_int_prop(ship, STR("PilotID"), p) && p == obj_id(ctrl);
    }

    // WHAT: player chunk (PlayerCachedChunkLocation) and the player's solar system. false when unreadable: then nothing is set or cleared.
    bool ch_player(int& psys, int64_t pch[3])
    {
        UObject* ctrl = ch_ctrl();
        if (!alive(ctrl) || !sec_axes(ctrl, STR("PlayerCachedChunkLocation"), pch)) return false;
        UObject* pobj = get_obj_prop(ctrl, STR("PlayerObject"));
        psys = alive(pobj) ? sys_id(pobj) : 0;
        return psys > 0;
    }

    // WHAT: logs a refusal line, at most one per CH_LOG_EVERY_MS (refusals repeat every tick).
    void ch_log_throttled(const std::wstring& s)
    {
        const ULONGLONG now = GetTickCount64();
        if (g_ch.log_ms != 0 && now - g_ch.log_ms < CH_LOG_EVERY_MS) return;
        g_ch.log_ms = now;
        log_line(s);
    }
}

// ---- API (declared in mb_mining.hpp, which calls it from mine_step) ----
namespace
{
    // WHAT: sets (or moves) the ship's cube through MSCore. Called every mine_step tick in SEEK/MINE, at the belt arrival, and in CHECK for an
    //       undocked ship with nothing in range. MSCore returns at once when the cube is already there (2 = unchanged).
    // WHY: the cube, its player-zone rule, the chunk cap and the native safety live in MSCore (one copy for every mod).
    struct ChTarget { int sys = 0; int64_t c[3] = {0, 0, 0}; };
    std::map<int, ChTarget> g_ch_target;   // ship id -> chunk the cube is centred on instead of the ship's own (a save-data rock the ship should load)

    void chunk_hold_target(int sid, int sys, const int64_t c[3])
    {
        ChTarget& t = g_ch_target[sid];
        t.sys = sys;
        for (int i = 0; i < 3; ++i) t.c[i] = c[i];
    }

    void chunk_hold_target_clear(int sid) { g_ch_target.erase(sid); }

    bool chunk_hold_has(int sid, unsigned bit) { const auto h = g_ch_why.find(sid); return h != g_ch_why.end() && (h->second & bit) != 0; }

    // WHAT: drops the ship's cube in MSCore and its record. Reasons (g_ch_why) and the target stay: the next update re-evaluates.
    void ch_release_cube(int sid)
    {
        const auto it = g_ch.ships.find(sid);
        if (it == g_ch.ships.end()) return;
        const ChRec rec = it->second;
        g_ch.ships.erase(it);
        const int ok = g_ms.chunk_release ? g_ms.chunk_release(CH_OWNER_BASE + sid) : 0;
        log_line(STR("CHUNKHOLD released ship=") + std::to_wstring(sid) + STR(" sys=") + std::to_wstring(rec.sys) + STR(" centre=") + ch_key_text(rec.c) +
                 STR(" msc_ok=") + std::to_wstring(ok));
    }

    // WHAT: drops the cube, the target and every reason of the ship (no-op without them).
    void ch_release_now(int sid)
    {
        g_ch_target.erase(sid);
        g_ch_why.erase(sid);
        ch_release_cube(sid);
    }

    // ---- attacker sweep cubes: ONE cube (radius 1) per owner id sweep_owner(sid, half, slot); MSCore refcounts per chunk, so a new ring is placed
    //      before the previous half is released (no flap). v[h] = owner ids placed for ring parity h.
    struct ChSweep { std::vector<int> v[2]; };
    std::map<int, ChSweep> g_ch_sweep;

    bool chunk_hold_sweep_active(int sid) { return g_ch_sweep.count(sid) != 0; }

    bool chunk_hold_usable() { std::wstring why; return !g_ch.disabled && g_compat.usable(F_CHUNKHOLD) && ms_chunk_ok(why) && g_ms.chunk_hold2; }   // same test chunk_hold_scan_ready uses for its early true (+ chunk_hold2 the sweep needs)

    void ch_sweep_release(int sid)
    {
        const auto it = g_ch_sweep.find(sid);
        if (it == g_ch_sweep.end()) return;
        for (int h = 0; h < 2; ++h) for (int o : it->second.v[h]) if (g_ms.chunk_release) g_ms.chunk_release(o);
        g_ch_sweep.erase(it);
        log_line(STR("CHUNKHOLD sweep_release ship=") + std::to_wstring(sid));
    }

    // WHAT: holds the cubes of ring k (sweep_ring_cubes over the sector box lo..hi, offsets from the centre chunk C) in system sys, then releases the other parity.
    void ch_sweep_place(int sid, int sys, const int64_t C[3], int k, const int64_t lo[3], const int64_t hi[3])
    {
        std::wstring why;
        if (g_ch.disabled || !g_compat.usable(F_CHUNKHOLD) || !ms_chunk_ok(why) || !g_ms.chunk_hold2) return;
        const auto cubes = sweep_ring_cubes(k, lo, hi);
        const int half = k & 1;
        std::vector<int> placed;
        for (size_t i = 0; i < cubes.size() && i < SWEEP_SLOTS; ++i)
        {
            const int owner = sweep_owner(sid, half, static_cast<int>(i));
            const long long c3[3] = {C[0] + cubes[i][0], C[1] + cubes[i][1], C[2] + cubes[i][2]};
            wchar_t e[256] = {0};
            const int r = g_ms.chunk_hold2(owner, sys, c3, 1, e, 256);
            if (r != 0) { placed.push_back(owner); continue; }
            const std::wstring err = e;
            if (err.find(L"disabled for this session") != std::wstring::npos || err.find(L"native") != std::wstring::npos)
            {
                g_ch.disabled = true;
                g_ch.ships.clear();
                log_line(STR("CHUNKHOLD disabled: ") + err);
                break;
            }
            ch_log_throttled(STR("CHUNKHOLD sweep ") + err + STR(" ship=") + std::to_wstring(sid));   // cap: this cube is skipped, the ring retries
        }
        ChSweep& sw = g_ch_sweep[sid];
        for (int o : sw.v[half]) if (std::find(placed.begin(), placed.end(), o) == placed.end() && g_ms.chunk_release) g_ms.chunk_release(o);   // old same-parity owners the new ring no longer uses
        sw.v[half] = placed;
        for (int o : sw.v[1 - half]) if (g_ms.chunk_release) g_ms.chunk_release(o);
        sw.v[1 - half].clear();
        log_line(STR("CHUNKHOLD sweep ship=") + std::to_wstring(sid) + STR(" ring=") + std::to_wstring(k) + STR(" cubes=") + std::to_wstring(placed.size()) +
                 STR(" held=") + std::to_wstring(g_ch.ships.size()));
    }

    // ---- manual sector scan hold: radius-1 cubes over the whole sector box, owners SCAN_OWNER_BASE+i (no ship travel)
    constexpr int SCAN_OWNER_BASE = 1200000000;
    int g_ch_scan_n = 0;

    void ch_scan_release()
    {
        const int n = g_ch_scan_n;
        for (int i = 0; i < n; ++i) if (g_ms.chunk_release) g_ms.chunk_release(SCAN_OWNER_BASE + i);
        g_ch_scan_n = 0;
        if (n) log_line(STR("CHUNKHOLD scan released"));
    }

    bool ch_scan_held() { return g_ch_scan_n > 0; }

    // WHAT: holds a cube for every offset covering the sector box (centre chunk C, half extents he). False = nothing held.
    bool ch_scan_place(int sys, const int64_t C[3], const int64_t he[3])
    {
        std::wstring why;
        if (g_ch.disabled || !g_compat.usable(F_CHUNKHOLD) || !ms_chunk_ok(why) || !g_ms.chunk_hold2) return false;
        const int64_t lo[3] = {-he[0], -he[1], -he[2]};
        const int kmax = sweep_kmax(lo, he);
        std::vector<std::array<int, 3>> offs;
        if (kmax < 1) offs.push_back({0, 0, 0});
        for (int k = 1; k <= kmax && offs.size() < 512; ++k)
            for (const auto& c : sweep_ring_cubes(k, lo, he)) { if (offs.size() >= 512) break; offs.push_back(c); }
        ch_scan_release();
        int n = 0;
        for (size_t i = 0; i < offs.size(); ++i)
        {
            const long long c3[3] = {C[0] + offs[i][0], C[1] + offs[i][1], C[2] + offs[i][2]};
            wchar_t e[256] = {0};
            if (g_ms.chunk_hold2(SCAN_OWNER_BASE + static_cast<int>(i), sys, c3, 1, e, 256) != 0) { ++n; continue; }
            const std::wstring err = e;
            for (int j = 0; j < n; ++j) if (g_ms.chunk_release) g_ms.chunk_release(SCAN_OWNER_BASE + j);
            g_ch_scan_n = 0;
            log_line(STR("CHUNKHOLD scan fail ") + err);
            if (err.find(L"disabled for this session") != std::wstring::npos || err.find(L"native") != std::wstring::npos)
            {
                g_ch.disabled = true;
                g_ch.ships.clear();
                log_line(STR("CHUNKHOLD disabled: ") + err);
            }
            return false;
        }
        g_ch_scan_n = n;
        log_line(STR("CHUNKHOLD scan placed cubes=") + std::to_wstring(n));
        return true;
    }

    void chunk_hold_update(int sid, UObject* ship, bool own_only, unsigned reason_bit)
    {
        const std::wstring sd = std::to_wstring(sid);
        if (g_ch.disabled || !g_compat.usable(F_CHUNKHOLD) || !alive(ship)) { ch_log_throttled(STR("CHUNKHOLD skip ship=") + sd + STR(": disabled/unusable/dead")); return; }
        g_ch_why[sid] |= reason_bit;
        own_only = fl_hold_own_only(own_only, g_ch_why[sid], reason_bit);   // a full cube of another reason is never downgraded
        if (ch_player_flies(ship)) { ch_release_cube(sid); ch_log_throttled(STR("CHUNKHOLD skip ship=") + sd + STR(": player flies it")); return; }
        int sys = 0;
        int64_t sch[3] = {0, 0, 0};
        if (!ship_pos(ship, sys, sch)) { ch_log_throttled(STR("CHUNKHOLD skip ship=") + sd + STR(": ship_pos unreadable sys=") + std::to_wstring(sys)); return; }
        const auto tgt = g_ch_target.find(sid);
        const bool has_tgt = tgt != g_ch_target.end();
        if (has_tgt) { sys = tgt->second.sys; for (int i = 0; i < 3; ++i) sch[i] = tgt->second.c[i]; }
        int psys = 0;
        int64_t pch[3] = {0, 0, 0};
        if (!ch_player(psys, pch)) { ch_log_throttled(STR("CHUNKHOLD skip ship=") + sd + STR(": player chunk unreadable")); return; }
        // inside the player's zone: its own streaming covers the ship. Up to CH_NEAR_CH chunks out: hold only the ship's own chunk (actor read), not the cube.
        if (!has_tgt && sys == psys && chunk_cheb(sch, pch) > CH_PLAYER_ZONE && chunk_cheb(sch, pch) <= CH_NEAR_CH && fl_hold_own_only(true, g_ch_why[sid], reason_bit)) own_only = true;
        if (!has_tgt && sys == psys && chunk_cheb(sch, pch) <= CH_PLAYER_ZONE)
        {
            if (fl_hold_drop(g_ch_why[sid], reason_bit) == 0) ch_release_cube(sid);   // only this reason: its cube goes; another reason (mine/attack/travel) keeps the hold
            return;
        }
        std::wstring why;
        if (!ms_chunk_ok(why))
        {
            if (!g_ch.warned) { g_ch.warned = true; log_line(STR("CHUNKHOLD off: ") + why); }
            return;
        }
        const int32_t c[3] = {static_cast<int32_t>(sch[0]), static_cast<int32_t>(sch[1]), static_cast<int32_t>(sch[2])};
        const auto old = g_ch.ships.find(sid);
        if (old != g_ch.ships.end() && old->second.sys == sys && old->second.c[0] == c[0] && old->second.c[1] == c[1] && old->second.c[2] == c[2] && old->second.one == own_only) return;
        if (old != g_ch.ships.end() && old->second.sys == sys)
        {
            const int64_t oc[3] = {old->second.c[0], old->second.c[1], old->second.c[2]};
            if (fl_hold_keep_cube(chunk_cheb(oc, sch), old->second.one, own_only, has_tgt)) return;   // corner jitter: the cube stands, no settle restart
        }
        const long long c3[3] = {sch[0], sch[1], sch[2]};
        wchar_t e[256] = {0};
        const int r = g_ms.chunk_hold2(CH_OWNER_BASE + sid, sys, c3, own_only ? 0 : 1, e, 256);
        const std::wstring err = e;
        if (r == 0)
        {
            if (err.rfind(L"cap:", 0) == 0) { ch_log_throttled(STR("CHUNKHOLD ") + err + STR(" ship=") + sd + STR(" (kept, retry next tick)")); return; }   // MSCore keeps the ship's old cube
            if (err.find(L"disabled for this session") != std::wstring::npos || err.find(L"native") != std::wstring::npos)
            {
                g_ch.disabled = true;
                g_ch.ships.clear();
                log_line(STR("CHUNKHOLD disabled: ") + err);
                return;
            }
            ch_log_throttled(STR("CHUNKHOLD ") + err);
            return;
        }
        // 1 = set (or moved), 2 = unchanged: keep the record; a set starts the settle timer and the forced passes
        ChRec rec;
        rec.sys = sys;
        rec.one = own_only;
        for (int i = 0; i < 3; ++i) rec.c[i] = c[i];
        const ULONGLONG now = GetTickCount64();
        const bool same_centre = old != g_ch.ships.end() && old->second.sys == sys && old->second.c[0] == c[0] && old->second.c[1] == c[1] && old->second.c[2] == c[2];
        if (same_centre)
        {   // grow (own -> cube) or shrink (cube -> own) on the same centre: the own chunk stays loaded, so its settle timer and passes stand; only a grow restarts the cube timer
            rec.set_ms = fl_keep_settle(true, old->second.set_ms, now);
            rec.forced[0] = old->second.forced[0];
            rec.forced[1] = old->second.forced[1];
            rec.cube_ms = (old->second.one && !own_only) ? now : old->second.cube_ms;
        }
        else
        {
            if (r == 1) rec.set_ms = now;
            else if (old != g_ch.ships.end()) { rec.set_ms = old->second.set_ms; rec.forced[0] = old->second.forced[0]; rec.forced[1] = old->second.forced[1]; }   // unchanged: the settle timer and the passes of the earlier set stand
            else rec.forced[0] = rec.forced[1] = true;   // unchanged but not known here: no passes
            rec.cube_ms = r == 1 ? now : (old != g_ch.ships.end() ? old->second.cube_ms : 0);
        }
        g_ch.ships[sid] = rec;
    }

    // WHAT: drops one reason (bit) of the ship's hold. The cube (and the target) go with the last reason; MSCore clears its chunks no other ship holds.
    void chunk_hold_drop(int sid, unsigned bit)
    {
        const auto it = g_ch_why.find(sid);
        const unsigned before = it == g_ch_why.end() ? 0u : it->second;
        const unsigned after = fl_hold_drop(before, bit);
        if (fl_hold_last(after)) { ch_release_now(sid); return; }
        it->second = after;   // not last: the cube stays for the other reasons
    }

    // WHAT: drops the mining reason. Mining call sites use this (no-op without a hold).
    void chunk_hold_release(int sid) { chunk_hold_drop(sid, CHR_MINE); }

    // WHAT: forced rock passes. 1 s and 3 s after a set the rock list is refreshed at once (FindAllOf over the fallback class), so the rocks
    //       of the new cube are in the list before the belt counters start. Called every mine_step tick.
    void chunk_hold_tick(int sid)
    {
        const auto it = g_ch.ships.find(sid);
        if (it == g_ch.ships.end()) return;
        ChRec& r = it->second;
        const ULONGLONG age = GetTickCount64() - r.set_ms;
        for (int i = 0; i < 2; ++i)
        {
            if (r.forced[i] || age < CH_FORCE_MS[i]) continue;
            r.forced[i] = true;
            rock_fallback_request();
            g_rock_fb_pass_ms = 0;   // the next rock_list_ensure runs the FindAllOf pass now
            rock_list_ensure();
        }
    }

    bool chunk_hold_has(int sid) { return g_ch.ships.find(sid) != g_ch.ships.end(); }

    // WHAT: true while the ship's cube was set less than CH_SETTLE_MS ago. The belt counters (CHECK empty_t, SEEK rng_t) do not count then.
    bool chunk_hold_settling(int sid)
    {
        const auto it = g_ch.ships.find(sid);
        return it != g_ch.ships.end() && GetTickCount64() - it->second.set_ms < CH_SETTLE_MS;
    }

    // WHAT: true when a sector scan for this ship may count: the hold exists and has settled, or the ship is inside the player zone (own streaming
    //       covers it), or holds are impossible (nothing to wait for). false = the chunk may not be streamed yet, an empty scan proves nothing.
    //       Unlike chunk_hold_settling, a ship with NO hold entry is not ready (needs the game, not unit-testable).
    bool chunk_hold_scan_ready(int sid, UObject* ship, bool want_cube)
    {
        std::wstring why;
        if (g_ch.disabled || !g_compat.usable(F_CHUNKHOLD) || !ms_chunk_ok(why)) return true;
        const auto it = g_ch.ships.find(sid);
        if (it != g_ch.ships.end()) { const ULONGLONG now = GetTickCount64(); return fl_scan_ready(true, it->second.one, want_cube, now - it->second.set_ms, now - it->second.cube_ms, CH_SETTLE_MS); }
        int sys = 0, psys = 0; int64_t sch[3] = {0, 0, 0}, pch[3] = {0, 0, 0};
        if (!ship_pos(ship, sys, sch) || !ch_player(psys, pch)) return false;
        return sys == psys && chunk_cheb(sch, pch) <= CH_PLAYER_ZONE;
    }

    // WHAT: drops the mining reason of every ship not in sids (mining list changed). Attacker and travel reasons stay.
    void chunk_hold_keep_only(const std::vector<int>& sids)
    {
        std::vector<int> ids;
        for (const auto& p : g_ch_why) ids.push_back(p.first);
        for (int sid : ids) if (std::find(sids.begin(), sids.end(), sid) == sids.end()) chunk_hold_drop(sid, CHR_MINE);
        std::vector<int> sw;
        for (const auto& p : g_ch_sweep) sw.push_back(p.first);
        for (int sid : sw) if (!alive(find_by_id(STR("DMSPlayerShipObject"), sid))) ch_sweep_release(sid);   // ship lost (an attacker's sweep outlives the mining list)
    }

    // WHAT: releases every hold of this mod. Dev Menu "Release all chunk holds", game exit, mod unload. MSCore releases only the owners given here.
    void chunk_hold_release_all()
    {
        ch_scan_release();
        std::set<int> sids;
        for (const auto& p : g_ch.ships) sids.insert(p.first);
        for (const auto& p : g_ch_why) sids.insert(p.first);
        for (int sid : sids) ch_release_now(sid);
        while (!g_ch_sweep.empty()) ch_sweep_release(g_ch_sweep.begin()->first);
        g_ch_why.clear();
        log_line(STR("CHUNKHOLD release_all ships=") + std::to_wstring(sids.size()));
    }

    // WHAT: Refresh chunks (Combat page button). Releases every cube in MSCore and forgets the records; the reasons (g_ch_why) and targets stay,
    //       so the next mine/attack tick or the 1 s sweep sets the cubes again (travel holds are re-set by the sweep).
    void chunk_hold_refresh()
    {
        std::set<int> sids;
        for (const auto& p : g_ch.ships) sids.insert(p.first);
        for (int sid : sids) ch_release_cube(sid);
        while (!g_ch_sweep.empty()) ch_sweep_release(g_ch_sweep.begin()->first);
        log_line(STR("CHUNKHOLD refresh ships=") + std::to_wstring(sids.size()) + STR(" (reasons kept, holds re-set on the next tick)"));
    }

    // WHAT: ChunkStats.txt "chunks|owners|ships" for the Combat page counter. chunks/owners from MSCore (MSCore_chunk_stats, API 28), ships = cubes
    //       this mod holds. "-" for chunks/owners when MSCore is too old or the export fails. Written only when the text changed (called by the 1 s sweep).
    void chunk_stats_write()
    {
        const std::string ships = std::to_string(g_ch.ships.size());
        std::string line = "-|-|" + ships;
        int c = 0, o = 0;
        if (g_ms.chunk_stats && g_ms.chunk_stats(&c, &o) == 1) line = std::to_string(c) + "|" + std::to_string(o) + "|" + ships;
        static std::string last;
        if (line == last) return;
        last = line;
        try { write_atomic(get_dll_dir() / "ChunkStats.txt", line + "\n"); } catch (...) {}
    }

    // ---- travel holds (real warps) ----
    // WHAT: ship alive, undocked and not flown by the player: the only state in which a travel hold may stand.
    bool ch_travel_ok(UObject* ship) { return alive(ship) && !ship_docked(ship) && !ch_player_flies(ship); }

    bool ch_has_travel(int sid)
    {
        const auto it = g_ch_why.find(sid);
        return it != g_ch_why.end() && (it->second & CHR_TRAVEL) != 0;
    }

    // WHAT: drops the travel reason of a ship and logs the release (one line per transition).
    void ch_travel_drop(int sid)
    {
        if (!ch_has_travel(sid)) return;
        chunk_hold_drop(sid, CHR_TRAVEL);
        log_line(STR("CHUNKHOLD travel released ship=") + std::to_wstring(sid));
    }

    // WHAT: 1 s pass. (a) every active real warp (g_wrs) holds its destination cube, so the chunks exist on arrival. (b) a travel-held ship
    //       outside any warp keeps its own chunk. (c) a dead, docked or player-flown ship drops the travel reason. (d) safety: a cube whose ship
    //       is dead/docked/piloted, or with no reason left, is released; empty reason masks are erased.
    // WHY: the warp run is per ship in g_wrs; the hold must already be there when the ship lands (mb_testcmd.hpp calls this per cmd tick).
    void chunk_hold_sweep(double dt)
    {
        g_ch_sweep_acc += dt;
        if (g_ch_sweep_acc < 1.0) return;
        g_ch_sweep_acc = 0.0;
        static std::set<int> warping;   // ships whose warp run was active at the last pass (arrival = leaves this set)
        std::vector<int> wr_ids;
        for (const auto& p : g_wrs) wr_ids.push_back(p.first);
        // (a)
        for (int sid : wr_ids)
        {
            const auto wi = g_wrs.find(sid);
            UObject* ship = find_by_id(STR("DMSPlayerShipObject"), sid);
            if (wi == g_wrs.end() || !ch_travel_ok(ship)) continue;
            const bool was = ch_has_travel(sid);
            chunk_hold_target(sid, wi->second.sys, wi->second.ch);
            chunk_hold_update(sid, ship, false, CHR_TRAVEL);
            if (!was && ch_has_travel(sid))
                log_line(STR("CHUNKHOLD travel set ship=") + std::to_wstring(sid) + STR(" dest sys=") + std::to_wstring(wi->second.sys) + STR(" centre=") + trio_text(wi->second.ch));
            warping.insert(sid);
        }
        // (b) and (c)
        std::vector<int> why_ids;
        for (const auto& p : g_ch_why) if (p.second & CHR_TRAVEL) why_ids.push_back(p.first);
        for (int sid : why_ids)
        {
            UObject* ship = find_by_id(STR("DMSPlayerShipObject"), sid);
            if (!ch_travel_ok(ship)) { ch_travel_drop(sid); warping.erase(sid); continue; }
            if (g_wrs.count(sid) != 0) continue;   // (a) holds the destination
            if (fl_hold_drop(g_ch_why[sid], CHR_TRAVEL) != 0) { warping.erase(sid); ch_travel_drop(sid); continue; }   // another reason (mine/attack) owns the hold: drop travel, keep the cube
            if (warping.erase(sid) != 0) log_line(STR("CHUNKHOLD travel arrived ship=") + std::to_wstring(sid) + STR(" own chunk held"));
            chunk_hold_target_clear(sid);
            chunk_hold_update(sid, ship, true, CHR_TRAVEL);
        }
        // (d)
        std::vector<int> cubes;
        for (const auto& p : g_ch.ships) cubes.push_back(p.first);
        for (int sid : cubes)
        {
            const auto wi = g_ch_why.find(sid);
            const unsigned m = wi == g_ch_why.end() ? 0u : wi->second;
            if (!ch_travel_ok(find_by_id(STR("DMSPlayerShipObject"), sid)) || m == 0) ch_release_now(sid);
        }
        std::vector<int> swp;
        for (const auto& p : g_ch_sweep) swp.push_back(p.first);
        for (int sid : swp) if (!ch_travel_ok(find_by_id(STR("DMSPlayerShipObject"), sid))) ch_sweep_release(sid);
        for (auto it = g_ch_why.begin(); it != g_ch_why.end();) it = it->second == 0 ? g_ch_why.erase(it) : std::next(it);
        chunk_stats_write();
    }
}
