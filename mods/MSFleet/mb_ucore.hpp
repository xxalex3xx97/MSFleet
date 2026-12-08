// FILE: mods/MSFleet/mb_ucore.hpp
// WHAT: pure core of userConfig.json (std only, no engine): load, resolve, set/clear (read-modify-write), atomic write, schema version,
//       corrupt-file handling, new-game key rename, legacy-file importer, INI-text builder. NOT wired into the engine yet (slice S2b).
// FILE FORMAT: {"version":1,"global":{<section>:<value>},"worlds":{<key>:{<section>:<value>}},"imported":{"at":..,"files":N}}
//   Effective value = world section else global section else code default. A present-but-empty world section is a real override.
// KINDS: K keyed scalars (section = {key:"text"}; world overrides single keys)  R rows (JSON array; world replaces whole)
//        T text blob (JSON string, parsed by the existing parsers)               N nested doc (any JSON; world replaces whole)
// DEPENDS ON: mb_json.hpp. USED BY: tests/test_userconfig.cpp (engine wiring comes in S2b).
// ponytail: single store object, no locking: C++ and Lua writers run on the game thread (assumption, plan 2026-12-08). Every write re-reads the file first so the other side's changes survive.
#pragma once
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "mb_json.hpp"

namespace mbuc
{
    namespace fs = std::filesystem;
    using mbj::J;

    // WHAT: the default FleetSettings.ini text (documents every key). reload_config writes it when no INI exists; uc_ini_text() uses it as the base layer.
    // WHY: one constant, so the file text and the userConfig base layer cannot drift. Its lines are data, not comments of this file.
    inline constexpr const char* DEFAULT_INI =
        "# MiningBench.ini - set your own values. Lines starting with # are comments.\n"
        "# enabled: 1 = mod active, 0 = off\n"
        "enabled=1\n"
        "# resource: item name (object name or display name) or numeric item id to mine\n"
        "resource=\n"
        "# amount: ore amount to mine on this row (ore gained); 0 = unlimited (mine until cargo full)\n"
        "amount=0\n"
        "# dock_id: numeric dock ID (see docks.txt / Mining tab) OR the dock's in-game name (case-insensitive exact match first, then contains; must match exactly one dock)\n"
        "dock_id=0\n"
        "# dock_name_filter: optional. If non-empty, the dock whose in-game name equals (else contains) this text is used and dock_id is ignored\n"
        "dock_name_filter=\n"
        "# range_raw: raw PNum Value passed to MiningBeacon::SetRange once per dock (scale unknown, see 'Range raw' log lines). 0 = leave unchanged\n"
        "range_raw=0\n"
        "# max_radius: legacy, ignored (kept so old INIs parse)\n"
        "max_radius=50km\n"
        "# radius: mining radius, e.g. 5km, 2500m or plain meters; replaces range_raw when set. UNCALIBRATED scale\n"
        "radius=\n"
        "# per-ship overrides: add sections [ship.<id>] at the END of the file with keys enabled, repeat, resource, amount, items, dock_id, dock_name_filter, radius, idle_seconds; missing key = global value\n"
        "# items: per-ship ordered queue ITEM_Cobalt:500,ITEM_Graphite:500; replaces resource/amount\n"
        "# idle_seconds: mining loop idle limit: go home after this many idle seconds (no rock in range / no ore gained); refuel stall halt after wait_seconds. 0 = off\n"
        "idle_seconds=0\n"
        "# log_interval_seconds: how often the ship scan / discovery runs\n"
        "log_interval_seconds=10\n"
        "# order_retry_seconds: min seconds between order attempts per ship\n"
        "order_retry_seconds=30\n"
        "# max_attempts: max order attempts per ship per game session\n"
        "max_attempts=3\n"
        "# repeat: 1 = after unloading undock and mine again, 0 = stop and wait (per-ship key allowed). Not acted on yet in M3a\n"
        "repeat=0\n"
        "# record: no effect since 0.0.1 (recorder removed)\n"
        "record=0\n"
        "# record_interval_seconds: seconds between recorder lines (global only)\n"
        "record_interval_seconds=2\n"
        "# flee_on_target: 1 = a ship targeted by a hostile (2 samples in a row) or in combat flees to a dock like after a hull hit (global only)\n"
        "flee_on_target=1\n"
        "# path_clearance_m: clear-path check, metres kept from a rock beyond its block radius (0-100, global only)\n"
        "path_clearance_m=4\n"
        "# bubble_clearance_m: bubble reflex, metres beyond ship radius + rock block radius (0-100, global only)\n"
        "bubble_clearance_m=6\n"
        "# flee_target_range_km: a hostile targeter farther than this many km does not trigger the flee (1-100, global only)\n"
        "flee_target_range_km=5\n"
        "# flee_resume: 1 = a pool miner that fled and docked resumes mining once its hull is back to 80% and it was calm, 0 = stays stopped (global only)\n"
        "flee_resume=1\n"
        "# flee_resume_calm_s: seconds without a hostile sign before the flee resume (1-3600, global only)\n"
        "flee_resume_calm_s=120\n"
        "# low_power_return: 1 = a ship in low power for 10 s while flying or mining goes to dock to refuel like fuel low, 0 = off (global only)\n"
        "low_power_return=1\n"
        "# reactor_auto_input: 1 = reactors of active mining ships get bAutoInputFuel on (at task start and every 60 s), 0 = off (global only)\n"
        "reactor_auto_input=1\n"
        "# refuel_dock_id: numeric dock id OR in-game dock name of the refuel dock (empty = none; per-ship key allowed)\n"
        "refuel_dock_id=\n";

