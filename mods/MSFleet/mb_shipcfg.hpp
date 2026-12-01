// FILE: mods/MSFleet/mb_shipcfg.hpp
// WHAT: FleetShips.json model + strict parser + resolver (ship -> group -> role -> global). Pure: std headers only.
// WHY: per-ship settings. Any parse problem = empty doc = every setting inherits = old behaviour. Lua is the only writer.
// DEPENDS ON: nothing. USED BY: mb_logic.hpp (g_ss), tests/test_shipcfg.cpp.
#pragma once
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>
#include <string>

struct SsVal { char t = 0; double n = 0; std::string s; };   // t: 'n' number, 's' string, 'b' bool (n = 0/1), 0 = none
typedef std::map<std::string, SsVal> SsLayer;
struct SsDoc { SsLayer global; std::map<std::string, SsLayer> role, group, ship; };

namespace ss_detail
{
struct P
{
    const std::string& s; size_t i = 0;
    explicit P(const std::string& t) : s(t) {}
    void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) ++i; }
    bool eat(char c) { ws(); if (i < s.size() && s[i] == c) { ++i; return true; } return false; }
    bool str(std::string& o)
    {
        ws(); if (i >= s.size() || s[i] != '"') return false; ++i; o.clear();
        while (i < s.size())
        {
            const char c = s[i++];
            if (c == '"') return true;
            if (c == '\\')
            {
                if (i >= s.size()) return false;
                const char e = s[i++];
                if (e == '"' || e == '\\' || e == '/') o += e; else if (e == 'n') o += '\n'; else if (e == 't') o += '\t'; else if (e == 'r') o += '\r'; else return false;
            }
            else if (static_cast<unsigned char>(c) < 0x20) return false;
            else o += c;
        }
        return false;
    }
    bool val(SsVal& v)   // scalar only; null -> v.t stays 0 (key skipped by the caller)
    {
        ws(); if (i >= s.size()) return false;
        v = SsVal();
        if (s[i] == '"') { v.t = 's'; return str(v.s); }
        if (s.compare(i, 4, "true") == 0) { i += 4; v.t = 'b'; v.n = 1; return true; }
        if (s.compare(i, 5, "false") == 0) { i += 5; v.t = 'b'; v.n = 0; return true; }
        if (s.compare(i, 4, "null") == 0) { i += 4; return true; }
        if (!(s[i] == '-' || std::isdigit(static_cast<unsigned char>(s[i])))) return false;   // no nan/inf/hex
        char* e = nullptr; const double d = std::strtod(s.c_str() + i, &e);
        if (e == s.c_str() + i || !std::isfinite(d)) return false;
        i = static_cast<size_t>(e - s.c_str()); v.t = 'n'; v.n = d; return true;
    }
    bool layer(SsLayer& L)   // { "k": scalar, ... }
    {
        if (!eat('{')) return false;
        if (eat('}')) return true;
        do { std::string k; SsVal v; if (!str(k) || !eat(':') || !val(v)) return false; if (v.t) L[k] = v; else L.erase(k); } while (eat(','));
        return eat('}');
    }
    bool layers(std::map<std::string, SsLayer>& M)   // { "name": layer, ... }
    {
        if (!eat('{')) return false;
        if (eat('}')) return true;
        do { std::string k; if (!str(k) || !eat(':')) return false; SsLayer& L = M[k]; if (!layer(L)) return false; } while (eat(','));
        return eat('}');
    }
};
}

// WHAT: parse text into out. true = ok. false = ANY problem (not an object, truncated, bad token, trailing garbage, unknown top key that is not a scalar): out is left EMPTY.
//       A UTF-8 BOM is skipped. Top keys: v (scalar, ignored), global, role, group, ship. Duplicate keys: last wins. Fixed depth, no recursion.
inline bool ss_parse(const std::string& text, SsDoc& out)
{
    out = SsDoc();
    std::string t = text;
    if (t.compare(0, 3, "\xEF\xBB\xBF") == 0) t.erase(0, 3);
    ss_detail::P p(t); SsDoc d;
    if (!p.eat('{')) return false;
    if (!p.eat('}'))
    {
        do
        {
            std::string k; if (!p.str(k) || !p.eat(':')) return false;
            if (k == "global") { if (!p.layer(d.global)) return false; }
            else if (k == "role") { if (!p.layers(d.role)) return false; }
            else if (k == "group") { if (!p.layers(d.group)) return false; }
            else if (k == "ship") { if (!p.layers(d.ship)) return false; }
            else { SsVal v; if (!p.val(v)) return false; }   // "v" and unknown scalar keys
        } while (p.eat(','));
        if (!p.eat('}')) return false;
    }
    p.ws();
    if (p.i != t.size()) return false;
    out = d;
    return true;
}

