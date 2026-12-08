// FILE: mods/MSFleet/mb_userconfig.hpp
// WHAT: engine side of userConfig.json (Mods\MSFleet\userConfig.json, beside config.json): one store object, the current world key (MSCore), resolver getters/setters,
//       reset callbacks on key change, poll (file mtime + key), and the legacy-file importer run once at DLL init. Pure rules live in mb_ucore.hpp / mb_json.hpp (tested).
// WHY: every user choice is read through here, so a per-save override and the global value resolve in one place. Existing parsers stay: readers feed them text from the store.
// KEY: MSCore export MSCore_world_key (API 35) via ms_world_key() (mb_mscore.hpp); fallback the file Mods\MSCore\world_key.txt (gen<TAB>ready<TAB>key); key unknown / MSCore missing = "_default", ready at once.
//      Not ready (a save is loading): readers use the GLOBAL layer, writers return false. Key "_new" = new game before its first save; the first save renames worlds._new to the real key.
// POLL: uc_poll() (throttled 500 ms) is called from check_config (tick_work + compat_killed every second) and danger_cfg_read; it re-reads the file on mtime change and runs the reset callbacks on any key/gen/ready change.
// ponytail: game thread only, no locking (plan 2026-12-08). Callbacks must not call uc_poll.
// DEPENDS ON: mb_common.hpp (get_dll_dir, log_line, widen), mb_ucore.hpp. USED BY: mb_config, mb_belt, mb_attackrun, mb_escort, mb_haulrun, mb_fleettags, mb_ships, mod_mine.
#pragma once
#include <functional>

#include "mb_ucore.hpp"

namespace
{
    int ms_world_key(char* buf, int cap, int* gen, int* ready);   // mb_mscore.hpp: key length, -1 unknown / export missing, -2 module off

    struct UcState
    {
        mbuc::Store st;
        bool inited = false;
        std::string key = "_default";
        bool ready = true;
        int mgen = 0;                       // MSCore's gen of the last accepted key
        unsigned gen = 0;                   // bumped on every key change and every file re-read
        std::filesystem::file_time_type mt{};
        bool mt_ok = false;
        ULONGLONG next_poll = 0;
        std::vector<std::function<void()>> cbs;
        std::map<std::string, std::string> seen;   // uc_changed tags
    };
    UcState g_uc;

    std::filesystem::path uc_path() { return get_dll_dir().parent_path() / "userConfig.json"; }

    void uc_drain()
    {
        for (const std::string& l : g_uc.st.log) log_line(widen(l));
        g_uc.st.log.clear();
    }
    void uc_note_mtime()
    {
        std::error_code ec;
        auto t = std::filesystem::last_write_time(g_uc.st.path, ec);
        g_uc.mt_ok = !ec;
        if (!ec) g_uc.mt = t;
    }
    void uc_init()
    {
        if (g_uc.inited) return;
        g_uc.inited = true;
        g_uc.st.path = uc_path();
        mbuc::uc_reload(g_uc.st, mbuc::uc_stamp());
        uc_note_mtime();
        uc_drain();
    }

    // ---------------------------------------------------------------- state
    bool uc_ready() { uc_init(); return g_uc.ready; }
    const std::string& uc_key() { return g_uc.key; }
    unsigned uc_gen() { return g_uc.gen; }
    void uc_on_change(std::function<void()> fn) { g_uc.cbs.push_back(std::move(fn)); }
    // world used for reads: current key when ready, else "" (global layer only)
    std::string uc_world() { uc_init(); return g_uc.ready ? g_uc.key : std::string(); }

    // WHAT: true when text for tag differs from the last text seen for it (and remembers it). Reset callbacks forget every tag, so every reader reloads after a key change.
    bool uc_changed(const std::string& tag, const std::string& text)
    {
        auto it = g_uc.seen.find(tag);
        if (it != g_uc.seen.end() && it->second == text) return false;
        g_uc.seen[tag] = text;
        return true;
    }

