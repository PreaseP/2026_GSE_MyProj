#include "stdafx.h"
#include "PrototypeWorld.h"
#include <algorithm>
#include <cmath>
#include <chrono>

namespace
{
    const Color Cyan(.10f, .88f, .95f), Pink(.95f, .16f, .53f), Gold(.98f, .65f, .24f);

    void Floor(Renderer& r, double x, double y, double w, double d, double z, Color c)
    {
        r.Quad({x, y, z}, {x + w, y, z}, {x + w, y + d, z}, {x, y + d, z}, c);
    }
} // namespace

PrototypeWorld::PrototypeWorld()
{
    Reset();
}

std::uint64_t PrototypeWorld::Hash(std::int64_t x, std::int64_t y)
{
    // Fixed-width unsigned arithmetic makes generation independent of visit order.
    std::uint64_t n = static_cast<std::uint64_t>(x) * 0x9E3779B97F4A7C15ull ^
                      static_cast<std::uint64_t>(y) * 0xBF58476D1CE4E5B9ull ^ 20260908ull;
    n = (n ^ (n >> 30)) * 0xBF58476D1CE4E5B9ull;
    n = (n ^ (n >> 27)) * 0x94D049BB133111EBull;
    return n ^ (n >> 31);
}

std::int64_t PrototypeWorld::ChunkX() const
{
    return static_cast<std::int64_t>(std::floor(playerX / ChunkSize));
}

std::int64_t PrototypeWorld::ChunkY() const
{
    return static_cast<std::int64_t>(std::floor(playerY / ChunkSize));
}

PrototypeWorld::Chunk PrototypeWorld::Generate(Key key) const
{
    Chunk result;
    const auto chunkSeed = Hash(key.first, key.second) ^ worldSeed;
    result.plaza = (key.first == 0 && key.second == 0) || chunkSeed % 7 == 0;
    const double ox = static_cast<double>(key.first) * ChunkSize,
                 oy = static_cast<double>(key.second) * ChunkSize;

    for (int j = 0; j < 2; ++j)
    {
        for (int i = 0; i < 2; ++i)
        {
            if (result.plaza && i == 0 && j == 0)
            {
                continue;
            }

            const auto seed = chunkSeed ^ Hash(i + 13, j + 27);
            const double w = 76 + seed % 28, d = 72 + (seed >> 8) % 32, h = 45 + (seed >> 16) % 85;
            const float tone = static_cast<float>((seed >> 24) % 8) * .012f;
            // Each footprint stays inside its own lot. Including foundations, the
            // minimum gap is 24 units, wider than the player's 16-unit diameter.
            const double jitterX = (seed >> 32) % 14, jitterY = (seed >> 40) % 14;
            result.buildings.push_back({ox + 91 + i * 148 + jitterX, oy + 91 + j * 148 + jitterY, w, d, h,
                                        Color(.14f + tone, .19f + tone, .29f + tone),
                                        seed % 2 ? Cyan : Pink});
        }
    }

    return result;
}

void PrototypeWorld::Stream(int width, int height)
{
    // Inverse isometric projection bounds, plus tall-building and camera margins.
    const int radius =
        static_cast<int>(std::ceil((width * .25 / zoom + height * .5 / zoom + 230) / ChunkSize)) + 1;
    const auto cx = ChunkX(), cy = ChunkY();

    for (auto it = chunks.begin(); it != chunks.end();)
    {
        if (it->first.first < cx - radius || it->first.first > cx + radius ||
            it->first.second < cy - radius || it->first.second > cy + radius)
        {
            it = chunks.erase(it);
        }
        else
        {
            ++it;
        }
    }

    for (auto y = cy - radius; y <= cy + radius; ++y)
    {
        for (auto x = cx - radius; x <= cx + radius; ++x)
        {
            Key key(x, y);

            if (chunks.find(key) == chunks.end())
            {
                chunks.emplace(key, Generate(key));
            }
        }
    }
}

bool PrototypeWorld::Blocked(double x, double y, double radius) const
{
    const auto cx = static_cast<std::int64_t>(std::floor(x / ChunkSize));
    const auto cy = static_cast<std::int64_t>(std::floor(y / ChunkSize));

    for (auto yy = cy - 1; yy <= cy + 1; ++yy)
    {
        for (auto xx = cx - 1; xx <= cx + 1; ++xx)
        {
            auto it = chunks.find({xx, yy});

            if (it == chunks.end())
            {
                return true;
            }

            for (const auto& b : it->second.buildings)
            {
                const double closestX = (std::max)(b.x - 4, (std::min)(x, b.x + b.w + 4));
                const double closestY = (std::max)(b.y - 4, (std::min)(y, b.y + b.d + 4));

                if ((x - closestX) * (x - closestX) + (y - closestY) * (y - closestY) < radius * radius)
                {
                    return true;
                }
            }
        }
    }

    return false;
}

bool PrototypeWorld::IsWalkable(double x, double y, double radius) const
{
    return !Blocked(x, y, radius);
}

