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
        Passage,
        Facility,
        Hospital
    };
    constexpr Area Rooms[] = {Area::Workshop, Area::Inspection, Area::Passage, Area::Facility,
                              Area::Hospital};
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

    inline const Layout& Facility()
    {
        // Both connected rooms share the exterior return point.
        static const Layout room{"prototype.central_facility",
                                 320,
                                 300,
                                 Passage().entrance,
                                 {160, 278},
                                 {160, 252},
                                 {{{108, 22, 104, 56, 18}, {22, 91, 48, 78, 38}, {250, 91, 48, 78, 38}}}};
        return room;
    }

    inline Position Mayor()
    {
        return {160, 122};
    }

    inline const Layout& Hospital()
    {
        static const Layout room{"prototype.city_hospital",
                                 232,
                                 176,
                                 {136, 70},
                                 {116, 156},
                                 {102, 88},
                                 {{{37, 65, 44, 28, 14}, {151, 65, 44, 28, 14}, {41, 30, 150, 14, 24}}}};
        return room;
    }

    constexpr Position MemorialMayor{122, 2908};
    constexpr Position MayorGrave{145, 2908};

    constexpr Position MayorRelays[] = {{104, 183}, {216, 183}};

    inline Position ReturnedMayor()
    {
        return {154, 218};
    }

    inline Position CoreTerminal()
    {
        return {209, 109};
    }

    inline Position SealedChamber()
    {
        return {46, 177};
    }

    inline Position FacilityCompanion()
    {
        return {108, 170};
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
            case Area::Facility:
                return &Facility();
            case Area::Hospital:
                return &Hospital();
            default:
                return nullptr;
        }
    }

    inline Position InspectionConsole()
    {
        return {132, 36};
    }
} // namespace Interior
