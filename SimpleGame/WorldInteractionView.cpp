#include "stdafx.h"
#include "WorldInteraction.h"
#include "InteractionGeometry.h"
#include "PrototypeWorld.h"
#include "PlayerActor.h"
#include "KoreanText.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
    using ScreenPoint = InteractionGeometry::Point;
    const Color Yellow(1, .86f, .2f), TextColor(.88f, .92f, .95f), Muted(.5f, .61f, .67f),
        Cyan(.15f, .87f, .95f), TargetColor(1, .32f, .22f);

    void Rect(double x, double y, double width, double height, Color color, float alpha = 1)
    {
        glColor4f(color.r, color.g, color.b, alpha);
        glBegin(GL_QUADS);
        glVertex2d(x, y);
        glVertex2d(x + width, y);
        glVertex2d(x + width, y + height);
        glVertex2d(x, y + height);
        glEnd();
    }

    void Border(double x, double y, double width, double height, Color color)
    {
        glColor3f(color.r, color.g, color.b);
        glBegin(GL_LINE_LOOP);
        glVertex2d(x, y);
        glVertex2d(x + width, y);
        glVertex2d(x + width, y + height);
        glVertex2d(x, y + height);
        glEnd();
    }

    constexpr double StoryBarFraction = .19;

    void Letterbox(int width, int height, double fraction = .10)
    {
        const double bar = height * fraction;
        const Color black(0, 0, 0);
        Rect(0, 0, width, bar, black);
        Rect(0, height - bar, width, bar, black);
    }

    void RoundedRect(double x, double y, double width, double height, double radius, Color color)
    {
        const ScreenPoint corners[] = {{x + width - radius, y + height - radius},
                                       {x + radius, y + height - radius},
                                       {x + radius, y + radius},
                                       {x + width - radius, y + radius}};
        glColor3f(color.r, color.g, color.b);
        glBegin(GL_POLYGON);
        for (int corner = 0; corner < 4; ++corner)
        {
            for (int step = 0; step <= 5; ++step)
            {
                const double angle = (corner * 5 + step) * 3.141592653589793 / 10;
                glVertex2d(corners[corner].x + radius * std::cos(angle),
                           corners[corner].y + radius * std::sin(angle));
            }
        }
        glEnd();
    }

    double IrisEase(double t)
    {
        const double v = (std::max)(0., (std::min)(1., t));
        return v * v * (3 - 2 * v);
    }

    void Eyelids(int width, int height, double open, double softness)
    {
        if (open <= 0)
        {
            Rect(0, 0, width, height, Color(0, 0, 0));
            return;
        }
        for (int side : {-1, 1})
        {
            glBegin(GL_QUAD_STRIP);
            for (int i = 0; i <= 64; ++i)
            {
                const double u = i / 32. - 1;
                const double x = (u + 1) * width * .5;
                const double y = height * (.5 + side * open * (.57 - .25 * u * u));
                glColor4f(0, 0, 0, 1);
                glVertex2d(x, side < 0 ? (std::min)(0., y) : (std::max)(double(height), y));
                glVertex2d(x, y);
            }
            glEnd();
            glBegin(GL_QUAD_STRIP);
            for (int i = 0; i <= 64; ++i)
            {
                const double u = i / 32. - 1, x = (u + 1) * width * .5;
                const double y = height * (.5 + side * open * (.57 - .25 * u * u));
                glColor4f(0, 0, 0, 1);
                glVertex2d(x, y);
                glColor4f(0, 0, 0, 0);
                glVertex2d(x, y - side * height * softness);
            }
            glEnd();
        }
    }

    // A short upward-looking perspective shot. Local -Z points through the skylight.
    void DrawSkylight(int width, int height, double t)
    {
        if (width <= 0 || height <= 0)
        {
            return;
        }
        const double focus = IrisEase((t - 1.4) / 2.3);
        const double aspect = double(width) / height;
        Rect(0, 0, width, height, Color(.055f, .15f, .24f));
        glPushAttrib(GL_DEPTH_BUFFER_BIT | GL_ENABLE_BIT | GL_CURRENT_BIT | GL_POLYGON_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LEQUAL);
        glClearDepth(1);
        glClear(GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        const double f = .64 + .09 * (1 - focus);
        glFrustum(-aspect * f, aspect * f, -f, f, 1, 120);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
        glRotated(2 * std::sin(t * 1.4), 0, 0, 1);
        glRotated(4 - 7 * focus, 1, 0, 0);
        const Color steel(.08f, .14f, .21f), ink(.018f, .032f, .055f), rose(1, .17f, .45f);
        // Four towers recede toward the sky, with alternating lit rooms.
        for (int side : {-1, 1})
        {
            glPushMatrix();
            glScaled(side, 1, 1);
            for (int block = 0; block < 2; ++block)
            {
                const double x = block ? 6 : 8, y = block ? -9 : 1;
                const double farZ = block ? 26 + side * 5 : 39 - side * 6;
                glTranslated(0, 0, -farZ);
                Rect(x, y, 18, 9, steel);
                glTranslated(0, 0, farZ);
                glPushMatrix();
                glTranslated(x, y, -farZ);
                glRotated(-90, 0, 1, 0);
                Rect(0, 0, farZ - 6, 9, ink);
                glTranslated(0, 0, .04); // Lift emissive panels off the facade.
                const Color neon = side == 1 ? Cyan : rose;
                for (int row = 0; row < 16 && row * 2 < farZ - 7; ++row)
                {
                    for (int col = 0; col < 6; ++col)
                    {
                        if ((row * 17 + col * 3 + block) % 7 < 4)
                        {
                            Rect(.15 + row * 2, .35 + col * 1.4, 1.1, .93,
                                 (row + col) % 5 == 0 ? neon * .65f : steel * 2.1f);
                        }
                    }
                }
                Rect(0, .04, farZ - 6, .11, neon * (std::fmod(t + block * .32, 2.2) < .09 ? .17f : .9f));
                glPopMatrix();
            }
            glPopMatrix();
        }
        // Distant high-rises close the far end of the street canyon.
        for (int i = 0; i < 5; ++i)
        {
            glPushMatrix();
            glTranslated(-10 + i * 4, 6, -32 + (i % 3) * 6);
            glRotated(90, 1, 0, 0);
            Rect(0, 0, 3.9, 16, steel * .59f);
            glTranslated(0, 0, .04); // Lift emissive panels off the facade.
            for (int panel = 0; panel < 3; ++panel)
            {
                Rect(.4 + panel * 1.15, .5, .32, 13, (i % 2 ? Cyan : rose) * .62f);
            }
            glPopMatrix();
        }
        // Rain, skylight and drone are ordered foreground layers with coplanar details.
        glDisable(GL_DEPTH_TEST);
        glTranslated(0, 0, -5);
        for (int i = 0; i < 90; ++i)
        {
            const double y = std::fmod(i * 3.741 + t * (3 + i % 4), 8.) - 4;
            Rect((std::fmod(i * .618, 1.) - .5) * 8 * aspect + .09 * y, y, (std::max)(.012, 12 * f / height), .10 + i % 4 * .036, Cyan,
                 .38f);
        }
        glTranslated(0, 0, 1);
        for (int side : {-1, 1})
        {
            glPushMatrix();
            glScaled(side, side, 1);
            Rect(-6 * aspect, 1.95, 12 * aspect, 4, ink);
            Rect(-6 * aspect, 1.94, 12 * aspect, .055, steel);
            Rect(2.1 * aspect, -3, 6 * aspect, 6, ink);
            Rect(1.54 * aspect, -3, .075, 6, steel);
            Rect(-1.4, 2.08, 2.8, .026, Cyan, .75f);
            glPopMatrix();
        }
        glPopMatrix();
        // Companion descends into view and tilts its sensor toward the player.
        glPushMatrix();
        glLoadIdentity();
        const double approach = IrisEase((t - 2.1) / 2.1);
        glTranslated((1 - approach) * 3.7 * aspect, .08 * std::sin(t * 4) + .55 * (1 - approach),
                     -3.4 + 1.28 * approach);
        glRotated(12 * (1 - approach) + 4 * std::sin(t * 3), 0, 0, 1);
        glRotated(15 + 7 * std::sin(t * 2.8), 1, 0, 0);
        Rect(-.57, -.075, 1.14, .15, steel);
        for (int side : {-1, 1})
        {
            glPushMatrix();
            glTranslated(side * .52, 0, .04);
            Rect(-.105, -.27, .21, .54, ink);
            Rect(-.08, -.24, .16, .48, steel);
            Rect(-.035, -.19, .07, .38, Cyan);
            glPopMatrix();
        }
        glTranslated(0, 0, .09);
        for (int side : {-1, 1})
        {
            glPushMatrix();
            glTranslated(0, side * .25, 0);
            glRotated(-90, 1, 0, 0);
            Rect(-.33, 0, .66, .21, steel * .65f);
            glPopMatrix();
        }
        Rect(-.33, -.25, .66, .5, Color(.52f, .67f, .74f));
        Rect(-.33, -.21, .66, .36, steel);
        Rect(-.27, -.13, .54, .22, ink);
        Rect(-.19, -.052, .38, .067, Cyan);
        Rect(-.19, -.11, .38, .19, Cyan, .19f);
        glPopMatrix();
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopAttrib();
        Rect(0, 0, width, height, Color(.62f, .88f, 1), static_cast<float>((1 - focus) * .43));
        const double open = IrisEase(t / .95) * (1 - IrisEase((t - 1) / .22) + IrisEase((t - 1.37) / .85)) *
                            (1 - IrisEase((t - 4.8) / .48));
        Eyelids(width, height, open, .04 + .14 * (1 - focus));
    }

    void BeginScreenOverlay(int width, int height)
    {
        glUseProgram(0);
        glBindVertexArray(0);
        glActiveTexture(GL_TEXTURE0);
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_LINE_BIT);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_LIGHTING);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0, width, height, 0, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
    }

    void EndScreenOverlay()
    {
        glPopMatrix();
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopAttrib();
    }

    std::wstring Fit(KoreanText& font, std::wstring text, int width)
    {
        if (width <= 0)
        {
            return {};
        }
        if (font.MeasureWidth(text) <= width)
        {
            return text;
        }
        while (!text.empty() && font.MeasureWidth(text + L"…") > width)
        {
            text.pop_back();
        }
        return text.empty() ? L"" : text + L"…";
    }

    std::vector<std::wstring> Wrap(KoreanText& font, const std::wstring& value, int width)
    {
        std::vector<std::wstring> lines;
        std::wstring line;
        for (wchar_t letter : value)
        {
            if (letter == L'\n' || (!line.empty() && font.MeasureWidth(line + letter) > width))
            {
                lines.push_back(line);
                line.clear();
            }
            if (letter != L'\n')
            {
                line += letter;
            }
        }
        if (!line.empty())
        {
            lines.push_back(line);
        }
        return lines;
    }

    // Use fragments only. Waiting for a stable frame must never reveal the original log.
    void DrawCorruptLog(KoreanText& font, int width, int height, int y, int row, double elapsed)
    {
        const wchar_t* fragments[] = {L"SYS  //  XX-XX   [ XXX ]", L"신호  XX  /  XX.XX",
                                      L"XX - XXX  //  기록 X"};
        auto text = Fit(font, fragments[row], (std::max)(1, width - 48));
        const int tick = static_cast<int>(elapsed * 12);
        const int seed = tick * 17 + row * 31;
        for (size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] == L'X' && (seed + i * 7) % 5 < 2)
            {
                text[i] = L"#/%X"[(seed + i) % 4];
            }
        }
        const int length = font.MeasureWidth(text);
        const bool tear = seed % 7 < 2;
        const int x = (width - length) / 2 + (tear ? seed % 13 - 6 : 0);
        if (tear)
        {
            font.Draw(x - 4, y + 1, height, text, Color(.65f, .06f, .26f));
        }
        font.Draw(x, y, height, text, tear ? Cyan : TextColor);
        Rect(x + seed % 11 - 5, y - 14 + seed % 9, length, 2, Color(.01f, .02f, .04f), .95f);
        Rect(x + length * .25, y - 6 + seed % 5, length * .48, 1, Cyan, .56f);
    }

    void Icon(double x, double y, bool credits, double size = 26)
    {
        const Color color = credits ? Yellow : Cyan;
        Rect(x - size * .5, y - size * .5, size, size, color * .25f);
        Border(x - size * .5, y - size * .5, size, size, color);
        if (credits)
        {
            Rect(x - size * .22, y - size * .30, size * .44, size * .10, color);
            Rect(x - size * .22, y - size * .20, size * .10, size * .40, color);
            Rect(x - size * .22, y + size * .20, size * .44, size * .10, color);
        }
        else
        {
            Border(x - size * .2, y - size * .2, size * .4, size * .4, color);
            for (int side : {-1, 1})
            {
                Rect(x + side * size * .37 - 2, y - 3, 4, 6, color);
                Rect(x - 3, y + side * size * .37 - 2, 6, 4, color);
            }
        }
    }

    double Cross(ScreenPoint a, ScreenPoint b, ScreenPoint c)
    {
        return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    }

    void OutlineAt(const PrototypeWorld& world, WorldSociety::Position p, int width, int height,
                   double bodyHeight, Color color)
    {
        std::vector<ScreenPoint> points;
        for (double z : {0.0, bodyHeight})
        {
            for (double y : {-8.0, 8.0})
            {
                for (double x : {-10.0, 10.0})
                {
                    points.push_back(InteractionGeometry::Project(
                        p.x + x, p.y + y, z, world.CameraX(), world.CameraY(), world.Scale(), width, height));
                }
            }
        }
        std::sort(points.begin(), points.end(),
                  [](ScreenPoint a, ScreenPoint b)
                  {
                      return a.x == b.x ? a.y < b.y : a.x < b.x;
                  });
        std::vector<ScreenPoint> hull;
        for (const auto point : points)
        {
            while (hull.size() >= 2 && Cross(hull[hull.size() - 2], hull.back(), point) <= 0)
            {
                hull.pop_back();
            }
            hull.push_back(point);
        }
        const size_t lower = hull.size();
        for (int i = static_cast<int>(points.size()) - 2; i >= 0; --i)
        {
            while (hull.size() > lower && Cross(hull[hull.size() - 2], hull.back(), points[i]) <= 0)
            {
                hull.pop_back();
            }
            hull.push_back(points[i]);
        }
        glColor3f(color.r, color.g, color.b);
        glLineWidth(2);
        glBegin(GL_LINE_LOOP);
        for (const auto point : hull)
        {
            glVertex2d(point.x, point.y);
        }
        glEnd();
        glLineWidth(1);
    }

    void Outline(const PrototypeWorld& world, const WorldSociety::Person& person, int width, int height,
                 Color color = Yellow)
    {
        OutlineAt(world, world.Society().RenderPosition(person), width, height, 40, color);
    }

    // Clip each perpendicular bisector to the stretch where both towns are nearest.
    // Parameter t measures screen pixels along the edge, anchored to the world midpoint.
    void DrawOutskirts(KoreanText& font, const PrototypeWorld& world, int width, int height)
    {
        const auto& society = world.Society();
        const auto& towns = society.Towns();
        const auto player = society.Player().position;
        const auto scale = world.Scale();
        const auto center = InteractionGeometry::Project(player.x, player.y, 0, world.CameraX(),
                                                         world.CameraY(), scale, width, height);
        const Color violet(.73f, .58f, 1.f);
        const int current = society.TownAt(player) < 0 ? society.NearestTown(player) : -1;
        double closest = PrototypeWorld::BorderRevealDistance + 1;
        int first = -1, second = -1;
        ScreenPoint labels[2]{};
        glColor4f(violet.r, violet.g, violet.b, .78f);
        glBegin(GL_QUADS);
        for (size_t i = 0; i < towns.size(); ++i)
        {
            for (size_t j = i + 1; j < towns.size(); ++j)
            {
                const auto a = towns[i].position, b = towns[j].position;
                const double mx = (a.x + b.x) * .5, my = (a.y + b.y) * .5;
                const double dx = b.x - a.x, dy = b.y - a.y;
                const double length = std::hypot(dx + dy, .5 * (dx - dy));
                if (length < .001)
                {
                    continue;
                }
                const double tx = -(dy + dx) / length, ty = .5 * (dx - dy) / length;
                const double nx = ty, ny = -tx;
                const auto origin = InteractionGeometry::Project(mx, my, 0, world.CameraX(), world.CameraY(),
                                                                 scale, width, height);
                const double along = (center.x - origin.x) * tx + (center.y - origin.y) * ty;
                const double across = (center.x - origin.x) * nx + (center.y - origin.y) * ny;
                if (std::abs(across) > width + height)
                {
                    continue;
                }
                double lo = along - width - height, hi = along + width + height;
                // |p-a|^2 <= |p-c|^2 becomes a linear constraint on t.
                for (size_t k = 0; k < towns.size() && lo < hi; ++k)
                {
                    if (k == i || k == j)
                    {
                        continue;
                    }
                    const auto c = towns[k].position;
                    const double x = c.x - a.x, y = c.y - a.y;
                    const double slope = 2 * (dx * y - dy * x) / (length * scale);
                    const double limit = x * (c.x - b.x) + y * (c.y - b.y);
                    if (slope > 0)
                    {
                        hi = (std::min)(hi, limit / slope);
                    }
                    else if (slope < 0)
                    {
                        lo = (std::max)(lo, limit / slope);
                    }
                    else if (limit < 0)
                    {
                        hi = lo;
                    }
                }
                if (hi - lo < 1)
                {
                    continue;
                }
                // Clamp the world-space projection to the clipped segment, not the infinite bisector.
                const double norm = std::hypot(dx, dy);
                const double px = player.x - mx, py = player.y - my;
                const double foot = (py * dx - px * dy) * length * scale / (norm * norm);
                const double nearest = (std::max)(lo, (std::min)(hi, foot)) / (length * scale);
                const double distance = std::hypot(px + dy * nearest, py - dx * nearest);
                if (distance > PrototypeWorld::BorderRevealDistance)
                {
                    continue;
                }
                for (double t = std::floor(lo / 20) * 20; t < hi; t += 20)
                {
                    const double from = (std::max)(lo, t), to = (std::min)(hi, t + 11);
                    if (from >= to)
                    {
                        continue;
                    }
                    const double x = origin.x + from * tx, y = origin.y + from * ty;
                    if (x < -12 || x > width + 12 || y < -12 || y > height + 12)
                    {
                        continue;
                    }
                    const double ex = origin.x + to * tx, ey = origin.y + to * ty;
                    glVertex2d(x - nx * .8, y - ny * .8);
                    glVertex2d(x + nx * .8, y + ny * .8);
                    glVertex2d(ex + nx * .8, ey + ny * .8);
                    glVertex2d(ex - nx * .8, ey - ny * .8);
                }
                if (distance >= closest || (current != static_cast<int>(i) && current != static_cast<int>(j)))
                {
                    continue;
                }
                for (int sign : {-1, 1})
                {
                    const double t = along + sign * 132;
                    if (t < lo + 65 || t > hi - 65)
                    {
                        continue;
                    }
                    const double x = origin.x + t * tx, y = origin.y + t * ty;
                    const double gap = 24 + 62 * std::abs(nx);
                    if (x < 90 + gap * std::abs(nx) || x > width - 90 - gap * std::abs(nx) ||
                        y < 155 + gap * std::abs(ny) || y > height - 105 - gap * std::abs(ny))
                    {
                        continue;
                    }
                    labels[0] = {x - nx * gap, y - ny * gap};
                    labels[1] = {x + nx * gap, y + ny * gap};
                    first = static_cast<int>(i);
                    second = static_cast<int>(j);
                    closest = distance;
                    break;
                }
            }
        }
        glEnd();
        if (first < 0)
        {
            return;
        }

        for (int side = 0; side < 2; ++side)
        {
            const int id = side ? second : first;
            const auto text = towns[id].name + L" 외곽";
            const int w = font.MeasureWidth(text);
            const int x = static_cast<int>(labels[side].x) - w / 2, y = static_cast<int>(labels[side].y);
            Rect(x - 8, y - 14, w + 16, 28, Color(.02f, .025f, .06f), .94f);
            Border(x - 8, y - 14, w + 16, 28, id == current ? violet : Muted);
            font.Draw(x, y + 6, height, text, id == current ? TextColor : violet);
        }
    }

    void DrawZoneEdge(KoreanText& font, const PrototypeWorld& world, int width, int height)
    {
        if (world.Indoors() || width < 360 || height < 300)
        {
            return;
        }
        DrawOutskirts(font, world, width, height);
        const double edge = WorldSociety::TownHalfExtent;
        const auto player = world.Society().Player().position;
        for (const auto& town : world.Society().Towns())
        {
            const double dx = player.x - town.position.x, dy = player.y - town.position.y;
            const bool vertical = std::abs(dx) >= std::abs(dy);
            const double axis = vertical ? dx : dy;
            const double beyond = (std::max)(0., std::abs(vertical ? dy : dx) - edge);
            if (std::hypot(std::abs(axis) - edge, beyond) > PrototypeWorld::BorderRevealDistance)
            {
                continue;
            }
            const double side = axis < 0 ? -1 : 1;
            const double along = vertical ? dy : dx;
            const double offset = 104 / world.Scale();
            const double tangent = along + (along + offset > edge ? -offset : offset);
            if (std::abs(tangent) > edge)
            {
                continue;
            }
            const auto point =
                InteractionGeometry::Project(town.position.x + (vertical ? side * edge : tangent),
                                             town.position.y + (vertical ? tangent : side * edge), .32,
                                             world.CameraX(), world.CameraY(), world.Scale(), width, height);
            if (point.x < 56 || point.x > width - 56 || point.y < 156 || point.y > height - 100)
            {
                continue;
            }
            // Screen normal to the projected street edge, oriented away from town.
            const double nx = (vertical ? 1 : -1) * side * .4472, ny = side * .8944;
            for (int direction : {-1, 1})
            {
                const Color ink = direction < 0 ? Cyan : Color(1, .36f, .12f);
                const std::wstring label = direction < 0 ? L"안전" : L"위험";
                const int x = static_cast<int>(point.x + nx * direction * 31);
                const int y = static_cast<int>(point.y + ny * direction * 31);
                Rect(x - 26, y - 13, 52, 26, Color(.015f, .035f, .06f), .94f);
                Border(x - 26, y - 13, 52, 26, ink);
                font.Draw(x - font.MeasureWidth(label) / 2, y + 6, height, label, ink);
            }
            break;
        }
    }

    void QuestMarker(const PrototypeWorld& world, WorldSociety::Position p, double bodyHeight, int width,
                     int height)
    {
        auto point = InteractionGeometry::Project(p.x, p.y, bodyHeight, world.CameraX(), world.CameraY(),
                                                  world.Scale(), width, height);
        point.y -= 60; // Screen-space clearance from hover text, independent of zoom.
        if (point.x < 12 || point.x > width - 12 || point.y < 16 || point.y > height - 16)
        {
            return;
        }
        const int panelWidth = (std::max)(1, (std::min)(440, width - 32));
        if (point.x + 10 >= width - panelWidth - 16 && point.y - 14 <= 104 && point.y + 14 >= 16)
        {
            return;
        }
        Rect(point.x - 9, point.y - 14, 18, 28, Color(.025f, .045f, .06f), .96f);
        Border(point.x - 9, point.y - 14, 18, 28, Yellow);
        Rect(point.x - 2, point.y - 9, 4, 12, Yellow);
        Rect(point.x - 2, point.y + 6, 4, 4, Yellow);
    }
} // namespace

