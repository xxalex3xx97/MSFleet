// FILE: mods/MSFleet/mb_haul.hpp
// WHAT: pure haul block: FleetHaulGroups.txt parser, haul route text parser (port of FleetUI haul_route.lua load_text, first condition only), next-step and leader pick.
// WHY: shared rules, no game names, no UE types. Std headers only.
// DEPENDS ON: nothing. USED BY: tests/test_haul.cpp (mb_haulrun.hpp later).
#pragma once
#include <cmath>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

constexpr size_t HL_MAX_STEPS = 200;   // haul_route.lua M.MAX

struct HlSubj { std::string key; bool item; bool pct; };   // item = needs an item name, pct = clamps 0..100
inline const std::vector<HlSubj>& hl_subjects()
{
    static const std::vector<HlSubj> v{
        {"dock_stock", true, false}, {"ship_item", true, false}, {"cargo_pct", false, true},
        {"hull_pct", false, true}, {"fuel_pct", false, true}, {"waited_s", false, false}};
    return v;
}
inline const HlSubj* hl_subj(const std::string& k)
{
    for (const HlSubj& s : hl_subjects()) if (s.key == k) return &s;
    return nullptr;
}
inline bool hl_act_ok(const std::string& a) { return a == "load" || a == "unload" || a == "wait" || a == "refuel" || a == "park"; }
inline bool hl_op_ok(const std::string& o) { return o == "lt" || o == "gt" || o == "eq" || o == "ne" || o == "le" || o == "ge"; }
inline bool hl_mode_ok(const std::string& m) { return m == "wait" || m == "skip" || m == "stop"; }

struct HlCond { std::string subj, item, op; double val = 0; };   // the one kept condition of a step
struct HlStep { std::string dock, act, item; double amt = 0; bool has_cond = false; HlCond cond; std::string mode = "wait"; double minwait = 0; };
struct HlGroup { int rid = 0; double spacing_m = 0; bool rep = false; std::vector<int> ids; };   // ids[0] = leader

// WHAT: split on every '|' (n pipes -> n+1 fields, empties kept).
inline std::vector<std::string> hl_split(const std::string& s, char sep)
{
    std::vector<std::string> out;
    std::string::size_type pos = 0;
    while (true) {
        auto k = s.find(sep, pos);
        out.push_back(s.substr(pos, k == std::string::npos ? std::string::npos : k - pos));
        if (k == std::string::npos) break;
        pos = k + 1;
    }
    return out;
}
// WHAT: whole-string number (Lua tonumber-like), finite only.
inline bool hl_num(const std::string& s, double& out)
{
    if (s.empty()) return false;
    char* end = nullptr;
    double v = std::strtod(s.c_str(), &end);
    if (end != s.c_str() + s.size() || !std::isfinite(v)) return false;
    out = v;
    return true;
}
// WHAT: clamp a condition value like haul_route.lua clampVal: floor, min 0, pct max 100.
inline void hl_clamp_cond(HlCond& c)
{
    const HlSubj* s = hl_subj(c.subj);
    c.val = std::floor(c.val); if (c.val < 0) c.val = 0;
    if (s && s->pct && c.val > 100) c.val = 100;
    if (s && !s->item) c.item.clear();
}

// WHAT: FleetHaulGroups.txt lines `rid|spacing_m|rep 0/1|id,id,...`. Bad lines skipped (wrong field count, non-int rid/id, empty id list, rep not 0/1).
inline void hl_parse_groups(const std::string& text, std::vector<HlGroup>& out)
{
    out.clear();
    for (std::string line : hl_split(text, '\n')) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        auto p = hl_split(line, '|');
        if (p.size() != 4) continue;
        double rid_d, sp;
        if (!hl_num(p[0], rid_d) || rid_d != std::floor(rid_d) || std::fabs(rid_d) > 2e9) continue;
        if (!hl_num(p[1], sp)) continue;
        if (p[2] != "0" && p[2] != "1") continue;
        HlGroup g; g.rid = (int)rid_d; g.spacing_m = sp; g.rep = p[2] == "1";
        bool ok = true;
        for (const std::string& tok : hl_split(p[3], ',')) {
            double v;
            if (!hl_num(tok, v) || v != std::floor(v) || std::fabs(v) > 2e9) { ok = false; break; }
            g.ids.push_back((int)v);
        }
        if (ok && !g.ids.empty()) out.push_back(g);
    }
}

