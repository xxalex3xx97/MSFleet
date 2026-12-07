// FILE: tests/test_fleet_actions.cpp
// WHAT: unit checks for the pure Fleet action helpers in mb_fleetlogic.hpp (resume kind, done test, reason texts, log normalising, action plans, ore labels, pct).
// WHY: these decide what a Fleet action refuses, waits for and resumes; the checks keep those rules fixed. No game needed.
// RUN: tests\run.ps1 (step test_fleet_actions). Or by hand: cl /nologo /EHsc /std:c++17 /I mods\MSFleet tests\test_fleet_actions.cpp
// DEPENDS ON: mods/MSFleet/mb_fleetlogic.hpp (std headers only).
// NOTE: CHECK counts failures and keeps going; the summary line prints the pass and fail counts.
#include <cstdio>
#include <string>
#include <vector>

#include "mb_fleetlogic.hpp"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

using Plan = std::vector<int>;

static void t_pct()
{
    CHECK(fl_pct(200, 200) == 100);
    CHECK(fl_pct(100, 200) == 50);
    CHECK(fl_pct(5, 0) == -1);
}

static void t_resume()
{
    CHECK(fl_resume_kind(true, true) == 2);
    CHECK(fl_resume_kind(false, true) == 1);
    CHECK(fl_resume_kind(false, false) == 0);
    // auto start on load: piloted 0, role 3, clean 2, clean only 0, mine 1
    CHECK(fl_autostart_kind(false, false, false, false) == 1);
    CHECK(fl_autostart_kind(false, true, false, false) == 2);
    CHECK(fl_autostart_kind(false, false, true, false) == 0);
    CHECK(fl_autostart_kind(true, false, false, false) == 3);
    CHECK(fl_autostart_kind(false, false, false, true) == 0);
    CHECK(fl_autostart_role_name(true, false, false, false) == "escort");
    CHECK(fl_autostart_role_name(false, true, false, false) == "attack");
    CHECK(fl_autostart_role_name(false, false, true, false) == "defend");
    CHECK(fl_autostart_role_name(false, false, false, true) == "haul");
    CHECK(fl_autostart_role_name(true, false, false, true) == "haul");
    CHECK(fl_autostart_role_name(false, false, false, false).empty());
    CHECK(fl_autostart_retry("error: COMPAT self-test pending, try again in a few seconds"));
    CHECK(fl_autostart_retry("error: registering ship"));
    CHECK(fl_autostart_retry("error: ship not found"));
    CHECK(!fl_autostart_retry("ok"));
    CHECK(!fl_autostart_retry("error: no ore"));
    CHECK(fl_autostart_retry("error: need a second configured dock to leave"));
    CHECK(fl_autostart_retry("no dock configured"));
    CHECK(fl_autostart_retry("error: no ore lists this dock"));
    CHECK(!fl_docks_ready(0, 5, 3.0));
    CHECK(!fl_docks_ready(1, 0, 10.0));
    CHECK(fl_docks_ready(1, 2, 0.5));
    CHECK(fl_docks_ready(0, 0, 45.0));
    CHECK(fl_halt_transient("dock trip failed: no dock configured"));
    CHECK(fl_halt_transient("ERROR: undock failed: error: need a second configured dock to leave"));
    CHECK(fl_halt_transient("no rock in range"));
    CHECK(!fl_halt_transient("Nothing to unload"));
    CHECK(!fl_halt_transient("stopped by STOP ALL"));
    CHECK(fl_halt_retry_delay(0) == 15.0);
    CHECK(fl_halt_retry_delay(4) == 120.0);
    CHECK(fl_halt_retry_delay(5) < 0);
    CHECK(fl_halt_retry_delay(-1) < 0);
    CHECK(fl_halt_transient("ERROR: internal fault seek"));
    CHECK(fl_as_new_load(true, false));
    CHECK(fl_as_new_load(false, true));
    CHECK(!fl_as_new_load(false, false));
    CHECK(fl_haul_fail_limit("waiting dock") == 12);
    CHECK(fl_haul_fail_limit("error: need a second configured dock to leave") == 12);
    CHECK(fl_haul_fail_limit("error: OrderIDs unreadable") == 12);
    CHECK(fl_haul_fail_limit("error: cargo mismatch") == 3);
    CHECK(fl_keep_after_miss(1));
    CHECK(!fl_keep_after_miss(2));
    auto dtxt = [](const RowObj& r) { std::string o; for (const char* k : {"id", "name", "obj", "class", "display", "sid", "sname", "kind"}) { std::string v; rv_str_get(r, k, v); o += (o.empty() ? "" : "|") + v; } return o; };
    CHECK(dtxt(fl_dock_row(5, "n", "o", "c", "d", -1, "")) == "5|n|o|c|d|-1||-1");
    CHECK(dtxt(fl_dock_row(5, "n", "o", "c", "d", -1, "", 1)) == "5|n|o|c|d|-1||1");
    CHECK(dtxt(fl_dock_row(5, "n", "o", "c", "d", -1, "", 0)) == "5|n|o|c|d|-1||0");
    CHECK(dtxt(fl_dock_row(5, "n", "o", "c", "d", -1, "", 7)) == "5|n|o|c|d|-1||-1");
    CHECK(fl_act_resume_wanted("dock_mining", 2));
    CHECK(!fl_act_resume_wanted("park", 2));          // park stays parked
    CHECK(!fl_act_resume_wanted("mine_start", 1));    // mine_start is the loop itself
    CHECK(!fl_act_resume_wanted("dock_mining", 0));   // nothing was paused
    CHECK(!fl_act_resume_wanted("recall", 1));        // recall drops the mining loop / escort pause, never resumes it
    CHECK(!fl_act_resume_wanted("recall", 2));
    CHECK(fl_nearest_dock_index({5.0, -1.0, 3.0}) == 2);      // nearest known dock; -1 = unknown skipped
    CHECK(fl_nearest_dock_index({4.0, 4.0}) == 0);            // ties: first wins
    CHECK(fl_nearest_dock_index({-1.0, -1.0}) == -1);         // none known
    CHECK(fl_nearest_dock_index({}) == -1);
    CHECK(fl_nearest_cfg_dock({5, 6, 7}, {3.0, -1.0, 1.0}) == 7);   // nearest known
    CHECK(fl_nearest_cfg_dock({5, 6}, {-1.0, -1.0}) == 5);          // none known: first dock
    CHECK(fl_nearest_cfg_dock({}, {}) == 0);                        // no dock configured
    CHECK(fl_dock_auto_empty_retry("dock_auto", true));             // Dock + nothing to unload: nearest dock
    CHECK(!fl_dock_auto_empty_retry("dock_mining", true));          // Unload keeps the refusal
    CHECK(!fl_dock_auto_empty_retry("dock_auto", false));           // cargo present: unchanged
    CHECK(fl_act_resume_wanted("warp_to:5", 2));
    CHECK(!fl_hr_budget_reset(119.9)); CHECK(fl_hr_budget_reset(120.0));
    CHECK(fl_fault_keeps_run(2)); CHECK(!fl_fault_keeps_run(3));
    CHECK(fl_halt_transient("dock trip failed: error: dock timeout (no progress for 180 s)"));
    CHECK(fl_halt_transient("ERROR: undock failed: error: undock timeout (30 s)"));
    CHECK(fl_halt_transient("ERROR: Cannot move: seems stuck (docked?)"));
    CHECK(fl_halt_transient("waited 15 min for a dock"));
    CHECK(fl_halt_transient("ERROR: warp to sector 3 timed out"));
    CHECK(fl_halt_transient("approach failed 3x: x"));
    CHECK(fl_halt_transient("rock lost 3x"));
    CHECK(fl_halt_transient("dock trip failed: error: dock trip too slow (total 900 s)"));
    CHECK(!fl_halt_transient("ERROR: hull damaged, fled, docked, stopped"));
    CHECK(!fl_halt_transient("cargo still full after unload (does the ore have an unload dock?)"));
    CHECK(!fl_halt_transient("refuel stalled, not delivered: x"));
    CHECK(!fl_halt_transient("rocks give no ore"));
    CHECK(!fl_halt_transient("ERROR: not enough warp fuel for round trip"));
    CHECK(fl_autostart_retry("error: ShipControl not installed or too old (needs API 5); update MSCore Manager"));
    CHECK(!fl_autostart_retry("error: COMPAT: mining disabled after game update"));
    CHECK(fl_as_lost_step(0, false, 2) == 2);
    CHECK(fl_as_lost(fl_as_lost_step(2, false, 3)));
    CHECK(!fl_as_lost(4.9));
    CHECK(fl_as_lost_step(4, true, 1) == 0);
    CHECK(fl_role_fault_delay(1) == 15.0);
    CHECK(fl_role_fault_delay(2) == 60.0);
    CHECK(fl_role_fault_delay(3) < 0);
    CHECK(fl_role_fault_delay(0) < 0);
    CHECK(fl_keep_stations(true, true, 1));
    CHECK(!fl_keep_stations(true, true, 2));
    CHECK(!fl_keep_stations(true, false, 1));
    CHECK(!fl_keep_stations(false, true, 1));
    CHECK(fl_dock_fast(1, true, false, 0.0));
    CHECK(fl_dock_fast(1, true, false, 44.9));
    CHECK(!fl_dock_fast(1, true, false, 45.0));
    CHECK(!fl_dock_fast(0, true, false, 0.0));
    CHECK(!fl_dock_fast(1, false, false, 0.0));
    CHECK(!fl_dock_fast(1, true, true, 1.0));
    CHECK(fl_hr_new_incident(0, 4));
    CHECK(fl_hr_new_incident(4, 2));
    CHECK(!fl_hr_new_incident(4, 4));
    CHECK(!fl_hr_new_incident(4, 0));
    CHECK(!fl_hr_new_incident(0, 0));
    CHECK(fl_halt_class("dock trip failed: error: dock timeout (no progress for 180 s)") == 4);
    CHECK(fl_halt_class("ERROR: warp to sector 3 timed out") == 6);
    CHECK(fl_halt_class("waited 15 min for a dock") == 5);
    CHECK(fl_halt_class("approach failed 3x: x") == 7);
    CHECK(fl_halt_class("no rock in range") == 2);
    CHECK(fl_halt_class("no dock configured") == 1);
    CHECK(fl_halt_class("ERROR: internal fault seek") == 3);
    CHECK(fl_halt_transient("error: order build timeout"));
    CHECK(fl_halt_transient("dock trip failed: error: no free parking dock"));
    CHECK(!fl_halt_transient("ERROR: dock_timeout_s must be above 0"));
    CHECK(!fl_halt_transient("config: fight_los_timeout_s too slow engines"));
    CHECK(!fl_halt_transient("timeout"));
    CHECK(!fl_halt_transient("timed out"));
    CHECK(!fl_halt_transient("too slow"));
    CHECK(!fl_autostart_retry("error: ship owned by escort"));
    CHECK(fl_hr_total_ok(0)); CHECK(fl_hr_total_ok(14)); CHECK(!fl_hr_total_ok(15)); CHECK(!fl_hr_total_ok(40));
}

