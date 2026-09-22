#pragma once
#include "Renderer.h"
#include <vector>
#include <random>
#include <queue>

class PrototypeWorld;

class NavigationField
{
public:
    struct WorkMetrics
    {
        double milliseconds = 0;
        unsigned nodes = 0;
        bool started = false, published = false, pending = false;
    };

    const WorkMetrics& Metrics() const
    {
        return metrics;
    }

    void ResetMetrics()
    {
        metrics = {};
        metrics.pending = building;
    }

    void Reset();
    void Update(float dt, const PrototypeWorld& world);
    Point NextTarget(Point position, const PrototypeWorld& world) const;
    bool SampleSpawn(std::mt19937& random, const PrototypeWorld& world, Point& position) const;

private:
    void StartBuild(const PrototypeWorld& world);

    struct Navigation
    {
        static const int Side = 37, Center = Side / 2, Step = 20;
        double x = 0, y = 0;
        std::vector<int> distance;
    } navigation, working;

    std::queue<int> frontier;
    std::uint64_t collisionRevision = 0;
    double targetX = 0, targetY = 0;
    bool building = false;
    WorkMetrics metrics;

    float timer = 0;
};