static void SpeechBubble(KoreanText& font, int width, int height, ScreenPoint anchor,
                         const std::wstring& body, size_t visible, const wchar_t* prompt)
{
    const bool complete = visible == body.size();
    constexpr int margin = 10, padding = 14, lineHeight = 21, tail = 11;
    const int available = (std::min)(336, width - 2 * (margin + padding));
    const auto lines = Wrap(font, body, available);
    const auto footer = Fit(font, prompt, available);
    int contentWidth = font.MeasureWidth(footer);
    for (const auto& text : lines)
    {
        contentWidth = (std::max)(contentWidth, font.MeasureWidth(text));
    }
    const double boxWidth = (std::max)((std::min)(108, available), contentWidth) + 2 * padding;
    const double top = margin, bottom = height - margin;
    const int capacity = (std::max)(1, static_cast<int>((bottom - top - 43) / lineHeight));
    const int rows = (std::min)(capacity, static_cast<int>(lines.size()));
    const double boxHeight = 36 + rows * lineHeight;
    const double targetX = (std::max)(double(margin), (std::min)(anchor.x, double(width - margin)));
    const double targetY = (std::max)(top, (std::min)(anchor.y, bottom));
    const bool above = targetY - boxHeight - tail >= top || targetY - top >= bottom - targetY;
    const double x =
        (std::max)(double(margin), (std::min)(targetX - boxWidth * .5, width - boxWidth - margin));
    const double y =
        (std::max)(top, (std::min)(above ? targetY - boxHeight - tail : targetY + tail, bottom - boxHeight));
    const double edge = above ? y + boxHeight - 2 : y + 2;
    const double baseX = (std::max)(x + 17, (std::min)(targetX, x + boxWidth - 17));
    const double tipY = edge + (above ? tail : -tail);
    const Color outline(.02f, .024f, .03f), paper(.985f, .985f, .975f);
    RoundedRect(x, y, boxWidth, boxHeight, 11, outline);
    glColor3f(outline.r, outline.g, outline.b);
    glBegin(GL_TRIANGLES);
    glVertex2d(baseX - 9, edge);
    glVertex2d(baseX + 9, edge);
    glVertex2d(targetX, tipY);
    glEnd();
    RoundedRect(x + 2, y + 2, boxWidth - 4, boxHeight - 4, 9, paper);
    glColor3f(paper.r, paper.g, paper.b);
    glBegin(GL_TRIANGLES);
    glVertex2d(baseX - 6, edge + (above ? -2 : 2));
    glVertex2d(baseX + 6, edge + (above ? -2 : 2));
    glVertex2d(targetX, tipY + (above ? -4 : 4));
    glEnd();

    size_t remaining = visible;
    for (int row = 0; row < rows && remaining; ++row)
    {
        auto text = lines[row].substr(0, remaining);
        remaining -= text.size();
        if (row + 1 == rows && remaining)
        {
            text = Fit(font, text + L"…", available);
        }
        font.Draw(static_cast<int>(x) + padding, static_cast<int>(y) + 24 + row * lineHeight, height, text,
                  outline);
    }
    if (complete)
    {
        font.Draw(static_cast<int>(x + boxWidth) - padding - font.MeasureWidth(footer),
                  static_cast<int>(y + boxHeight) - 11, height, footer, Color(.26f, .30f, .36f));
    }
}

