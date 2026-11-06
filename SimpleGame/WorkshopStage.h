#pragma once

#include "WorldSociety.h"
#include <array>
#include <cmath>

namespace WorkshopStage
{
    using Position = WorldSociety::Position;

    constexpr double Width = 232, Depth = 176, DoorRange = 34, PlayerRadius = 8;

    inline const char* Id()
    {
        return "prototype.repair_workshop";
    }

    inline Position Entrance()
    {
        return {284, 70};
    }

    inline Position Exit()
    {
        return {116, 156};
    }

    inline Position Spawn()
    {
        return {116, 130};
    }

    struct Fixture
    {
        double x, y, width, depth, height;
    };

    inline const std::array<Fixture, 3>& Fixtures()
    {
        static const std::array<Fixture, 3> fixtures{{
            {26, 28, 75, 26, 24},   // Workbench
            {164, 24, 40, 30, 46},  // Parts cabinet
            {160, 105, 30, 28, 18}, // Parts crates
        }};
        return fixtures;
    }

    inline bool Walkable(Position p, double radius = PlayerRadius)
    {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || p.x < radius || p.y < radius ||
            p.x > Width - radius || p.y > Depth - radius)
        {
            return false;
        }
        for (const auto& f : Fixtures())
        {
            const double dx = p.x < f.x ? f.x - p.x : p.x > f.x + f.width ? p.x - f.x - f.width : 0;
            const double dy = p.y < f.y ? f.y - p.y : p.y > f.y + f.depth ? p.y - f.y - f.depth : 0;
            if (dx * dx + dy * dy < radius * radius)
            {
                return false;
            }
        }
        return true;
    }

    inline bool ValidReturn(Position p)
    {
        const auto entrance = Entrance();
        return p.x == entrance.x && p.y == entrance.y;
    }
} // namespace WorkshopStage