    enum Kind { K, R, T, N };

    // WHAT: legacy .txt -> JSON rows text for an R section ("tags", "poolPins"). Set by the engine (mod_mine.hpp) to the same parsers state_load used; empty = .txt not convertible (import aborts, originals kept).
    inline std::function<bool(const std::string& sec, const std::string& txt, std::string& rows_json)> g_uc_legacy_rows;

    // WHAT: section registry = the plan Inventory. name -> kind. "haulRoute_<rid>" is T too (one per convoy).
    inline bool uc_kind(const std::string& sec, Kind& k)
    {
        static const std::map<std::string, Kind> M = {
            {"ini", K}, {"iniShips", N}, {"danger", K}, {"ui", K}, {"ships", N},
            {"roles", T}, {"roleGroups", T}, {"escort", T}, {"attack", T}, {"defend", T}, {"clean", T},
            {"haulGroups", T}, {"haulRoute", T}, {"roleTags", T}, {"names", T},
            {"tags", R}, {"poolPins", R}, {"shipsExtra", R}};
        auto it = M.find(sec);
        if (it != M.end()) { k = it->second; return true; }
        if (sec.rfind("haulRoute_", 0) == 0 && sec.size() > 10) { k = T; return true; }
        return false;
    }

    // ---------------------------------------------------------------- files
    inline bool uc_read(const fs::path& p, std::string& out)
    {
        std::ifstream f(p, std::ios::binary);
        if (!f) return false;
        std::ostringstream ss; ss << f.rdbuf(); out = ss.str();
        return true;
    }
    // WHAT: writes data to p.tmp, then renames over p. false on any failure (p untouched unless the rename itself failed).
    inline bool uc_write_atomic(const fs::path& p, const std::string& data)
    {
        std::error_code ec;
        fs::path tmp = p; tmp += ".tmp";
        { std::ofstream o(tmp, std::ios::binary | std::ios::trunc); if (!o) return false; o << data; o.flush(); if (!o) { o.close(); fs::remove(tmp, ec); return false; } }
        fs::rename(tmp, p, ec);
        if (ec) { fs::remove(tmp, ec); return false; }
        return true;
    }
    // WHAT: yyyymmdd-hhmmss local time.
    inline std::string uc_stamp()
    {
        std::time_t t = std::time(nullptr); std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        char b[32]; std::strftime(b, sizeof b, "%Y%m%d-%H%M%S", &tm);
        return b;
    }
    inline fs::path uc_unique(const fs::path& p)
    {
        std::error_code ec;
        if (!fs::exists(p, ec)) return p;
        for (int i = 1; i < 10000; ++i) { fs::path q = p; q += "." + std::to_string(i); if (!fs::exists(q, ec)) return q; }
        return p;   // ponytail: 10000 copies in one second does not happen
    }

