// FILE: mods/MSFleet/mb_sscan.hpp
// WHAT: pure manual sector scan state machine: one scan at a time, place chunks (hold), wait for settle, count, release. Timeout releases.
// WHY: shared rules, no game names, no UE types. Std headers only.
// DEPENDS ON: nothing. USED BY: tests/test_sscan.cpp (engine wiring comes in a later slice).
#pragma once
#include <string>

constexpr unsigned long long SS_SETTLE_MS = 6000;   // chunks loaded, count after this
constexpr unsigned long long SS_TIMEOUT_MS = 20000; // give up and release the hold

enum SsPhase { SS_IDLE, SS_PLACE, SS_WAIT };
struct SsSt { SsPhase ph = SS_IDLE; int sector = 0; long long seq = -1; unsigned long long t0 = 0; };

// WHAT: accept a scan request. Accepted only when idle and seq is newer than the last seen. A busy or old request is rejected; seq is consumed either way (no queue).
inline bool ss_request(SsSt& st, long long seq, int sector)
{
    const bool ok = st.ph == SS_IDLE && seq > st.seq;
    if (ok) { st.ph = SS_PLACE; st.sector = sector; }
    if (seq > st.seq) st.seq = seq;
    return ok;
}

enum SsAct { SS_NONE, SS_DO_PLACE, SS_DO_COUNT };
struct SsOut { SsAct act; bool done; bool ok; const char* msg; };

// WHAT: advance one tick. act = what the engine must do now; done = scan finished (ok or fail); msg = short reason on fail.
// WAIT order: place_ok, ref_ok, timeout, settle.
inline SsOut ss_step(SsSt& st, unsigned long long now, bool ref_ok, bool place_ok)
{
    if (st.ph == SS_IDLE) return {SS_NONE, false, false, ""};
    if (st.ph == SS_PLACE)
    {
        if (!ref_ok) { st.ph = SS_IDLE; return {SS_NONE, true, false, "no fleet ship in that system"}; }
        st.ph = SS_WAIT; st.t0 = now;
        return {SS_DO_PLACE, false, false, ""};
    }
    if (!place_ok) { st.ph = SS_IDLE; return {SS_NONE, true, false, "chunks not loaded"}; }
    if (!ref_ok) { st.ph = SS_IDLE; return {SS_NONE, true, false, "ship lost"}; }
    if (now - st.t0 >= SS_TIMEOUT_MS) { st.ph = SS_IDLE; return {SS_NONE, true, false, "scan timed out"}; }
    if (now - st.t0 >= SS_SETTLE_MS) { st.ph = SS_IDLE; return {SS_DO_COUNT, true, true, ""}; }
    return {SS_NONE, false, false, ""};
}

// WHAT: one state line for the status file: "state|sector|seq|msg\n". '|' and newlines in msg become spaces.
inline std::string ss_state_line(const char* state, int sector, long long seq, const std::string& msg)
{
    std::string m = msg;
    for (char& c : m) if (c == '|' || c == '\n' || c == '\r') c = ' ';
    return std::string(state) + "|" + std::to_string(sector) + "|" + std::to_string(seq) + "|" + m + "\n";
}
