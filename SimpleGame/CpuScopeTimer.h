#pragma once
#include <chrono>

class CpuScopeTimer
{
public:
    explicit CpuScopeTimer(double& destination)
        : destination(destination)
    {
    }

    ~CpuScopeTimer()
    {
        destination += std::chrono::duration<double, std::milli>(Clock::now() - started).count();
    }

    CpuScopeTimer(const CpuScopeTimer&) = delete;
    CpuScopeTimer& operator=(const CpuScopeTimer&) = delete;

private:
    using Clock = std::chrono::steady_clock;
    double& destination;
    Clock::time_point started = Clock::now();
};
