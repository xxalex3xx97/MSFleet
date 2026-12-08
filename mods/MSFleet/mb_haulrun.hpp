// FILE: mods/MSFleet/mb_haulrun.hpp
// WHAT: FleetHaul runtime (slice E3b). FleetHaulGroups.txt lists haul groups; the leader (first live id) runs its route (FleetHaulRoute.txt for rid 0, FleetHaulRoute_<rid>.txt else) step by step: dock steps via dock jobs, park, refuel, wait with a first condition. Followers escort the leader (FleetEscort lines written by hl_convoy_text).
// WHY: one step per tick like the escort; parsing is pure in mb_haul.hpp, this file is the glue to dock jobs and the escort.
// DEPENDS ON: mb_haul.hpp (HlStep, HlCond, HlGroup, hl_parse_groups, hl_parse_route, hl_next, hl_leader, hl_cmp), mb_attackrun.hpp (atk_read), mb_escort.hpp (g_esc_paused, esc_mining_busy, act_dock), mb_dockjob.hpp (job_start, g_jobs, g_job_res, ok_res), mb_cmdstate.hpp (g_dock_pick, g_dock_plain), mb_shipctl.hpp (is_piloted), mb_mscore.hpp (ms_hull), mb_registry.hpp (reg_state), mb_registry_logic.hpp (mining_world_ready).
// USED BY: dllmain.cpp (include), mb_testcmd.hpp (haul_tick from cmd_tick, hl_pause from act_stop), mb_escort.hpp (hl_convoy_text from esc_sync_file).
// GAME FACTS: none. Ship and dock ids are save object ids; every read goes through find_by_id / MSCore.
#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "mb_haul.hpp"

namespace
{
    std::wstring act_dock_to(int sid, const std::string& cmd, int seq);   // mb_testcmd.hpp
    std::wstring act_park(int sid, int seq);                              // mb_testcmd.hpp

    enum HlPh { HP_NEXT, HP_COND, HP_ACT, HP_RUN, HP_HOLD, HP_DONE };
    struct HlRoute { std::string text; std::vector<HlStep> steps; bool rep = false; };
    struct HlRun { HlGroup g; int leader = -1; int idx = -1; int ph = HP_NEXT; double t = 0, cool = 0; int tries = 0; std::string note; bool unsup = false; };
    std::map<int, HlRun> g_hlr;                 // rid -> running group
    std::map<int, HlRoute> g_hl_routes;         // rid -> last route text and its steps
    std::string g_hl_conv;                      // FleetEscort lines of the haul convoys (hl_convoy_text)
    double g_hl_acc = 1e9;                      // seconds since the last group/route file read

    std::string hl_convoy_text() { return g_hl_conv; }

    void hl_log(int rid, const std::string& s) { log_line(STR("PROBE HAUL rid=") + std::to_wstring(rid) + STR(" ") + widen(s)); }
    bool hl_alive(int sid) { return alive(find_by_id(STR("DMSPlayerShipObject"), sid)); }
    std::string hl_route_name(int rid) { return rid == 0 ? std::string("haulRoute") : "haulRoute_" + std::to_string(rid); }   // store section of a convoy's route

    // WHAT: emergency stop of a leader: its route stops too (escort pause). Called from act_stop.
    void hl_pause(int sid)
    {
        for (const auto& kv : g_hlr)
            if (kv.second.leader == sid) { g_esc_paused.insert(sid); hl_log(kv.first, "leader paused (stop): press Start to resume"); }
    }

    // WHAT: every 2 s: re-read groups and routes, follow leader changes, rebuild the convoy escort lines.
    void hl_sync(double dt)
    {
        g_hl_acc += dt;
        if (g_hl_acc < 2.0) return;
        g_hl_acc = 0.0;
        if (!uc_ready()) return;   // id-keyed data: wait until the save's key is known
        std::vector<HlGroup> gs;
        hl_parse_groups(atk_read("haulGroups"), gs);
        std::set<int> live;
        for (const HlGroup& g : gs) live.insert(g.rid);
        for (auto it = g_hlr.begin(); it != g_hlr.end();) { if (!live.count(it->first)) it = g_hlr.erase(it); else ++it; }

        std::string conv;
        for (const HlGroup& g : gs) {
            HlRun& r = g_hlr[g.rid];
            r.g = g;
            std::set<int> al;
            for (int id : g.ids) if (hl_alive(id)) al.insert(id);
            const int nl = hl_leader(g.ids, al);
            if (nl != r.leader) {
                r.leader = nl; r.tries = 0; r.cool = 0;
                if (r.idx >= 0) r.ph = HP_COND;   // new leader redoes the current step
                hl_log(g.rid, "leader now " + std::to_string(nl));
            }

            const std::string rt = atk_read(hl_route_name(g.rid).c_str());
            HlRoute& R = g_hl_routes[g.rid];
            if (rt != R.text) {
                R.text = rt;
                std::vector<std::string> msgs;
                hl_parse_route(rt, R.steps, R.rep, &msgs);
                if (r.idx >= (int)R.steps.size() || r.ph == HP_DONE) { r.idx = -1; r.ph = HP_NEXT; }   // a finished route restarts when edited
                for (const std::string& m : msgs) hl_log(g.rid, m);
                hl_log(g.rid, "route steps=" + std::to_string(R.steps.size()));
            }

            std::string csv;
            for (int id : g.ids) if (id != nl && al.count(id)) { if (!csv.empty()) csv += ","; csv += std::to_string(id); }
            if (nl > 0 && !csv.empty())
                conv += std::to_string(nl) + "|" + std::to_string((int)g.spacing_m) + "|column|" + csv + "|stay\n";
        }
        g_hl_conv = conv;
    }

