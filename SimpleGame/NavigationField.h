#pragma once
#include "Renderer.h"
#include <vector>
#include <random>

class PrototypeWorld;

class NavigationField
{
public:
    void Reset();
    void Update(float dt, const PrototypeWorld& world);
    Point NextTarget(Point position, const PrototypeWorld& world) const;
    bool SampleSpawn(std::mt19937& random, const PrototypeWorld& world, Point& position) const;

private:
    void Rebuild(const PrototypeWorld& world);

    struct Navigation
    {
        static const int Side = 37, Center = Side / 2, Step = 20;
        double x = 0, y = 0;
        std::vector<int> distance;
    } navigation;

    float timer = 0;
};