static void t_done()
{
    CHECK(!fl_act_done(false, 1.0));   // too early
    CHECK(fl_act_done(false, 1.6));    // 1.5 s and idle
    CHECK(!fl_act_done(true, 5.0));    // still busy
    CHECK(!fl_act_busy("mine_start", false, true, false, false, false));   // loop on after Start is not busy
    CHECK(fl_act_busy("mine_start", true, true, false, false, false));     // dock job running
    CHECK(fl_act_busy("mine_start", false, false, true, false, false));    // real warp
    CHECK(fl_act_busy("park", false, true, false, false, false));          // holder working
    CHECK(fl_act_busy("dock_mining", false, true, false, false, false));
    CHECK(!fl_act_busy("park", false, false, false, false, false));
    // refuel hold verdict: RH_FULL when nothing short, RH_STALL, RH_LIMIT (0 = no limit), else RH_HOLD
    CHECK(fl_refuel_hold(true, 0.0, 10.0, 30, 60, 300) == RH_HOLD);
    CHECK(fl_refuel_hold(false, 0.0, 10.0, 30, 60, 300) == RH_FULL);
    CHECK(fl_refuel_hold(true, 60.0, 10.0, 30, 60, 300) == RH_STALL);
    CHECK(fl_refuel_hold(true, 0.0, 300.0, 30, 60, 300) == RH_LIMIT);
    CHECK(fl_refuel_hold(true, 0.0, 9999.0, 30, 60, 0) == RH_HOLD);
    CHECK(!fl_act_done(fl_refuel_hold(true, 0.0, 5.0, 30, 60, 300) == RH_HOLD, 5.0));
    CHECK(fl_act_done(fl_refuel_hold(false, 0.0, 5.0, 30, 60, 300) == RH_HOLD, 5.0));
    // queued refuel: "waiting dock" is not a start; "waiting" and "ok..." are
    CHECK(!fl_act_started("waiting dock"));
    CHECK(fl_act_started("waiting"));
    CHECK(fl_act_started("ok already free"));
    CHECK(!fl_act_started("error: ship not found"));
    CHECK(!fl_act_started(""));
    CHECK(fl_act_label("mine_start", 2) == "resume escort");
    CHECK(fl_act_label("mine_start", 3) == "resume attack");
    CHECK(fl_act_label("mine_start", 4) == "resume defend");
    CHECK(fl_act_label("mine_start", 0) == "mine_start");
    CHECK(fl_act_label("mine_start", 1) == "mine_start");
    CHECK(fl_act_label("dock_refuel", 2) == "dock_refuel");
    CHECK(fl_reason_text("waiting dock", "dock_refuel") == "Refuel dock busy, ship queued");
    CHECK(fl_reason_text("waiting dock", "dock_mining") == "Dock busy, ship queued");
}