    // WHAT: first condition of a step. waited_s = seconds in this step; hull_pct = leader hull percent. Unknown hull = met. Other subjects: logged once per run, treated as met.
    bool hl_cond_ok(HlRun& r, UObject* ship, const HlCond& c)
    {
        if (c.subj == "waited_s") return hl_cmp(c.op, r.t, c.val);
        if (c.subj == "hull_pct") {
            int hc = -1, hm = -1;
            ms_hull(ship, hc, hm);
            if (hc < 0 || hm <= 0) return true;
            return hl_cmp(c.op, 100.0 * hc / hm, c.val);
        }
        if (!r.unsup) { r.unsup = true; hl_log(r.g.rid, "condition " + c.subj + " not supported, treated as met"); }
        return true;
    }

    // WHAT: a dock step failed: retry after 10 s, 12 tries for a busy dock, else 3, then skip the step.
    void hl_fail(HlRun& r, const std::string& why)
    {
        if (++r.tries >= fl_haul_fail_limit(why)) { hl_log(r.g.rid, "step failed " + std::to_string(r.tries) + "x, skipped: " + why); r.ph = HP_NEXT; r.note = "step failed: skipped"; }
        else { r.cool = 10.0; r.ph = HP_ACT; hl_log(r.g.rid, "step failed, retry in 10 s: " + why); r.note = "step failed: retrying"; }
    }

    std::map<int, int> g_hl_dg;                 // ship -> sector it is currently avoiding (log on change only)

    // WHAT: sector id of a dock (stored dock position -> sector_of), cached 30 s per dock. 0 = unreadable (no avoiding).
    int hl_dock_sector(int dk)
    {
        static std::map<int, int> cache, when;
        const int now = (int)(GetTickCount64() / 1000);
        const auto it = cache.find(dk);
        if (it != cache.end() && now - when[dk] < 30) return it->second;
        int sec = 0;
        const auto pi = g_net_dockpos.find(dk);
        if (pi != g_net_dockpos.end() && pi->second.known && pi->second.sys > 0) {
            const std::vector<SecInfo> secs = sectors_read();
            if (const SecInfo* s = sector_of(secs, pi->second.sys, pi->second.ch)) sec = s->id;
        }
        cache[dk] = sec; when[dk] = now;
        return sec;
    }

    struct HlCtx { HlRun* r; const HlRoute* rt; double dt; };

