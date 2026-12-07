#pragma once
#include <cstdint>
#include <string>
class WorldSociety;

namespace MonitoringSnapshot
{
    struct WorldStatus
    {
        const char* playerStage = nullptr;
        int cityMinute = -1;
    };

    std::string Serialize(const WorldSociety& society, bool paused, std::uint64_t seed,
                          const std::string& session, std::uint64_t sequence, WorldStatus status = {});
}