static void t_pending()
{
    CHECK(fl_cmd_pending("error: registering ship", 0.0));
    CHECK(fl_cmd_pending("error: registering ship", 29.0));
    CHECK(!fl_cmd_pending("error: registering ship", 30.0));
    CHECK(!fl_cmd_pending("error: ship is not a mining ship", 0.0));
    CHECK(!fl_cmd_pending("ok", 0.0));
    CHECK(fl_reason_text("error: registering ship", "mine_start") == "Registering ship...");
    CHECK(fl_reason_text("error: ship is not a mining ship", "mine_start") == "This ship cannot mine.");
}

static void t_reason()
{
    CHECK(fl_reason_text("error: no free parking dock", "park") == "No free parking dock. Free one or add parking docks in General > Docks.");
    CHECK(fl_reason_text("error: you are piloting this ship", "dock_mining") == "You are piloting this ship. Leave the pilot seat first.");
    CHECK(fl_reason_text("error: weird thing", "x") == "Weird thing.");
    CHECK(fl_reason_text("ok", "x").empty());
    CHECK(fl_reason_text("waiting", "x").empty());
    CHECK(fl_reason_text("error: no sector (pin a sector on the map first)", "warp_to") == "No sector selected. Pin one on the map or pick one in the list.");
    CHECK(fl_reason_text("error: sector 7 not found", "warp_to") == "That sector was not found.");
    CHECK(fl_reason_text("error: COMPAT warp disabled (self-test pending)", "warp_to") == "Warp is disabled in this game version.");
}

