// FILE: mods/MSFleet/mb_publish.hpp
// WHAT: in-memory store of published text, keyed by file name (publish, get, version, names, dump). Thread-safe. Also kLiveOnly: the names of LIVE telemetry files that are never written to disk.
// WHY: live telemetry is memory-only (user decision 2026-12-06). Lua reads it through MSFleetNative_get; MSFleetNative_dump writes everything to Mods/MSFleet/logs/FleetDump.txt for bug reports.
// DEPENDS ON (exact): std headers only (cstdint, map, mutex, optional, set, string, vector).
// USED BY: mb_common.hpp (write_atomic), mb_state.hpp (state_write), dllmain.cpp (MSFleetNative_* Lua globals), tests/test_publish.cpp.
#pragma once

#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

class MbPublish
{
public:
    // WHAT: stores data under name and bumps the version (first publish = 1).
    void publish(const std::string& name, const std::string& data)
    {
        std::lock_guard<std::mutex> g(mu_);
        Entry& e = map_[name];
        e.data = data;
        ++e.version;
    }

    // WHAT: latest text of name, nullopt when never published.
    std::optional<std::string> get(const std::string& name) const
    {
        std::lock_guard<std::mutex> g(mu_);
        const auto it = map_.find(name);
        if (it == map_.end()) return std::nullopt;
        return it->second.data;
    }

    // WHAT: version of name (0 when never published).
    std::uint64_t version(const std::string& name) const
    {
        std::lock_guard<std::mutex> g(mu_);
        const auto it = map_.find(name);
        return it == map_.end() ? 0 : it->second.version;
    }

    // WHAT: every published name, sorted.
    std::vector<std::string> names() const
    {
        std::lock_guard<std::mutex> g(mu_);
        std::vector<std::string> out;
        for (const auto& kv : map_) out.push_back(kv.first);
        return out;
    }

    // WHAT: all published text: "=== name (version N) ===" line, then the text (a newline is added when missing), one section per name.
    std::string dump() const
    {
        std::lock_guard<std::mutex> g(mu_);
        std::string out;
        for (const auto& kv : map_)
        {
            out += "=== " + kv.first + " (version " + std::to_string(kv.second.version) + ") ===\n";
            out += kv.second.data;
            if (kv.second.data.empty() || kv.second.data.back() != '\n') out += "\n";
        }
        return out;
    }

private:
    struct Entry { std::string data; std::uint64_t version = 0; };
    mutable std::mutex mu_;
    std::map<std::string, Entry> map_;
};

// The process-wide store: write_atomic and state_write publish into it, the Lua globals read from it.
inline MbPublish g_publish;

// WHAT: names (file name only) of the LIVE telemetry files. These are published to memory and never written to disk.
// WHY: fleet-5a-classification LIVE rows. MiningCmd.txt and SectorScanReq.txt are Lua->C++ IPC, not telemetry, so they stay files. The *.json names are the same LIVE rows after their JSON move (state_write path).
inline const std::set<std::string> kLiveOnly = {
    "AttackState.txt", "ChunkStats.txt", "Clutter.txt", "Clutter.json", "DockBusy.txt",
    "DockFilter.txt", "DockFilter.json", "DockTags.txt", "DockTags.json", "EmergencyState.txt",
    "EscortState.txt", "FleetReasons.txt", "FleetShipDetail.txt", "FleetShips.txt", "FleetStatus.txt",
    "HaulState.txt", "MiningStatus.txt", "MiningStatusX.txt", "NetDocks.txt", "NetShips.txt",
    "PilotedShip.txt", "PoolReal.txt", "PoolShips.txt", "RoleAvail.txt", "SectorDanger.txt",
    "SectorScan.txt", "Sectors.txt", "Sectors.json", "ShipChunk.txt", "ShipDist.txt",
    "ShipFuel.txt", "StationAnchors.txt", "StationAnchors.json", "SelfTestProbe.txt",
};

// WHAT: true when name is a LIVE file (memory only, no disk write).
inline bool is_live_only(const std::string& name) { return kLiveOnly.count(name) != 0; }