    // ---------------------------------------------------------------- store
    struct Store
    {
        fs::path path;                  // userConfig.json
        J root;                         // always a well-formed {"version","global","worlds"} object
        bool readonly = false;          // file version > 1: reads work, every write is refused
        bool unreadable = false;        // file exists but cannot be read (locked) or its corrupt copy (.bad) failed: root keeps the last good value, every write is refused
        bool ver_logged = false;
        std::vector<std::string> log;   // caller drains (one line each, no engine types)
    };

    inline J uc_empty_root()
    {
        J r = J::obj();
        r.o["version"] = J::num(1); r.o["global"] = J::obj(); r.o["worlds"] = J::obj();
        return r;
    }

    // WHAT: (re)reads st.path into st.root. Missing/blank file = empty. Unparseable or wrong shape = copy to userConfig.<stamp>.bad (never overwrites an
    //       existing .bad: a counter suffix is added) and treat as empty. version > 1 = readonly (logged once).
    // Test seam: replaces the .bad copy step (src, dst -> ok). Empty = fs::copy_file.
    inline std::function<bool(const fs::path&, const fs::path&)> g_uc_copy_bad;

    inline void uc_reload(Store& st, const std::string& stamp)
    {
        const bool was_unreadable = st.unreadable;
        st.readonly = false; st.unreadable = false;
        std::string txt;
        if (!uc_read(st.path, txt))
        {
            std::error_code ec;
            if (fs::exists(st.path, ec))
            {   // exists but unreadable (locked / permission / not a file): keep the last good root, never write over it
                st.unreadable = true;
                if (!was_unreadable) st.log.push_back("userConfig.json exists but cannot be read (locked?): changes are not saved until it can be read");
                return;
            }
            st.root = uc_empty_root();   // missing file = empty
            return;
        }
        st.root = uc_empty_root();
        if (txt.find_first_not_of(" \t\r\n") == std::string::npos) return;
        J v; std::string err;
        bool ok = mbj::parse(txt, v, &err) && v.is_obj();
        if (ok) { const J* g = v.get("global"); const J* w = v.get("worlds"); ok = (!g || g->is_obj()) && (!w || w->is_obj()); }
        if (ok) { const J* ver = v.get("version"); ok = !ver || ver->t == J::Num; }
        if (!ok)
        {
            fs::path bad = st.path.parent_path() / ("userConfig." + stamp + ".bad");
            bad = uc_unique(bad);
            std::error_code ec; bool copied;
            if (g_uc_copy_bad) copied = g_uc_copy_bad(st.path, bad);
            else { fs::copy_file(st.path, bad, fs::copy_options::none, ec); copied = !ec && fs::exists(bad, ec); }
            if (copied) st.log.push_back("userConfig.json corrupt (" + err + "), copied to " + bad.filename().string() + ", using empty config");
            else
            {   // no backup of the corrupt file: never overwrite it
                st.unreadable = true;
                if (!was_unreadable) st.log.push_back("userConfig.json corrupt (" + err + ") and the .bad copy failed: using empty config, changes are not saved");
            }
            return;
        }
        long long ver = 1;
        if (const J* vv = v.get("version")) ver = std::atoll(vv->s.c_str());
        if (!v.get("global")) v.o["global"] = J::obj();
        if (!v.get("worlds")) v.o["worlds"] = J::obj();
        if (ver > 1)
        {
            st.readonly = true;
            if (!st.ver_logged) { st.ver_logged = true; st.log.push_back("userConfig.json version " + std::to_string(ver) + " is newer than 1: read-only"); }
        }
        else v.o["version"] = J::num(1);
        st.root = std::move(v);
    }
    inline Store uc_load(const fs::path& path, const std::string& stamp)
    {
        Store st; st.path = path; uc_reload(st, stamp); return st;
    }

