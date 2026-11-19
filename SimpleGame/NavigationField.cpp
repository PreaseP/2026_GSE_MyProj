#include "stdafx.h"
#include "NavigationField.h"
#include "PrototypeWorld.h"
#include "CombatActors.h"
#include "ActorDrawing.h"
#include "CpuScopeTimer.h"
#include <chrono>
#include <queue>
#include <cmath>

namespace
{
    double Distance(double x, double y, double tx, double ty)
    {
        return ActorDrawing::Distance({x, y, 0}, {tx, ty, 0});
    }
} // namespace

void NavigationField::Reset()
{
    timer = 0;
    navigation.distance.clear();
    working.distance.clear();
    frontier = {};
    building = false;
    collisionRevision = 0;
    metrics = {};
}

void NavigationField::StartBuild(const PrototypeWorld& world)
{
    targetX = world.PlayerX();
    targetY = world.PlayerY();
    working.x = world.PlayerX();
    working.y = world.PlayerY();
    // A player can stand closer to a wall than the larger enemy navigation radius.
    // Anchor the field on an adjacent reachable point in that case.
    if (!world.IsWalkable(working.x, working.y, 10))
    {
        bool found = false;

        for (int y = -1; y <= 1 && !found; ++y)
        {
            for (int x = -1; x <= 1 && !found; ++x)
            {
                const double nx = world.PlayerX() + x * 12, ny = world.PlayerY() + y * 12;

                if (world.IsWalkable(nx, ny, 10) &&
                    world.CanTravel(world.PlayerX(), world.PlayerY(), nx, ny, 8))
                {
                    working.x = nx;
                    working.y = ny;
                    found = true;
                }
            }
        }
    }
    working.distance.assign(Navigation::Side * Navigation::Side, -1);
    const int start = Navigation::Center * Navigation::Side + Navigation::Center;
    frontier = {};
    if (world.IsWalkable(working.x, working.y, 10))
    {
        working.distance[start] = 0;
        frontier.push(start);
    }
    building = true;
    metrics.started = true;
}

void NavigationField::Update(float dt, const PrototypeWorld& world)
{
    metrics = {};
    CpuScopeTimer measurement(metrics.milliseconds);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1);
    timer -= dt;
    if (collisionRevision != world.CollisionRevision())
    {
        collisionRevision = world.CollisionRevision();
        navigation.distance.clear();
        building = false;
        timer = 0;
    }
    if (building && Distance(targetX, targetY, world.PlayerX(), world.PlayerY()) >
                        Navigation::Center * Navigation::Step * .75)
    {
        building = false;
        timer = 0;
    }
    if (!building && (navigation.distance.empty() ||
                      (timer <= 0 && Distance(targetX, targetY, world.PlayerX(), world.PlayerY()) >= 10)))
    {
        StartBuild(world);
    }
    const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    // Publish only a completed field; consumers keep using the previous complete field.
    while (building && !frontier.empty() && metrics.nodes < 64 && std::chrono::steady_clock::now() < deadline)
    {
        const int current = frontier.front();
        frontier.pop();
        ++metrics.nodes;
        const int x = current % Navigation::Side, y = current / Navigation::Side;
        const double wx = working.x + (x - Navigation::Center) * Navigation::Step;
        const double wy = working.y + (y - Navigation::Center) * Navigation::Step;
        for (const auto& offset : offsets)
        {
            const int nx = x + offset[0], ny = y + offset[1];
            if (nx < 0 || ny < 0 || nx >= Navigation::Side || ny >= Navigation::Side)
            {
                continue;
            }
            const int next = ny * Navigation::Side + nx;
            const double tx = working.x + (nx - Navigation::Center) * Navigation::Step;
            const double ty = working.y + (ny - Navigation::Center) * Navigation::Step;
            if (working.distance[next] < 0 && world.CanTravel(wx, wy, tx, ty, 10))
            {
                working.distance[next] = working.distance[current] + 1;
                frontier.push(next);
            }
        }
    }
    if (building && frontier.empty())
    {
        std::swap(navigation, working);
        building = false;
        timer = .6f;
        metrics.published = true;
    }
    metrics.pending = building;
}

Point NavigationField::NextTarget(Point position, const PrototypeWorld& world) const
{
    double tx = world.PlayerX(), ty = world.PlayerY();
    if (navigation.distance.empty())
    {
        return position;
    }
    if (!world.CanTravel(position.x, position.y, tx, ty, 10))
    {
        const int gx =
            static_cast<int>(std::round((position.x - navigation.x) / Navigation::Step)) + Navigation::Center;
        const int gy =
            static_cast<int>(std::round((position.y - navigation.y) / Navigation::Step)) + Navigation::Center;
        double best = 1e9;
        tx = position.x;
        ty = position.y;

        for (int y = gy - 1; y <= gy + 1; ++y)
        {
            for (int x = gx - 1; x <= gx + 1; ++x)
            {
                if (x < 0 || y < 0 || x >= Navigation::Side || y >= Navigation::Side)
                {
                    continue;
                }

                const int cost = navigation.distance[y * Navigation::Side + x];
                const double wx = navigation.x + (x - Navigation::Center) * Navigation::Step;
                const double wy = navigation.y + (y - Navigation::Center) * Navigation::Step;
                // Prefer a lower-cost cell even when its travel distance ties the
                // current cell's score, otherwise enemies can stall on grid centers.
                const double score = cost * Navigation::Step * 1.5 + Distance(position.x, position.y, wx, wy);

                if (cost >= 0 && score < best && world.CanTravel(position.x, position.y, wx, wy, 10))
                {
                    best = score;
                    tx = wx;
                    ty = wy;
                }
            }
        }
    }
    return {tx, ty, position.z};
}

bool NavigationField::SampleSpawn(std::mt19937& random, const PrototypeWorld& world, Point& position) const
{
    if (navigation.distance.empty())
    {
        return false;
    }
    const auto enemies = world.Scene().Query<EnemyActor>();
    for (int attempt = 0; attempt < 80; ++attempt)
    {
        const int index = static_cast<int>(random() % navigation.distance.size());
        if (navigation.distance[index] < 0)
        {
            continue;
        }
        const double x = navigation.x + (index % Navigation::Side - Navigation::Center) * Navigation::Step;
        const double y = navigation.y + (index / Navigation::Side - Navigation::Center) * Navigation::Step;
        const double distance = Distance(x, y, world.PlayerX(), world.PlayerY());
        if (distance < 200 || distance > 310 || !world.IsWalkable(x, y, 10))
        {
            continue;
        }
        bool occupied = false;
        for (const auto* enemy : enemies)
        {
            if (ActorDrawing::Distance({x, y, 0}, enemy->WorldPosition()) < 35)
            {
                occupied = true;
                break;
            }
        }
        if (!occupied)
        {
            position = {x, y, 0};
            return true;
        }
    }
    return false;
}