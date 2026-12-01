// FILE: tests/test_shipcfg.cpp
// WHAT: unit checks for mb_shipcfg.hpp (strict JSON parse, layer resolve, typed readers, ship id key).
// RUN: tests\run.ps1 (step test_shipcfg). DEPENDS ON: mods/MSFleet/mb_shipcfg.hpp (std headers only).
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "mb_shipcfg.hpp"
#include "mb_shipcfg_atk.hpp"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static bool parse_rejected(const std::string& in)
{
    SsDoc d;
    SsVal v; v.t = 'n'; v.n = 1;
    d.global["x"] = v;   // pre-filled: must be cleared on failure
    const bool ok = ss_parse(in, d);
    return !ok && d.global.empty() && d.ship.empty() && ss_find(d, 1, "", "", "a") == nullptr;
}

int main()
{
    // a) malformed / unsupported input -> false, doc empty
    CHECK(parse_rejected(""));
    CHECK(parse_rejected("   "));
    CHECK(parse_rejected("{"));
    CHECK(parse_rejected("[]"));
    CHECK(parse_rejected("nope"));
    CHECK(parse_rejected("{\"v\":1,\"ship\":{\"5\":{\"a\":1"));
    CHECK(parse_rejected("{\"v\":1} trailing"));
    CHECK(parse_rejected("{\"global\":{\"a\":nan}}"));
    CHECK(parse_rejected("{\"global\":{\"a\":1e999}}"));
    CHECK(parse_rejected("{\"global\":{\"a\":\"x\\u0041\"}}"));
    CHECK(parse_rejected("{\"global\":{\"a\":{\"b\":1}}}"));
    CHECK(parse_rejected("{\"junk\":{\"a\":1}}"));
    CHECK(parse_rejected(std::string("{\"global\":{\"a\":1}}\0x", 20)));
    CHECK(parse_rejected("{\"global\":{\"a\":1,}}"));
    CHECK(parse_rejected("{'global':{}}"));

    // b) valid empty object and BOM
    {
        SsDoc d;
        CHECK(ss_parse("{}", d) && d.global.empty() && d.ship.empty());
        CHECK(ss_parse(std::string("\xEF\xBB\xBF") + "{\"global\":{\"a\":1}}", d) && d.global.count("a") == 1);
    }

    // c) null drops key, duplicate keys last wins
    {
        SsDoc d;
        CHECK(ss_parse("{\"global\":{\"a\":null,\"b\":2}}", d));
        CHECK(d.global.count("a") == 0);
        CHECK(d.global.count("b") == 1);
        CHECK(ss_parse("{\"global\":{\"a\":1,\"a\":2}}", d));
        CHECK(ss_int(d, 1, "", "", "a", 0, 0, 10) == 2);
    }

    // d) fixture file resolve chain ship -> group -> role -> global
    {
        std::ifstream f("tests/data/shipcfg_sample.json");
        CHECK(f.is_open());
        std::stringstream buf; buf << f.rdbuf();
        SsDoc d;
        CHECK(ss_parse(buf.str(), d));
        CHECK(ss_int(d, 1234, "Convoy A", "mine", "fuel.h2.below", -1, 0, 5000) == 300);
        CHECK(ss_int(d, 999, "Convoy A", "mine", "fuel.h2.below", -1, 0, 5000) == 200);
        CHECK(ss_int(d, 999, "", "mine", "fuel.h2.below", -1, 0, 5000) == 100);
        CHECK(ss_int(d, 999, "", "hauler", "fuel.h2.below", -1, 0, 5000) == -1);
        CHECK(ss_bool(d, 1234, "", "", "move.allow_warp", true) == false);
        CHECK(ss_bool(d, 999, "", "", "move.allow_warp", true) == true);
    {
        SsDoc e;
        CHECK(ss_parse("{\"ship\":{\"1\":{\"combat.esc.dist\":300,\"combat.haul.spacing\":50},\"2\":{\"combat.haul.spacing\":50},\"3\":{\"combat.esc.dist\":99999}}}", e));
        CHECK(ss_esc_dist(e, 1, 120) == 300);
        CHECK(ss_esc_dist(e, 2, 120) == 120);   // haul spacing ignored
        CHECK(ss_esc_dist(e, 3, 120) == 9999);
    }
        CHECK(ss_bool(d, 5, "", "", "gen.autostart_load", false) == true);
        CHECK(ss_any_true(d, "gen.autostart_load")); CHECK(!ss_any_true(d, "no.such.key"));
        CHECK(ss_str(d, 5, "", "", "fuel.thruster", "x") == "best");
        CHECK(ss_str(d, 1234, "", "", "gen.note", "") == "a\"b\\c");
    }

    // e) type mismatch -> default, clamp to lo..hi
    {
        SsDoc d;
        CHECK(ss_parse("{\"global\":{\"s\":\"x\",\"b\":true}}", d));
        CHECK(ss_int(d, 1, "", "", "s", 7, 0, 10) == 7);
        CHECK(ss_str(d, 1, "", "", "b", "def") == "def");
        CHECK(ss_parse("{\"global\":{\"n\":99999}}", d));
        CHECK(ss_int(d, 1, "", "", "n", 0, 0, 5000) == 5000);
        CHECK(ss_parse("{\"global\":{\"n\":-3}}", d));
        CHECK(ss_int(d, 1, "", "", "n", 7, 0, 5000) == 0);
    }

    // f) ship id key is decimal, no leading zeros
    {
        SsDoc d;
        CHECK(ss_parse("{\"ship\":{\"1234\":{\"k\":1}}}", d));
        CHECK(ss_int(d, 1234, "", "", "k", 0, 0, 10) == 1);
        CHECK(ss_parse("{\"ship\":{\"01234\":{\"k\":1}}}", d));
        CHECK(ss_int(d, 1234, "", "", "k", 0, 0, 10) == 0);
    }

    // g) combat overlays
    {
        SsDoc d, e;
        CHECK(ss_parse("{\"ship\":{\"7\":{\"combat.atk.km\":50,\"combat.atk.pick\":\"farthest\",\"combat.atk.fight\":true}}}", d));
        AtkAttackLine l; l.id = 7; l.km = 30; l.flee = 30;
        ss_atk_overlay(l, d);
        CHECK(l.km == 50 && l.pick == 1 && l.flee == 0);
        AtkAttackLine o; o.id = 8; ss_atk_overlay(o, d); CHECK(o.km == 30 && o.pick == 0 && o.flee == 30);
        ss_atk_overlay(o, e); CHECK(o.km == 30 && o.flee == 30);
        CHECK(ss_parse("{\"ship\":{\"7\":{\"combat.atk.flee\":80,\"combat.atk.pick\":\"bogus\",\"combat.atk.km\":5000,\"combat.atk.idle\":\"dock\",\"combat.atk.warp\":true}}}", d));
        AtkAttackLine m; m.id = 7; m.pick = 2; ss_atk_overlay(m, d);
        CHECK(m.flee == 80 && m.pick == 2 && m.km == 1000 && m.idle == 1 && m.warp);
        AtkAttackLine s; s.id = 7; s.sector = 3; CHECK(ss_parse("{\"ship\":{\"7\":{\"combat.atk.warp\":false}}}", d)); ss_atk_overlay(s, d); CHECK(s.warp);

        CHECK(ss_parse("{\"ship\":{\"7\":{\"combat.def.r\":40,\"combat.def.giveup\":60,\"combat.def.loiter\":\"drift\",\"combat.def.lkm\":9,\"combat.def.ret\":false,\"combat.def.flee\":70}}}", d));
        AtkDefendLine f; f.id = 7; ss_def_overlay(f, d);
        CHECK(f.radius_km == 40 && f.giveup_km == 60 && f.loiter == 2 && f.lkm == 9 && !f.ret && f.flee == 70);
        CHECK(ss_parse("{\"ship\":{\"7\":{\"combat.def.fight\":true,\"combat.def.flee\":70,\"combat.def.r\":5000}}}", d));
        AtkDefendLine g; g.id = 7; ss_def_overlay(g, d); CHECK(g.flee == 0 && g.radius_km == 1000);
        AtkDefendLine h; h.id = 7; ss_def_overlay(h, e); CHECK(h.flee == 30 && h.radius_km == 15 && h.ret);

        CHECK(ss_parse("{\"ship\":{\"7\":{\"combat.esc_flee\":150,\"combat.haul.spacing\":-4}},\"global\":{\"combat.haul.spacing\":12000}}", d));
        CHECK(ss_flee_pct(d, 7, 30) == 100 && ss_flee_pct(d, 8, 30) == 30 && ss_flee_pct(e, 7, -1) == -1);
        CHECK(ss_slot_dist(d, 7, 5) == 0 && ss_slot_dist(d, 8, 5) == 9999 && ss_slot_dist(e, 7, 5.5) == 5.5);
    }

    {
        SsDoc d; const char* const nm[3] = {"a", "b", "c"};
        CHECK(ss_parse("{\"ship\":{\"5\":{\"k\":\"a, C\"},\"6\":{\"k\":\"\"},\"7\":{\"k\":3}}}", d));
        CHECK(ss_set_mask(d, 5, "", "", "k", nm, 3, 7) == 5);
        CHECK(ss_set_mask(d, 6, "", "", "k", nm, 3, 7) == 0);
        CHECK(ss_set_mask(d, 7, "", "", "k", nm, 3, 7) == 7);
        CHECK(ss_set_mask(d, 8, "", "", "k", nm, 3, 7) == 7);
    }

    std::printf("test_shipcfg: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
