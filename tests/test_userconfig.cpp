// FILE: tests/test_userconfig.cpp
// WHAT: unit checks for mb_json.hpp + mb_ucore.hpp (userConfig.json core: round-trip, resolve, read-modify-write, corrupt/.bad, version, _new rename, importer, INI text).
// RUN: tests\run.ps1 (step test_userconfig), from the repo root (reads tests/data/userConfig.golden.json). DEPENDS ON: mb_json.hpp, mb_ucore.hpp, mb_logic.hpp (trim/to_int, std only).
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

#include "mb_logic.hpp"
#include "mb_ucore.hpp"

using namespace mbuc;
namespace fs = std::filesystem;

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static std::string rd(const fs::path& p) { std::string s; uc_read(p, s); return s; }
static void wr(const fs::path& p, const std::string& s) { std::ofstream o(p, std::ios::binary | std::ios::trunc); o << s; }
static bool has(const Store& st, const std::string& frag) { for (const auto& l : st.log) if (l.find(frag) != std::string::npos) return true; return false; }
static int count_ext(const fs::path& d, const std::string& ext) { int n = 0; for (const auto& e : fs::directory_iterator(d)) if (e.path().extension() == ext) ++n; return n; }

// copy of the INI parser loop in reload_config (mb_config.hpp), kept verbatim to prove the text trick changes nothing
static void old_parse(const std::string& text, std::map<std::string, std::string>& kv, std::map<int, std::map<std::string, std::string>>& skv)
{
    std::istringstream f(text);
    std::map<std::string, std::string>* cur = &kv;
    std::string line;
    while (std::getline(f, line))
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
                if (!num.empty() && num.find_first_not_of("0123456789") == std::string::npos) cur = &skv[to_int(num, -1)];
            }
            continue;
        }
        auto eq = line.find('=');
        if (eq == std::string::npos || !cur) continue;
        (*cur)[trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
}

