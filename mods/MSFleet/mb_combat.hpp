// FILE: mods/MSFleet/mb_combat.hpp
// WHAT: pure combat blocks (target pick, lead aim, orbit geometry, fire control). No UE types, no game names.
// DEPENDS ON: std only. USED BY: nothing yet (tests/test_combat.cpp).
#pragma once
#include <cmath>
#include <vector>

struct CbV3 { double x = 0, y = 0, z = 0; };
inline CbV3 cb_add(CbV3 a, CbV3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline CbV3 cb_sub(CbV3 a, CbV3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline CbV3 cb_mul(CbV3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
inline double cb_dot(CbV3 a, CbV3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline CbV3 cb_cross(CbV3 a, CbV3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double cb_len(CbV3 a) { return std::sqrt(cb_dot(a, a)); }
// WHAT: unit vector; zero-length input returns zero vector.
inline CbV3 cb_unit(CbV3 a) { const double l = cb_len(a); return l < 1e-9 ? CbV3{} : cb_mul(a, 1.0 / l); }

// ---- target pick ----
enum CbPick { CB_CLOSEST, CB_FARTHEST, CB_ATTACKER, CB_LOWHULL, CB_HIGHHULL };
struct CbCand { int id; double d; double hull; bool attacker; };
// WHAT: id of the chosen enemy, -1 if none. Candidates with d > giveup_m are ignored in every mode.
//       CB_ATTACKER = closest candidate flagged attacker (none -> -1, caller decides the fallback). Ties: lowest id.
inline int cb_pick(CbPick mode, const std::vector<CbCand>& c, double giveup_m)
{
    int best = -1; double bv = 0;
    for (const CbCand& e : c)
    {
        if (e.d > giveup_m) continue;
        double v;
        if (mode == CB_CLOSEST) v = e.d;
        else if (mode == CB_FARTHEST) v = -e.d;
        else if (mode == CB_ATTACKER) { if (!e.attacker) continue; v = e.d; }
        else if (mode == CB_LOWHULL) v = e.hull;
        else v = -e.hull;
        if (best < 0 || v < bv || (v == bv && e.id < best)) { best = e.id; bv = v; }
    }
    return best;
}

// ---- aim solver (lead intercept) ----
struct CbAim { bool ok = false; CbV3 point; double t = 0; };
// WHAT: aim point and flight time so a bullet of speed bullet_mps (relative to the shooter) meets the target.
//       Solves |r + vr*t| = s*t, r = tpos - spos, vr = tvel - svel; smallest t >= 0. No solution (bullet_mps <= 0, target outrunning bullet) -> ok=false.
//       point = aim direction target in shooter frame; world intercept = tpos + tvel*t
// ASSUMPTION (check in game): bullet speed is relative to the shooter, so shooter velocity is subtracted.
inline CbAim cb_aim(CbV3 spos, CbV3 svel, CbV3 tpos, CbV3 tvel, double bullet_mps)
{
    CbAim o;
    if (bullet_mps <= 0) return o;
    const CbV3 r = cb_sub(tpos, spos), vr = cb_sub(tvel, svel);
    const double a = cb_dot(vr, vr) - bullet_mps * bullet_mps, b = 2.0 * cb_dot(r, vr), c = cb_dot(r, r);
    double t = -1;
    if (c < 1e-12) t = 0;
    else if (std::fabs(a) < 1e-9) { if (b < 0) t = -c / b; }
    else
    {
        const double disc = b * b - 4.0 * a * c;
        if (disc >= 0)
        {
            const double sq = std::sqrt(disc), t1 = (-b - sq) / (2.0 * a), t2 = (-b + sq) / (2.0 * a);
            const double lo = t1 < t2 ? t1 : t2, hi = t1 < t2 ? t2 : t1;
            t = lo >= 0 ? lo : hi;
        }
    }
    if (t < 0) return o;
    o.ok = true; o.t = t; o.point = cb_add(spos, cb_add(r, cb_mul(vr, t)));
    return o;
}

// ---- orbit geometry ----
// WHAT: default orbit radius = ratio * weapon range (ratio default 0.7). range <= 0 -> 0.
inline double cb_orbit_radius(double range_m, double ratio = 0.7) { return range_m <= 0 ? 0.0 : range_m * ratio; }
struct CbOrbit { CbV3 point; CbV3 vel; CbV3 face; CbV3 heading; };
// WHAT: orbit of radius R around tpos in the plane normal to `up`. dir = +1 or -1 (turn side).
//   point   = nearest point on the circle; vel = tangent * speed + radial * k * (R - d) (strafe mode: ship keeps its nose on the target);
//   face    = unit vector from ship to target (guns on target);
//   heading = forward-circle fallback (no strafe): unit(tangent + radial * clamp((R - d) / R, -1, 1)), spirals onto the circle.
//   ship at the target centre (radial unknown) or radial parallel to up: radial = any unit vector perpendicular to up.
inline CbOrbit cb_orbit(CbV3 tpos, CbV3 spos, CbV3 up, double R, double dir, double speed, double k = 1.0)
{
    CbOrbit o;
    const CbV3 up1 = cb_unit(up);
    CbV3 rel = cb_sub(spos, tpos);
    rel = cb_sub(rel, cb_mul(up1, cb_dot(rel, up1)));
    const double d = cb_len(rel);
    CbV3 u = cb_unit(rel);
    if (d < 1e-9)
    {
        CbV3 ax = std::fabs(up1.x) < 0.9 ? CbV3{1, 0, 0} : CbV3{0, 1, 0};
        u = cb_unit(cb_sub(ax, cb_mul(up1, cb_dot(ax, up1))));
    }
    const CbV3 tg = cb_mul(cb_unit(cb_cross(up1, u)), dir < 0 ? -1.0 : 1.0);
    o.point = cb_add(tpos, cb_mul(u, R));
    o.vel = cb_add(cb_mul(tg, speed), cb_mul(u, k * (R - d)));
    o.face = cb_unit(cb_sub(tpos, spos));
    double c = R > 0 ? (R - d) / R : 0.0;
    c = c > 1 ? 1 : (c < -1 ? -1 : c);
    o.heading = cb_unit(cb_add(tg, cb_mul(u, c)));
    return o;
}

// ---- fire control ----
// WHAT: angle in deg between forward and dir; a zero-length vector returns 180 (never fire).
inline double cb_angle_deg(CbV3 fwd, CbV3 dir)
{
    const CbV3 a = cb_unit(fwd), b = cb_unit(dir);
    if (cb_len(a) < 0.5 || cb_len(b) < 0.5) return 180.0;
    double c = cb_dot(a, b); c = c > 1 ? 1 : (c < -1 ? -1 : c);
    return std::acos(c) * 180.0 / 3.14159265358979323846;
}
// WHAT: fire only when angle error <= max_err_deg (default 5) and dist <= range. range <= 0 -> false.
inline bool cb_fire_ok(double err_deg, double dist_m, double range_m, double max_err_deg = 5.0)
{
    return range_m > 0 && dist_m <= range_m && err_deg <= max_err_deg;
}