static void t_plan()
{
    CHECK((fl_action_plan("park", false) == Plan{FS_STOP_ALL, FS_PARK}));
    CHECK((fl_action_plan("park", true) == fl_action_plan("park", false)));
    CHECK((fl_action_plan("warp_to:12", false) == Plan{FS_STOP_ALL, FS_WARP_TO}));
}

static void t_log_norm()
{
    CHECK(fl_log_norm("holding d=123 m") == "holding");
    CHECK(fl_log_norm("holding d=7 m") == "holding");
    CHECK(fl_log_norm("dock job") == "dock job");
}

static void t_ore_label()
{
    CHECK(fl_ore_label(6) == "Graphite");
    CHECK(fl_ore_label(7) == "Lonsdaleite");
    CHECK(fl_ore_label(8) == "Strange Matter Crystal");
    CHECK(fl_ore_label(9) == "");
}

static void t_esc_react()
{
    const EscPose a = {{0, 0, 0}, {1, 0, 0}, true};
    EscPose b = a;
    CHECK(esc_captain_changed(a, b) == ECH_NONE);
    b.p[0] = 3;
    CHECK(esc_captain_changed(a, b) == ECH_MOVE);
    EscPose r = a; r.fw[0] = 0.99; r.fw[1] = 0.14; // ~8 deg
    CHECK(esc_captain_changed(a, r) == ECH_ROTATE);
    r.p[0] = 5;
    CHECK(esc_captain_changed(a, r) == ECH_MOVE);
    EscPose bad = a; bad.ok = false;
    CHECK(esc_captain_changed(bad, b) == ECH_NONE);
    CHECK(esc_captain_changed(a, bad) == ECH_NONE);
    CHECK(esc_captain_changed(a, a) == ECH_NONE);

    const double z[3] = {0, 0, 0}, p0[3] = {0, 0, 0}, p1[3] = {100, 0, 0};
    double v[3] = {0, 0, 0};
    esc_captain_vel(p0, p1, 1.0, z, 0.5, v);
    CHECK(std::fabs(v[0] - 50.0) < 1e-9);
    for (int i = 0; i < 20; ++i) { const double s[3] = {v[0], v[1], v[2]}; esc_captain_vel(p0, p1, 1.0, s, 0.5, v); }
    CHECK(std::fabs(v[0] - 100.0) < 0.01);
    const double s2[3] = {v[0], v[1], v[2]};
    esc_captain_vel(p0, p1, 5.0, s2, 0.5, v);
    CHECK(v[0] == 0.0 && v[1] == 0.0 && v[2] == 0.0);
    esc_captain_vel(p0, p1, 0.05, s2, 0.5, v);
    CHECK(v[0] == 0.0);

    const double off[3] = {10, 0, 0}, vel[3] = {100, 0, 0};
    double o[3];
    esc_lead_pt(off, vel, 1.5, 1500.0, o);
    CHECK(std::fabs(o[0] - 160.0) < 1e-9);
    esc_lead_pt(off, vel, 100.0, 1500.0, o);
    CHECK(std::fabs(o[0] - 1510.0) < 1e-9);
    esc_lead_pt(off, z, 1.5, 1500.0, o);
    CHECK(o[0] == 10.0 && o[1] == 0.0);
    {   // ff_cms_from: captain speed along escort -> goal
        const double e0[3] = {0, 0, 0}, gx[3] = {1000, 0, 0}, vz[3] = {0, 0, 0}, vt[3] = {50, 0, 0}, va[3] = {-50, 0, 0}, vb[3] = {1e6, 0, 0};
        CHECK(ff_cms_from(vt, e0, gx) == 5000);
        CHECK(ff_cms_from(va, e0, gx) == -5000);
        CHECK(ff_cms_from(vz, e0, gx) == 0);
        CHECK(ff_cms_from(vb, e0, gx) == 40000);
        CHECK(ff_cms_from(va, e0, e0) == 0);
    }

    CHECK(fl_esc_react(8, 60, 0, false, 0, 1, ECH_MOVE) == ESC_START);
    CHECK(fl_esc_react(8, 60, 0, false, 0, 1, ECH_NONE) == ESC_HOLD);
    CHECK(fl_esc_react(3, 60, 0, false, 0, 1, ECH_MOVE) == ESC_HOLD);
    CHECK(fl_esc_react(31, 60, 0, false, 0, 1, ECH_NONE) == ESC_START);
    CHECK(fl_esc_react(8, 60, 20, true, 0.5, 1, ECH_MOVE) == ESC_WAIT);
    CHECK(fl_esc_react(8, 60, 6, true, 1.5, 1, ECH_ROTATE) == ESC_RETARGET);
    CHECK(fl_esc_react(8, 60, 6, true, 1.5, 1, ECH_NONE) == ESC_WAIT);
    CHECK(fl_esc_react(8, 60, 16, true, 1.5, 1, ECH_NONE) == ESC_RETARGET);
    CHECK(fl_esc_react(8, 60, 4, true, 1.5, 1, ECH_MOVE) == ESC_WAIT);
}