    // ---------------------------------------------------------------- resolve
    inline const J* uc_sec(const Store& st, const std::string& world, const std::string& sec)
    {
        if (!world.empty())
            if (const J* w = st.root.get("worlds")) if (const J* wo = w->get(world)) if (const J* s = wo->get(sec)) return s;
        if (const J* g = st.root.get("global")) return g->get(sec);
        return nullptr;
    }
    // WHAT: K value: world section key, else global section key, else def.
    inline std::string uc_get(const Store& st, const std::string& world, const std::string& sec, const std::string& key, const std::string& def = "")
    {
        auto at = [&](const J* s) -> const J* { if (!s || !s->is_obj()) return nullptr; const J* v = s->get(key); return (v && (v->t == J::Str || v->t == J::Num)) ? v : nullptr; };
        const J* v = nullptr;
        if (!world.empty())
            if (const J* w = st.root.get("worlds")) if (const J* wo = w->get(world)) v = at(wo->get(sec));
        if (!v) if (const J* g = st.root.get("global")) v = at(g->get(sec));
        return v ? v->s : def;
    }
    // WHAT: T value: world text else global text else "".
    inline std::string uc_text(const Store& st, const std::string& world, const std::string& sec)
    {
        const J* s = uc_sec(st, world, sec);
        return (s && s->t == J::Str) ? s->s : std::string();
    }

    // ---------------------------------------------------------------- write (read-modify-write)
    // WHAT: reloads the file, runs fn on the fresh root, writes atomically, re-reads to verify the bytes. false = refused (readonly) or failed; file unchanged then.
    inline bool uc_mutate(Store& st, const std::string& stamp, const std::function<bool(J&)>& fn)
    {
        uc_reload(st, stamp);
        if (st.readonly) return false;
        if (st.unreadable) { st.log.push_back("userConfig.json write refused: file is unreadable or its .bad copy failed"); return false; }
        J r = st.root;
        if (!fn(r)) return false;
        const std::string data = mbj::dump(r);
        if (!uc_write_atomic(st.path, data)) { st.log.push_back("userConfig.json write failed"); return false; }
        std::string back;
        if (!uc_read(st.path, back) || back != data) { st.log.push_back("userConfig.json verify failed"); return false; }
        st.root = std::move(r);
        return true;
    }
    inline J& uc_target(J& r, const std::string& world)
    {
        J& base = world.empty() ? r.o["global"] : r.o["worlds"].o[world];
        if (!base.is_obj()) base = J::obj();
        return base;
    }
    // WHAT: sets one K key (world "" = global).
    inline bool uc_set(Store& st, const std::string& stamp, const std::string& world, const std::string& sec, const std::string& key, const std::string& val)
    {
        return uc_mutate(st, stamp, [&](J& r) { J& t = uc_target(r, world); J& s = t.o[sec]; if (!s.is_obj()) s = J::obj(); s.o[key] = J::str(val); return true; });
    }
    // WHAT: sets a whole section (R/T/N value; also K object). World "" = global. A world section replaces the global one as a whole.
    inline bool uc_set_section(Store& st, const std::string& stamp, const std::string& world, const std::string& sec, const J& val)
    {
        return uc_mutate(st, stamp, [&](J& r) { uc_target(r, world).o[sec] = val; return true; });
    }
    // WHAT: removes one K key (key given) or a whole section (key null). A K section left empty is dropped; a world left without sections is dropped.
    inline bool uc_clear(Store& st, const std::string& stamp, const std::string& world, const std::string& sec, const char* key = nullptr)
    {
        return uc_mutate(st, stamp, [&](J& r) {
            J& t = uc_target(r, world);
            auto it = t.o.find(sec);
            if (it != t.o.end())
            {
                if (key && it->second.is_obj()) { it->second.o.erase(key); if (it->second.o.empty()) t.o.erase(it); }
                else if (!key) t.o.erase(it);
            }
            if (!world.empty() && t.o.empty()) r.o["worlds"].o.erase(world);
            return true; });
    }
    // WHAT: first save of a new game: worlds._new -> worlds.<newkey>. New key without an entry: moved. With an entry: _new replaces it and a log line says so.
    inline bool uc_rename_new(Store& st, const std::string& stamp, const std::string& newkey)
    {
        if (newkey.empty() || newkey == "_new") return false;
        std::string note;
        bool ok = uc_mutate(st, stamp, [&](J& r) {
            J& w = r.o["worlds"];
            auto it = w.o.find("_new");
            if (it == w.o.end()) return false;
            if (w.o.count(newkey)) note = "userConfig world '" + newkey + "' replaced by the new game's settings (_new)";
            J v = std::move(it->second); w.o.erase("_new"); w.o[newkey] = std::move(v);
            return true; });
        if (!note.empty() && ok) st.log.push_back(note);
        return ok;
    }

