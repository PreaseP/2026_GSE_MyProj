#include "stdafx.h"
#include "PrototypeWorld.h"
#include "PlayerActor.h"
#include "EnvironmentActors.h"
#include "HudActor.h"
#include <algorithm>
#include <cmath>
#include <chrono>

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

PlayerActor* PrototypeWorld::Player()
{
    return scene.Find<PlayerActor>(playerId);
}

const PlayerActor* PrototypeWorld::Player() const
{
    return scene.Find<PlayerActor>(playerId);
}

double PrototypeWorld::PlayerX() const
{
    const auto p = Player();
    return p ? p->WorldPosition().x : 32;
}

double PrototypeWorld::PlayerY() const
{
    const auto p = Player();
    return p ? p->WorldPosition().y : 32;
}

std::int64_t PrototypeWorld::ChunkX() const
{
    return static_cast<std::int64_t>(std::floor(PlayerX() / ChunkSize));
}

std::int64_t PrototypeWorld::ChunkY() const
{
    return static_cast<std::int64_t>(std::floor(PlayerY() / ChunkSize));
}

PrototypeWorld::Chunk PrototypeWorld::Generate(Key key)
{
    const auto seed = Hash(key.first, key.second) ^ worldSeed;
    const bool plaza = (key.first == 0 && key.second == 0) || seed % 7 == 0;
    auto& root = scene.Spawn<Actor>(terrainRoot, "Chunk");
    root.SetLocalPosition(
        {static_cast<double>(key.first) * ChunkSize, static_cast<double>(key.second) * ChunkSize, 0});
    auto& cached =
        scene.Spawn<CachedGroupActor>(root.Id(), Renderer::MeshKey{worldSeed, key.first, key.second, 0});
    auto& ground = scene.Spawn<GeometryActor>(cached.Id(), "Terrain");
    AddTerrainGeometry(ground, plaza);
    const Color cyan(.10f, .88f, .95f), pink(.95f, .16f, .53f);
    for (int j = 0; j < 2; ++j)
    {
        for (int i = 0; i < 2; ++i)
        {
            if (plaza && i == 0 && j == 0)
            {
                continue;
            }
            const auto buildingSeed = seed ^ Hash(i + 13, j + 27);
            const double w = 76 + buildingSeed % 28, d = 72 + (buildingSeed >> 8) % 32,
                         h = 45 + (buildingSeed >> 16) % 85;
            const float tone = static_cast<float>((buildingSeed >> 24) % 8) * .012f;
            auto& building =
                scene.Spawn<BuildingActor>(cached.Id(), w, d, h, Color(.14f + tone, .19f + tone, .29f + tone),
                                           buildingSeed % 2 ? cyan : pink);
            // Separate lots preserve the original 24-unit minimum foundation gap.
            building.SetLocalPosition({91 + i * 148 + static_cast<double>((buildingSeed >> 32) % 14),
                                       91 + j * 148 + static_cast<double>((buildingSeed >> 40) % 14), 0});
        }
    }
    for (int s = 0; s < 2; ++s)
    {
        auto& lamp = scene.Spawn<GeometryActor>(cached.Id(), "StreetLight");
        lamp.SetLocalPosition({73.0 + s * 204, 73, 0});
        AddStreetLightGeometry(lamp);
    }
    scene.Spawn<DecorationActor>(root.Id(), DecorationType::DeliveryDrone,
                                 static_cast<double>(Hash(key.first, key.second) % 384));
    scene.Spawn<DecorationActor>(root.Id(), DecorationType::ChunkBoundary);
    if (plaza)
    {
        scene.Spawn<DecorationActor>(root.Id(), DecorationType::PlazaLight);
    }
    return {root.Id()};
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
            scene.Destroy(it->second.root);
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
    scene.Commit();
}

void PrototypeWorld::RebuildCollisionIndex()
{
    colliders.clear();
    for (const auto* building : scene.Query<BuildingActor>())
    {
        const auto p = building->WorldPosition();
        const auto minX = static_cast<std::int64_t>(std::floor((p.x - 4) / ChunkSize));
        const auto minY = static_cast<std::int64_t>(std::floor((p.y - 4) / ChunkSize));
        const auto maxX = static_cast<std::int64_t>(std::floor((p.x + building->Width() + 4) / ChunkSize));
        const auto maxY = static_cast<std::int64_t>(std::floor((p.y + building->Depth() + 4) / ChunkSize));
        for (auto y = minY; y <= maxY; ++y)
        {
            for (auto x = minX; x <= maxX; ++x)
            {
                colliders[{x, y}].push_back(building->Id());
            }
        }
    }
}

bool PrototypeWorld::Blocked(double x, double y, double radius) const
{
    const auto cx = static_cast<std::int64_t>(std::floor(x / ChunkSize));
    const auto cy = static_cast<std::int64_t>(std::floor(y / ChunkSize));
    const auto reach = (std::max)(std::int64_t(1), static_cast<std::int64_t>(std::ceil(radius / ChunkSize)));
    for (auto yy = cy - reach; yy <= cy + reach; ++yy)
    {
        for (auto xx = cx - reach; xx <= cx + reach; ++xx)
        {
            if (chunks.find({xx, yy}) == chunks.end())
            {
                return true;
            }
            auto it = colliders.find({xx, yy});
            if (it == colliders.end())
            {
                continue;
            }
            for (auto id : it->second)
            {
                const auto building = scene.Find<BuildingActor>(id);
                if (building && building->Overlaps(x, y, radius))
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
    Stream(width, height);
    RebuildCollisionIndex();
    if (dt <= 0 || levelOne.IsDown())
    {
        return;
    }
    if (auto player = Player())
    {
        player->SetInput(horizontal, vertical, running);
    }
    ActorContext context{*this, scene};
    scene.Update(dt, context);
    levelOne.Update(dt, *this);
    scene.Commit();
    const double follow = 1 - std::exp(-9 * dt);
    cameraX += (PlayerX() - cameraX) * follow;
    cameraY += (PlayerY() - cameraY) * follow;
}

void PrototypeWorld::Reset()
{
    chunks.clear();
    colliders.clear();
    events.clear();
    scene.Clear();
    navigation.Reset();
    cameraX = cameraY = 32;
    worldSeed = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    terrainRoot = scene.Spawn<Actor>(0, "TerrainRoot").Id();
    combatRoot = scene.Spawn<Actor>(0, "CombatRoot").Id();
    playerId = scene.Spawn<PlayerActor>(0).Id();
    scene.Spawn<AutoWeaponActor>(playerId, playerId);
    scene.Spawn<CompanionDroneActor>(playerId, playerId);
    rangeId = scene.Spawn<RangeIndicatorActor>(playerId, playerId).Id();
    scene.Spawn<HudActor>(0);
    scene.Commit();
    levelOne.Reset(static_cast<unsigned>(worldSeed ^ (worldSeed >> 32)), *this);
    scene.Commit();
}

void PrototypeWorld::Zoom(float delta)
{
    zoom = (std::max)(.65f, (std::min)(1.8f, zoom + delta));
}

void PrototypeWorld::ToggleRange()
{
    if (auto range = scene.Find<RangeIndicatorActor>(rangeId))
    {
        range->ToggleRange();
    }
}

void PrototypeWorld::Draw(Renderer& renderer) const
{
    RenderContext context{renderer, *this};
    scene.Draw(context, RenderLayer::World);
}

void PrototypeWorld::DrawOverlay(Renderer& renderer, KoreanText& text, bool help, bool paused) const
{
    RenderContext context{renderer, *this, &text, help, paused};
    scene.Draw(context, RenderLayer::Overlay);
}
