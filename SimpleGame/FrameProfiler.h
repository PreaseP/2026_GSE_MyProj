#pragma once
#include "RenderMetrics.h"
#include <chrono>
#include <cstdint>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <string>
class Renderer;
class PrototypeWorld;

// Worker owns output streams. Packets contain values only, never world/GL references.
class ProfileLogWriter
{
public:
    struct Packet
    {
        std::string frame, events, summary;
        bool flush = false;
    };

    ~ProfileLogWriter();
    void Start(std::wstring prefix, std::string header);
    void Enqueue(Packet packet);
    void Shutdown();

    std::uint64_t Dropped() const
    {
        return dropped.load();
    }

private:
    void Run(std::wstring prefix, std::string header);
    std::mutex mutex;
    std::condition_variable ready;
    std::deque<Packet> pending;
    std::thread worker;
    bool stopping = false;
    std::atomic<std::uint64_t> dropped{0};
};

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