static bool orth(const double* fw, const double* R)
{
    return std::fabs(R[0]*fw[0] + R[1]*fw[1] + R[2]*fw[2]) < 1e-9 && std::fabs(std::sqrt(R[0]*R[0] + R[1]*R[1] + R[2]*R[2]) - 1) < 1e-9;
}

static void t_esc_new()
{
    CHECK(esc_zone_step(29,false)); CHECK(!esc_zone_step(31,false)); CHECK(esc_zone_step(34,true)); CHECK(!esc_zone_step(36,true)); CHECK(esc_zone_step(30,false));
    CHECK(esc_face_need(7,false)); CHECK(!esc_face_need(5,false)); CHECK(esc_face_need(3,true)); CHECK(!esc_face_need(1.9,true));
    { // constant 10 m/s
        std::vector<EscVelSample> h; double v[3] = {0,0,0};
        for (int k = 0; k <= 40; ++k) { double p[3] = { 10.0 * 0.05 * k, 0, 0 }; esc_vel_update(h, 0.05 * k, p, v, v); }
        CHECK(std::fabs(v[0] - 10) < 0.3 && std::fabs(v[1]) < 0.01);
    }
    { // noise on a still body
        std::vector<EscVelSample> h; double v[3] = {0,0,0}; double mx = 0;
        for (int k = 0; k <= 40; ++k) { double p[3] = { (k % 2) ? 1.0 : -1.0, 0, 0 }; esc_vel_update(h, 0.05 * k, p, v, v); mx = std::max(mx, std::fabs(v[0])); }
        CHECK(mx < 3);
    }
    { // jump
        std::vector<EscVelSample> h; double v[3] = {5,5,5}, o[3];
        double p0[3] = {0,0,0}, p1[3] = {5000,0,0};
        esc_vel_update(h, 0, p0, v, o); esc_vel_update(h, 0.5, p1, v, o);
        CHECK(o[0] == 0 && o[1] == 0 && o[2] == 0 && h.size() == 1);
    }
    { // repeated t holds
        std::vector<EscVelSample> h; double v[3] = {1,2,3}, o[3];
        double p0[3] = {0,0,0};
        esc_vel_update(h, 1, p0, v, o); esc_vel_update(h, 1, p0, v, o);
        CHECK(o[0] == 1 && o[1] == 2 && o[2] == 3);
    }
    { // slot frame
        const double vel[3] = {10,0,0}, nose[3] = {0,1,0}, cR[3] = {1,0,0}, z[3] = {0,0,0}, nose2[3] = {0,0,1}, v15[3] = {1.5,0,0};
        double fw[3], R[3];
        bool mv = false, hl = false; double last[3] = {0,0,0};
        esc_slot_frame(vel, nose, cR, mv, hl, last, fw, R);
        CHECK(mv && fw[0] == 1 && fw[1] == 0 && orth(fw, R));
        esc_slot_frame(z, nose2, cR, mv, hl, last, fw, R);
        CHECK(!mv && fw[0] == 1 && fw[2] == 0);
        bool mv2 = true, hl2 = false; double l2[3] = {0,0,0};
        esc_slot_frame(v15, nose2, cR, mv2, hl2, l2, fw, R); CHECK(mv2 && fw[0] == 1);
        bool mv1 = false, hl1 = false; double l1[3] = {0,0,0};
        esc_slot_frame(v15, nose2, cR, mv1, hl1, l1, fw, R); CHECK(!mv1 && hl1 && fw[2] == 1);
        bool m3 = false, h3 = false; double l3[3] = {0,0,0};
        esc_slot_frame(z, nose, cR, m3, h3, l3, fw, R); CHECK(fw[1] == 1 && h3);
        bool m4 = false, h4 = false; double l4[3] = {0,0,0};
        esc_slot_frame(z, z, cR, m4, h4, l4, fw, R); CHECK(!h4 && fw[0] == 0 && fw[1] == 0 && fw[2] == 0);
        bool m5 = false, h5 = false; double l5[3] = {0,0,0};
        esc_slot_frame(vel, nose, z, m5, h5, l5, fw, R); CHECK(orth(fw, R));
        bool m6 = false, h6 = false; double l6[3] = {0,0,0};
        esc_slot_frame(vel, nose, vel, m6, h6, l6, fw, R); CHECK(orth(fw, R));
    }
}