    // ---------------------------------------------------------------- INI text
    // WHAT: the text the existing FleetSettings.ini parser reads: DEFAULT_INI, then global ini keys, then world ini keys (later keys win in that parser),
    //       then [ship.<id>] sections (world's iniShips replaces the global one as a whole). Empty store = DEFAULT_INI unchanged.
    inline std::string uc_ini_text(const Store& st, const std::string& world)
    {
        auto clean = [](std::string v) { for (char& c : v) if (c == '\n' || c == '\r') c = ' '; return v; };
        std::string o = DEFAULT_INI;
        auto keys = [&](const J* s) { if (s && s->is_obj()) for (const auto& kv : s->o) if (kv.second.t == J::Str || kv.second.t == J::Num) o += kv.first + "=" + clean(kv.second.s) + "\n"; };
        const J* g = st.root.get("global");
        keys(g ? g->get("ini") : nullptr);
        if (!world.empty()) if (const J* w = st.root.get("worlds")) if (const J* wo = w->get(world)) keys(wo->get("ini"));
        const J* ships = uc_sec(st, world, "iniShips");
        if (ships && ships->is_obj())
            for (const auto& sh : ships->o) { o += "[ship." + sh.first + "]\n"; keys(&sh.second); }
        return o;
    }

    // ---------------------------------------------------------------- importer
    struct ImpItem
    {
        fs::path file;
        std::string section;    // "" = backup only (.bak/.tmp leftovers, MiningBench.ini when FleetSettings.ini exists)
        Kind kind = T;
    };
    struct ImpPlan { fs::path dir; std::vector<ImpItem> items; };