void WorldInteraction::DrawEncounter(KoreanText& font, const PrototypeWorld& world, int width,
                                     int height) const
{
    if (width < 64 || height < 120)
    {
        return;
    }
    const bool story = StoryDialogue();
    if (story)
    {
        Letterbox(width, height, StoryBarFraction);
    }

    const auto& line = encounterLines[dialogueLine];
    WorldSociety::Position position{world.PlayerX(), world.PlayerY()};
    if (line.speaker == Speaker::Girl)
    {
        const auto girl = world.Indoors() ? Object::FarewellGirl : Object::Girl;
        position = world.Quests().ObjectPosition(world.Society(), girl);
    }
    else if (line.speaker == Speaker::Mayor)
    {
        const auto mayor = targetObject == Object::MemorialMayor ? Object::MemorialMayor : Object::Mayor;
        position = world.Quests().ObjectPosition(world.Society(), mayor);
    }
    const auto anchor = InteractionGeometry::Project(position.x, position.y, 43, world.CameraX(),
                                                     world.CameraY(), world.Scale(), width, height);
    const size_t visible = VisibleDialogueCharacters();
    const std::wstring body = line.text;
    const wchar_t* prompt = L"클릭  ▸";
    if (dialogueLine + 1 == encounterLines.size())
    {
        const auto phase = world.Quests().Data().story;
        using Phase = QuestJournal::StoryPhase;
        prompt = targetObject == Object::MemorialMayor ? L"대화를 마친다  ▸"
                 : phase == Phase::ShutdownDecided     ? L"작별을 고한다  ▸"
                 : phase == Phase::ChamberExamined     ? L"시장의 결심을 확인한다  ▸"
                 : phase == Phase::MayorReturned       ? L"소녀의 이야기를 듣는다  ▸"
                 : targetObject == Object::Mayor       ? L"물러서지 않는다  ▸"
                 : phase == Phase::ResearchReport      ? L"수신 기록 확인  ▸"
                 : phase == Phase::ReportTrace         ? L"중계 기록 확인  ▸"
                                                       : L"함께 조사하겠다고 답한다  ▸";
    }

    SpeechBubble(font, width, height, anchor, body, visible, prompt);
}

