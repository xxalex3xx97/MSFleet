// FILE: mods/MSFleet/mb_json.hpp
// WHAT: tiny nested JSON value + strict recursive-descent parser + canonical dump (std only, no engine types).
// WHY: userConfig.json needs nested objects/arrays; the older flat row codec (mb_rows/mb_state) cannot hold them. Shared by mb_ucore.hpp and its tests.
// RULES: keys sorted (std::map), 2-space indent, trailing newline, UTF-8 in and out (only " \ and control chars are escaped), numbers keep their raw text so ints round-trip exactly.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace mbj
{
    struct J
    {
        enum T { Null, Bool, Num, Str, Arr, Obj };
        T t = Null;
        bool b = false;
        std::string s;                  // Str text, or Num raw text
        std::vector<J> a;
        std::map<std::string, J> o;     // sorted = canonical output

        static J str(const std::string& v) { J j; j.t = Str; j.s = v; return j; }
        static J num(long long v) { J j; j.t = Num; j.s = std::to_string(v); return j; }
        static J boolean(bool v) { J j; j.t = Bool; j.b = v; return j; }
        static J arr() { J j; j.t = Arr; return j; }
        static J obj() { J j; j.t = Obj; return j; }
        bool is_obj() const { return t == Obj; }
        const J* get(const std::string& k) const { if (t != Obj) return nullptr; auto it = o.find(k); return it == o.end() ? nullptr : &it->second; }
        J* get(const std::string& k) { if (t != Obj) return nullptr; auto it = o.find(k); return it == o.end() ? nullptr : &it->second; }
        bool operator==(const J& r) const { return t == r.t && b == r.b && s == r.s && a == r.a && o == r.o; }
    };

    namespace detail
    {
        struct P
        {
            const std::string& x; size_t i = 0; std::string err;
            explicit P(const std::string& t) : x(t) {}
            bool fail(const char* m) { if (err.empty()) err = std::string(m) + " at " + std::to_string(i); return false; }
            void ws() { while (i < x.size() && (x[i] == ' ' || x[i] == '\t' || x[i] == '\n' || x[i] == '\r')) ++i; }
            static void put8(std::string& o, unsigned cp)
            {
                if (cp < 0x80) o += (char)cp;
                else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
                else if (cp < 0x10000) { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
                else { o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 0x3F)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
            }
            bool hex4(unsigned& v)
            {
                if (i + 4 > x.size()) return fail("bad \\u");
                v = 0;
                for (int k = 0; k < 4; ++k)
                {
                    char c = x[i++]; v <<= 4;
                    if (c >= '0' && c <= '9') v |= c - '0'; else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10; else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10; else return fail("bad hex");
                }
                return true;
            }
            bool string_(std::string& out)
            {
                if (i >= x.size() || x[i] != '"') return fail("expected string");
                ++i;
                while (i < x.size())
                {
                    unsigned char c = (unsigned char)x[i++];
                    if (c == '"') return true;
                    if (c < 0x20) return fail("control char in string");
                    if (c != '\\') { out += (char)c; continue; }
                    if (i >= x.size()) break;
                    char e = x[i++];
                    switch (e)
                    {
                    case '"': out += '"'; break; case '\\': out += '\\'; break; case '/': out += '/'; break;
                    case 'b': out += '\b'; break; case 'f': out += '\f'; break; case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break; case 't': out += '\t'; break;
                    case 'u':
                    {
                        unsigned cp; if (!hex4(cp)) return false;
                        if (cp >= 0xD800 && cp < 0xDC00)
                        {
                            unsigned lo = 0;
                            if (i + 1 < x.size() && x[i] == '\\' && x[i + 1] == 'u') { i += 2; if (!hex4(lo)) return false; }
                            cp = (lo >= 0xDC00 && lo < 0xE000) ? 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00) : 0xFFFD;
                        }
                        else if (cp >= 0xDC00 && cp < 0xE000) cp = 0xFFFD;
                        put8(out, cp);
                        break;
                    }
                    default: return fail("bad escape");
                    }
                }
                return fail("unterminated string");
            }
            bool number(J& v)
            {
                size_t s = i;
                if (i < x.size() && x[i] == '-') ++i;
                if (i >= x.size() || x[i] < '0' || x[i] > '9') return fail("bad number");
                if (x[i] == '0') ++i; else while (i < x.size() && x[i] >= '0' && x[i] <= '9') ++i;
                if (i < x.size() && x[i] == '.') { ++i; size_t d = i; while (i < x.size() && x[i] >= '0' && x[i] <= '9') ++i; if (d == i) return fail("bad number"); }
                if (i < x.size() && (x[i] == 'e' || x[i] == 'E'))
                {
                    ++i; if (i < x.size() && (x[i] == '+' || x[i] == '-')) ++i;
                    size_t d = i; while (i < x.size() && x[i] >= '0' && x[i] <= '9') ++i; if (d == i) return fail("bad number");
                }
                v.t = J::Num; v.s = x.substr(s, i - s); return true;
            }
            bool lit(const char* w, J& v, J::T t, bool b)
            {
                size_t n = std::char_traits<char>::length(w);
                if (x.compare(i, n, w) != 0) return fail("bad literal");
                i += n; v.t = t; v.b = b; return true;
            }
            bool value(J& v, int depth)
            {
                if (depth > 200) return fail("too deep");
                ws();
                if (i >= x.size()) return fail("unexpected end");
                char c = x[i];
                if (c == '{')
                {
                    ++i; v.t = J::Obj; ws();
                    if (i < x.size() && x[i] == '}') { ++i; return true; }
                    for (;;)
                    {
                        ws(); std::string k; if (!string_(k)) return false;
                        ws(); if (i >= x.size() || x[i] != ':') return fail("expected :"); ++i;
                        J c2; if (!value(c2, depth + 1)) return false;
                        v.o[k] = std::move(c2);
                        ws(); if (i < x.size() && x[i] == ',') { ++i; continue; }
                        if (i < x.size() && x[i] == '}') { ++i; return true; }
                        return fail("expected , or }");
                    }
                }
                if (c == '[')
                {
                    ++i; v.t = J::Arr; ws();
                    if (i < x.size() && x[i] == ']') { ++i; return true; }
                    for (;;)
                    {
                        J c2; if (!value(c2, depth + 1)) return false;
                        v.a.push_back(std::move(c2));
                        ws(); if (i < x.size() && x[i] == ',') { ++i; continue; }
                        if (i < x.size() && x[i] == ']') { ++i; return true; }
                        return fail("expected , or ]");
                    }
                }
                if (c == '"') { v.t = J::Str; return string_(v.s); }
                if (c == 't') return lit("true", v, J::Bool, true);
                if (c == 'f') return lit("false", v, J::Bool, false);
                if (c == 'n') return lit("null", v, J::Null, false);
                return number(v);
            }
        };

        inline void esc(std::string& o, const std::string& s)
        {
            o += '"';
            for (unsigned char c : s)
            {
                switch (c)
                {
                case '"': o += "\\\""; break; case '\\': o += "\\\\"; break;
                case '\n': o += "\\n"; break; case '\r': o += "\\r"; break; case '\t': o += "\\t"; break;
                case '\b': o += "\\b"; break; case '\f': o += "\\f"; break;
                default:
                    if (c < 0x20) { static const char* H = "0123456789abcdef"; o += "\\u00"; o += H[c >> 4]; o += H[c & 15]; }
                    else o += (char)c;
                }
            }
            o += '"';
        }

        inline void dump_(std::string& o, const J& v, int ind)
        {
            const std::string pad((size_t)(ind + 1) * 2, ' '), end((size_t)ind * 2, ' ');
            switch (v.t)
            {
            case J::Null: o += "null"; break;
            case J::Bool: o += v.b ? "true" : "false"; break;
            case J::Num: o += v.s.empty() ? "0" : v.s; break;
            case J::Str: esc(o, v.s); break;
            case J::Arr:
                if (v.a.empty()) { o += "[]"; break; }
                o += "[\n";
                for (size_t k = 0; k < v.a.size(); ++k) { o += pad; dump_(o, v.a[k], ind + 1); o += (k + 1 < v.a.size()) ? ",\n" : "\n"; }
                o += end + "]"; break;
            case J::Obj:
                if (v.o.empty()) { o += "{}"; break; }
                o += "{\n";
                { size_t k = 0; for (const auto& kv : v.o) { o += pad; esc(o, kv.first); o += ": "; dump_(o, kv.second, ind + 1); o += (++k < v.o.size()) ? ",\n" : "\n"; } }
                o += end + "}"; break;
            }
        }
    }

    // WHAT: parses text (UTF-8, optional BOM) into out. Returns false + err on any syntax error or trailing garbage. out is unspecified on failure.
    inline bool parse(const std::string& text, J& out, std::string* err = nullptr)
    {
        detail::P p(text);
        if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) p.i = 3;
        J v;
        bool ok = p.value(v, 0);
        if (ok) { p.ws(); if (p.i != text.size()) ok = p.fail("trailing data"); }
        if (!ok) { if (err) *err = p.err; return false; }
        out = std::move(v);
        return true;
    }

    // WHAT: canonical text: sorted keys, 2-space indent, trailing newline.
    inline std::string dump(const J& v) { std::string o; detail::dump_(o, v, 0); o += '\n'; return o; }
}
