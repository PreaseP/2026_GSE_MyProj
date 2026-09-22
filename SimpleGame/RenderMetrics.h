#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct CacheEvent
{
    std::string asset;
    std::string action;
};

struct RenderMetrics
{
    std::uint64_t staticDraws = 0, dynamicDraws = 0, postDraws = 0;
    std::uint64_t staticInstances = 0, dynamicInstances = 0;
    std::uint64_t uploadBytes = 0, uploadCalls = 0, batchRebuilds = 0;
    std::uint64_t chunkHits = 0, chunkBuilds = 0, modelHits = 0, modelBuilds = 0;
    std::uint64_t diskHits = 0, diskMisses = 0, diskInvalid = 0, diskWrites = 0, diskErrors = 0;
    std::uint64_t primitiveSubmissions = 0, modelSubmissions = 0, cacheBytes = 0;
    double geometryBuildMs = 0, diskReadMs = 0, diskWriteMs = 0, staticBatchMs = 0;
    std::vector<CacheEvent> events;
};

struct FrameTiming
{
    double collectMs = 0, flushMs = 0, postMs = 0, hudMs = 0, swapMs = 0;
};
