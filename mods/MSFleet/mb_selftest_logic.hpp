// FILE: mods/MSFleet/mb_selftest_logic.hpp
// WHAT: pure helpers for the in-game self-test probes (st:*): probe text with the seq line, the st:mark / st:log argument parsers, and the bounded log ring with its token filter.
// WHY separate: no game calls here, so tests/test_selftest.cpp can check the protocol without UE4SS.
// DEPENDS ON (exact): std headers only (cstddef, deque, string, vector).
// USED BY: mb_common.hpp (log ring in log_line), mb_selftest.hpp (st_cmd), tests/test_selftest.cpp.
// PROTOCOL: every probe reply is SelfTestProbe.txt = "seq=<n>" then "k=v" lines; n goes up by one per publish.
#pragma once

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

// WHAT: probe text: "seq=<n>\n" then each line followed by "\n".
inline std::string st_text(int seq, const std::vector<std::string>& lines)
{
    std::string out = "seq=" + std::to_string(seq) + "\n";
    for (const auto& l : lines) out += l + "\n";
    return out;
}

// WHAT: the token of "st:log:<token>" (empty when the prefix is missing or the token is empty).
inline std::string st_log_token(const std::string& cmd)
{
    const std::string pre = "st:log:";
    if (cmd.rfind(pre, 0) != 0) return std::string();
    return cmd.substr(pre.size());
}

// WHAT: "st:mark:begin" -> 1, "st:mark:end" -> 0, anything else -> -1.
inline int st_mark_arg(const std::string& cmd)
{
    if (cmd == "st:mark:begin") return 1;
    if (cmd == "st:mark:end") return 0;
    return -1;
}

// WHAT: appends line to r and drops the oldest lines past cap.
inline void st_ring_push(std::deque<std::string>& r, const std::string& line, std::size_t cap)
{
    r.push_back(line);
    while (r.size() > cap) r.pop_front();
}

// WHAT: the ring lines that contain token (every line when token is empty), oldest first.
inline std::vector<std::string> st_filter(const std::deque<std::string>& r, const std::string& token)
{
    std::vector<std::string> out;
    for (const auto& l : r) if (token.empty() || l.find(token) != std::string::npos) out.push_back(l);
    return out;
}

// WHAT: "key=1" or "key=0" for a flag probe line.
inline std::string st_kv_flag(const std::string& key, bool on)
{
    return key + (on ? "=1" : "=0");
}

// WHAT: wide text to narrow for the ring: ASCII kept, every other character becomes '?'.
// WHY: the probe text is ASCII (ship ids, names); no codepage conversion needed here.
inline std::string st_narrow(const std::wstring& w)
{
    std::string out;
    out.reserve(w.size());
    for (const wchar_t c : w) out += (c >= 0 && c < 128) ? static_cast<char>(c) : '?';
    return out;
}
