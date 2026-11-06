#pragma once

#include "WorldSociety.h"
#include <array>
#include <cmath>

namespace Interior
{
    using Position = WorldSociety::Position;

    enum class Area
    {
        Outside,
        Workshop,
        Inspection
    };
    constexpr double DoorRange = 34, PlayerRadius = 8;

    struct Fixture
    {
        double x, y, width, depth, height;
    };

    struct Layout
    {
        const char* id;
        double width, depth;
        Position entrance, exit, spawn;
        std::array<Fixture, 3> fixtures;

        bool ValidReturn(Position p) const
        {
            return p.x == entrance.x && p.y == entrance.y;
        }

        bool Walkable(Position p, double radius = PlayerRadius) const
        {
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || p.x < radius || p.y < radius ||
                p.x > width - radius || p.y > depth - radius)
            {
                return false;
            }
            for (const auto& f : fixtures)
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
    };

    inline const Layout& Workshop()
    {
        static const Layout room{"prototype.repair_workshop",
                                 232,
                                 176,
                                 {284, 70},
                                 {116, 156},
                                 {116, 130},
                                 {{{26, 28, 75, 26, 24}, {164, 24, 40, 30, 46}, {160, 105, 30, 28, 18}}}};
        return room;
    }

    inline const Layout& Inspection()
    {
        static const Layout room{"prototype.inspection_area",
                                 264,
                                 192,
                                 {284, 2758},
                                 {132, 172},
                                 {132, 146},
                                 {{{26, 24, 66, 30, 45}, {176, 24, 62, 30, 45}, {96, 84, 72, 20, 18}}}};
        return room;
    }

    inline const Layout* Find(Area area)
    {
        switch (area)
        {
            case Area::Workshop:
                return &Workshop();
            case Area::Inspection:
                return &Inspection();
            default:
                return nullptr;
        }
    }

    inline Position InspectionConsole()
    {
        return {132, 36};
    }
} // namespace Interior
