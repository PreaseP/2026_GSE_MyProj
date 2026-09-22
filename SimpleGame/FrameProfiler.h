#pragma once
#include "RenderMetrics.h"
#include <chrono>
#include <cstdint>
#include "ProfileLogWriter.h"
#include <string>
class Renderer;
class PrototypeWorld;

class FrameProfiler
{
public:
    void Initialize(const Renderer& renderer);
    void Reset();
    void AddUpdateTime(double milliseconds);
    void EndFrame(const Renderer& renderer, const FrameTiming& timing, const PrototypeWorld& world,
                  std::uint64_t hudCalls, bool paused);
    void FlushFiles();
    void Shutdown();

private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point started = Clock::now(), previousFrame = started, sessionStart = started;
    std::uint64_t frames = 0, totalDrawCalls = 0, minDrawCalls = 0, maxDrawCalls = 0, frameId = 0, epoch = 0;
    double updateMs = 0, maxFrameMs = 0, sumUpdateMs = 0, sumRenderMs = 0, sumSwapMs = 0;
    std::uint64_t windowUploads = 0, windowBuilds = 0, windowDiskHits = 0, windowDiskErrors = 0;
    std::wstring prefix;
    ProfileLogWriter writer;
};