void PrototypeWorld::DrawCombatOverlay(KoreanText& font, int width, int height) const
{
    float flash = 0;
    for (const auto& burst : bursts)
    {
        const double t = visualTime - burst.start;
        if (t >= .78)
        {
            continue;
        }
        const auto& hit = burst.hit;
        if (hit.incoming)
        {
            flash = (std::max)(flash, static_cast<float>(1 - t / .32));
        }
        const auto p = InteractionGeometry::Project(hit.position.x, hit.position.y, 52, CameraX(), CameraY(),
                                                    Scale(), width, height);
        const int x = static_cast<int>(p.x) + (burst.levelUp ? 0 : hit.incoming ? -32 : 32);
        const int y = static_cast<int>(p.y - 44 * t);
        if (x < 0 || x > width || y < 0 || y > height)
        {
            continue;
        }
        const auto label = burst.levelUp ? std::wstring(L"LEVEL UP")
                                         : L"-" + std::to_wstring(static_cast<int>(std::round(hit.damage)));
        const Color color = burst.levelUp   ? Cyan
                            : hit.incoming  ? TargetColor
                            : hit.destroyed ? Yellow
                                            : Color(1, 1, 1);
        const int left = x - font.MeasureWidth(label) / 2;
        font.Draw(left + 1, y + 1, height, label, Color(0, 0, 0));
        font.Draw(left, y, height, label, color);
    }
    if (flash > 0)
    {
        const Color red(1, .04f, .1f);
        for (int i = 0; i < 12; ++i)
        {
            const float alpha = flash * (12 - i) * .045f;
            Rect(0, i * 3, width, 3, red, alpha);
            Rect(0, height - 3 - i * 3, width, 3, red, alpha);
            Rect(i * 3, 0, 3, height, red, alpha);
            Rect(width - 3 - i * 3, 0, 3, height, red, alpha);
        }
    }
}

void WorldInteraction::DrawBanner(KoreanText& font, int width, int height, const PrototypeWorld& world) const
{
    if (banner == Banner::None || contextOpen || width < 180 || height < 320)
    {
        return;
    }

    const bool zone = banner == Banner::Zone;
    const bool safe = bannerSafe;
    const bool done = banner == Banner::Completed;
    const auto& towns = world.Society().Towns();
    if (zone && (bannerTown < 0 || static_cast<size_t>(bannerTown) >= towns.size()))
    {
        return;
    }

    const float enter = static_cast<float>(IrisEase(bannerAge / .35));
    const float fade = enter * static_cast<float>(IrisEase((3 - bannerAge) / .55));
    const Color accent = zone && !safe ? Color(1, .36f, .12f) : done ? Yellow : Cyan;
    const int span = (std::min)(width - 40, 364);
    const int cx = width / 2;
    const int cy = static_cast<int>(height * .72 + 12 * (1 - enter));
    const int half = static_cast<int>(span * .5 * enter);
    const auto label = [&](const std::wstring& value, int y, Color ink)
    {
        const auto text = Fit(font, value, span - 24);
        font.Draw(cx - font.MeasureWidth(text) / 2, y, height, text, ink * fade);
    };
    const int h = 34;
    Rect(cx - span / 2, cy - h, span, 2 * h, Color(.012f, .035f, .06f), .88f * fade);
    Rect(cx - half, cy - h, 2 * half, 2, accent, fade);
    Rect(cx - half, cy + h, 2 * half, 1, accent, .55f * fade);
    if (zone)
    {
        label(towns[bannerTown].name + (safe ? L"  ·  안전 구역 진입" : L" 외곽  ·  위험 구역 진입"), cy - 5, accent);
        label(safe ? L"마을 내 선제공격은 PK 활성화 후 락온" : L"고장 드론과 약탈자를 경계하세요.", cy + 19,
              TextColor);
    }
    else
    {
        label(done ? L"의뢰 완료  ·  드론 수리" : L"의뢰 수락  ·  드론 수리", cy - 5, accent);
        label(done ? L"+20 Cr     경험치 +8" : L"의뢰인의 집 앞에서 드론을 확인하세요.", cy + 19, TextColor);
    }
}

void PrototypeWorld::DrawMayorHud(KoreanText& font, int width, int height) const
{
    if (width < 160 || height < 180)
    {
        return;
    }
    const int w = (std::min)(540, width - 32), x = (width - w) / 2;
    const Color background(.018f, .034f, .06f);
    const bool exposed = mayorExposure > 0;
    const Color status = exposed ? Yellow : Cyan;
    const auto center = [&](int y, const std::wstring& value, Color color)
    {
        const auto text = Fit(font, value, w - 20);
        font.Draw((width - font.MeasureWidth(text)) / 2, y, height, text, color);
    };
    Rect(x, 12, w, 87, background, .95f);
    Rect(x, 12, 3, 87, status);
    const auto hp = std::to_wstring(static_cast<int>(std::ceil(quests.Data().mayorHealth))) + L" / " +
                    std::to_wstring(static_cast<int>(QuestJournal::MayorMaxHealth));
    font.Draw(x + 14, 36, height, L"시장", TextColor);
    font.Draw(x + w - 14 - font.MeasureWidth(hp), 36, height, hp, TextColor);
    Rect(x + 14, 45, w - 28, 9, Color(.22f, .09f, .13f));
    Rect(x + 14, 45, (w - 28) * quests.Data().mayorHealth / QuestJournal::MayorMaxHealth, 9, TargetColor);
    for (int i = 1; i < 6; ++i)
    {
        Rect(x + 14 + (w - 28) * i / 6, 45, 2, 9, background);
    }
    if (exposed)
    {
        const int tenths = static_cast<int>(std::ceil(mayorExposure * 10));
        center(80,
               L"보호막 파괴  ·  피해 ×1.5  ·  " + std::to_wstring(tenths / 10) + L"." +
                   std::to_wstring(tenths % 10) + L"초",
               Yellow);
        Rect(x + 14, 90, (w - 28) * mayorExposure / MayorExposureDuration, 3, Yellow);
    }
    else
    {
        center(80,
               L"보호막 가동  ·  폭격을 중계기로 유도  " + std::to_wstring(DisabledMayorRelays()) + L" / 2",
               Cyan);
        if (mayorWarning > 0)
        {
            const auto color = MayorWarningColor();
            Rect(x, 104, w, 34, background, .95f);
            center(127, MayorAttackWarning(), color);
            Rect(x, 138, w * mayorWarning / mayorWarningDuration, 3, color);
        }
    }
}

