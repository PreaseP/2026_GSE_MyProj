#pragma once
#include "Renderer.h"
#include <cmath>

namespace ActorDrawing
{
    inline double Distance(Point a, Point b)
    {
        const double x = a.x - b.x, y = a.y - b.y;
        return std::sqrt(x * x + y * y);
    }

    inline void Floor(Renderer& renderer, double x, double y, double w, double d, double z, Color color)
    {
        renderer.Quad({x, y, z}, {x + w, y, z}, {x + w, y + d, z}, {x, y + d, z}, color);
    }

    inline void Ring(Renderer& renderer, Point center, double radius, Color color)
    {
        const std::string asset = "ring_" + std::to_string(radius) + "_" + std::to_string(color.r) + "_" +
                                  std::to_string(color.g) + "_" + std::to_string(color.b) + "_" +
                                  std::to_string(color.emission);
        renderer.DrawModel(
            asset, center,
            [&]()
            {
                for (int i = 0; i < 64; i += 2)
                {
                    const double a = i * 6.283185307 / 64, b = (i + 1) * 6.283185307 / 64;
                    renderer.Quad(
                        {center.x + std::cos(a) * radius, center.y + std::sin(a) * radius, center.z + .7},
                        {center.x + std::cos(b) * radius, center.y + std::sin(b) * radius, center.z + .7},
                        {center.x + std::cos(b) * (radius + 1.4), center.y + std::sin(b) * (radius + 1.4),
                         center.z + .7},
                        {center.x + std::cos(a) * (radius + 1.4), center.y + std::sin(a) * (radius + 1.4),
                         center.z + .7},
                        color);
                }
            });
    }
} // namespace ActorDrawing