    // WHAT: lists every legacy config file in dir (plan Inventory). Pure scan, nothing is changed.
    inline ImpPlan uc_import_plan(const fs::path& dir)
    {
        ImpPlan p; p.dir = dir;
        std::error_code ec;
        struct F { const char* file; const char* sec; Kind k; };
        static const F FILES[] = {
            {"FleetSettings.ini", "ini", K}, {"FleetDanger.txt", "danger", K}, {"FleetUiPrefs.txt", "ui", K}, {"FleetShips.json", "ships", N},
            {"FleetRoles.txt", "roles", T}, {"FleetRoleGroups.txt", "roleGroups", T}, {"FleetEscort.txt", "escort", T}, {"FleetAttack.txt", "attack", T},
            {"FleetDefend.txt", "defend", T}, {"FleetClean.txt", "clean", T}, {"FleetHaulGroups.txt", "haulGroups", T}, {"FleetHaulRoute.txt", "haulRoute", T},
            {"FleetRoleTags.txt", "roleTags", T}, {"FleetNames.txt", "names", T},
            {"FleetTags.json", "tags", R}, {"FleetPoolPins.json", "poolPins", R}, {"MiningShipsExtra.json", "shipsExtra", R}};
        auto add = [&](const std::string& name, const std::string& sec, Kind k) {
            if (fs::is_regular_file(dir / name, ec)) p.items.push_back({dir / name, sec, k});
            for (const char* ext : {".bak", ".tmp"}) if (fs::is_regular_file(dir / (name + ext), ec)) p.items.push_back({dir / (name + ext), "", k});
        };
        for (const F& f : FILES) add(f.file, f.sec, f.k);
        // legacy rows as .txt (FleetTags.txt, FleetPoolPins.txt): imported only when the .json is absent (state_load rule: json wins); else backup only
        for (const char* nm : {"FleetTags", "FleetPoolPins"})
        {
            const std::string t = std::string(nm) + ".txt";
            if (!fs::is_regular_file(dir / t, ec)) continue;
            const bool haveJson = fs::is_regular_file(dir / (std::string(nm) + ".json"), ec);
            p.items.push_back({dir / t, haveJson ? "" : (std::string(nm) == "FleetTags" ? "tags" : "poolPins"), R});
        }
        // MiningBench.ini: source of "ini" only when FleetSettings.ini is absent (today's migration); always backed up and deleted (user 2026-12-08)
        const bool haveFleetIni = fs::is_regular_file(dir / "FleetSettings.ini", ec);
        add("MiningBench.ini", haveFleetIni ? "" : "ini", K);
        // per-convoy haul routes FleetHaulRoute_<rid>.txt (+ .bak/.tmp)
        if (fs::is_directory(dir, ec))
            for (const auto& e : fs::directory_iterator(dir, ec))
            {
                const std::string n = e.path().filename().string();
                if (n.rfind("FleetHaulRoute_", 0) != 0) continue;
                std::string stem = n, ext;
                for (const char* x : {".bak", ".tmp"}) { std::string xs = x; if (stem.size() > xs.size() && stem.compare(stem.size() - xs.size(), xs.size(), xs) == 0) { stem.resize(stem.size() - xs.size()); ext = xs; } }
                if (stem.size() < 20 || stem.compare(stem.size() - 4, 4, ".txt") != 0) continue;
                const std::string rid = stem.substr(15, stem.size() - 19);
                if (rid.empty() || rid.find_first_not_of("0123456789") != std::string::npos) continue;
                p.items.push_back({e.path(), ext.empty() ? "haulRoute_" + rid : std::string(), T});
            }
        return p;
    }

    // WHAT: same line rules as the FleetSettings.ini parser in reload_config (comments/blank skipped, [ship.<digits>] sections, other sections ignored).
    inline void uc_parse_ini(const std::string& text, J& kv, J& ships)
    {
        auto trim = [](const std::string& s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == std::string::npos ? std::string() : s.substr(a, b - a + 1); };
        kv = J::obj(); ships = J::obj();
        J* cur = &kv;
        std::istringstream in(text); std::string line;
        while (std::getline(in, line))
        {
            line = trim(line);
            if (line.empty() || line[0] == '#') continue;
            if (line[0] == '[')
            {
                auto rb = line.find(']');
                std::string name = trim(line.substr(1, rb == std::string::npos ? std::string::npos : rb - 1));
                cur = nullptr;
                if (name.rfind("ship.", 0) == 0)
                {
                    std::string num = trim(name.substr(5));
                    if (!num.empty() && num.find_first_not_of("0123456789") == std::string::npos)
                    {
                        // same id spelled twice ("007" vs "7") maps to one section in the old parser (to_int): normalise by value
                        std::string id = std::to_string(std::atoll(num.c_str()));
                        J& s = ships.o[id]; if (!s.is_obj()) s = J::obj(); cur = &s;
                    }
                }
                continue;
            }
            auto eq = line.find('=');
            if (eq == std::string::npos || !cur) continue;
            cur->o[trim(line.substr(0, eq))] = J::str(trim(line.substr(eq + 1)));
        }
    }
    // WHAT: key=value lines (FleetDanger.txt, FleetUiPrefs.txt) -> K object. Blank/# lines skipped; text before the first '=' is the key.
    inline J uc_parse_kv(const std::string& text)
    {
        J k, ignore;
        uc_parse_ini(text, k, ignore);
        return k;
    }

