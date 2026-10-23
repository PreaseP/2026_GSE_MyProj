#include "stdafx.h"
#include "PrototypeWorld.h"
#include "PlayerActor.h"
#include "EnvironmentActors.h"
#include "HudActor.h"
#include "CpuScopeTimer.h"
#include "SocietyView.h"
#include "ActorDrawing.h"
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
    const int district = society.DistrictAt(key.first, key.second);
    const bool townHub =
        std::any_of(society.Towns().begin(), society.Towns().end(),
                    [&](const WorldSociety::Town& town)
                    {
                        const auto x = static_cast<std::int64_t>(std::floor(town.position.x / ChunkSize));
                        const auto y = static_cast<std::int64_t>(std::floor(town.position.y / ChunkSize));
                        return key == Key{x, y};
                    });
    const bool plaza = townHub || (district < 0 && seed % 7 == 0);
    auto& root = scene.Spawn<Actor>(terrainRoot, "Chunk");
    root.SetLocalPosition(
        {static_cast<double>(key.first) * ChunkSize, static_cast<double>(key.second) * ChunkSize, 0});
    auto& cached =
        scene.Spawn<CachedGroupActor>(root.Id(), Renderer::MeshKey{worldSeed, key.first, key.second, 0});
    auto& ground = scene.Spawn<GeometryActor>(cached.Id(), "Terrain");
    AddTerrainGeometry(ground, plaza, seed);
    const Color cyan(.10f, .88f, .95f), pink(.95f, .16f, .53f);
    Point bridgeEnds[2];
    for (int j = 0; j < 2; ++j)
    {
        for (int i = 0; i < 2; ++i)
        {
            if (plaza && i == 0 && j == 0)
            {
                continue;
            }
            const auto buildingSeed = seed ^ Hash(i + 13, j + 27);
            Point lot{91 + i * 148 + static_cast<double>((buildingSeed >> 32) % 14),
                      91 + j * 148 + static_cast<double>((buildingSeed >> 40) % 14), 0};
            if (district >= 0)
            {
                lot = {91.0 + i * 148, 91.0 + j * 148, 0};
            }
            const WorldSociety::House* residence = nullptr;
            for (const auto& house : society.Houses())
            {
                if (house.town == district &&
                    std::abs(house.position.x - (key.first * ChunkSize + lot.x)) < .1 &&
                    std::abs(house.position.y - (key.second * ChunkSize + lot.y)) < .1)
                {
                    residence = &house;
                    break;
                }
            }
            const double w = residence ? 90 : 76 + static_cast<int>(buildingSeed % 28);
            const double d = residence ? 84 : 72 + static_cast<int>((buildingSeed >> 8) % 32);
            const bool tower = district < 0 && !plaza && i == 0 && j == 0;
            const double h =
                residence ? 88 + residence->id % 4 * 7
                : tower   ? 210 + static_cast<int>((buildingSeed >> 16) % 70)
                          : 96 + static_cast<int>((buildingSeed >> 16) % (district >= 0 || plaza ? 65 : 90));
            const float tone = static_cast<float>((buildingSeed >> 24) % 8) * .006f;
            // One large ad per chunk; town lots stay lower around the player/NPC hub.
            const bool billboard = !residence && j == 0 && i == (plaza ? 1 : 0);
            auto& building = scene.Spawn<BuildingActor>(
                cached.Id(), w, d, h, Color(.065f + tone, .10f + tone, .14f + tone),
                buildingSeed % 2 ? cyan : pink, buildingSeed, billboard);
            // Separate lots preserve the original 24-unit minimum foundation gap.
            building.SetLocalPosition(lot);
            building.UseAsset(residence ? "housing" : "buildings", {w, d, h}, {},
                              static_cast<size_t>(buildingSeed),
                              residence && residence->entrance.y > residence->position.y + d);
            if (residence)
            {
                const Point gate{residence->entrance.x - key.first * ChunkSize,
                                 residence->entrance.y - key.second * ChunkSize, 0};
                ground.AddBox(gate.x - 7, gate.y - 1, 0, 14, 2, 2, cyan.Glow(.7f));
            }
            if (j == 1)
            {
                bridgeEnds[i] = {lot.x + (i == 0 ? w - 14 : 14), lot.y + 28, 0};
            }
        }
    }
    auto& bridge = scene.Spawn<GeometryActor>(cached.Id(), "Skybridge");
    AddSkybridgeGeometry(bridge, bridgeEnds[0].x, bridgeEnds[1].x,
                         (std::max)(bridgeEnds[0].y, bridgeEnds[1].y), seed % 2 ? cyan : pink);
    const Point lampPositions[] = {{57, 105, 0}, {265, 57, 0}, {57, 289, 0}, {373, 265, 0}};
    for (const auto position : lampPositions)
    {
        auto& lamp = scene.Spawn<GeometryActor>(cached.Id(), "StreetLight");
        lamp.SetLocalPosition(position);
        AddStreetLightGeometry(lamp);
        lamp.UseAsset("streetlights", {10, 10, 70}, {-5, -5, 0});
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
        static_cast<int>(std::ceil((width * .25 / zoom + height * .5 / zoom + 360) / ChunkSize)) + 1;
    const auto cx = ChunkX(), cy = ChunkY();

    for (auto it = chunks.begin(); it != chunks.end();)
    {
        if (it->first.first < cx - radius || it->first.first > cx + radius ||
            it->first.second < cy - radius || it->first.second > cy + radius)
        {
            ++collisionRevision;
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
                ++collisionRevision;
            }
        }
    }
    scene.Commit();
}