bool PrototypeWorld::CanTravel(double x, double y, double targetX, double targetY, double radius) const
{
    const double dx = targetX - x, dy = targetY - y;
    const int steps = (std::max)(1, static_cast<int>(std::ceil(std::sqrt(dx * dx + dy * dy) / 4)));

    for (int i = 0; i <= steps; ++i)
    {
        if (Blocked(x + dx * i / steps, y + dy * i / steps, radius))
        {
            return false;
        }
    }

    return true;
}

void PrototypeWorld::MoveActor(double& x, double& y, double dx, double dy, double radius) const
{
    const int steps = (std::max)(1, static_cast<int>(std::ceil(std::sqrt(dx * dx + dy * dy) / 4)));

    for (int i = 0; i < steps; ++i)
    {
        if (!Blocked(x + dx / steps, y, radius))
        {
            x += dx / steps;
        }

        if (!Blocked(x, y + dy / steps, radius))
        {
            y += dy / steps;
        }
    }
}

void PrototypeWorld::Update(float dt, float horizontal, float vertical, bool running, int width, int height)
{
    time += dt;
    Stream(width, height);

    if (levelOne.IsDown())
    {
        return;
    }
    // Screen-relative controls: right is (+x,-y); down is (+x,+y).
    double dx = horizontal + vertical, dy = -horizontal + vertical;
    const double length = std::sqrt(dx * dx + dy * dy);

    if (length > 0)
    {
        const double travel = (running ? 205 : 125) * dt;
        dx = dx / length * travel;
        dy = dy / length * travel;
        const int steps = (std::max)(1, static_cast<int>(std::ceil(travel / 4)));

        for (int i = 0; i < steps; ++i)
        {
            if (!Blocked(playerX + dx / steps, playerY))
            {
                playerX += dx / steps;
            }

            if (!Blocked(playerX, playerY + dy / steps))
            {
                playerY += dy / steps;
            }
        }
    }

    const double follow = 1 - std::exp(-7 * dt), cameraFollow = 1 - std::exp(-9 * dt);
    droneX += (playerX - 24 - droneX) * follow;
    droneY += (playerY - 18 - droneY) * follow;
    cameraX += (playerX - cameraX) * cameraFollow;
    cameraY += (playerY - cameraY) * cameraFollow;
    levelOne.Update(dt, *this);
}

void PrototypeWorld::Reset()
{
    playerX = playerY = cameraX = cameraY = 32;
    droneX = droneY = 10;
    chunks.clear();
    worldSeed = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    levelOne.Reset(static_cast<unsigned int>(worldSeed ^ (worldSeed >> 32)));
    time = 0;
}

void PrototypeWorld::Zoom(float delta)
{
    zoom = (std::max)(.65f, (std::min)(1.8f, zoom + delta));
}

void PrototypeWorld::DrawBuilding(Renderer& r, const Building& b) const
{
    r.Box(b.x - 4, b.y - 4, 0, b.w + 8, b.d + 8, 5, Color(.18f, .23f, .30f));
    r.Box(b.x, b.y, 5, b.w, b.d, b.h, b.color);
    // Slight offsets avoid coplanar window/facade depth fighting.
    for (double z = 19; z < b.h; z += 19)
    {
        for (double x = 10; x < b.w - 10; x += 17)
        {
            r.Quad({b.x + x, b.y + b.d + .1, z}, {b.x + x + 7, b.y + b.d + .1, z},
                   {b.x + x + 7, b.y + b.d + .1, z + 6}, {b.x + x, b.y + b.d + .1, z + 6}, b.neon.Glow(1.8f));
        }

        for (double y = 10; y < b.d - 10; y += 19)
        {
            r.Quad({b.x + b.w + .1, b.y + y, z}, {b.x + b.w + .1, b.y + y + 8, z},
                   {b.x + b.w + .1, b.y + y + 8, z + 5}, {b.x + b.w + .1, b.y + y, z + 5},
                   Color(.47f, .56f, .70f));
        }
    }

    r.Box(b.x - 1, b.y - 1, b.h + 5, b.w + 2, b.d + 2, 3, b.neon.Glow(3.0f));
    r.Box(b.x + 13, b.y + 14, b.h + 8, 23, 26, 12, b.color * .8f);
    r.Box(b.x + b.w - 16, b.y + 13, b.h + 8, 2, 2, 22, Color(.35f, .41f, .55f));
    r.Box(b.x + b.w - 17, b.y + 12, b.h + 29, 4, 4, 3, Pink.Glow(2.0f));
    // A luminous vertical storefront sign and a dark door.
    r.Quad({b.x + 8, b.y + b.d + .2, 12}, {b.x + 26, b.y + b.d + .2, 12}, {b.x + 26, b.y + b.d + .2, 32},
           {b.x + 8, b.y + b.d + .2, 32}, Color(.035f, .055f, .10f));
    r.Quad({b.x + b.w - 17, b.y + b.d + .2, 27}, {b.x + b.w - 7, b.y + b.d + .2, 27},
           {b.x + b.w - 7, b.y + b.d + .2, 49}, {b.x + b.w - 17, b.y + b.d + .2, 49}, b.neon.Glow(3.5f));
}