    // ---------------------------------------------------------------- getters
    std::string uc_get_str(const std::string& sec, const std::string& key, const std::string& def = "")
    {
        uc_init(); return mbuc::uc_get(g_uc.st, uc_world(), sec, key, def);
    }
    double uc_get_num(const std::string& sec, const std::string& key, double def = 0.0)
    {
        const std::string s = uc_get_str(sec, key, "");
        if (s.empty()) return def;
        char* e = nullptr; const double v = std::strtod(s.c_str(), &e);
        return e == s.c_str() ? def : v;
    }
    bool uc_get_bool(const std::string& sec, const std::string& key, bool def = false)
    {
        const std::string s = uc_get_str(sec, key, "");
        if (s.empty()) return def;
        if (s == "1" || s == "true" || s == "yes" || s == "on") return true;
        if (s == "0" || s == "false" || s == "no" || s == "off") return false;
        return def;
    }
    // T section text (world else global else ""); the existing parsers read it unchanged
    std::string uc_section_text(const std::string& sec)
    {
        uc_init(); return mbuc::uc_text(g_uc.st, uc_world(), sec);
    }
    // R / N section as JSON text (world else global); "" = absent
    std::string uc_section_json(const std::string& sec)
    {
        uc_init();
        const mbj::J* s = mbuc::uc_sec(g_uc.st, uc_world(), sec);
        return s ? mbj::dump(*s) : std::string();
    }
    // text the FleetSettings.ini parser reads (defaults + global + world ini keys + [ship.<id>] sections)
    std::string uc_ini_text() { uc_init(); return mbuc::uc_ini_text(g_uc.st, uc_world()); }

    // ---------------------------------------------------------------- setters (read-modify-write inside mbuc; false = not ready / refused / failed)
    // global=true writes the global layer (migrations); else the current world's override.
    // World-scoped writes are refused when MSCore's key / gen / ready no longer match the cache (a save switched since the last uc_poll): never write into the wrong save. No uc_poll here.
    void uc_read_key(std::string& key, int& gen, bool& ready);   // defined below
    bool uc_key_fresh()
    {
        std::string k; int g = 0; bool r = true;
        uc_read_key(k, g, r);
        return k == g_uc.key && g == g_uc.mgen && r == g_uc.ready;
    }
    bool uc_set_str(const std::string& sec, const std::string& key, const std::string& val, bool global = false)
    {
        uc_init();
        if (!global && (!g_uc.ready || !uc_key_fresh())) return false;
        const bool ok = mbuc::uc_set(g_uc.st, mbuc::uc_stamp(), global ? std::string() : g_uc.key, sec, key, val);
        uc_drain(); if (ok) { uc_note_mtime(); ++g_uc.gen; }
        return ok;
    }
    bool uc_set_num(const std::string& sec, const std::string& key, double v, bool global = false)
    {
        char b[64]; std::snprintf(b, sizeof b, "%.15g", v);
        return uc_set_str(sec, key, b, global);
    }
    bool uc_set_bool(const std::string& sec, const std::string& key, bool v, bool global = false) { return uc_set_str(sec, key, v ? "1" : "0", global); }
    bool uc_clear_key(const std::string& sec, const std::string& key, bool global = false)
    {
        uc_init();
        if (!global && (!g_uc.ready || !uc_key_fresh())) return false;
        const bool ok = mbuc::uc_clear(g_uc.st, mbuc::uc_stamp(), global ? std::string() : g_uc.key, sec, key.c_str());
        uc_drain(); if (ok) { uc_note_mtime(); ++g_uc.gen; }
        return ok;
    }
    // R / N / T section written into the current world (id-keyed data is per save). json_text = JSON for R/N; T callers use uc_set_section_text.
    bool uc_set_section_json(const std::string& sec, const std::string& json_text)
    {
        uc_init();
        if (!g_uc.ready || !uc_key_fresh()) return false;
        mbj::J v; std::string err;
        if (!mbj::parse(json_text, v, &err)) return false;
        const bool ok = mbuc::uc_set_section(g_uc.st, mbuc::uc_stamp(), g_uc.key, sec, v);
        uc_drain(); if (ok) { uc_note_mtime(); ++g_uc.gen; }
        return ok;
    }
    bool uc_set_section_text(const std::string& sec, const std::string& text)
    {
        uc_init();
        if (!g_uc.ready || !uc_key_fresh()) return false;
        const bool ok = mbuc::uc_set_section(g_uc.st, mbuc::uc_stamp(), g_uc.key, sec, mbj::J::str(text));
        uc_drain(); if (ok) { uc_note_mtime(); ++g_uc.gen; }
        return ok;
    }

