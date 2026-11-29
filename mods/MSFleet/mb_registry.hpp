// FILE: mods/MSFleet/mb_registry.hpp
// WHAT: thin client of the MSCore rock registry service (API 16, MSCore 0.8.15). The table, the seed, the disk cache (Mods\MSCore\rockreg) and
//       the queries live in MSCore; this file only calls the exports (g_ms.rockreg_*, mb_mscore.hpp), converts rows to RegRock and keeps the
//       dev commands. No game names or offsets here.
// FEED: reg_feed(2, ships, targets) from registry_frame (mb_testcmd.hpp) every ~0.25 s. Owner id 2 = Fleet (1 = standalone mining mod).
// UNAVAILABLE: an export missing (MSCore too old) or a -2 (module off) logs ONE line 'rock registry needs MSCore 0.8.15 (API 16)'; the queries
//       then return nothing and reg_state() reports world_ok = false, so mining and escort wait.
// UNITS: metres (see mb_registry_logic.hpp). Game thread only (static scratch vectors).
// USED BY: mb_mining.hpp, mb_bubble.hpp, mb_steer.hpp, mb_escort.hpp, mb_testcmd.hpp (registry_frame), mb_devcmd.hpp (registry_dev).
// INCLUDE ORDER: after mb_rocks.hpp (act_frame, sys_id, find_by_id), before mb_steer.hpp.
// DEV CMDS: reg_dump, reg_query:<ship>:<radius_m>, reg_check:<ship>[:<n>] (registry_dev); MSCore writes the report files to Mods\MSCore\rockreg.
#pragma once

#include "mb_registry_logic.hpp"

