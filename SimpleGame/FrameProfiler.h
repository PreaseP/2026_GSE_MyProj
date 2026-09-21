#pragma once
#include <chrono>
#include <cstdint>

// CPU wall-clock frame throughput; no GPU synchronization or timing queries.
class FrameProfiler
{
public:
    void Reset();
    void EndFrame(std::uint64_t drawCalls);

private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point started = Clock::now();
    std::uint64_t frames = 0, totalDrawCalls = 0;
    std::uint64_t minDrawCalls = 0, maxDrawCalls = 0;
};
