// FILE: tests/test_rows.cpp
// WHAT: unit checks for mb_rows.hpp (flat array of objects codec: escapes, UTF-8, numbers, bools, malformed input).
// RUN: tests\run.ps1 (step test_rows). DEPENDS ON: mods/MSFleet/mb_rows.hpp (std headers only).
#include <cstdio>
#include <string>

#include "mb_rows.hpp"

static int g_pass = 0;
static int g_fail = 0;
#define CHECK(c) do { if (c) ++g_pass; else { ++g_fail; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static RowVal S(const std::string& s) { RowVal v; v.kind = RowVal::Str; v.s = s; return v; }
static RowVal N(double n) { RowVal v; v.kind = RowVal::Num; v.n = n; return v; }
static RowVal B(bool b) { RowVal v; v.kind = RowVal::Bool; v.b = b; return v; }

int main()
{
    // a) round trip: awkward name, all escapes, UTF-8, number, bool
    const std::string name = "A|B\"C\nD\\E\tF\r\b\f";
    const std::string utf8 = "Z\xC3\xBC" "rich \xE2\x9C\x93 \xF0\x9F\x9A\x80";  // ü, ✓, rocket
    Rows in(2);
    in[0].push_back({"name", S(name)});
    in[0].push_back({"n", N(-2.5)});
    in[0].push_back({"on", B(true)});
    in[1].push_back({"name", S(utf8)});
    in[1].push_back({"big", N(1e-7)});
    in[1].push_back({"off", B(false)});
    const std::string text = rows_encode(in);
    Rows out;
    CHECK(rows_decode(text, out));
    CHECK(out.size() == 2);
    if (out.size() == 2)
    {
        CHECK(out[0].size() == 3 && out[0][0].first == "name" && out[0][0].second.s == name);
        CHECK(out[0][1].second.kind == RowVal::Num && out[0][1].second.n == -2.5);
        CHECK(out[0][2].second.kind == RowVal::Bool && out[0][2].second.b);
        CHECK(out[1][0].second.s == utf8);
        CHECK(out[1][1].second.n == 1e-7);
        CHECK(out[1][2].second.kind == RowVal::Bool && !out[1][2].second.b);
    }
    // b) the name is escaped: quote, backslash and newline never appear raw inside the text
    CHECK(text.find("A|B\\\"C\\nD") != std::string::npos);
    CHECK(text.find('\n') == std::string::npos);

    // c) empty array and empty object
    Rows empty;
    CHECK(rows_encode(empty) == "[]");
    CHECK(rows_decode("[]", out) && out.empty());
    CHECK(rows_decode(" [ { } ] ", out) && out.size() == 1 && out[0].empty());

    // d) decoder reads \u escapes, surrogate pairs and hand-written spacing
    CHECK(rows_decode("[{\"a\" : \"\\u00fc\\u2713\"}]", out) && out[0][0].second.s == "\xC3\xBC\xE2\x9C\x93");
    CHECK(rows_decode("[{\"a\":\"\\ud83d\\ude80\"}]", out) && out[0][0].second.s == "\xF0\x9F\x9A\x80");
    CHECK(rows_decode("[\n {\"x\": 3,\n \"y\": false}\n]", out) && out[0][0].second.n == 3 && !out[0][1].second.b);
    CHECK(rows_decode("[{\"x\":0.5e1}]", out) && out[0][0].second.n == 5.0);

    // e) malformed input is rejected
    CHECK(!rows_decode("", out));
    CHECK(!rows_decode("{}", out));
    CHECK(!rows_decode("[{\"a\":1}", out));
    CHECK(!rows_decode("[{\"a\":1},]", out));
    CHECK(!rows_decode("[{\"a\":\"x}]", out));
    CHECK(!rows_decode("[{\"a\":\"\x01\"}]", out));          // raw control char
    CHECK(!rows_decode("[{\"a\":\"\\q\"}]", out));           // unknown escape
    CHECK(!rows_decode("[{\"a\":\"\\u12G4\"}]", out));       // bad hex
    CHECK(!rows_decode("[{\"a\":nan}]", out));
    CHECK(!rows_decode("[{\"a\":1}] x", out));
    CHECK(!rows_decode("[{a:1}]", out));

    std::printf("test_rows: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
