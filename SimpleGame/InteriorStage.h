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
        Inspection,
        Passage
    };
    constexpr Area Rooms[] = {Area::Workshop, Area::Inspection, Area::Passage};
    constexpr double DoorRange = 34, PlayerRadius = 8;

    struct Fixture
    {
        double x, y, width, depth, height;

        bool Blocks(Position p, double radius) const
        {
            const double dx = p.x < x ? x - p.x : p.x > x + width ? p.x - x - width : 0;
            const double dy = p.y < y ? y - p.y : p.y > y + depth ? p.y - y - depth : 0;
            return dx * dx + dy * dy < radius * radius;
        }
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
                if (f.Blocks(p, radius))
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

    inline const Layout& Passage()
    {
        static const Layout room{"prototype.service_passage",
                                 264,
                                 408,
                                 {284, 2374},
                                 {132, 388},
                                 {132, 362},
                                 {{{0, 143, 104, 12, 40}, {160, 143, 104, 12, 40}, {34, 244, 68, 32, 24}}}};
        return room;
    }

    constexpr Fixture PassageGate{104, 143, 56, 12, 36};

    inline Position PassagePanel()
    {
        return {190, 192};
    }

    inline Position FacilityApproach()
    {
        return {132, 82};
    }

    inline const Layout* Find(Area area)
    {
        switch (area)
        {
            case Area::Workshop:
                return &Workshop();
            case Area::Inspection:
                return &Inspection();
            case Area::Passage:
                return &Passage();
            default:
                return nullptr;
        }
    }

    inline Position InspectionConsole()
    {
        return {132, 36};
    }
} // namespace Interior