int main()
{
    const fs::path tmp = fs::temp_directory_path() / ("uc_test_" + std::to_string((long long)std::time(nullptr)));
    fs::remove_all(tmp); fs::create_directories(tmp);
    const std::string ST = "20261208-120000";

    // ---- JSON round-trip + unicode + canonical golden
    {
        std::string g = rd("tests/data/userConfig.golden.json");
        CHECK(!g.empty());
        mbj::J v; std::string err;
        CHECK(mbj::parse(g, v, &err));
        CHECK(mbj::dump(v) == g);   // golden fixture is canonical: sorted keys, 2-space indent, trailing newline
        CHECK(g.back() == '\n');
        const mbj::J* names = v.get("global")->get("names");
        CHECK(names && names->s == "1|\xC3\x9Cn\xC3\xAF \xE2\x9C\x93 \xF0\x9F\x98\x80\n2|Bob \"B\" \\ x\n");
        mbj::J u; CHECK(mbj::parse("{\"b\":1,\"a\":\"\\u00dc\\ud83d\\ude00\\u0041\\n\",\"c\":[true,false,null,-1.5e3,0]}", u));
        CHECK(u.get("a")->s == "\xC3\x9C\xF0\x9F\x98\x80" "A\n");
        CHECK(mbj::dump(u) == "{\n  \"a\": \"\xC3\x9C\xF0\x9F\x98\x80" "A\\n\",\n  \"b\": 1,\n  \"c\": [\n    true,\n    false,\n    null,\n    -1.5e3,\n    0\n  ]\n}\n");
        mbj::J bad;
        CHECK(!mbj::parse("{\"a\":1,}", bad));
        CHECK(!mbj::parse("{\"a\":1} x", bad));
        CHECK(!mbj::parse("[1,2", bad));
        CHECK(!mbj::parse("{\"a\":\"\\q\"}", bad));
        CHECK(mbj::parse("\xEF\xBB\xBF[]", bad));   // BOM accepted
    }

    // ---- resolve order + present-empty override (uses the golden file as the store)
    {
        fs::path d = tmp / "resolve"; fs::create_directories(d);
        fs::copy_file("tests/data/userConfig.golden.json", d / "userConfig.json");
        Store st = uc_load(d / "userConfig.json", ST);
        CHECK(!st.readonly && st.log.empty());
        CHECK(uc_get(st, "", "danger", "level", "9") == "2");              // global
        CHECK(uc_get(st, "alpha", "danger", "level", "9") == "2");         // world has no danger section -> global
        CHECK(uc_get(st, "_new", "danger", "miner", "9") == "0");          // world override
        CHECK(uc_get(st, "_new", "danger", "level", "9") == "2");          // key not overridden -> global
        CHECK(uc_get(st, "alpha", "danger", "nokey", "dflt") == "dflt");   // nothing -> code default
        CHECK(uc_get(st, "nosuch", "danger", "miner", "9") == "1");        // unknown world -> global
        CHECK(uc_text(st, "", "names").find("Bob") != std::string::npos);
        CHECK(uc_text(st, "alpha", "names") == "");                        // present-empty world text overrides global
        const mbj::J* pp = uc_sec(st, "alpha", "poolPins");
        CHECK(pp && pp->t == mbj::J::Arr && pp->a.empty());                // present-empty rows override global rows
        CHECK(uc_sec(st, "", "poolPins")->a.size() == 2);
        CHECK(uc_sec(st, "nosuch", "poolPins")->a.size() == 2);
        CHECK(uc_sec(st, "", "roles") == nullptr);
        Kind k; CHECK(uc_kind("ini", k) && k == K); CHECK(uc_kind("poolPins", k) && k == R); CHECK(uc_kind("names", k) && k == T);
        CHECK(uc_kind("ships", k) && k == N); CHECK(uc_kind("haulRoute_3", k) && k == T); CHECK(!uc_kind("PoolAssign", k));
    }

    // ---- read-modify-write keeps other sections, also when another writer changed the file meanwhile
    {
        fs::path d = tmp / "rmw"; fs::create_directories(d);
        fs::copy_file("tests/data/userConfig.golden.json", d / "userConfig.json");
        Store a = uc_load(d / "userConfig.json", ST);
        Store b = uc_load(d / "userConfig.json", ST);            // second writer (e.g. Lua side) with a stale view
        CHECK(uc_set(a, ST, "alpha", "danger", "miner", "1"));
        CHECK(uc_set(b, ST, "", "ui", "text_size_pct", "150"));  // must not undo a's write
        Store c = uc_load(d / "userConfig.json", ST);
        CHECK(uc_get(c, "alpha", "danger", "miner", "x") == "1");
        CHECK(uc_get(c, "", "ui", "text_size_pct", "x") == "150");
        CHECK(uc_get(c, "", "danger", "level", "x") == "2");     // untouched section survives
        CHECK(uc_sec(c, "", "poolPins")->a.size() == 2);
        CHECK(uc_text(c, "alpha", "names") == "");               // present-empty survives
        CHECK(c.root.get("imported") != nullptr);
        CHECK(uc_set_section(c, ST, "alpha", "roles", mbj::J::str("1|Haul\n")));
        CHECK(uc_text(c, "alpha", "roles") == "1|Haul\n");
        CHECK(uc_clear(c, ST, "alpha", "danger", "miner"));      // last key -> section dropped
        CHECK(c.root.get("worlds")->get("alpha")->get("danger") == nullptr);
        CHECK(uc_clear(c, ST, "alpha", "roles"));
        CHECK(uc_clear(c, ST, "alpha", "names"));
        CHECK(uc_clear(c, ST, "alpha", "poolPins"));
        CHECK(uc_clear(c, ST, "alpha", "iniShips"));
        CHECK(c.root.get("worlds")->get("alpha") == nullptr);    // world without sections dropped
        CHECK(!fs::exists(d / "userConfig.json.tmp"));
    }

    // ---- corrupt -> .bad copy + empty; .bad never overwritten; empty file is not corrupt
    {
        fs::path d = tmp / "bad"; fs::create_directories(d);
        wr(d / "userConfig.json", "{ not json");
        Store s1 = uc_load(d / "userConfig.json", ST);
        CHECK(has(s1, "corrupt"));
        CHECK(s1.root.get("global")->o.empty() && s1.root.get("worlds")->o.empty());
        CHECK(fs::exists(d / ("userConfig." + ST + ".bad")));
        CHECK(rd(d / ("userConfig." + ST + ".bad")) == "{ not json");
        wr(d / "userConfig.json", "[1,2]");                      // second corruption, same second: must not overwrite
        Store s2 = uc_load(d / "userConfig.json", ST);
        CHECK(count_ext(d, ".bad") == 1 || count_ext(d, ".1") == 1);
        CHECK(rd(d / ("userConfig." + ST + ".bad")) == "{ not json");
        CHECK(rd(d / ("userConfig." + ST + ".bad.1")) == "[1,2]");
        wr(d / "userConfig.json", "{\"version\":1,\"global\":[]}");   // wrong shape = corrupt too
        Store s3 = uc_load(d / "userConfig.json", ST);
        CHECK(has(s3, "corrupt") && fs::exists(d / ("userConfig." + ST + ".bad.2")));
        wr(d / "userConfig.json", "  \n");
        Store s4 = uc_load(d / "userConfig.json", ST);
        CHECK(s4.log.empty());
        CHECK(uc_set(s4, ST, "", "ui", "k", "v"));               // writing over a corrupt/empty file works and yields a valid file
        CHECK(uc_get(uc_load(d / "userConfig.json", ST), "", "ui", "k") == "v");
        Store s5 = uc_load(d / "missing.json", ST);              // missing = empty, no .bad
        CHECK(s5.log.empty());
    }

    // ---- version 2 = read-only, logged once
    {
        fs::path d = tmp / "ver"; fs::create_directories(d);
        const std::string v2 = "{\n  \"global\": {\n    \"ui\": {\n      \"k\": \"v\"\n    }\n  },\n  \"version\": 2,\n  \"worlds\": {}\n}\n";
        wr(d / "userConfig.json", v2);
        Store s = uc_load(d / "userConfig.json", ST);
        CHECK(s.readonly && has(s, "read-only") && s.log.size() == 1);
        CHECK(uc_get(s, "", "ui", "k") == "v");                  // reads work
        CHECK(!uc_set(s, ST, "", "ui", "k", "w"));               // writes refused
        CHECK(!uc_clear(s, ST, "", "ui"));
        CHECK(!uc_rename_new(s, ST, "x"));
        CHECK(s.log.size() == 1);                                // logged once only
        CHECK(rd(d / "userConfig.json") == v2);                  // file untouched
        CHECK(count_ext(d, ".bad") == 0);
    }

    // ---- _new rename: both cases
    {
        fs::path d = tmp / "ren"; fs::create_directories(d);
        Store s = uc_load(d / "userConfig.json", ST);
        CHECK(!uc_rename_new(s, ST, "slot1"));                   // nothing to move
        CHECK(uc_set(s, ST, "_new", "danger", "miner", "0"));
        CHECK(uc_rename_new(s, ST, "slot1"));                    // new key has no entry: moved
        CHECK(s.root.get("worlds")->get("_new") == nullptr);
        CHECK(uc_get(s, "slot1", "danger", "miner", "x") == "0");
        CHECK(s.log.empty());
        CHECK(uc_set(s, ST, "slot1", "danger", "level", "3"));
        CHECK(uc_set(s, ST, "_new", "danger", "miner", "1"));
        CHECK(uc_rename_new(s, ST, "slot1"));                    // entry exists: _new replaces it, a line is logged
        CHECK(uc_get(s, "slot1", "danger", "miner", "x") == "1");
        CHECK(uc_get(s, "slot1", "danger", "level", "x") == "x");   // old slot1 content is gone (replaced, not merged)
        CHECK(has(s, "replaced") && s.root.get("worlds")->get("_new") == nullptr);
    }

    // ---- exists but unreadable (a directory sits in place of the file): last root kept, every write refused, file untouched
    {
        fs::path d = tmp / "unr"; fs::create_directories(d);
        fs::path uc = d / "userConfig.json";
        wr(uc, "{\"version\":1,\"global\":{\"danger\":{\"miner\":\"1\"}},\"worlds\":{}}");
        Store s = uc_load(uc, ST);
        CHECK(uc_get(s, "", "danger", "miner", "x") == "1" && !s.unreadable);
        fs::remove(uc); fs::create_directories(uc);
        uc_reload(s, ST);
        CHECK(s.unreadable && uc_get(s, "", "danger", "miner", "x") == "1" && has(s, "cannot be read"));   // old root kept, logged
        CHECK(!uc_set(s, ST, "", "danger", "miner", "0") && fs::is_directory(uc) && has(s, "write refused"));
        ImpPlan p; p.dir = d; p.items.push_back({uc, "x", T});
        s.log.clear();
        CHECK(!uc_import_run(p, s, d / "bk", ST) && has(s, "blocked by userConfig.json"));   // abort line names the blocker
        fs::remove(uc);
        CHECK(uc_set(s, ST, "", "danger", "miner", "0") && !s.unreadable && uc_get(s, "", "danger", "miner", "x") == "0");   // readable again: writes work
    }
    // ---- corrupt file and the .bad copy fails: no write, the corrupt file stays as it is
    {
        fs::path d = tmp / "badfail"; fs::create_directories(d);
        fs::path uc = d / "userConfig.json";
        wr(uc, "{not json");
        g_uc_copy_bad = [](const fs::path&, const fs::path&) { return false; };
        Store s = uc_load(uc, ST);
        CHECK(s.unreadable && has(s, ".bad copy failed") && s.root.get("global")->o.empty());
        CHECK(!uc_set(s, ST, "", "danger", "miner", "0") && rd(uc) == "{not json");
        g_uc_copy_bad = nullptr;
        Store s2 = uc_load(uc, ST);   // copy works: .bad written, empty config, writes allowed
        CHECK(!s2.unreadable && count_ext(d, ".bad") == 1 && uc_set(s2, ST, "", "danger", "miner", "0"));
    }

    // ---- importer
    {
        fs::path d = tmp / "imp" / "dlls"; fs::create_directories(d);
        fs::path bk = tmp / "imp" / "backup" / "20261208";
        const std::string ini = "# my ini\nenabled=0\nresource=ITEM_Cobalt\n[ship.12]\nidle_seconds=30\n[other]\nx=1\n";
        wr(d / "FleetSettings.ini", ini);
        wr(d / "FleetSettings.ini.bak", "old ini\n");
        wr(d / "MiningBench.ini", "enabled=1\n");
        wr(d / "FleetDanger.txt", "miner=0\nlevel=3\n");
        wr(d / "FleetUiPrefs.txt", "text_size_pct=130\n");
        wr(d / "FleetRoles.txt", "5|Haul\n");
        wr(d / "FleetHaulRoute_2.txt", "P|1\nS|a\n");
        wr(d / "FleetHaulRoute_2.txt.tmp", "partial");
        wr(d / "FleetPoolPins.json", "[{\"id\":7,\"ore\":\"ITEM_Cobalt\"}]");
        wr(d / "FleetShips.json", "{\"ship\":{\"7\":{\"mine\":{\"docks\":[1]}}}}");
        wr(d / "PoolAssign.json", "[]");                         // OUT: must stay untouched
        wr(d / "config.json", "{}");                             // OUT
        ImpPlan p = uc_import_plan(d);
        CHECK(p.items.size() == 10);
        fs::path uc = d.parent_path() / "userConfig.json";
        Store st = uc_load(uc, ST);

        // failure keeps originals: backup folder blocked by a file
        wr(tmp / "imp" / "blocked", "x");
        CHECK(!uc_import_run(p, st, tmp / "imp" / "blocked" / "sub", ST));
        CHECK(fs::exists(d / "FleetSettings.ini") && fs::exists(d / "MiningBench.ini") && fs::exists(d / "FleetDanger.txt") && fs::exists(d / "FleetShips.json"));
        CHECK(st.root.get("imported") == nullptr);
        CHECK(has(st, "originals kept"));

        // failure keeps originals: invalid JSON source aborts before anything is written
        wr(d / "FleetTags.json", "{ broken");
        ImpPlan pb = uc_import_plan(d);
        fs::path uc2 = tmp / "imp" / "userConfig2.json";
        Store st2 = uc_load(uc2, ST);
        CHECK(!uc_import_run(pb, st2, bk, ST));
        CHECK(!fs::exists(uc2) && fs::exists(d / "FleetTags.json") && fs::exists(d / "FleetDanger.txt"));
        fs::remove(d / "FleetTags.json");

        // success
        p = uc_import_plan(d);
        CHECK(uc_import_run(p, st, bk, ST));
        CHECK(st.root.get("imported") && st.root.get("imported")->get("files")->s == "10");
        std::string vtxt = rd(uc); mbj::J vj; CHECK(mbj::parse(vtxt, vj) && mbj::dump(vj) == vtxt);   // written file = canonical
        CHECK(uc_get(st, "", "ini", "enabled", "x") == "0");     // FleetSettings.ini wins over MiningBench.ini
        CHECK(uc_get(st, "", "ini", "resource", "x") == "ITEM_Cobalt");
        CHECK(uc_get(st, "", "danger", "miner", "x") == "0" && uc_get(st, "", "danger", "level", "x") == "3");
        CHECK(uc_get(st, "", "ui", "text_size_pct", "x") == "130");
        CHECK(uc_text(st, "", "roles") == "5|Haul\n");
        CHECK(uc_text(st, "", "haulRoute_2") == "P|1\nS|a\n");
        CHECK(uc_sec(st, "", "poolPins")->a.size() == 1);
        CHECK(uc_sec(st, "", "ships")->get("ship")->get("7") != nullptr);
        CHECK(uc_sec(st, "", "iniShips")->get("12")->get("idle_seconds")->s == "30");
        // originals deleted, OUT files kept, backups equal
        for (const char* n : {"FleetSettings.ini", "FleetSettings.ini.bak", "MiningBench.ini", "FleetDanger.txt", "FleetUiPrefs.txt", "FleetRoles.txt", "FleetHaulRoute_2.txt", "FleetHaulRoute_2.txt.tmp", "FleetPoolPins.json", "FleetShips.json"})
            CHECK(!fs::exists(d / n));
        CHECK(fs::exists(d / "PoolAssign.json") && fs::exists(d / "config.json"));
        CHECK(rd(bk / "FleetSettings.ini") == ini && rd(bk / "MiningBench.ini") == "enabled=1\n" && rd(bk / "FleetSettings.ini.bak") == "old ini\n");
        CHECK(rd(bk / "FleetHaulRoute_2.txt.tmp") == "partial" && rd(bk / "FleetPoolPins.json").find("ITEM_Cobalt") != std::string::npos);
        // idempotent: second run, no legacy files left -> no change; with a leftover file and "imported" set -> untouched
        const std::string before = rd(uc);
        CHECK(uc_import_run(uc_import_plan(d), st, bk, ST) && rd(uc) == before);
        wr(d / "FleetDanger.txt", "miner=1\n");
        CHECK(uc_import_run(uc_import_plan(d), st, bk, ST) && rd(uc) == before && fs::exists(d / "FleetDanger.txt"));
        // MiningBench.ini alone (no FleetSettings.ini) is the ini source, then backed up and deleted
        fs::path d2 = tmp / "imp2" / "dlls"; fs::create_directories(d2);
        wr(d2 / "MiningBench.ini", "enabled=0\n");
        Store s3 = uc_load(d2.parent_path() / "userConfig.json", ST);
        CHECK(uc_import_run(uc_import_plan(d2), s3, tmp / "imp2" / "bk", ST));
        CHECK(uc_get(s3, "", "ini", "enabled", "x") == "0" && !fs::exists(d2 / "MiningBench.ini") && fs::exists(tmp / "imp2" / "bk" / "MiningBench.ini"));
        // legacy rows as .txt only: converted by the engine hook, backed up, deleted; a .txt next to a .json is backup-only
        {
            fs::path d4 = tmp / "imp4" / "dlls"; fs::create_directories(d4);
            wr(d4 / "FleetTags.txt", "12|waterice\n"); wr(d4 / "FleetPoolPins.txt", "7|nickel|1\n"); wr(d4 / "FleetPoolPins.json", "[]");
            g_uc_legacy_rows = [](const std::string& sec, const std::string& txt, std::string& out) { out = "[{\"sec\":\"" + sec + "\",\"n\":" + std::to_string(txt.size()) + "}]"; return true; };
            Store s5 = uc_load(d4.parent_path() / "userConfig.json", ST);
            CHECK(uc_import_run(uc_import_plan(d4), s5, tmp / "imp4" / "bk", ST));
            const J* tg = s5.root.get("global")->get("tags");
            CHECK(tg && tg->t == J::Arr && tg->a.size() == 1 && tg->a[0].get("sec")->s == "tags");
            CHECK(s5.root.get("global")->get("poolPins") && s5.root.get("global")->get("poolPins")->a.empty());   // the .json wins over the .txt
            CHECK(!fs::exists(d4 / "FleetTags.txt") && !fs::exists(d4 / "FleetPoolPins.txt") && !fs::exists(d4 / "FleetPoolPins.json"));
            CHECK(fs::exists(tmp / "imp4" / "bk" / "FleetTags.txt") && fs::exists(tmp / "imp4" / "bk" / "FleetPoolPins.txt"));
            // no converter = abort, originals kept
            fs::path d5 = tmp / "imp5" / "dlls"; fs::create_directories(d5); wr(d5 / "FleetTags.txt", "1|x\n");
            g_uc_legacy_rows = nullptr;
            Store s6 = uc_load(d5.parent_path() / "userConfig.json", ST);
            CHECK(!uc_import_run(uc_import_plan(d5), s6, tmp / "imp5" / "bk", ST) && fs::exists(d5 / "FleetTags.txt"));
        }
        // nothing to import: file created with the "imported" marker only (files 0); a later legacy file is not imported
        fs::path d3 = tmp / "imp3" / "dlls"; fs::create_directories(d3);
        Store s4 = uc_load(d3.parent_path() / "userConfig.json", ST);
        CHECK(uc_import_run(uc_import_plan(d3), s4, tmp / "imp3" / "bk", ST) && fs::exists(d3.parent_path() / "userConfig.json"));
        CHECK(s4.root.get("imported") && s4.root.get("imported")->get("files")->s == "0" && s4.root.get("global")->o.empty() && !fs::exists(tmp / "imp3" / "bk"));
        wr(d3 / "FleetDanger.txt", "miner=1\n");
        CHECK(uc_import_run(uc_import_plan(d3), s4, tmp / "imp3" / "bk", ST) && fs::exists(d3 / "FleetDanger.txt") && s4.root.get("global")->o.empty());
    }

    // ---- INI text trick: default text through the old parser == default text + empty store
    {
        std::map<std::string, std::string> kv0, kv1; std::map<int, std::map<std::string, std::string>> sk0, sk1;
        old_parse(DEFAULT_INI, kv0, sk0);
        Store empty; empty.root = uc_empty_root();
        CHECK(uc_ini_text(empty, "") == std::string(DEFAULT_INI));
        old_parse(uc_ini_text(empty, "w"), kv1, sk1);
        CHECK(kv0 == kv1 && sk0 == sk1);
        CHECK(kv0.size() == 24 && kv0["enabled"] == "1" && kv0["refuel_dock_id"] == "" && kv0["max_radius"] == "50km" && sk0.empty());
        // global then world override, per-ship sections last
        Store s; s.root = uc_empty_root();
        s.root.o["global"].o["ini"] = mbj::J::obj(); s.root.o["global"].o["ini"].o["enabled"] = mbj::J::str("0"); s.root.o["global"].o["ini"].o["resource"] = mbj::J::str("A");
        s.root.o["worlds"].o["w"].t = mbj::J::Obj; s.root.o["worlds"].o["w"].o["ini"] = mbj::J::obj(); s.root.o["worlds"].o["w"].o["ini"].o["resource"] = mbj::J::str("B");
        mbj::J ships, k; std::string err; uc_parse_ini("[ship.5]\namount=9\n", k, ships);
        s.root.o["global"].o["iniShips"] = ships;
        std::map<std::string, std::string> kv2; std::map<int, std::map<std::string, std::string>> sk2;
        old_parse(uc_ini_text(s, "w"), kv2, sk2);
        CHECK(kv2["enabled"] == "0" && kv2["resource"] == "B" && kv2["amount"] == "0" && sk2[5]["amount"] == "9");
        std::map<std::string, std::string> kv3; std::map<int, std::map<std::string, std::string>> sk3;
        old_parse(uc_ini_text(s, ""), kv3, sk3);
        CHECK(kv3["resource"] == "A");
    }

    fs::remove_all(tmp);
    std::printf("test_userconfig: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