void WorldInteraction::Draw(Renderer& renderer, KoreanText& font, const PrototypeWorld& world) const
{
    const int width = renderer.Width(), height = renderer.Height();
    BeginScreenOverlay(width, height);
    if (talking && !encounterLines.empty())
    {
        DrawEncounter(font, world, width, height);
        EndScreenOverlay();
        return;
    }
    if (!Modal())
    {
        DrawZoneEdge(font, world, width, height);
        DrawBanner(font, width, height, world);
        world.DrawCombatOverlay(font, width, height);
        const auto& journal = world.Quests();
        const auto area = world.CurrentArea();
        const auto story = journal.Data().story;
        if (world.MayorFightActive())
        {
            world.DrawMayorHud(font, width, height);
        }
        else
        {
            const int panelWidth = (std::max)(1, (std::min)(440, width - 32));
            const int left = width - panelWidth - 16;
            const auto lines = Wrap(font, journal.Objective(world.Society(), area), panelWidth - 24);
            const int rows = static_cast<int>((std::min)(lines.size(), size_t(5)));
            const int panelHeight = (std::max)(88, 52 + 22 * rows);
            Rect(left, 16, panelWidth, panelHeight, Color(.018f, .04f, .06f), .95f);
            Border(left, 16, panelWidth, panelHeight, Cyan);
            const auto title =
                journal.Data().combatLesson                       ? L"귀갓길 · 드론 전투"
                : journal.Orienting()                             ? journal.OrientationTitle()
                : story == QuestJournal::StoryPhase::ProjectEnded ? L"프로젝트 종료"
                : story >= QuestJournal::StoryPhase::ShutdownDecided && area != Interior::Area::Inspection
                    ? L"프로젝트 중단"
                : area == Interior::Area::Facility ? L"중앙 시설 · 시장과 대면"
                : area != Interior::Area::Inspection && story >= QuestJournal::StoryPhase::InspectionComplete
                    ? L"정비 통로 · 중앙 시설"
                : story >= QuestJournal::StoryPhase::ResearchComplete ? L"폐쇄된 점검 구역"
                : story >= QuestJournal::StoryPhase::FirstLead        ? L"경계 연구촌 · 수신 기록"
                : story >= QuestJournal::StoryPhase::Joined           ? L"첫 조사 · 끊긴 신호"
                : story == QuestJournal::StoryPhase::Work             ? L"의뢰 · 드론 수리"
                                                                      : L"프롤로그";
            font.Draw(left + 12, 40, height, title, Cyan);
            for (int row = 0; row < rows; ++row)
            {
                font.Draw(left + 12, 64 + row * 22, height, lines[row], TextColor);
            }
        }
        WorldSociety::Position goal;
        const auto indoorObject = journal.InteriorObject(area);
        if (journal.ObjectInteractable(indoorObject))
        {
            QuestMarker(world, journal.ObjectPosition(world.Society(), indoorObject),
                        QuestJournal::ObjectHeight(indoorObject), width, height);
        }
        if (area == Interior::Area::Passage && story >= QuestJournal::StoryPhase::FacilityArrived &&
            story < QuestJournal::StoryPhase::ProjectEnded)
        {
            QuestMarker(world, Interior::FacilityApproach(), 12, width, height);
        }
        if (journal.GuideTarget(world.Society(), goal, area))
        {
            const auto& society = world.Society();
            const auto player = world.Indoors() ? WorldSociety::Position{world.PlayerX(), world.PlayerY()}
                                                : society.RenderPosition(society.Player());
            const auto center = InteractionGeometry::Project(player.x, player.y, 20, world.CameraX(),
                                                             world.CameraY(), world.Scale(), width, height);
            const auto guide = InteractionGeometry::QuestGuide(center, goal.x - player.x, goal.y - player.y);
            if (guide.visible)
            {
                glColor4f(Yellow.r, Yellow.g, Yellow.b, .95f);
                glBegin(GL_TRIANGLES);
                for (const auto vertex : guide.vertices)
                {
                    glVertex2d(vertex.x, vertex.y);
                }
                glEnd();
                glColor3f(.04f, .08f, .1f);
                glLineWidth(2);
                glBegin(GL_LINE_LOOP);
                for (const auto vertex : guide.vertices)
                {
                    glVertex2d(vertex.x, vertex.y);
                }
                glEnd();
                glLineWidth(1);
            }
        }
        if (!world.Indoors())
        {
            if (story == QuestJournal::StoryPhase::ResearchComplete ||
                story == QuestJournal::StoryPhase::InspectionSearch)
            {
                QuestMarker(world, Interior::Inspection().entrance, 12, width, height);
            }
            if (story >= QuestJournal::StoryPhase::InspectionComplete &&
                story < QuestJournal::StoryPhase::ProjectEnded)
            {
                QuestMarker(world, Interior::Passage().entrance, 12, width, height);
            }
            const auto& society = world.Society();
            const auto& player = society.Player();
            for (const auto& monster : society.People())
            {
                if (!monster.alive || monster.job != WorldSociety::Job::Machine ||
                    monster.monsterCombat.target != player.id ||
                    monster.monsterCombat.incarnation != player.incarnation)
                {
                    continue;
                }
                const auto p = society.RenderPosition(monster);
                const auto top = InteractionGeometry::Project(p.x, p.y, 82, world.CameraX(), world.CameraY(),
                                                              world.Scale(), width, height);
                if (top.x < 16 || top.x > width - 16 || top.y < 20 || top.y > height)
                {
                    continue;
                }
                const bool ranged = WorldSociety::IsRangedMonster(monster.monsterKind);
                const wchar_t* label = monster.monsterCombat.windup > 0
                                           ? (ranged ? L"조준 중" : L"근접 공격 예고")
                                           : (ranged ? L"원거리 추격" : L"근접 추격");
                const int labelWidth = font.MeasureWidth(label);
                const int x = (std::max)(
                    8, (std::min)(static_cast<int>(top.x) - labelWidth / 2, width - labelWidth - 8));
                const int y = static_cast<int>(top.y);
                Rect(x - 5, y - 18, labelWidth + 10, 23, Color(.09f, .025f, .035f), .94f);
                font.Draw(x, y, height, label, monster.monsterCombat.windup > 0 ? Yellow : TargetColor);
            }
            if (const auto machine = journal.LessonTarget(society))
            {
                QuestMarker(world, society.RenderPosition(*machine), 48, width, height);
            }
            const auto client = society.FindPerson(journal.Data().client);
            if (client && client->alive && journal.ClientMarker(client->id))
            {
                QuestMarker(world, world.Society().RenderPosition(*client), 40, width, height);
            }
            for (const auto object :
                 {Object::RepairDrone, Object::Wreck, Object::Girl, Object::Relay, Object::Receiver})
            {
                if (journal.ObjectInteractable(object))
                {
                    QuestMarker(world, journal.ObjectPosition(world.Society(), object),
                                QuestJournal::ObjectHeight(object), width, height);
                }
            }
        }
    }
    if (const auto locked = world.Society().LockedTarget())
    {
        if (!Modal())
        {
            Outline(world, *locked, width, height, TargetColor);
            const auto p = world.Society().RenderPosition(*locked);
            const auto top = InteractionGeometry::Project(p.x, p.y, 64, world.CameraX(), world.CameraY(),
                                                          world.Scale(), width, height);
            if (top.x >= 0 && top.x < width && top.y >= 20 && top.y < height)
            {
                font.Draw(static_cast<int>(top.x) - 30, static_cast<int>(top.y), height, L"LOCK ON",
                          TargetColor);
            }
            const int panelWidth = (std::max)(1, (std::min)(380, width - 32));
            const int left = width - panelWidth - 16, topY = (std::max)(16, height - 264);
            Rect(left, topY, panelWidth, 106, Color(.018f, .03f, .045f), .94f);
            Border(left, topY, panelWidth, 106, TargetColor);
            font.Draw(left + 12, topY + 23, height,
                      Fit(font, L"드론 표적 · " + locked->name, panelWidth - 24), TargetColor);
            const auto player = world.Player();
            const auto origin = world.Society().Player().position;
            const auto distance = WorldSociety::Distance(origin, locked->position);
            const bool inRange = player && distance <= player->Stats().Range();
            const bool clear =
                inRange && world.CanTravel(origin.x, origin.y, locked->position.x, locked->position.y, 2);
            const std::wstring state = !inRange
                                           ? L"사거리 밖 · 직접 이동 필요"
                                           : (clear ? L"표적 우선 공격" : L"장애물에 막힘 · 사선 확보 필요");
            font.Draw(left + 12, topY + 48, height,
                      Fit(font,
                          L"HP " + std::to_wstring(static_cast<int>(locked->health)) + L"/" +
                              std::to_wstring(static_cast<int>(locked->maxHealth)) + L" · 거리 " +
                              std::to_wstring(static_cast<int>(distance)),
                          panelWidth - 24),
                      TextColor);
            font.Draw(left + 12, topY + 72, height, Fit(font, state, panelWidth - 24), clear ? Cyan : Yellow);
            font.Draw(left + 12, topY + 95, height, L"X: 락온 해제 · 자동 공격 재개", Muted);
        }
    }
    if (const auto person = world.Society().FindPerson(hovered))
    {
        Outline(world, *person, width, height);
        const auto p = world.Society().RenderPosition(*person);
        const auto top = InteractionGeometry::Project(p.x, p.y, 52, world.CameraX(), world.CameraY(),
                                                      world.Scale(), width, height);
        const std::wstring label = person->name +
                                   (world.Society().CanAttack(person->id) ? L" · 좌클릭 락온" : L"") +
                                   (world.Society().CanTalk(person->id) ? L" · 우클릭 상호작용" : L"");
        const int labelWidth = font.MeasureWidth(label);
        const int x =
            (std::max)(8, (std::min)(static_cast<int>(top.x) - labelWidth / 2, width - labelWidth - 8));
        font.Draw(x, (std::max)(20, static_cast<int>(top.y)), height, label, Yellow);
    }
    if (world.MayorLocked())
    {
        const auto p = Interior::Mayor();
        const auto body = QuestJournal::ObjectHeight(Object::Mayor);
        OutlineAt(world, p, width, height, body, TargetColor);
        const auto top = InteractionGeometry::Project(p.x, p.y, body + 30, world.CameraX(), world.CameraY(),
                                                      world.Scale(), width, height);
        if (top.x >= 0 && top.x < width && top.y >= 20 && top.y < height)
        {
            font.Draw(static_cast<int>(top.x) - 30, static_cast<int>(top.y), height, L"LOCK ON", TargetColor);
        }
    }
    if (const auto drop = world.Society().FindMaterial(hoveredMaterial))
    {
        const auto p = drop->position;
        OutlineAt(world, p, width, height, 14, Yellow);
        const auto top = InteractionGeometry::Project(p.x, p.y, 24, world.CameraX(), world.CameraY(),
                                                      world.Scale(), width, height);
        const auto label = std::wstring(WorldSociety::MaterialName(drop->kind)) + L" × " +
                           std::to_wstring(drop->quantity) + L" · 좌클릭 습득";
        font.Draw((std::max)(8, static_cast<int>(top.x) - font.MeasureWidth(label) / 2),
                  (std::max)(20, static_cast<int>(top.y)), height, label, Yellow);
    }
    if (hoveredObject != Object::None && !(hoveredObject == Object::Mayor && world.MayorLocked()))
    {
        const auto p = world.Quests().ObjectPosition(world.Society(), hoveredObject);
        const auto body = QuestJournal::ObjectHeight(hoveredObject);
        OutlineAt(world, p, width, height, body, Yellow);
        const auto top = InteractionGeometry::Project(p.x, p.y, body + 14, world.CameraX(), world.CameraY(),
                                                      world.Scale(), width, height);
        const std::wstring label = std::wstring(QuestJournal::ObjectName(hoveredObject)) +
                                   (world.MayorFightActive() ? L" · 좌클릭 락온" : L" · 우클릭");
        font.Draw((std::max)(8, static_cast<int>(top.x) - font.MeasureWidth(label) / 2),
                  (std::max)(20, static_cast<int>(top.y)), height, label, Yellow);
    }
    if ((noticeTime > 0 || approaching) && !Modal())
    {
        const auto value = Fit(font, approaching ? L"대상에게 이동 중 · WASD/방향키 입력으로 취소" : notice,
                               (std::max)(1, (std::min)(520, width - 48)));
        const int x = (std::max)(24, width - font.MeasureWidth(value) - 24);
        Rect(x - 8, height - 123, font.MeasureWidth(value) + 16, 28, Color(.01f, .03f, .05f), .9f);
        font.Draw(x, height - 103, height, value, Yellow);
    }
    if (contextOpen)
    {
        const auto panel = ContextPanel(menuX, menuY, width, height);
        const auto person = world.Society().FindPerson(menuTarget);
        if (person || menuObject != Object::None)
        {
            Rect(panel.x, panel.y, panel.width, panel.height, Color(.018f, .04f, .06f), .98f);
            Border(panel.x, panel.y, panel.width, panel.height, Muted);
            const auto name =
                Fit(font,
                    menuObject != Object::None ? std::wstring(QuestJournal::ObjectName(menuObject))
                                               : person->name + L" · " + WorldSociety::JobName(person->job),
                    panel.width - 24);
            font.Draw(panel.x + 12, panel.y + 27, height, name, TextColor);
            for (size_t row = 0; row < menuActions.size(); ++row)
            {
                const auto bounds =
                    InteractionGeometry::ContextRow(panel.x, panel.y, panel.width, static_cast<int>(row));
                Rect(bounds.x, bounds.y, bounds.width, bounds.height, Color(.05f, .13f, .16f));
                font.Draw(static_cast<int>(bounds.x) + 12, static_cast<int>(bounds.y) + 27, height,
                          menuActions[row].label, Cyan);
            }
        }
    }
    if (talking)
    {
        const auto person = Target(world.Society());
        if (person)
        {
            const InteractionGeometry::Canvas layout(width, height);
            const auto bounds = InteractionGeometry::DialoguePanel;
            const auto close = InteractionGeometry::DialogueClose;
            const auto ScreenRect = [&](InteractionGeometry::Rect r, Color color, float alpha = 1)
            {
                Rect(layout.left + r.x * layout.scale, layout.top + r.y * layout.scale,
                     r.width * layout.scale, r.height * layout.scale, color, alpha);
            };
            const auto Label =
                [&](double x, double y, const std::wstring& text, Color color, double available)
            {
                font.Draw(static_cast<int>(layout.left + x * layout.scale),
                          static_cast<int>(layout.top + y * layout.scale), height,
                          Fit(font, text, static_cast<int>(available * layout.scale)), color);
            };
            ScreenRect(bounds, Color(.018f, .04f, .06f), .98f);
            Border(layout.left + bounds.x * layout.scale, layout.top + bounds.y * layout.scale,
                   bounds.width * layout.scale, bounds.height * layout.scale, Cyan);
            Label(170, 269, person->name + L" · " + WorldSociety::JobName(person->job), Cyan, 830);
            ScreenRect(close, Color(.12f, .065f, .075f));
            Label(1054, 275, L"닫기", TextColor, 62);
            const int lineHeight = 24;
            const int bodyTop = static_cast<int>(layout.top + 322 * layout.scale);
            const bool hasQuest = world.Quests().IsClient(target);
            const int bodyBottom = static_cast<int>(layout.top + (hasQuest ? 530 : 575) * layout.scale);
            const auto lines = Wrap(font, dialogueText, static_cast<int>(928 * layout.scale));
            const int capacity = (std::max)(1, (bodyBottom - bodyTop) / lineHeight);
            for (int row = 0; row < static_cast<int>(lines.size()) && row < capacity; ++row)
            {
                auto value = lines[row];
                if (row + 1 == capacity && row + 1 < static_cast<int>(lines.size()))
                {
                    value = Fit(font, value + L"…", static_cast<int>(928 * layout.scale));
                }
                font.Draw(static_cast<int>(layout.left + 170 * layout.scale), bodyTop + row * lineHeight,
                          height, value, TextColor);
            }
            for (int row = 0; row < 3; ++row)
            {
                const auto button = InteractionGeometry::Topic(row);
                ScreenRect(button, topic == row ? Color(.08f, .18f, .21f) : Color(.025f, .055f, .07f));
                Label(button.x + 12, button.y + 22, NpcInteraction::Topic(row),
                      topic == row ? Yellow : TextColor, button.width - 24);
            }
            if (hasQuest)
            {
                const auto button = InteractionGeometry::QuestButton;
                const auto phase = world.Quests().Data().phase;
                const wchar_t* label =
                    phase == QuestJournal::Phase::Available
                        ? (questPresented ? L"의뢰 수락 · 보상 20 Cr / 경험치 8" : L"의뢰 이야기")
                    : phase == QuestJournal::Phase::Report    ? L"수리 완료 보고 · 보상 받기"
                    : phase == QuestJournal::Phase::Completed ? L"완료한 의뢰"
                                                              : L"의뢰 진행 확인";
                ScreenRect(button, topic == 3 ? Color(.08f, .18f, .21f) : Color(.025f, .055f, .07f));
                Label(button.x + 12, button.y + 25, label, topic == 3 ? Yellow : Cyan, button.width - 24);
            }
            Label(170, 703, L"↑ ↓ / Tab: 주제 선택    Enter: 대화    Esc: 닫기", Muted, 920);
        }
    }
    if (trading)
    {
        const auto person = Target(world.Society());
        if (person)
        {
            const InteractionGeometry::Canvas layout(width, height);
            const auto& TradePanel = InteractionGeometry::TradePanel;
            const auto& Close = InteractionGeometry::Close;
            const auto& Exchange = InteractionGeometry::Exchange;
            Rect(0, 0, width, height, Color(.005f, .012f, .02f), .75f);
            glTranslatef(static_cast<float>(layout.left), static_cast<float>(layout.top), 0);
            glScalef(static_cast<float>(layout.scale), static_cast<float>(layout.scale), 1);
            const auto Label =
                [&](double x, double y, const std::wstring& value, Color color, double available = 0)
            {
                font.Draw(static_cast<int>(layout.left + x * layout.scale),
                          static_cast<int>(layout.top + y * layout.scale), height,
                          available > 0 ? Fit(font, value, static_cast<int>(available * layout.scale))
                                        : value,
                          color);
            };
            Rect(TradePanel.x, TradePanel.y, TradePanel.width, TradePanel.height, Color(.035f, .065f, .082f));
            Border(TradePanel.x, TradePanel.y, TradePanel.width, TradePanel.height, Muted);
            Label(170, 136, L"거래  |  " + person->name, TextColor, 820);
            Rect(Close.x, Close.y, Close.width, Close.height, Color(.12f, .065f, .075f));
            Label(1062, 134, L"닫기", TextColor, 48);
            Label(170, 174, L"거래 목록", Muted);
            using Society = WorldSociety;
            const auto& society = world.Society();
            const auto& player = society.Player();
            const auto& stats = world.Player()->Stats();
            const bool materials = offer == MaterialOffer;
            const bool growth = offer >= GrowthFirst && offer < MaterialOffer;
            const auto materialQuote = society.InspectMaterialExchange(target, materialGive, materialReceive);
            const auto Growth = [&](int row)
            {
                return society.InspectGrowth(target, static_cast<Society::GrowthOffer>(row - GrowthFirst),
                                             stats.level, stats.attackSpeed);
            };
            static const wchar_t* labels[] = {L"부품 구매",        L"부품 판매",           L"경험치 구매",
                                              L"드론 공격력 강화", L"드론 공격 속도 강화", L"강화 부품 교환"};
            const auto details = growth ? Growth(offer) : Society::GrowthQuote{};
            const auto selected = materials ? materialQuote
                                  : growth  ? details.trade
                                            : society.InspectTrade(target, offer == 0);
            for (int row = 0; row < OfferCount; ++row)
            {
                const auto bounds = InteractionGeometry::Offer(row);
                const bool upgrade = row >= GrowthFirst && row < MaterialOffer;
                const auto next = upgrade ? Growth(row) : Society::GrowthQuote{};
                const auto quote = row == MaterialOffer ? materialQuote
                                   : upgrade            ? next.trade
                                                        : society.InspectTrade(target, row == 0);
                Rect(bounds.x, bounds.y, bounds.width, bounds.height,
                     row == offer ? Color(.08f, .18f, .21f) : Color(.025f, .045f, .06f));
                Border(bounds.x, bounds.y, bounds.width, bounds.height, row == offer ? Yellow : Muted * .5f);
                Label(bounds.x + 16, bounds.y + 23, labels[row],
                      quote.available || row == MaterialOffer ? TextColor : Muted, 268);
                const std::wstring price = std::to_wstring(quote.price) + L" Cr";
                std::wstring subtitle = price;
                if (row == 1)
                {
                    subtitle = L"부품 1개 → " + price;
                }
                else if (row == MaterialOffer)
                {
                    subtitle = L"부품 3개 → 원하는 부품 1개";
                }
                else if (row > GrowthFirst)
                {
                    subtitle =
                        next.stage ? L"+" + std::to_wstring(next.stage) + L" · " + price : L"최대 강화";
                }
                Label(bounds.x + 16, bounds.y + 47, subtitle, quote.available ? Cyan : Muted, 268);
            }
            Label(550, 200, materials ? L"내줄 부품 × 3" : L"지불", Muted);
            Label(850, 200, materials ? L"받을 부품 × 1" : L"획득", Muted);
            if (materials)
            {
                for (int column = 0; column < 2; ++column)
                {
                    const auto choice = column == 0 ? materialGive : materialReceive;
                    for (int row = 0; row < 3; ++row)
                    {
                        const auto kind = static_cast<Society::MonsterKind>(row);
                        const auto bounds = InteractionGeometry::MaterialChoice(column, row);
                        Rect(bounds.x, bounds.y, bounds.width, bounds.height,
                             choice == kind ? Color(.08f, .18f, .21f) : Color(.018f, .035f, .045f));
                        Border(bounds.x, bounds.y, bounds.width, bounds.height,
                               choice == kind ? Yellow : Muted);
                        Label(bounds.x + 12, bounds.y + 27,
                              std::wstring(Society::MaterialName(kind)) + L" · " +
                                  std::to_wstring(society.MaterialCount(kind)) + L"개 보유",
                              choice == kind ? Yellow : TextColor, bounds.width - 24);
                    }
                }
            }
            else
            {
                for (int side = 0; side < 2; ++side)
                {
                    const double x = side == 0 ? 550 : 850;
                    const bool credits = (offer != 1) == (side == 0);
                    Rect(x, 220, 170, 124, Color(.018f, .035f, .045f));
                    Border(x, 220, 170, 124, Muted);
                    Icon(x + 85, 264, credits);
                    std::wstring value = credits ? std::to_wstring(selected.price) + L" Cr" : L"부품 × 1";
                    if (growth)
                    {
                        if (side == 0 && details.quantity)
                        {
                            Label(x + 12, 337,
                                  std::wstring(Society::MaterialName(details.material)) + L" × " +
                                      std::to_wstring(details.quantity),
                                  TextColor, 148);
                        }
                        if (side == 1)
                        {
                            value = details.experience ? L"경험치 +" + std::to_wstring(details.experience)
                                    : details.stage    ? L"강화 +" + std::to_wstring(details.stage)
                                                       : L"최대 강화";
                        }
                    }
                    Label(x + 12, 313, value, TextColor, 148);
                }
            }
            Label(materials ? 800 : 766, 289, L"→", selected.available ? Yellow : Muted);
            Rect(Exchange.x, Exchange.y, Exchange.width, Exchange.height,
                 selected.available ? Color(.065f, .32f, .27f) : Color(.1f, .13f, .14f));
            Label(756, 421, materials ? L"교환" : L"거래", selected.available ? TextColor : Muted);
            Label(550, 370, selected.reason, selected.available ? Cyan : Yellow, 480);
            Label(550, 478, L"보유 자원", Muted);
            if (details.quantity)
            {
                Label(550, 450,
                      L"필요 Lv." + std::to_wstring(details.level) + L" · " +
                          Society::MonsterName(details.material) + L" · " +
                          society.Towns()[details.sourceTown].name + L" 사냥터에서 자주 출현",
                      Cyan, 540);
            }
            for (int slot = 0; slot < 2; ++slot)
            {
                const double x = 550 + slot * 244.0;
                Rect(x, 495, 224, 82, Color(.02f, .04f, .052f));
                Border(x, 495, 224, 82, Muted * .6f);
                Icon(x + 28, 536, slot == 0, 24);
                Label(x + 55, 541,
                      slot == 0 ? std::to_wstring(player.gold) + L" Cr"
                                : L"부품 × " + std::to_wstring(player.cargo),
                      TextColor, 157);
            }
            Label(
                550, 610,
                L"Lv." + std::to_wstring(stats.level) + L" · 회전 모터 " +
                    std::to_wstring(society.MaterialCount(Society::MonsterKind::Winged)) + L" · 구동 관절 " +
                    std::to_wstring(society.MaterialCount(Society::MonsterKind::Legged)) + L" · 출력 코어 " +
                    std::to_wstring(society.MaterialCount(Society::MonsterKind::Armored)),
                TextColor, 540);
            if (selected.town >= 0)
            {
                const auto& town = world.Society().Towns()[selected.town];
                Label(170, 604,
                      town.name + L" · 부품 " + std::to_wstring(town.stock) + L"개 · 시장 자금 " +
                          std::to_wstring(town.gold) + L" Cr",
                      Muted, 360);
            }
            if (noticeTime > 0)
            {
                Label(170, 642, notice, Yellow, 900);
            }
            Label(170, 681, L"거래 선택: ↑ ↓ / Tab    실행: Enter / 거래 버튼    닫기: Esc", Muted, 900);
        }
    }
    EndScreenOverlay();
}

