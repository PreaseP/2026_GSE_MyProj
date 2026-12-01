#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace InteractionGeometry
{
    struct Point
    {
        double x, y;
    };

    struct Rect
    {
        double x, y, width, height;

        bool Contains(double px, double py) const
        {
            return px >= x && py >= y && px < x + width && py < y + height;
        }
    };

    struct Canvas
    {
        double scale, left, top;

        Canvas(int width, int height)
        {
            scale = (std::max)(.001, (std::min)(width / 1280.0, height / 800.0));
            left = (width - 1280 * scale) / 2;
            top = (height - 800 * scale) / 2;
        }

        Point Local(int x, int y) const
        {
            return {(x - left) / scale, (y - top) / scale};
        }
    };

    constexpr Rect TradePanel{140, 90, 1000, 620}, Exchange{650, 390, 300, 48}, Close{1044, 110, 72, 36};
    constexpr Rect DialoguePanel{140, 230, 1000, 480}, DialogueClose{1044, 250, 72, 36};
    constexpr Rect SpeechBubble{170, 296, 920, 219};
    constexpr Rect QuestButton{170, 544, 920, 36};

    inline Rect Topic(int row)
    {
        return {170, 594 + row * 32.0, 920, 28};
    }

    inline Rect ContextRow(int x, int y, int width, int row)
    {
        return {x + 8.0, y + 42.0 + row * 44.0, width - 16.0, 40};
    }

    inline Rect Offer(int row)
    {
        return {170, 190 + row * 67.0, 300, 59};
    }

    inline Rect MaterialChoice(int column, int row)
    {
        return {column == 0 ? 550.0 : 850.0, 213 + row * 46.0, 220, 41};
    }

    inline Point Project(double x, double y, double z, double cameraX, double cameraY, double zoom, int width,
                         int height)
    {
        return {width * .5 + (x - cameraX - y + cameraY) * zoom,
                height * .5 + (.5 * (x - cameraX + y - cameraY) - z) * zoom};
    }

    inline Point GroundRay(double x, double y, double cameraX, double cameraY, double zoom, int width,
                           int height)
    {
        const double a = (x - width * .5) / zoom, b = (y - height * .5) / zoom;
        return {cameraX + b + a * .5, cameraY + b - a * .5};
    }

    struct GuideTriangle
    {
        bool visible = false;
        double size = 0;
        std::array<Point, 3> vertices{};
    };

    inline GuideTriangle QuestGuide(Point playerScreen, double worldDx, double worldDy)
    {
        GuideTriangle result;
        const double distance = std::hypot(worldDx, worldDy);
        if (!std::isfinite(distance) || distance < .001)
        {
            return result;
        }
        // Direction follows the isometric projection; distance/size do not depend on camera zoom.
        Point direction{worldDx - worldDy, .5 * (worldDx + worldDy)};
        const double length = std::hypot(direction.x, direction.y);
        direction.x /= length;
        direction.y /= length;
        const Point center{playerScreen.x + direction.x * 48, playerScreen.y + direction.y * 48};
        result.visible = true;
        result.size = 6 + 16 * 240 / (distance + 240);
        const double size = result.size;
        result.vertices = {{{center.x + direction.x * size, center.y + direction.y * size},
                            {center.x - direction.x * size * .55 - direction.y * size * .6,
                             center.y - direction.y * size * .55 + direction.x * size * .6},
                            {center.x - direction.x * size * .55 + direction.y * size * .6,
                             center.y - direction.y * size * .55 - direction.x * size * .6}}};
        return result;
    }

    inline bool RayBox(Point ray, double minX, double minY, double minZ, double maxX, double maxY,
                       double maxZ, double& front)
    {
        const double first = (std::max)({minX - ray.x, minY - ray.y, minZ});
        front = (std::min)({maxX - ray.x, maxY - ray.y, maxZ});
        return front >= first && front >= 0;
    }
} // namespace InteractionGeometry
