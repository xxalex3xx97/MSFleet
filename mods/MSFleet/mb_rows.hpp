// FILE: mods/MSFleet/mb_rows.hpp
// WHAT: codec for a flat JSON array of objects: [{"k":v,...},...] with string / number / bool values.
// WHY: shared row format for the Fleet data files (slice 5a). Same text as mods/FleetUI/Scripts/rows_json.lua.
// DEPENDS ON (exact): std headers only (cctype, cmath, cstdio, cstdlib, string, utility, vector). No UE4SS, no Windows.h, so tests/test_rows.cpp builds alone.
// FORMAT: strings escape " \ and control chars < 0x20 (\b \f \n \r \t or \u00XX). UTF-8 bytes pass through. Decoder also reads \uXXXX (surrogate pairs -> UTF-8).
#pragma once

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

struct RowVal
{
    enum Kind { Str, Num, Bool } kind = Str;
    std::string s;     // Str
    double n = 0.0;    // Num
    bool b = false;    // Bool
};

// Keys keep insertion order (decode keeps file order, encode writes it back).
using RowObj = std::vector<std::pair<std::string, RowVal>>;
using Rows = std::vector<RowObj>;

// WHAT: JSON string literal (with quotes) for raw bytes.
inline std::string rows_quote(const std::string& in)
{
    std::string o = "\"";
    for (const unsigned char c : in)
    {
        switch (c)
        {
        case '"':  o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\b': o += "\\b"; break;
        case '\f': o += "\\f"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        default:
            if (c < 0x20)
            {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                o += buf;
            }
            else o += static_cast<char>(c);
        }
    }
    return o + "\"";
}

// WHAT: [{"k":v,...},...] text for the rows. Numbers written with %.17g (round trips a double).
inline std::string rows_encode(const Rows& rows)
{
    std::string o = "[";
    for (std::size_t r = 0; r < rows.size(); ++r)
    {
        if (r) o += ",";
        o += "{";
        for (std::size_t k = 0; k < rows[r].size(); ++k)
        {
            if (k) o += ",";
            const RowVal& v = rows[r][k].second;
            o += rows_quote(rows[r][k].first) + ":";
            if (v.kind == RowVal::Str) o += rows_quote(v.s);
            else if (v.kind == RowVal::Bool) o += v.b ? "true" : "false";
            else
            {
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.17g", v.n);
                o += buf;
            }
        }
        o += "}";
    }
    return o + "]";
}

namespace rows_detail
{
inline void ws(const std::string& t, std::size_t& i)
{
    while (i < t.size() && std::isspace(static_cast<unsigned char>(t[i]))) ++i;
}

inline void put_utf8(std::string& o, unsigned cp)
{
    if (cp < 0x80) o += static_cast<char>(cp);
    else if (cp < 0x800)
    {
        o += static_cast<char>(0xC0 | (cp >> 6));
        o += static_cast<char>(0x80 | (cp & 0x3F));
    }
    else if (cp < 0x10000)
    {
        o += static_cast<char>(0xE0 | (cp >> 12));
        o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        o += static_cast<char>(0x80 | (cp & 0x3F));
    }
    else
    {
        o += static_cast<char>(0xF0 | (cp >> 18));
        o += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        o += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// reads 4 hex digits at t[i..i+3]; false when missing or not hex
inline bool hex4(const std::string& t, std::size_t i, unsigned& v)
{
    if (i + 4 > t.size()) return false;
    v = 0;
    for (std::size_t k = 0; k < 4; ++k)
    {
        const char c = t[i + k];
        unsigned d;
        if (c >= '0' && c <= '9') d = static_cast<unsigned>(c - '0');
        else if (c >= 'a' && c <= 'f') d = static_cast<unsigned>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = static_cast<unsigned>(c - 'A' + 10);
        else return false;
        v = v * 16 + d;
    }
    return true;
}

inline bool str(const std::string& t, std::size_t& i, std::string& out)
{
    if (i >= t.size() || t[i] != '"') return false;
    ++i;
    out.clear();
    while (i < t.size())
    {
        const unsigned char c = static_cast<unsigned char>(t[i++]);
        if (c == '"') return true;
        if (c < 0x20) return false;
        if (c != '\\') { out += static_cast<char>(c); continue; }
        if (i >= t.size()) return false;
        const char e = t[i++];
        switch (e)
        {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u':
        {
            unsigned cp;
            if (!hex4(t, i, cp)) return false;
            i += 4;
            if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 <= t.size() && t[i] == '\\' && t[i + 1] == 'u')
            {
                unsigned lo;
                if (hex4(t, i + 2, lo) && lo >= 0xDC00 && lo <= 0xDFFF)
                {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    i += 6;
                }
            }
            put_utf8(out, cp);
            break;
        }
        default: return false;
        }
    }
    return false;  // unterminated
}

// number = run of [-+0-9.eE]; no hex, inf or nan
inline bool num(const std::string& t, std::size_t& i, double& out)
{
    std::size_t j = i;
    while (j < t.size() && std::string("+-0123456789.eE").find(t[j]) != std::string::npos) ++j;
    if (j == i) return false;
    const std::string s = t.substr(i, j - i);
    char* end = nullptr;
    out = std::strtod(s.c_str(), &end);
    if (end != s.c_str() + s.size() || !std::isfinite(out)) return false;
    i = j;
    return true;
}
}  // namespace rows_detail

// WHAT: parses rows text into out. False on any syntax problem (out then holds a partial result; callers ignore it).
inline bool rows_decode(const std::string& t, Rows& out)
{
    using namespace rows_detail;
    out.clear();
    std::size_t i = 0;
    ws(t, i);
    if (i >= t.size() || t[i] != '[') return false;
    ++i;
    ws(t, i);
    if (i < t.size() && t[i] == ']')
    {
        ++i;
        ws(t, i);
        return i == t.size();
    }
    while (true)
    {
        ws(t, i);
        if (i >= t.size() || t[i] != '{') return false;
        ++i;
        RowObj row;
        ws(t, i);
        const bool empty = i < t.size() && t[i] == '}';
        if (empty) ++i;
        while (!empty)
        {
            ws(t, i);
            std::string key;
            if (!str(t, i, key)) return false;
            ws(t, i);
            if (i >= t.size() || t[i] != ':') return false;
            ++i;
            ws(t, i);
            RowVal v;
            if (i < t.size() && t[i] == '"') { v.kind = RowVal::Str; if (!str(t, i, v.s)) return false; }
            else if (t.compare(i, 4, "true") == 0) { v.kind = RowVal::Bool; v.b = true; i += 4; }
            else if (t.compare(i, 5, "false") == 0) { v.kind = RowVal::Bool; v.b = false; i += 5; }
            else { v.kind = RowVal::Num; if (!num(t, i, v.n)) return false; }
            row.emplace_back(key, v);
            ws(t, i);
            if (i < t.size() && t[i] == ',') { ++i; continue; }
            if (i < t.size() && t[i] == '}') { ++i; break; }
            return false;
        }
        out.push_back(row);
        ws(t, i);
        if (i < t.size() && t[i] == ',') { ++i; continue; }
        if (i < t.size() && t[i] == ']') { ++i; break; }
        return false;
    }
    ws(t, i);
    return i == t.size();
}