void PrototypeWorld::Draw(Renderer& r) const
{
    for (const auto& entry : chunks)
    {
        const double x = static_cast<double>(entry.first.first) * ChunkSize;
        const double y = static_cast<double>(entry.first.second) * ChunkSize;
        r.DrawCachedMesh({worldSeed, entry.first.first, entry.first.second}, {x, y, 0},
                         [&]()
                         {
                             // Every chunk reserves the same road edges, so neighboring roads connect.
                             Floor(r, x, y, 384, 384, -2, Color(.065f, .085f, .13f));
                             Floor(r, x + 66, y + 66, 310, 310, -1, Color(.115f, .145f, .20f));
                             Floor(r, x + 62, y, 2, 384, -.5, Cyan * .35f);
                             Floor(r, x, y + 62, 384, 2, -.5, Pink * .30f);

                             for (int s = 0; s < 384; s += 48)
                             {
                                 Floor(r, x + 30, y + s + 6, 2, 17, -.5, Color(.31f, .37f, .40f));
                                 Floor(r, x + s + 6, y + 30, 17, 2, -.5, Color(.31f, .37f, .40f));
                             }

                             for (int s = 0; s < 6; ++s)
                             {
                                 Floor(r, x + 5 + s * 9, y + 46, 5, 13, 0, Color(.42f, .48f, .53f));
                                 Floor(r, x + 46, y + 5 + s * 9, 13, 5, 0, Color(.42f, .48f, .53f));
                             }

                             if (entry.second.plaza)
                             {
                                 Floor(r, x + 96, y + 96, 92, 92, 0, Color(.09f, .19f, .24f));

                                 for (int s = 0; s < 4; ++s)
                                 {
                                     Floor(r, x + 99 + s * 27, y + 98, 1, 88, .5, Cyan * .4f);
                                 }

                                 r.Box(x + 131, y + 131, 0, 25, 25, 7, Color(.19f, .26f, .35f));
                                 r.Box(x + 137, y + 137, 7, 13, 13, 36, Cyan.Glow(2.0f));
                             }

                             // Street hardware is decorative; building footprints are the collision layer.
                             for (int s = 0; s < 2; ++s)
                             {
                                 const double lx = x + 73 + s * 204, ly = y + 73;
                                 r.Box(lx, ly, 0, 3, 3, 44, Color(.24f, .30f, .39f));
                                 r.Box(lx - 4, ly - 4, 44, 11, 11, 3, Cyan.Glow(3.0f));
                             }

                             for (const auto& building : entry.second.buildings)
                             {
                                 DrawBuilding(r, building);
                             }
                         });

        // Only animated or toggled objects submit new instance data each frame.
        if (showChunks)
        {
            Floor(r, x, y, 384, 1, 1, Gold);
            Floor(r, x, y, 1, 384, 1, Gold);
        }

        if (entry.second.plaza)
        {
            r.Box(x + 135, y + 135, 47 + std::sin(time * 2) * 3, 17, 17, 5, Cyan.Glow(4.0f));
        }

        // Autonomous delivery drone on a repeating lane, derived from chunk identity.
        const double phase = std::fmod(
            time * 33 + static_cast<double>(Hash(entry.first.first, entry.first.second) % 384), 384.0);
        r.Box(x + phase, y + 22, 32, 13, 9, 5, Color(.40f, .46f, .58f));
        r.Box(x + phase + 4, y + 24, 38, 5, 5, 2, Gold.Glow(2.0f));
    }

    Floor(r, playerX - 10, playerY - 10, 20, 20, .2, Color(.03f, .045f, .065f));
    // Coat, boots, head, cyan visor and backpack: procedural placeholder character.
    r.Box(playerX - 6, playerY - 5, 1, 5, 10, 8, Color(.20f, .24f, .31f));
    r.Box(playerX + 1, playerY - 5, 1, 5, 10, 8, Color(.20f, .24f, .31f));
    r.Box(playerX - 7, playerY - 6, 8, 14, 12, 17, Color(.59f, .66f, .75f));
    r.Box(playerX - 5, playerY - 5, 25, 10, 10, 9, Color(.89f, .72f, .59f));
    r.Box(playerX - 5, playerY + 5.1, 29, 10, 1, 3, Cyan.Glow(1.2f));
    r.Box(playerX - 4, playerY - 9, 11, 8, 3, 12, Color(.15f, .22f, .31f));
    const double hover = 36 + std::sin(time * 3) * 3;
    Floor(r, droneX - 7, droneY - 7, 14, 14, .3, Color(.025f, .05f, .075f));
    r.Box(droneX - 7, droneY - 5, hover, 14, 10, 6, Color(.72f, .80f, .88f));
    r.Box(droneX - 3, droneY + 5, hover + 1, 6, 1, 3, Cyan.Glow(2.0f));

    for (int side = -1; side <= 1; side += 2)
    {
        r.Box(droneX + side * 11 - 3, droneY - 4, hover + 2, 6, 8, 2, Cyan * .7f);
    }

    levelOne.Draw(r, *this);
}
