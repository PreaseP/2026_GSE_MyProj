#include "stdafx.h"
#include "NavigationField.h"
#include "PrototypeWorld.h"
#include "EnemyActor.h"
#include "ActorDrawing.h"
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
}

void NavigationField::Update(float dt, const PrototypeWorld& world)
{
    timer -= dt;
    if (timer <= 0 || navigation.distance.empty())
    {
        Rebuild(world);
        timer = .6f;
    }
}

void NavigationField::Rebuild(const PrototypeWorld& world)
{
    navigation.x = world.PlayerX();
    navigation.y = world.PlayerY();
    // A player can stand closer to a wall than the larger enemy navigation radius.
    // Anchor the field on an adjacent reachable point in that case.
    if (!world.IsWalkable(navigation.x, navigation.y, 10))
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
                    navigation.x = nx;
                    navigation.y = ny;
                    found = true;
                }
            }
        }
    }
    navigation.distance.assign(Navigation::Side * Navigation::Side, -1);
    const int center = Navigation::Center;
    const int start = center * Navigation::Side + center;
    navigation.distance[start] = 0;
    std::queue<int> frontier;
    frontier.push(start);
    const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

    while (!frontier.empty())
    {
        const int current = frontier.front();
        frontier.pop();
        const int x = current % Navigation::Side, y = current / Navigation::Side;
        const double wx = navigation.x + (x - center) * Navigation::Step;
        const double wy = navigation.y + (y - center) * Navigation::Step;

        for (const auto& offset : offsets)
        {
            const int nx = x + offset[0], ny = y + offset[1];

            if (nx < 0 || ny < 0 || nx >= Navigation::Side || ny >= Navigation::Side)
            {
                continue;
            }

            const int next = ny * Navigation::Side + nx;
            const double tx = navigation.x + (nx - center) * Navigation::Step;
            const double ty = navigation.y + (ny - center) * Navigation::Step;

            if (navigation.distance[next] < 0 && world.CanTravel(wx, wy, tx, ty, 10))
            {
                navigation.distance[next] = navigation.distance[current] + 1;
                frontier.push(next);
            }
        }
    }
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