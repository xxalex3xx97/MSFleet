// FILE: mods/MSFleet/mb_shipcfg_atk.hpp
// WHAT: per-ship overlay of combat.atk.* / combat.def.* keys (FleetShips.json layers) onto parsed FleetAttack/FleetDefend lines. Key absent or wrong type = field untouched.
#pragma once
#include <algorithm>
#include <string>
#include "mb_shipcfg.hpp"
#include "mb_attack.hpp"

namespace ss_atk_detail
{
inline bool n(const SsDoc& d, int id, const char* k, double lo, double hi, double& out)
{
    const SsVal* v = ss_find(d, id, "", "", k);
    if (!v || v->t != 'n') return false;
    out = std::min(hi, std::max(lo, v->n));
    return true;
}
inline bool b(const SsDoc& d, int id, const char* k, bool& out)
{
    const SsVal* v = ss_find(d, id, "", "", k);
    if (!v || v->t != 'b') return false;
    out = v->n != 0;
    return true;
}
// string -> index in list "a|b|c"; false when absent / not a string / unknown
inline bool e(const SsDoc& d, int id, const char* k, const char* const* names, int cnt, int& out)
{
    const SsVal* v = ss_find(d, id, "", "", k);
    if (!v || v->t != 's') return false;
    for (int i = 0; i < cnt; ++i) if (v->s == names[i]) { out = i; return true; }
    return false;
}
static const char* const kPick[] = { "closest", "farthest", "attacker", "lowhull", "highhull" };
}

inline void ss_atk_overlay(AtkAttackLine& l, const SsDoc& d)
{
    using namespace ss_atk_detail;
    static const char* const idle[] = { "hold", "dock", "follow", "center" };
    double x; bool f; int i;
    if (n(d, l.id, "combat.atk.km", 1, 1000, x)) l.km = x;
    if (n(d, l.id, "combat.atk.flee", 0, 100, x)) l.flee = static_cast<int>(x);
    if (e(d, l.id, "combat.atk.pick", kPick, 5, i)) l.pick = i;
    if (e(d, l.id, "combat.atk.idle", idle, 4, i)) l.idle = i;
    if (b(d, l.id, "combat.atk.warp", f)) l.warp = f;
    if (b(d, l.id, "combat.atk.coop", f)) l.coop = f;
    if (b(d, l.id, "combat.atk.emer", f)) l.emer = f;
    if (b(d, l.id, "combat.atk.fight", f) && f) l.flee = 0;   // fight = never flee, applied last
    if (l.sector >= 0) l.warp = true;
}

inline void ss_def_overlay(AtkDefendLine& l, const SsDoc& d)
{
    using namespace ss_atk_detail;
    static const char* const loit[] = { "hold", "circle", "drift" };
    double x; bool f; int i;
    if (n(d, l.id, "combat.def.r", 1, 1000, x)) l.radius_km = x;
    if (n(d, l.id, "combat.def.giveup", 1, 1000, x)) l.giveup_km = x;
    if (n(d, l.id, "combat.def.flee", 0, 100, x)) l.flee = static_cast<int>(x);
    if (e(d, l.id, "combat.def.pick", kPick, 5, i)) l.pick = i;
    if (b(d, l.id, "combat.def.ret", f)) l.ret = f;
    if (e(d, l.id, "combat.def.loiter", loit, 3, i)) l.loiter = i;
    if (n(d, l.id, "combat.def.lkm", 0, 100, x)) l.lkm = x;
    if (b(d, l.id, "combat.def.fight", f) && f) l.flee = 0;
}