    // WHAT: plan steps 1-5. Already "imported" -> true, no change. Nothing to import -> only the "imported" marker (files 0) is written.
    //   1 read + parse every source (any failure: abort, originals kept)   2 add sections to GLOBAL (existing global sections win), write + re-read verify
    //   3 copy every legacy file (incl. .bak/.tmp, MiningBench.ini) to backup_dir + verify bytes   4 delete originals   5 set "imported" {"at","files"}.
    // Any failure before step 4 keeps all originals; a retry on the next start is safe (idempotent).
    inline bool uc_import_run(const ImpPlan& plan, Store& st, const fs::path& backup_dir, const std::string& stamp)
    {
        uc_reload(st, stamp);
        if (st.readonly) return false;
        if (st.unreadable) { st.log.push_back("userConfig import aborted, originals kept: blocked by " + st.path.filename().string() + " (unreadable or its .bad copy failed)"); return false; }
        if (st.root.get("imported")) return true;
        // nothing to import: still write the marker (user 2026-12-08), so later stray legacy files are never imported over newer settings
        if (plan.items.empty())
            return uc_mutate(st, stamp, [&](J& r) { J m = J::obj(); m.o["at"] = J::str(stamp); m.o["files"] = J::num(0); r.o["imported"] = m; return true; });
        auto fail = [&](const std::string& why) { st.log.push_back("userConfig import aborted, originals kept: " + why); return false; };
        // 1 read
        std::vector<std::string> bytes(plan.items.size());
        std::vector<std::pair<std::string, J>> secs;
        for (size_t i = 0; i < plan.items.size(); ++i)
        {
            const ImpItem& it = plan.items[i];
            if (!uc_read(it.file, bytes[i])) return fail("cannot read " + it.file.filename().string());
            if (it.section.empty()) continue;
            if (it.section == "ini")
            {
                J kv, ships; uc_parse_ini(bytes[i], kv, ships);
                secs.push_back({"ini", kv});
                if (!ships.o.empty()) secs.push_back({"iniShips", ships});
            }
            else if (it.kind == K) secs.push_back({it.section, uc_parse_kv(bytes[i])});
            else if (it.kind == T) secs.push_back({it.section, J::str(bytes[i])});
            else
            {
                J v; std::string err;
                if (it.file.extension() == ".txt")
                {
                    std::string js;
                    if (!g_uc_legacy_rows || !g_uc_legacy_rows(it.section, bytes[i], js)) return fail("cannot convert " + it.file.filename().string());
                    if (!mbj::parse(js, v, &err)) return fail(it.file.filename().string() + " conversion invalid (" + err + ")");
                }
                else if (!mbj::parse(bytes[i], v, &err)) return fail(it.file.filename().string() + " is not valid JSON (" + err + ")");
                secs.push_back({it.section, v});
            }
        }
        // 2 write global (+ verify inside uc_mutate)
        if (!uc_mutate(st, stamp, [&](J& r) { J& g = r.o["global"]; for (auto& s : secs) if (!g.o.count(s.first)) g.o[s.first] = s.second; return true; }))
            return fail("cannot write userConfig.json");
        // 3 backup + verify
        std::error_code ec;
        fs::create_directories(backup_dir, ec);
        if (!fs::is_directory(backup_dir, ec)) return fail("cannot create backup folder");
        for (size_t i = 0; i < plan.items.size(); ++i)
        {
            fs::path dst = uc_unique(backup_dir / plan.items[i].file.filename());
            std::string back;
            if (!uc_write_atomic(dst, bytes[i]) || !uc_read(dst, back) || back != bytes[i]) return fail("backup of " + plan.items[i].file.filename().string() + " failed");
        }
        // 4 delete originals
        bool allGone = true;
        for (const ImpItem& it : plan.items) { fs::remove(it.file, ec); if (ec || fs::exists(it.file)) { allGone = false; st.log.push_back("userConfig import: cannot delete " + it.file.filename().string()); } }
        if (!allGone) return false;
        // 5 mark
        if (!uc_mutate(st, stamp, [&](J& r) { J m = J::obj(); m.o["at"] = J::str(stamp); m.o["files"] = J::num((long long)plan.items.size()); r.o["imported"] = m; return true; })) return false;
        st.log.push_back("userConfig import done: " + std::to_string(plan.items.size()) + " legacy files backed up to " + backup_dir.filename().string() + " and removed");
        return true;
    }
}
