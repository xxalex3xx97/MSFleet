// FILE: mods/MSFleet/mb_state.hpp
// WHAT: state files of slice 5a (PoolStats, PoolAssign, MiningShipsExtra, FleetPoolPins, FleetTags). <name>.json (flat rows, mb_rows.hpp) is the truth.
//       Reader: json if present; else the legacy <name>.txt is imported once (the caller's import parses the legacy text) and <name>.json is written.
//       After the json is written, it is read back and must decode to the same rows; only then the legacy .txt is removed.
//       Failed write / mismatch: txt kept. LIVE names (kLiveOnly): no json on disk, txt kept (regenerated).
//       Writer: <name>.json only.
// WHY: one row format for all state; '|' inside a value is safe inside a JSON string.
// DEPENDS ON (exact): mb_rows.hpp, std headers only (no UE, so the pure tests build alone). Paths come in as arguments (get_dll_dir() at the call site).
#pragma once

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#include "mb_rows.hpp"
#include "mb_publish.hpp"

inline RowVal rv_num(double n) { RowVal v; v.kind = RowVal::Num; v.n = n; return v; }
inline RowVal rv_str(const std::string& s) { RowVal v; v.kind = RowVal::Str; v.s = s; return v; }
inline RowVal rv_bool(bool b) { RowVal v; v.kind = RowVal::Bool; v.b = b; return v; }

// WHAT: value of key k in the row, null when absent.
inline const RowVal* rv_find(const RowObj& r, const char* k)
{
    for (const auto& kv : r) if (kv.first == k) return &kv.second;
    return nullptr;
}
// WHAT: typed reads; false when the key is missing or has another type (out untouched).
inline bool rv_num_get(const RowObj& r, const char* k, double& out)
{
    const RowVal* v = rv_find(r, k);
    if (!v || v->kind != RowVal::Num) return false;
    out = v->n;
    return true;
}
inline bool rv_str_get(const RowObj& r, const char* k, std::string& out)
{
    const RowVal* v = rv_find(r, k);
    if (!v || v->kind != RowVal::Str) return false;
    out = v->s;
    return true;
}
inline bool rv_bool_get(const RowObj& r, const char* k, bool& out)
{
    const RowVal* v = rv_find(r, k);
    if (!v || v->kind != RowVal::Bool) return false;
    out = v->b;
    return true;
}

// WHAT: x printed with dec decimals (printf %.Nf, what the legacy text held) and read back.
inline std::string state_fmt(double x, int dec) { char b[64]; std::snprintf(b, sizeof(b), "%.*f", dec, x); return b; }
inline double state_round(double x, int dec) { return std::strtod(state_fmt(x, dec).c_str(), nullptr); }

// WHAT: <dir>/<name><ext>.
inline std::filesystem::path state_file(const std::filesystem::path& dir, const char* name, const char* ext)
{
    return dir / (std::string(name) + ext);
}

// WHAT: whole file text ("" when missing).
inline std::string state_read(const std::filesystem::path& p)
{
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// WHAT: writes text to p through <p>.tmp then rename (std::filesystem::rename replaces on Windows). Throws on failure.
inline void state_write(const std::filesystem::path& p, const std::string& text)
{
    const std::string name = p.filename().string();
    g_publish.publish(name, text);
    if (is_live_only(name)) return;   // LIVE telemetry (kLiveOnly): memory only
    const std::filesystem::path tmp(p.string() + ".tmp");
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) throw std::runtime_error("cannot write temp file");
        f << text;
    }
    std::filesystem::rename(tmp, p);
}

// WHAT: the file a reader uses now: json, else legacy txt, else empty path (its mtime drives the refresh checks).
inline std::filesystem::path state_src(const std::filesystem::path& dir, const char* name)
{
    std::error_code ec;
    const auto j = state_file(dir, name, ".json");
    if (std::filesystem::exists(j, ec)) return j;
    const auto t = state_file(dir, name, ".txt");
    if (std::filesystem::exists(t, ec)) return t;
    return {};
}

// WHAT: log sink for import/delete problems (set by dllmain; null = silent, the tests). Each key is logged once.
inline std::function<void(const std::string&)> g_state_warn;
inline void state_warn_once(const std::string& key, const std::string& msg)
{
    static std::set<std::string> seen;
    if (!g_state_warn || !seen.insert(key).second) return;
    g_state_warn(msg);
}

// WHAT: true when the json on disk decodes to the same rows as `rows` (compared through the encoder).
inline bool state_legacy_verified(const std::filesystem::path& j, const Rows& rows)
{
    Rows back;
    if (!rows_decode(state_read(j), back)) return false;
    return rows_encode(back) == rows_encode(rows);
}

// WHAT: removes an imported legacy txt. Errors ignored (logged once). Returns true when removed.
inline bool state_legacy_remove(const std::filesystem::path& t)
{
    std::error_code ec;
    if (std::filesystem::remove(t, ec)) return true;
    state_warn_once(t.string(), "legacy " + t.filename().string() + " not removed: " + (ec ? ec.message() : std::string("not found")));
    return false;
}

// WHAT: rows of state <name>. json wins (unreadable json = no rows). Else the legacy txt is imported once: rows = import(legacy text), then <name>.json is written.
//       The json is read back and must decode to the same rows; only then the txt is removed. Failed write / mismatch / LIVE name: txt kept, no delete.
//       Returns false when neither file exists (rows empty).
template <class Import>
inline bool state_load(const std::filesystem::path& dir, const char* name, Rows& rows, Import import)
{
    rows.clear();
    std::error_code ec;
    const auto j = state_file(dir, name, ".json");
    if (std::filesystem::exists(j, ec))
    {
        if (!rows_decode(state_read(j), rows)) rows.clear();
        return true;
    }
    const auto t = state_file(dir, name, ".txt");
    if (!std::filesystem::exists(t, ec)) return false;
    rows = import(state_read(t));
    if (is_live_only(j.filename().string()) || is_live_only(t.filename().string())) return true;   // LIVE: memory only, regenerated
    try { state_write(j, rows_encode(rows)); }
    catch (...) { state_warn_once(j.string(), "legacy " + t.filename().string() + " import: json write failed, txt kept"); return true; }
    if (!state_legacy_verified(j, rows)) { state_warn_once(j.string(), "legacy " + t.filename().string() + " import: json does not match, txt kept"); return true; }
    state_legacy_remove(t);
    return true;
}