#include <cstdlib>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace
{
    constexpr ULONGLONG REG_SYS_MS = 2000;              // mining ship system check period (sys_id)
    constexpr size_t REG_CHECK_DEF_N = 30;              // reg_check rows when n is not given
    constexpr size_t REG_CHECK_MAX_N = 100;             // reg_check cap

    int sys_id(UObject* o);   // mb_warp.hpp (defined later)

    // WHAT: registry state from MSCore_rockreg_state. All false / 0 when the registry is unavailable.
    struct RegState { bool world_ok = false, world_wait = false, seeding = false, near_done = false; long long rocks = 0, alive = 0; uint64_t version = 0; };

    // WHAT: logs the "too old" line once.
    void reg_unavail()
    {
        static bool logged = false;
        if (logged) return;
        logged = true;
        log_line(STR("rock registry needs MSCore 0.8.15 (API 16)"));
    }

    // WHAT: true while the last registry call failed (any negative result). reg_state() then reports world_ok = false (fail closed).
    bool g_reg_failing = false;

    // WHAT: result check. >= 0 ok. -2 (module off or MSCore starting) logs once, keeps retrying. Any other negative logs once per code. All set the failing flag.
    bool reg_res_ok(int r)
    {
        if (r >= 0) { g_reg_failing = false; return true; }
        g_reg_failing = true;
        static std::set<int> logged;
        if (logged.insert(r).second)
            log_line(r == -2 ? std::wstring(STR("rock registry not ready (MSCore rockreg off or starting)"))
                             : STR("rock registry call failed, code ") + std::to_wstring(r));
        return false;
    }

    // WHAT: true when MSCore is loaded with API >= 16 and every registry export resolved. Cached once resolved; while unresolved re-checked every 10 s (logs once).
    bool reg_ok()
    {
        static bool resolved = false;
        static ULONGLONG last = 0;
        if (resolved) return true;
        const ULONGLONG now = GetTickCount64();
        if (last != 0 && now - last < 10000) return false;
        last = now;
        std::wstring why;
        if (!ms_load(why) || g_ms.api() < 16 || !g_ms.rockreg_feed || !g_ms.rockreg_state || !g_ms.rockreg_get || !g_ms.rockreg_box ||
            !g_ms.rockreg_seg || !g_ms.rockreg_nearest_n || !g_ms.rockreg_nearest_surface || !g_ms.rockreg_report)
        {
            reg_unavail();
            return false;
        }
        resolved = true;
        return true;
    }

    RegRock reg_conv(const MsRegRock& m)
    {
        RegRock r;
        r.id = m.id;
        r.sys = m.sys;
        r.alive = (m.flags & 1) != 0;
        r.rad_known = (m.flags & 2) != 0;
        std::copy(m.c, m.c + 3, r.c);
        r.rad_m = m.rad_m;
        return r;
    }

    // WHAT: runs call(MsRegRock* out, int max) (box / seg style: returns the total) into out; grows the buffer once when the total is bigger.
    template <class F>
    bool reg_rows(F call, std::vector<RegRock>& out)
    {
        static std::vector<MsRegRock> raw(64);   // first call buffer; one bigger retry when the total is larger
        out.clear();
        int n = call(raw.data(), static_cast<int>(raw.size()));
        if (!reg_res_ok(n)) return false;
        if (n > static_cast<int>(raw.size()))
        {
            raw.resize(static_cast<size_t>(n));
            n = call(raw.data(), static_cast<int>(raw.size()));
            if (!reg_res_ok(n)) return false;
        }
        n = std::min(n, static_cast<int>(raw.size()));
        for (int i = 0; i < n; ++i) out.push_back(reg_conv(raw[static_cast<size_t>(i)]));
        return true;
    }

    // WHAT: rock by id (dead rocks too: check alive). false when unknown or the registry is unavailable.
    bool reg_get(int id, RegRock& out)
    {
        if (!reg_ok()) return false;
        MsRegRock m{};
        const int r = g_ms.rockreg_get(id, &m);
        if (!reg_res_ok(r) || r == 0) return false;
        out = reg_conv(m);
        return true;
    }

    // WHAT: alive rocks of system sys inside the box lo..hi (m). out is cleared. false when unavailable.
    bool reg_box(int sys, const double lo[3], const double hi[3], std::vector<RegRock>& out)
    {
        out.clear();
        if (!reg_ok()) return false;
        return reg_rows([&](MsRegRock* o, int mx) { return g_ms.rockreg_box(sys, lo, hi, o, mx); }, out);
    }

    // WHAT: alive rocks of system sys whose centre is within margin_m of the segment a->b (m).
    bool reg_seg(int sys, const double a[3], const double b[3], double margin_m, std::vector<RegRock>& out)
    {
        out.clear();
        if (!reg_ok()) return false;
        return reg_rows([&](MsRegRock* o, int mx) { return g_ms.rockreg_seg(sys, a, b, margin_m, o, mx); }, out);
    }

    // WHAT: up to n alive rocks of system sys holding ore item (nullptr = any) nearest to p within max_m, nearest first, skipping skip ids. out = (centre distance m, rock).
    bool reg_nearest_n(int sys, UObject* item, const double p[3], const std::set<int>* skip, double max_m, size_t n, std::vector<std::pair<double, RegRock>>& out)
    {
        static std::vector<MsRegRock> raw;
        static std::vector<double> dist;
        static std::vector<int> ids;
        out.clear();
        if (!reg_ok() || n == 0) return false;
        raw.resize(n);
        dist.resize(n);
        ids.assign(skip ? skip->begin() : std::set<int>::const_iterator(), skip ? skip->end() : std::set<int>::const_iterator());
        const int r = g_ms.rockreg_nearest_n(sys, static_cast<void*>(item), p, ids.empty() ? nullptr : ids.data(), static_cast<int>(ids.size()), max_m,
                                              static_cast<int>(n), raw.data(), dist.data());
        if (!reg_res_ok(r)) return false;
        for (int i = 0; i < r && i < static_cast<int>(n); ++i) out.push_back({dist[static_cast<size_t>(i)], reg_conv(raw[static_cast<size_t>(i)])});
        return true;
    }

    // WHAT: rock of system sys with the smallest surface distance to p (an unread radius counts as REG_RAD_UNKNOWN_M); skip_id > 0 left out. surf = that distance. false = none.
    bool reg_nearest_surface(int sys, const double p[3], int skip_id, double& surf, RegRock& out)
    {
        if (!reg_ok()) return false;
        MsRegRock m{};
        double s = 0.0;
        const int r = g_ms.rockreg_nearest_surface(sys, p, skip_id, REG_RAD_UNKNOWN_M, &m, &s);
        if (!reg_res_ok(r) || r == 0) return false;
        surf = s;
        out = reg_conv(m);
        return true;
    }

    // WHAT: registry state. All false / 0 when the registry is unavailable (mining and escort then wait, see mining_world_ready).
    RegState reg_state()
    {
        RegState s;
        if (!reg_ok()) return s;
        const bool was_failing = g_reg_failing;   // a failing query keeps the world closed until a call succeeds again
        MsRegState m{};
        if (!reg_res_ok(g_ms.rockreg_state(&m))) return s;
        s.world_ok = m.world_ok != 0 && !was_failing;
        s.world_wait = m.world_wait != 0;
        s.seeding = m.seeding != 0;
        s.near_done = m.near_done != 0;
        s.rocks = m.rocks;
        s.alive = m.alive;
        s.version = m.version;
        return s;
    }

    // WHAT: feeds the registry (owner 2 = Fleet): ships (position m, optional approach segment) and the rock ids they target. Call every ~0.25 s.
    void reg_feed(int owner, const std::vector<MsRegShip>& ships, const std::vector<int>& targets)
    {
        if (!reg_ok()) return;
        reg_res_ok(g_ms.rockreg_feed(owner, ships.empty() ? nullptr : ships.data(), static_cast<int>(ships.size()),
                                     targets.empty() ? nullptr : targets.data(), static_cast<int>(targets.size())));
    }

    // WHAT: "reg_check:<ship>" or "reg_check:<ship>:<n>" -> sid and n (default 30, capped at 100). false when the ship id is not positive or n is not a positive whole number.
    inline bool reg_check_parse(const std::string& cmd, int& sid, size_t& n)
    {
        const std::string pre = "reg_check:";
        if (cmd.rfind(pre, 0) != 0) return false;
        std::vector<std::string> p;
        for (size_t st = pre.size();;)
        {
            const size_t c = cmd.find(':', st);
            p.push_back(cmd.substr(st, c == std::string::npos ? std::string::npos : c - st));
            if (c == std::string::npos) break;
            st = c + 1;
        }
        if (p.empty() || p.size() > 2) return false;
        if (p[0].empty() || p[0].find_first_not_of("0123456789") != std::string::npos) return false;
        sid = std::atoi(p[0].c_str());
        if (sid <= 0) return false;
        n = REG_CHECK_DEF_N;
        if (p.size() == 2)
        {
            if (p[1].empty() || p[1].find_first_not_of("0123456789") != std::string::npos) return false;
            n = static_cast<size_t>(std::strtoull(p[1].c_str(), nullptr, 10));
            if (n == 0) return false;
            n = std::min(n, REG_CHECK_MAX_N);
        }
        return true;
    }

    // WHAT: a ship's centre (m), system and ok flag (run under seh_run). ok = false when the ship or its frame is unreadable.
    struct RegShipPos { int sid = 0; int sys = 0; double p[3] = {0, 0, 0}; bool ok = false; };
    void reg_ship_pos_fn(void* p)
    {
        auto* x = static_cast<RegShipPos*>(p);
        const std::wstring cls = ms_ship_cls();
        if (cls.empty()) return;
        UObject* ship = find_by_id(cls.c_str(), x->sid);
        ActFrame f;
        if (!alive(ship) || !act_frame(ship, f)) return;
        x->sys = sys_id(ship);
        for (int k = 0; k < 3; ++k) x->p[k] = f.loc[k] / MV_UU_PER_M;
        x->ok = x->sys > 0;
    }

    // WHAT: dev commands. 'reg_dump' (dump around the ship), 'reg_query:<ship>:<radius_m>', 'reg_check:<ship>[:<n>]': MSCore writes the report file
    //       (Mods\MSCore\rockreg) and returns the one-line text.
    std::wstring registry_dev(int sid, const std::string& cmd)
    {
        if (!reg_ok()) return STR("error: rock registry needs MSCore 0.8.15 (API 16)");
        int kind = 0;
        int ship = sid;
        double arg = 0.0;
        if (cmd == "reg_dump") kind = 0;
        else if (cmd.rfind("reg_check:", 0) == 0)
        {
            size_t rn = 0;
            if (!reg_check_parse(cmd, ship, rn)) return STR("error: usage reg_check:<ship>[:<n>] (n 1..100, default 30)");
            kind = 2;
            arg = static_cast<double>(rn);
        }
        else
        {   // reg_query:<ship>:<radius_m>
            const size_t c1 = cmd.find(':');
            const size_t c2 = c1 == std::string::npos ? std::string::npos : cmd.find(':', c1 + 1);
            if (c2 == std::string::npos) return STR("error: usage reg_query:<ship>:<radius_m>");
            ship = std::atoi(cmd.substr(c1 + 1, c2 - c1 - 1).c_str());
            arg = std::atof(cmd.substr(c2 + 1).c_str());
            if (arg <= 0.0) return STR("error: radius must be > 0");
            kind = 1;
        }
        RegShipPos sp;
        sp.sid = ship;
        if (!seh_run(reg_ship_pos_fn, &sp)) return STR("error: probe fault ") + seh_describe(g_seh);
        if (!sp.ok) return STR("error: ship unreadable");
        wchar_t out[512] = {};
        const int r = g_ms.rockreg_report(kind, sp.sys, sp.p, arg, out, static_cast<int>(sizeof(out) / sizeof(out[0])));
        if (!reg_res_ok(r)) return STR("error: rock registry module off");
        return std::wstring(out);
    }
}