static void t_retreat_retry()
{
    double t = 0.0;
    CHECK(!fl_retreat_retry_due(t, 5.0, 10.0, false, false));          // 5 s: not yet
    CHECK(fl_retreat_retry_due(t, 5.0, 10.0, false, false));           // 10 s: due, t resets
    CHECK(t == 0.0 && !fl_retreat_retry_due(t, 9.9, 10.0, false, false));
    CHECK(fl_retreat_retry_due(t, 0.1, 10.0, false, false));           // exactly one period between sends
    t = 0.0; CHECK(!fl_retreat_retry_due(t, 50.0, 10.0, true, false) && t == 0.0);   // dock job running: no re-send, timer reset
    t = 0.0; CHECK(!fl_retreat_retry_due(t, 50.0, 10.0, false, true) && t == 0.0);   // docked: no re-send, timer reset
    t = 0.0; CHECK(!fl_retreat_retry_due(t, 9.0, 10.0, true, false));
    CHECK(!fl_retreat_retry_due(t, 9.0, 10.0, false, false));          // job ended: timer starts from 0 again
    CHECK(fl_retreat_retry_due(t, 1.0, 10.0, false, false));
    // 2026-11-27: a refused send (error text) re-sends every period while not settled at a refuel dock (settled = true stops it)
    t = 0.0; CHECK(!fl_retreat_retry_due(t, 9.0, 10.0, false, false) && fl_retreat_retry_due(t, 1.0, 10.0, false, false));
    t = 0.0; CHECK(!fl_retreat_retry_due(t, 50.0, 10.0, false, true) && t == 0.0);   // settled at refuel dock: no re-send
    // retry log gate: first send always logs; a re-send logs only when the result text changed
    CHECK(fl_retreat_log_due(false, std::wstring(), std::wstring(L"no dock configured")));
    CHECK(fl_retreat_log_due(true, std::wstring(L"no dock configured"), std::wstring(L"waiting dock")));
    CHECK(!fl_retreat_log_due(true, std::wstring(L"no dock configured"), std::wstring(L"no dock configured")));
    // docked attacker hold: refuel send on RETREAT or hull < flee (any rung), never once settled at a refuel dock
    CHECK(fl_hold_needs_refuel(false, false, 30.0, 25.0));   // IDLE rung, hp < flee, not settled
    CHECK(!fl_hold_needs_refuel(false, true, 30.0, 25.0));   // settled at refuel dock: no send
    CHECK(!fl_hold_needs_refuel(false, false, 30.0, 54.0));  // IDLE rung, hp >= flee: no send
    CHECK(fl_hold_needs_refuel(true, false, 30.0, 54.0));    // RETREAT, not settled: send
    CHECK(!fl_hold_needs_refuel(true, true, 30.0, 25.0));    // RETREAT but settled: no send
    CHECK(!fl_hold_needs_refuel(false, false, 0.0, 10.0));   // flee 0: no flee rule
}