    // ---------------------------------------------------------------- key + poll
    // WHAT: reads the world key: MSCore export first, else Mods\MSCore\world_key.txt, else "_default"/ready. -2 (MSCore module off) = "_default".
    void uc_read_key(std::string& key, int& gen, bool& ready)
    {
        key = "_default"; gen = 0; ready = true;
        char buf[512]; int g = 0, r = 0;
        int n = -1;
        try { n = ms_world_key(buf, (int)sizeof buf, &g, &r); } catch (...) { n = -1; }
        if (n >= 0 && n < (int)sizeof buf) { key.assign(buf, (size_t)n); gen = g; ready = r != 0; if (key.empty()) { key = "_default"; ready = true; } return; }
        if (n == -2) return;
        try
        {
            std::string t;
            if (!mbuc::uc_read(get_dll_dir() / ".." / ".." / "MSCore" / "world_key.txt", t)) return;
            const size_t a = t.find('\t'), b = a == std::string::npos ? a : t.find('\t', a + 1);
            if (b == std::string::npos) return;
            std::string k = t.substr(b + 1);
            while (!k.empty() && (k.back() == '\n' || k.back() == '\r')) k.pop_back();
            if (k.empty()) return;
            key = k; gen = std::atoi(t.c_str()); ready = t.substr(a + 1, b - a - 1) != "0";
        }
        catch (...) {}
    }

    // WHAT: file re-read on mtime change; key/gen/ready change = re-read, _new rename, reset callbacks. Throttled 500 ms.
    void uc_poll()
    {
        uc_init();
        const ULONGLONG now = GetTickCount64();
        if (now < g_uc.next_poll) return;
        g_uc.next_poll = now + 500;
        bool reread = false;
        {
            std::error_code ec;
            auto t = std::filesystem::last_write_time(g_uc.st.path, ec);
            if (ec) { if (g_uc.mt_ok) { g_uc.mt_ok = false; reread = true; } }
            else if (!g_uc.mt_ok || t != g_uc.mt) { g_uc.mt = t; g_uc.mt_ok = true; reread = true; }
        }
        std::string key; int mg = 0; bool rdy = true;
        uc_read_key(key, mg, rdy);
        const bool kchg = key != g_uc.key || mg != g_uc.mgen || rdy != g_uc.ready;
        if (kchg || reread)
        {
            mbuc::uc_reload(g_uc.st, mbuc::uc_stamp());
            uc_note_mtime();
        }
        if (kchg)
        {
            const std::string was = g_uc.key; const bool was_ready = g_uc.ready;
            g_uc.key = key; g_uc.mgen = mg; g_uc.ready = rdy;
            if (was == "_new" && was_ready && rdy && key != "_new") { mbuc::uc_rename_new(g_uc.st, mbuc::uc_stamp(), key); uc_note_mtime(); }
            log_line(STR("USERCFG key=") + widen(key) + STR(" gen=") + std::to_wstring(mg) + STR(" ready=") + std::to_wstring(rdy ? 1 : 0));
            g_uc.seen.clear();
            for (auto& cb : g_uc.cbs) { try { cb(); } catch (...) {} }
        }
        if (kchg || reread) ++g_uc.gen;
        uc_drain();
    }

    // ---------------------------------------------------------------- importer (DLL init)
    // WHAT: imports the legacy config files next to the dll into userConfig.json, backs them up to Mods\MSFleet\backup\<yyyy-mm-dd>\ and deletes them. Always leaves the "imported" marker.
    //       A failure keeps every original and retries on the next start (one log line says why; an unreadable source JSON names the file).
    void uc_import_at_init()
    {
        try
        {
            uc_init();
            const std::string st = mbuc::uc_stamp();
            const std::filesystem::path backup = get_dll_dir().parent_path() / "backup" / (st.substr(0, 4) + "-" + st.substr(4, 2) + "-" + st.substr(6, 2));
            mbuc::uc_import_run(mbuc::uc_import_plan(get_dll_dir()), g_uc.st, backup, st);
            uc_note_mtime();
            uc_drain();
        }
        catch (...) { log_line(STR("userConfig import failed (exception)")); }
    }
}