// WHAT: first layer that holds key: ship id, then group, then role, then global. nullptr = inherit (caller keeps its old behaviour). Empty group/role skip that layer.
inline const SsVal* ss_find(const SsDoc& d, int sid, const std::string& group, const std::string& role, const std::string& key)
{
    auto look = [&](const SsLayer& L) -> const SsVal* { const auto it = L.find(key); return it == L.end() ? nullptr : &it->second; };
    const auto s = d.ship.find(std::to_string(sid));
    if (s != d.ship.end()) if (const SsVal* v = look(s->second)) return v;
    if (!group.empty()) { const auto g = d.group.find(group); if (g != d.group.end()) if (const SsVal* v = look(g->second)) return v; }
    if (!role.empty()) { const auto r = d.role.find(role); if (r != d.role.end()) if (const SsVal* v = look(r->second)) return v; }
    return look(d.global);
}
// Typed readers: missing OR wrong type -> def (fail closed). int is clamped to lo..hi (a number is truncated toward zero).
inline int ss_int(const SsDoc& d, int sid, const std::string& g, const std::string& r, const std::string& k, int def, int lo, int hi)
{
    const SsVal* v = ss_find(d, sid, g, r, k);
    if (!v || v->t != 'n') return def;
    const double x = v->n < lo ? lo : v->n > hi ? hi : v->n;
    return static_cast<int>(x);
}
inline bool ss_bool(const SsDoc& d, int sid, const std::string& g, const std::string& r, const std::string& k, bool def)
{
    const SsVal* v = ss_find(d, sid, g, r, k);
    return (v && v->t == 'b') ? v->n != 0 : def;
}
inline std::string ss_str(const SsDoc& d, int sid, const std::string& g, const std::string& r, const std::string& k, const std::string& def)
{
    const SsVal* v = ss_find(d, sid, g, r, k);
    return (v && v->t == 's') ? v->s : def;
}
// WHAT: escort flee percent for ship sid: combat.esc_flee (number, clamped 0..100) else base.
inline int ss_flee_pct(const SsDoc& d, int sid, int base) { return ss_int(d, sid, "", "", "combat.esc_flee", base, 0, 100); }
// WHAT: bitmask from a csv string key: bit i set when a (trimmed, lowercased) csv token equals names[i]. Missing/wrong type -> def; "" -> 0; unknown tokens ignored.
inline unsigned ss_set_mask(const SsDoc& d, int sid, const std::string& g, const std::string& r, const std::string& k, const char* const* names, int n, unsigned def)
{
    const SsVal* v = ss_find(d, sid, g, r, k);
    if (!v || v->t != 's') return def;
    unsigned m = 0;
    size_t p = 0;
    while (p <= v->s.size())
    {
        size_t e = v->s.find(',', p);
        if (e == std::string::npos) e = v->s.size();
        std::string t = v->s.substr(p, e - p);
        p = e + 1;
        while (!t.empty() && t.front() == ' ') t.erase(0, 1);
        while (!t.empty() && t.back() == ' ') t.pop_back();
        for (char& ch : t) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        for (int i = 0; i < n; ++i) if (t == names[i]) m |= 1u << i;
    }
    return m;
}
// WHAT: haul slot spacing for ship sid: combat.haul.spacing (clamped 0..9999) else base.
inline double ss_slot_dist(const SsDoc& d, int sid, double base)
{
    const SsVal* v = ss_find(d, sid, "", "", "combat.haul.spacing");
    if (!v || v->t != 'n') return base;
    return v->n < 0 ? 0 : v->n > 9999 ? 9999 : v->n;
}
// WHAT: escort slot spacing for ship sid: combat.esc.dist (clamped 0..9999) else base. (Separate from combat.haul.spacing.)
inline double ss_esc_dist(const SsDoc& d, int sid, double base)
{
    const SsVal* v = ss_find(d, sid, "", "", "combat.esc.dist");
    if (!v || v->t != 'n') return base;
    return v->n < 0 ? 0 : v->n > 9999 ? 9999 : v->n;
}
inline bool ss_empty(const SsDoc& d) { return d.global.empty() && d.role.empty() && d.group.empty() && d.ship.empty(); }
// WHAT: true when any layer holds bool true for k (autostart tick must run if some ship opted in while the global is off).
inline bool ss_any_true(const SsDoc& d, const std::string& k)
{
    auto t = [&](const SsLayer& L) { const auto it = L.find(k); return it != L.end() && it->second.t == 'b' && it->second.n != 0; };
    if (t(d.global)) return true;
    for (const auto& kv : d.role) if (t(kv.second)) return true;
    for (const auto& kv : d.group) if (t(kv.second)) return true;
    for (const auto& kv : d.ship) if (t(kv.second)) return true;
    return false;
}