static void t_warp_allowed()
{
    CHECK(fl_warp_allowed(1, true)); CHECK(!fl_warp_allowed(0, true)); CHECK(fl_warp_allowed(-1, true)); CHECK(fl_warp_allowed(-2, true));
    CHECK(!fl_warp_allowed(1, false)); CHECK(!fl_warp_allowed(-1, false));
}

int main()
{
    t_warp_allowed();
    t_esc_new();
    t_esc_react();
    t_pct();
    t_resume();
    t_done();
    t_reason();
    t_pending();
    t_plan();
    t_log_norm();
    t_ore_label();
    t_retreat_retry();
    { double a[3]={0,0,0}, b[3]={10,0,5}, v[3]; fl_vel(a,b,2.0,v); CHECK(v[0]==5.0 && v[2]==2.5); fl_vel(a,b,0.0,v); CHECK(v[0]==0.0);
      double r[3]={1,0,0}; double w[3]={3,4,5}; CHECK(fl_proj(w,r)==3.0); }
    CHECK(fl_strafe_phase(0.5)==0); CHECK(fl_strafe_phase(1.0)==1); CHECK(fl_strafe_phase(1.9)==1); CHECK(fl_strafe_phase(2.0)==2); CHECK(fl_strafe_phase(5.0)==2);
    { int ax; double sg, sc; const char* er;
      CHECK(fl_strafe_args("", ax, sg, sc, er) && ax==0 && sg==1.0 && sc==3.0);
      CHECK(fl_strafe_args(":1:-1:20", ax, sg, sc, er) && ax==1 && sg==-1.0 && sc==8.0);
      CHECK(fl_strafe_args(" 0 1 0.1", ax, sg, sc, er) && sc==0.5);
      CHECK(!fl_strafe_args(" 2", ax, sg, sc, er)); CHECK(!fl_strafe_args(" 0 3", ax, sg, sc, er));
      double pk=0, pt=0; fl_peak_track(pk,pt,1.0,0.25); fl_peak_track(pk,pt,-3.0,0.5); fl_peak_track(pk,pt,2.0,0.75);
      CHECK(pk==-3.0 && pt==0.5);
      double dg; int pc;
      fl_turn_args("", dg, pc); CHECK(dg==90.0 && pc==200);
      fl_turn_args(" 45 500", dg, pc); CHECK(dg==45.0 && pc==400);
      fl_turn_args(":300 10", dg, pc); CHECK(dg==179.0 && pc==100); }
    { double f0[3]={1,0,0}, f1[3]={0,1,0}; double d=fl_rot_dps(f0,f1,1.0); CHECK(d>89.9 && d<90.1); CHECK(fl_rot_dps(f0,f1,0.0)==0.0); CHECK(fl_rot_dps(f0,f0,1.0)==0.0); }
    CHECK(!fl_refuel_stalled(59,0)); CHECK(fl_refuel_stalled(60,0)); CHECK(!fl_refuel_stalled(100,0,200)); CHECK(fl_refuel_stalled(200,0,200)); CHECK(!fl_refuel_stalled(100,80,60)); CHECK(fl_refuel_stalled(110,80,60));
    // refuel done: any_short = enabled && have < amount (hydrogen 46/300, 299/300, 300/300, fuel disabled); stall limit 60 s
    CHECK(!fl_refuel_done(46 < 300, 0.0, 0, 60)); CHECK(!fl_refuel_done(299 < 300, 0.0, 0, 60)); CHECK(fl_refuel_done(300 < 300, 0.0, 0, 60));
    CHECK(fl_refuel_done(false, 0.0, 0, 60)); CHECK(fl_refuel_done(46 < 300, 61.0, 0, 60)); CHECK(!fl_refuel_done(46 < 300, 59.0, 0, 60));
    // repair on refuel: flag && refuel dock && exports present
    CHECK(fl_repair_wanted(true,true,true)); CHECK(!fl_repair_wanted(false,true,true)); CHECK(!fl_repair_wanted(true,false,true)); CHECK(!fl_repair_wanted(true,true,false));
    std::printf("test_fleet_actions: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
