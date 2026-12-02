// mb_shipcfg_apply.hpp
// WHAT: ss_apply = overlays the FleetShips.json values (ship -> group -> role -> global) onto one ship's Config (fuel, dock keys).
// DEPENDS ON: mb_logic.hpp (Config, SETTING_BOUNDS) - included at the END of mb_logic.hpp. USED BY: eff_cfg.
#pragma once
namespace
{
    // number key -> out, clamped to the named SETTING_BOUNDS entry. false = absent or wrong type (inherit).
    inline bool ss_num(const SsDoc& d, int sid, const std::string& g, const std::string& r, const std::string& key, const char* bound, int& out)
    {
        const SsVal* v = ss_find(d, sid, g, r, key);
        if (!v || v->t != 'n') return false;
        double o = v->n;
        if (const SettingBound* b = find_setting_bound(bound)) clamp_setting(*b, v->n, o);
        out = static_cast<int>(o);
        return true;
    }
    inline bool ss_flag(const SsDoc& d, int sid, const std::string& g, const std::string& r, const std::string& key, bool& out)
    {
        const SsVal* v = ss_find(d, sid, g, r, key);
        if (!v || v->t != 'b') return false;
        out = v->n != 0;
        return true;
    }
    inline int ss_thruster(const SsDoc& d, int sid, const std::string& g, const std::string& r)
    { const SsVal* v = ss_find(d, sid, g, r, "fuel.thruster"); if (!v || v->t != 's') return 0; return v->s == "h2" ? 1 : v->s == "d2" ? 2 : 0; }
    inline int ss_thruster_veto(int choice) { return choice == 1 ? (1 << 2) : choice == 2 ? (1 << 0) : 0; }
    inline int ss_fuel_veto(const SsDoc& d, int sid, const std::string& g, const std::string& r)
    {
        static const char* const KEY[N_FUEL] = {"fuel.h2.on", "fuel.warp.on", "fuel.d2.on"};
        int veto = ss_thruster_veto(ss_thruster(d, sid, g, r));
        for (int i = 0; i < N_FUEL; ++i) { const SsVal* v = ss_find(d, sid, g, r, KEY[i]); if (v && v->t == 'b' && v->n == 0) veto |= 1 << i; }
        return veto;
    }
    void ss_apply(Config& c, const SsDoc& d, int sid, const std::string& g, const std::string& r)
    {
        { const int ch = ss_thruster(d, sid, g, r); if (ch == 1) { c.fuel[0].on = 1; c.fuel[2].on = 0; } if (ch == 2) { c.fuel[2].on = 1; c.fuel[0].on = 0; } }
        static const char* P[N_FUEL] = {"fuel.h2", "fuel.warp", "fuel.d2"};
        for (int i = 0; i < N_FUEL; ++i)
        {
            const std::string p = P[i], k = std::string("fuel_") + FUEL_KEY[i];
            bool b = false; int n = 0, touched = 0;
            if (ss_flag(d, sid, g, r, p + ".on", b)) c.fuel[i].on = b ? 1 : 0;
            if (ss_num(d, sid, g, r, p + ".below", (k + "_threshold").c_str(), n)) { c.fuel[i].threshold = n; touched = 1; }
            if (ss_num(d, sid, g, r, p + ".upto", (k + "_amount").c_str(), n)) { c.fuel[i].amount = n; touched = 1; }
            if (touched) c.fuel[i].amount = fuel_amount_floor(c.fuel[i].amount, c.fuel[i].threshold);
        }
        bool b = false; int n = 0;
        if (ss_flag(d, sid, g, r, "dock.repair", b)) c.fleet_repair_on_refuel = b;
        if (ss_num(d, sid, g, r, "dock.hold_limit", "dock_hold_limit", n)) c.dock_hold_limit = n;
        if (ss_num(d, sid, g, r, "dock.wait", "wait_seconds", n)) c.wait_seconds = n;
        {   // per-ship refuel / park dock (numeric id string); unknown, stale or empty id = ignored
            auto known = [&c](int id) {
                auto in = [id](const std::vector<int>& v) { return std::find(v.begin(), v.end(), id) != v.end(); };
                if (in(c.refuel_docks) || in(c.park_docks) || in(c.misc_docks)) return true;
                for (const auto& v : c.ore_docks) if (in(v)) return true;
                return false;
            };
            const std::string rs = ss_str(d, sid, g, r, "dock.refuel", ""), ps = ss_str(d, sid, g, r, "dock.park", "");
            const int rid = std::atoi(rs.c_str()), pid = std::atoi(ps.c_str());
            const bool kr = rid > 0 && known(rid), kp = pid > 0 && known(pid);   // both judged on the unmodified lists
            if (kr) { c.refuel_docks = { rid }; c.refuel_dock_id = rid; c.refuel_dock_name.clear(); }
            if (kp) c.park_docks = { pid };
        }
        if (ss_num(d,sid,g,r,"move.warp_trip_km","warp_trip_km",n)) c.warp_trip_km = n;
        if (ss_num(d,sid,g,r,"combat.retreat_hull","esc_retreat_hull_pct",n)) c.esc_retreat_hull_pct = n;
        if (ss_flag(d,sid,g,r,"combat.fight",b)) c.escort_fight = b ? 1 : 0;
        if (ss_flag(d,sid,g,r,"combat.flee",b)) c.flee_on_target = b ? 1 : 0;
        if (ss_flag(d,sid,g,r,"combat.big_avoid",b)) c.atk_big_enable = b ? 1 : 0;
        n = ss_int(d,sid,g,r,"mine.radius",-1,0,100000); if (n >= 0) c.radius = n == 0 ? "0" : std::to_string(n) + "km";
        n = ss_int(d,sid,g,r,"mine.mdist",-1,1,5000);    if (n >= 0) c.mining_distance = std::to_string(n) + "m";
        n = ss_int(d,sid,g,r,"mine.wrange",-1,1,100000); if (n >= 0) c.warp_range = std::to_string(n) + "km";
        {   const std::string bl = ss_str(d,sid,g,r,"mine.belt","");
            if (bl == "auto" || bl == "none" || (!bl.empty() && bl.find_first_not_of("0123456789") == std::string::npos)) c.belt = bl; }
        {   const std::string md = ss_str(d,sid,g,r,"mine.docks","");   // Manual dock mode: csv of dock ids
            if (!md.empty()) c.manual_docks = dock_list(md); }
        if (ss_flag(d,sid,g,r,"mine.jolly",b)) c.jolly = b;
    }
    inline bool ss_autostart_load(const SsDoc& d, bool cfg_def) { return ss_bool(d, -1, "", "", "gen.autostart_load", cfg_def); }
    inline bool ss_autostart_ship(const SsDoc& d, int sid, const std::string& g, const std::string& r, bool cfg_def) { return ss_bool(d, sid, g, r, "gen.autostart_load", cfg_def); }
    inline bool ss_warp_on(int sid){ if (ss_empty(g_ss)) return true; const SsVal* v = ss_find(g_ss, sid, ss_group_of(sid), ss_role_of(sid), "move.allow_warp"); return !(v && v->t=='b' && v->n==0); }
}