void PrototypeWorld::RebuildCollisionIndex()
{
    collisionIndexMs = 0;
    CpuScopeTimer timer(collisionIndexMs);
    std::vector<Obstacle> current;
    for (const auto* building : scene.Query<BuildingActor>())
    {
        const auto p = building->WorldPosition();
        current.push_back(
            {building->Id(), p.x - 4, p.y - 4, p.x + building->Width() + 4, p.y + building->Depth() + 4});
    }
    if (current == obstacles)
    {
        return;
    }
    obstacles = std::move(current);
    colliders.clear();
    ++collisionRevision;
    for (const auto& obstacle : obstacles)
    {
        const auto minX = static_cast<std::int64_t>(std::floor(obstacle.left / ChunkSize));
        const auto minY = static_cast<std::int64_t>(std::floor(obstacle.top / ChunkSize));
        const auto maxX = static_cast<std::int64_t>(std::floor(obstacle.right / ChunkSize));
        const auto maxY = static_cast<std::int64_t>(std::floor(obstacle.bottom / ChunkSize));
        for (auto y = minY; y <= maxY; ++y)
        {
            for (auto x = minX; x <= maxX; ++x)
            {
                colliders[{x, y}].push_back(obstacle);
            }
        }
    }
}

bool PrototypeWorld::Blocked(double x, double y, double radius) const
{
    // Only buckets touched by the circle's bounds can contain a collision.
    const auto minX = static_cast<std::int64_t>(std::floor((x - radius) / ChunkSize));
    const auto minY = static_cast<std::int64_t>(std::floor((y - radius) / ChunkSize));
    const auto maxX = static_cast<std::int64_t>(std::floor((x + radius) / ChunkSize));
    const auto maxY = static_cast<std::int64_t>(std::floor((y + radius) / ChunkSize));
    for (auto yy = minY; yy <= maxY; ++yy)
    {
        for (auto xx = minX; xx <= maxX; ++xx)
        {
            if (chunks.find({xx, yy}) == chunks.end())
            {
                return true;
            }
            const auto it = colliders.find({xx, yy});
            if (it == colliders.end())
            {
                continue;
            }
            for (const auto& obstacle : it->second)
            {
                const double dx = x - (std::max)(obstacle.left, (std::min)(x, obstacle.right));
                const double dy = y - (std::max)(obstacle.top, (std::min)(y, obstacle.bottom));
                if (dx * dx + dy * dy < radius * radius)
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
    navigation.ResetMetrics();
    Stream(width, height);
    RebuildCollisionIndex();
    if (dt <= 0)
    {
        return;
    }
    visualTime += dt;
    const bool automatic = interaction.Steer(dt, *this, horizontal, vertical);
    if (auto player = Player())
    {
        player->SetInput(horizontal, vertical, running && !automatic);
    }
    ActorContext context{*this, scene};
    const int previousKills = society.Player().kills;
    const auto previousIncarnation = society.Player().incarnation;
    scene.Update(dt, context);
    if (auto player = Player())
    {
        const Point p = player->WorldPosition();
        society.Player().position = {p.x, p.y};
        society.Update(dt);
        auto& stats = player->Stats();
        stats.health = society.Player().health;
        stats.AddExperience((society.Player().kills - previousKills) * 8);
        society.Player().maxHealth = stats.MaxHealth();
        society.Player().health = stats.health;
        stats.weapon = society.Player().weapon;
        const auto position = society.Player().position;
        player->SetWorldPosition({position.x, position.y, 0});
    }
    events.clear();
    quests.Update(society);
    if (society.Player().incarnation != previousIncarnation)
    {
        interaction.Suspend(society);
    }
    scene.Commit();
    const double follow = 1 - std::exp(-9 * dt);
    cameraX += (PlayerX() - cameraX) * follow;
    cameraY += (PlayerY() - cameraY) * follow;
    interaction.RefreshHover(*this, width, height);
}

void PrototypeWorld::Reset()
{
    interaction.Reset();
    chunks.clear();
    colliders.clear();
    obstacles.clear();
    ++collisionRevision;
    events.clear();
    scene.Clear();
    navigation.Reset();
    cameraX = cameraY = 32;
    visualTime = 0;
    worldSeed = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    society.Reset(static_cast<unsigned>(worldSeed ^ (worldSeed >> 32)));
    quests.Reset(society);
    terrainRoot = scene.Spawn<Actor>(0, "TerrainRoot").Id();
    scene.Spawn<DecorationActor>(terrainRoot, DecorationType::Rain);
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
    renderer.SetAssetWorld(worldSeed);
    double pointerX = 0, pointerY = 0;
    if (interaction.PointerRay(*this, renderer.Width(), renderer.Height(), pointerX, pointerY))
    {
        renderer.SetPointerReveal({pointerX, pointerY, 0});
    }
    if (const auto player = Player())
    {
        renderer.SetVisibilityFocus(player->WorldPosition());
    }
    RenderContext context{renderer, *this};
    scene.Draw(context, RenderLayer::World);
    DrawSociety(renderer, *this);
    if (quests.HasSite())
    {
        const auto p = quests.DronePosition(society);
        const Color accent = quests.DroneInteractable() ? Color(1, .65f, .15f) : Color(.15f, .9f, .65f);
        renderer.Box(p.x - 10, p.y - 7, 8, 20, 14, 7, Color(.24f, .31f, .39f));
        renderer.Box(p.x - 4, p.y + 7, 11, 8, 2, 3, accent.Glow(1.5f));
        ActorDrawing::Ring(renderer, {p.x, p.y, 0}, 17, accent);
    }
}

void PrototypeWorld::SocietyAction(char action)
{
    if (action == 'k')
    {
        society.TogglePK();
    }
    else if (action == 'n')
    {
        society.SelectNext();
    }
    else
    {
        society.Interact(action);
        if (auto player = Player())
        {
            player->Stats().health = society.Player().health;
            player->Stats().weapon = society.Player().weapon;
        }
    }
}

void PrototypeWorld::DrawOverlay(Renderer& renderer, KoreanText& text, bool help, bool paused) const
{
    RenderContext context{renderer, *this, &text, help, paused};
    scene.Draw(context, RenderLayer::Overlay);
}