    // WHAT: one route tick for one group (runs under seh_run). Phases: NEXT -> COND -> ACT -> RUN (dock job) -> HOLD -> NEXT.
    void hl_step_fn(void* p)
    {
        HlCtx& c = *static_cast<HlCtx*>(p);
        HlRun& r = *c.r;
        const std::vector<HlStep>& st = c.rt->steps;
        const int sid = r.leader;
        const double dt = c.dt;
        UObject* ship = find_by_id(STR("DMSPlayerShipObject"), sid);
        if (!alive(ship)) { r.note = "leader not found"; return; }
        if (is_piloted(sid)) { r.note = "paused: you are piloting the leader"; return; }
        if (g_esc_paused.count(sid)) { r.note = "paused (stop)"; return; }
        if (esc_mining_busy(sid)) { r.note = "leader runs a mining job"; return; }
        {   // lite flee (damage only, unarmed escorted leader): fly away, a new hit restarts it, then the route step runs again (HP_COND)
            LiteSt& L = g_lite[sid];
            if (ship_docked(ship)) { L.hull = -1; L.sh = -1; }
            else if (lite_hit(ship, sid) && lite_try(ship, sid)) { cancel_dock_job(ship, sid); g_job_res.erase(sid); r.ph = HP_COND; r.note = "lite flee"; return; }
            if (lite_tick(ship, sid, dt) == 1) { r.note = "lite flee"; return; }
        }
        if (st.empty()) { r.note = "route is empty"; r.ph = HP_DONE; return; }
        if (r.ph != HP_NEXT && r.ph != HP_DONE && (r.idx < 0 || r.idx >= (int)st.size())) { r.ph = HP_NEXT; return; }   // index guard after a route change

        switch (r.ph) {
        case HP_NEXT:
            r.idx = hl_next(r.idx, (int)st.size(), c.rt->rep);
            r.tries = 0; r.t = 0.0; r.cool = 0.0;
            r.ph = r.idx < 0 ? HP_DONE : HP_COND;
            return;
        case HP_COND: {
            const HlStep& s = st[r.idx];
            r.t += dt;
            if (!s.has_cond || hl_cond_ok(r, ship, s.cond)) { r.ph = HP_ACT; r.t = 0.0; return; }
            if (s.mode == "wait") { r.note = "waiting: condition not met"; return; }
            r.ph = HP_NEXT;
            return;
        }
        case HP_ACT: {
            if (r.cool > 0.0) { r.cool -= dt; return; }
            const HlStep& s = st[r.idx];
            const int dk = std::atoi(s.dock.c_str());
            if (dk > 0 && (s.act == "park" || s.act == "refuel" || s.act == "unload" || s.act == "wait")) {
                const int sec = hl_dock_sector(dk);
                if (sec > 0 && danger_avoid(1, sec, sid)) {
                    if (g_hl_dg[sid] != sec) { g_hl_dg[sid] = sec; log_line(STR("DANGER skip ship=") + std::to_wstring(sid) + STR(" sec=") + std::to_wstring(sec) + STR(" n=") + std::to_wstring(g_dg[sec].count) + STR(" role=haul")); }
                    r.note = "avoiding danger";
                    return;
                }
                g_hl_dg.erase(sid);
            }
            std::wstring res;
            if (s.act == "park") res = act_park(sid, -1);
            else if (s.act == "refuel") {
                if (dk > 0) { g_dock_pick[sid] = dk; g_dock_plain.erase(sid); res = job_start(sid, "dock_refuel", -1); }
                else res = act_dock(sid, "dock_refuel", -1);
            }
            else if (s.act == "unload" || (s.act == "wait" && dk > 0))
                res = dk > 0 ? act_dock_to(sid, "dock_to:" + std::to_string(dk), -1) : STR("error: unload needs a dock");
            else res = STR("ok");

            if (res == STR("waiting")) { g_job_res.erase(sid); r.ph = HP_RUN; r.note = s.act + " " + s.dock; return; }
            if (ok_res(res)) { r.ph = HP_HOLD; r.t = 0.0; return; }
            hl_fail(r, u8(res));
            return;
        }
        case HP_RUN: {
            const HlStep& s = st[r.idx];
            for (const DockJob& j : g_jobs) if (j.sid == sid) { r.note = s.act + " at dock " + s.dock; return; }
            const auto jr = g_job_res.find(sid);
            if (jr == g_job_res.end() || ok_res(jr->second)) { r.ph = HP_HOLD; r.t = 0.0; return; }
            hl_fail(r, u8(jr->second));
            return;
        }
        case HP_HOLD: {
            const HlStep& s = st[r.idx];
            r.t += dt;
            r.note = r.t < s.minwait ? "holding" : "step done";
            if (r.t >= s.minwait) r.ph = HP_NEXT;
            return;
        }
        case HP_DONE:
        default:
            r.note = "route finished";
            dock_leave_tick(sid, ship, dt, true, L"haul", L"done");
            return;
        }
    }

    // WHAT: HaulState.txt, one row per group: rid|leg|dock|leader|text. Written only when it changes.
    void hl_write_state()
    {
        std::string t;
        for (const auto& kv : g_hlr) {
            const HlRun& r = kv.second;
            const auto rt = g_hl_routes.find(kv.first);
            const int n = rt == g_hl_routes.end() ? 0 : (int)rt->second.steps.size();
            const bool has = r.idx >= 0 && r.idx < n;
            const std::string leg = (has ? std::to_string(r.idx + 1) : std::string("0")) + "/" + std::to_string(n);
            const std::string dock = has ? rt->second.steps[r.idx].dock : std::string();
            std::string text = r.leader < 0 ? std::string("no live ship") : r.note;
            for (char& ch : text) if (ch < 32 || ch > 126 || ch == '|') ch = '?';
            t += std::to_string(kv.first) + "|" + leg + "|" + dock + "|" + std::to_string(r.leader) + "|" + text + "\n";
        }
        static std::string last;
        if (t == last) return;
        try { write_atomic(get_dll_dir() / "HaulState.txt", t); last = t; } catch (...) {}
    }

    // WHAT: per-tick entry from cmd_tick. Groups/routes are read every 2 s; each group's leader runs one step per tick.
    void haul_tick(double dt)
    {
        set_last_step(STR("haul_file"));
        hl_sync(dt);
        const RegState wst = reg_state();
        if (!mining_world_ready(wst.world_ok, wst.world_wait)) return;
        for (auto& kv : g_hlr) {
            HlRun& r = kv.second;
            if (r.leader <= 0) { r.note = "no live ship"; continue; }
            HlCtx c{&r, &g_hl_routes[kv.first], dt};
            set_last_step(STR("haul rid=") + std::to_wstring(kv.first));
            try {
                if (!seh_run(hl_step_fn, &c)) { hl_log(kv.first, "SEH fault, leader paused"); g_esc_paused.insert(r.leader); }
            } catch (...) { hl_log(kv.first, "exception, leader paused"); g_esc_paused.insert(r.leader); }
        }
        hl_write_state();
    }
}