void PrototypeWorld::DrawCinematic(Renderer& renderer, KoreanText& font) const
{
    const int width = renderer.Width(), height = renderer.Height();
    BeginScreenOverlay(width, height);
    if (IntroActive())
    {
        const double t = cinematicTime;
        const auto center = [&](const std::wstring& value, int y, Color color)
        {
            const auto text = Fit(font, value, (std::max)(1, width - 32));
            font.Draw((width - font.MeasureWidth(text)) / 2, y, height, text, color);
        };
        const Color black(0, 0, 0);
        if (t < 6.6)
        {
            Rect(0, 0, width, height, black);
            if (t < 4)
            {
                const double beat = t < .84 ? t : t < 2.1 ? t - .84 : t - 2.1;
                const double pulse = beat < .28 ? std::sin(beat * 22.44) * 22 : 0;
                Rect(width * .5 - 110, height * .5, 220, 1, TargetColor * .55f);
                Rect(width * .5 - 1, height * .5 - std::abs(pulse), 2, std::abs(pulse) * 2, TargetColor);
                if (t > 2.4)
                {
                    center(L"분명, 내 심장이 멎었다.", height / 2 + 48, TextColor);
                }
            }
            else
            {
                for (int i = 0; i < 3; ++i)
                {
                    const double elapsed = t - 4 - i * .7;
                    if (elapsed >= 0)
                    {
                        DrawCorruptLog(font, width, height, height / 2 - 38 + i * 38, i, elapsed);
                    }
                }
                if (t > 6.35)
                {
                    for (int i = 0; i < 6; ++i)
                    {
                        Rect(width * .15, height * (.25 + .09 * i), width * .7, 2, Cyan, .32f);
                    }
                }
            }
        }
        else if (t < 12)
        {
            DrawSkylight(width, height, t - 6.6);
        }
        else if (t < IntroSpeech)
        {
            Eyelids(width, height, 1.65 * IrisEase((t - 12) / 1.65), .08);
        }
        Letterbox(width, height);
        if (t >= IntroSpeech && t < TitleStart && width >= 64 && height >= 120)
        {
            const auto& body = IntroLine();
            const auto visible = IntroVisible();
            const auto anchor = InteractionGeometry::Project(PlayerX(), PlayerY(), 43, CameraX(), CameraY(),
                                                             Scale(), width, height);
            SpeechBubble(font, width, height, anchor, body, visible, L"클릭  ▸");
        }
        if (t >= TitleStart)
        {
            const float fade = static_cast<float>((std::min)(1.0, (std::min)(t - TitleStart, IntroEnd - t)));
            Rect(0, height * .5 - 35, width, 70, black, fade * .7f);
            center(L"전 승 의 도 시", height / 2 + 6, TextColor * fade);
        }
        font.Draw(24, static_cast<int>(height * .05) + 6, height, L"Esc 길게 눌러 건너뛰기", Muted);
        Rect(24, height * .05 + 12, 176, 2, Muted * .4f);
        Rect(24, height * .05 + 12, 176 * skipHeld / .8f, 2, Cyan);
        EndScreenOverlay();
        return;
    }
    if (cinematic == Cinematic::MayorEntrance || cinematic == Cinematic::MayorDefeat)
    {
        const bool entry = cinematic == Cinematic::MayorEntrance;
        Letterbox(width, height, .15);
        const auto line =
            Fit(font,
                entry ? L"시장  /  중앙 시설 방어 시스템 가동" : L"시장이 쓰러졌다. 코어의 진동이 잦아든다.",
                (std::max)(1, width - 32));
        const int y = static_cast<int>(height * .925);
        const auto accent = entry ? Cyan : Yellow;
        const double half = (width * .18) * IrisEase(cinematicTime / .65);
        Rect(width * .5 - half, y - 20, half * 2, 2, accent);
        font.Draw((width - font.MeasureWidth(line)) / 2, y + 7, height, line, TextColor);
        font.Draw(20, static_cast<int>(height * .075) + 6, height, L"Esc  건너뛰기", Muted);
        EndScreenOverlay();
        return;
    }
    if (cinematic == Cinematic::Revival || RepairCallActive())
    {
        const bool revival = cinematic == Cinematic::Revival;
        if (revival)
        {
            Eyelids(width, height, 1.65 * IrisEase((cinematicTime - 2.05) / 1.85), .08);
            if (cinematicTime >= .4f && cinematicTime < 2)
            {
                DrawCorruptLog(font, width, height, height / 2, cinematicTime < 1.15f ? 1 : 2, cinematicTime);
            }
        }
        else
        {
            Letterbox(width, height, StoryBarFraction);
            if (cinematicTime < ReplyAt)
            {
                const int w = (std::max)(1, (std::min)(480, width - 40)), x = (width - w) / 2;
                const auto lines = Wrap(font, quests.Objective(society, area), (std::max)(1, w - 36));
                const int h = 78 + static_cast<int>(lines.size()) * 25, y = (height - h) / 2;
                Rect(x, y, w, h, Color(.01f, .04f, .06f), .97f);
                Border(x, y, w, h, Cyan);
                font.Draw(x + 18, y + 28, height, L"개인 단말   /   수리 문의", Cyan);
                size_t visible = static_cast<size_t>(cinematicTime * 32);
                int baseline = y + 61;
                for (const auto& line : lines)
                {
                    const auto count = (std::min)(visible, line.size());
                    font.Draw(x + 18, baseline, height, line.substr(0, count), TextColor);
                    visible -= count;
                    baseline += 25;
                }
                Rect(x, y + h - 3, w * cinematicTime / ReplyAt, 3, Cyan);
            }
            else if (width >= 64 && height >= 120)
            {
                const std::wstring reply = L"일단 일부터 하자. 광장에서 만나면 되겠지.";
                const auto anchor = InteractionGeometry::Project(PlayerX(), PlayerY(), 43, CameraX(),
                                                                 CameraY(), Scale(), width, height);
                SpeechBubble(font, width, height, anchor, reply,
                             (std::min)(reply.size(), static_cast<size_t>((cinematicTime - ReplyAt) * 14)),
                             L"길 안내 시작  ▸");
            }
        }
        font.Draw(24, height - 22, height, revival ? L"Esc  건너뛰기" : L"클릭 / J  다음     Esc  건너뛰기",
                  Muted);
        EndScreenOverlay();
        return;
    }
    const bool homecoming = cinematic == Cinematic::Homecoming;
    if (homecoming)
    {
        Letterbox(width, height);
    }
    else
    {
        const float fade = (std::max)(0.0f, 1.0f - cinematicTime / 1.4f);
        Rect(0, 0, width, height, Color(0, 0, 0), fade);
    }
    const auto title =
        Fit(font, homecoming ? L"경계 연구촌 · 프로젝트가 끝난 뒤" : L"새벽 정비촌 병원 · 이송 완료",
            (std::max)(1, width - 48));
    const int bottom = static_cast<int>(height * .95) + 6;
    if (!homecoming && cinematicTime >= 1.0f)
    {
        const int titleWidth = font.MeasureWidth(title);
        Rect((width - titleWidth) / 2 - 10, bottom - 22, titleWidth + 20, 30, Color(.01f, .03f, .05f), .94f);
    }
    if (homecoming || cinematicTime >= 1.0f)
    {
        font.Draw((width - font.MeasureWidth(title)) / 2, bottom, height, title, TextColor);
    }
    font.Draw(24, static_cast<int>(height * .05) + 6, height, L"Enter / Esc  건너뛰기", Muted);
    EndScreenOverlay();
}