// WHAT: route text (P/S/C/E lines) -> steps, port of haul_route.lua load_text.
//       Only the first condition is kept: S legacy fields (on=1) give it; a valid C line right after S replaces it; later C lines ignored.
//       'load' steps are skipped (not added) and push "Load not supported yet" to msgs when given. Cap HL_MAX_STEPS added steps.
inline void hl_parse_route(const std::string& text, std::vector<HlStep>& steps, bool& rep, std::vector<std::string>* msgs = nullptr)
{
    steps.clear();
    rep = false;
    int last = -1;
    bool got_c = false;
    for (std::string line : hl_split(text, '\n')) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "P|1") { rep = true; continue; }
        auto p = hl_split(line, '|');
        if (p[0] == "S") {
            last = -1; got_c = false;
            if (steps.size() >= HL_MAX_STEPS || p.size() != 11) continue;
            double amt, n;
            if (!hl_num(p[4], amt) || !hl_num(p[9], n)) continue;
            if (!hl_act_ok(p[2]) || (p[6] != "dock" && p[6] != "ship") || !hl_op_ok(p[8]) || !hl_mode_ok(p[10])) continue;
            if (p[2] == "load") { if (msgs) msgs->push_back("Load not supported yet"); continue; }
            HlStep s;
            s.dock = p[1]; s.act = p[2]; s.item = p[3]; s.amt = std::floor(amt); if (s.amt < 0) s.amt = 0; s.mode = p[10];
            if (p[5] == "1") {
                s.has_cond = true;
                s.cond.subj = p[6] == "dock" ? "dock_stock" : (p[7].empty() ? "cargo_pct" : "ship_item");
                s.cond.item = p[7]; s.cond.op = p[8]; s.cond.val = n;
            }
            steps.push_back(s);
            last = (int)steps.size() - 1;
        } else if (p[0] == "C" && last >= 0) {
            if (p.size() != 6 || !hl_subj(p[1]) || !hl_op_ok(p[3])) continue;
            double v;
            if (!hl_num(p[4], v)) continue;
            if (got_c) continue;
            HlStep& s = steps[last];
            s.has_cond = true; s.cond.subj = p[1]; s.cond.item = p[2]; s.cond.op = p[3]; s.cond.val = v;
            got_c = true;
        } else if (p[0] == "E" && last >= 0 && p.size() == 3 && hl_mode_ok(p[1])) {
            double mw;
            if (!hl_num(p[2], mw)) continue;
            steps[last].mode = p[1]; steps[last].minwait = mw;
        }
    }
    for (HlStep& s : steps) {
        s.minwait = std::floor(s.minwait);
        if (s.minwait < 0) s.minwait = 0;
        if (s.has_cond) hl_clamp_cond(s.cond);
    }
}

// WHAT: index of the step after idx (idx -1 = before the first). Past the end: 0 when rep, else -1. count<=0 -> -1.
inline int hl_next(int idx, int count, bool rep)
{
    if (count <= 0) return -1;
    if (idx + 1 < count) return idx + 1;
    return rep ? 0 : -1;
}
// WHAT: first id of ids that is in alive; -1 when none.
inline int hl_leader(const std::vector<int>& ids, const std::set<int>& alive)
{
    for (int id : ids) if (alive.count(id)) return id;
    return -1;
}
// WHAT: compare a with b by op (lt gt eq ne le ge). Unknown op -> false.
inline bool hl_cmp(const std::string& op, double a, double b)
{
    if (op == "lt") return a < b;
    if (op == "gt") return a > b;
    if (op == "eq") return a == b;
    if (op == "ne") return a != b;
    if (op == "le") return a <= b;
    if (op == "ge") return a >= b;
    return false;
}
