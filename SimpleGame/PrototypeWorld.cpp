#include "stdafx.h"
#include "PrototypeWorld.h"
#include "PlayerActor.h"
#include "EnvironmentActors.h"
#include "HudActor.h"
#include "CpuScopeTimer.h"
#include "ActorDrawing.h"
#include "CombatActors.h"
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstddef>

namespace
{
    constexpr float MayorAttackDelay = 1.25f, MayorDamageMultiplier = 1.5f;
    constexpr double OrbitalRadius = 32, BeamHalfWidth = 11;
    constexpr float ShockMovementWindow = .25f;
    constexpr double ShockMovementThreshold = 5;

    void DrawStrip(Renderer& renderer, Point from, Point to, double halfWidth, Color color)
    {
        const double dx = to.x - from.x, dy = to.y - from.y;
        const double length = std::hypot(dx, dy);
        if (length <= .001)
        {
            return;
        }
        const double x = -dy * halfWidth / length, y = dx * halfWidth / length;
        renderer.Quad({from.x + x, from.y + y, from.z}, {from.x - x, from.y - y, from.z},
                      {to.x - x, to.y - y, to.z}, {to.x + x, to.y + y, to.z}, color);
    }

    void DrawShockFront(Renderer& renderer, Point center, double radius, Color color)
    {
        constexpr int segments = 32;
        const double inner = (std::max)(0.0, radius - 2.0);
        for (int i = 0; i < segments; ++i)
        {
            const double a = 6.283185307 * i / segments;
            const double b = 6.283185307 * (i + 1) / segments;
            const double ax = std::cos(a), ay = std::sin(a), bx = std::cos(b), by = std::sin(b);
            renderer.Quad({center.x + ax * inner, center.y + ay * inner, 1},
                          {center.x + ax * radius, center.y + ay * radius, 1},
                          {center.x + bx * radius, center.y + by * radius, 1},
                          {center.x + bx * inner, center.y + by * inner, 1}, color);
        }
    }

    void DrawStoryGirl(Renderer& renderer, WorldSociety::Position p, double time)
    {
        if (!renderer.DrawCharacter(1000002, static_cast<int>(WorldSociety::Job::Seeker), {p.x, p.y, 0}, time,
                                    0))
        {
            renderer.Box(p.x - 6, p.y - 4, 3, 12, 8, 24, Color(.40f, .39f, .66f));
            renderer.Box(p.x - 5, p.y - 4, 27, 10, 8, 10, Color(.83f, .71f, .65f));
            renderer.Box(p.x - 6, p.y - 5, 35, 12, 10, 4, Color(.21f, .18f, .28f));
        }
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
    constexpr std::uint64_t layoutRevision = 2;
    auto& cached = scene.Spawn<CachedGroupActor>(
        root.Id(), Renderer::MeshKey{worldSeed, key.first, key.second, layoutRevision});
    auto& ground = scene.Spawn<GeometryActor>(cached.Id(), "Terrain");
    AddTerrainGeometry(ground, plaza, seed);
    const Color cyan(.10f, .88f, .95f), pink(.95f, .16f, .53f);
    if (key == Key{0, 0})
    {
        const auto gate = Interior::Workshop().entrance;
        ground.AddBox(gate.x - 17, gate.y - 5, .4, 34, 10, 1, cyan.Glow(1.5f));
        ground.AddBox(gate.x - 14, 89, 38, 28, 2, 5, cyan.Glow(1.5f));
    }
    for (int j = 0; j < 2; ++j)
    {
        for (int i = 0; i < 2; ++i)
        {
            const bool hospitalLot = key == Key{0, 0} && i == 0 && j == 0;
            if (plaza && i == 0 && j == 0 && !hospitalLot)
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
            // Rotate a low/mid/high mix per block. The renderer stacks whole facade modules.
            const unsigned corner = static_cast<unsigned>(i + 2 * j);
            const unsigned rank = corner ^ static_cast<unsigned>((seed >> 29) & 3);
            const bool tower = district >= 0 && !townHub && (seed >> 37) % 3 == 0;
            const double heights[] = {60, 100, (seed & 1) ? 60.0 : 100.0, tower ? 192.0 : 146.0};
            const double targetHeight = townHub ? (j == 0 ? 60.0 : 100.0) : heights[rank];
            const double w = residence ? 90 : 76 + static_cast<int>(buildingSeed % 28);
            const double d = residence ? 84 : 72 + static_cast<int>((buildingSeed >> 8) % 32);
            const float tone = static_cast<float>((buildingSeed >> 24) % 8) * .006f;
            auto& building = scene.Spawn<BuildingActor>(
                cached.Id(), w, d, targetHeight, Color(.065f + tone, .10f + tone, .14f + tone),
                buildingSeed % 2 ? cyan : pink, buildingSeed, targetHeight >= 100);
            building.SetLocalPosition(lot);
            building.UseBuildingAsset(residence ? "housing" : "buildings", static_cast<size_t>(buildingSeed),
                                      residence && residence->entrance.y > residence->position.y + d);
            if (residence)
            {
                const Point gate{residence->entrance.x - key.first * ChunkSize,
                                 residence->entrance.y - key.second * ChunkSize, 0};
                ground.AddBox(gate.x - 7, gate.y - 1, 0, 14, 2, 2, cyan.Glow(.7f));
            }
        }
    }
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
    scene.Spawn<DecorationActor>(root.Id(), DecorationType::Street);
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
        static_cast<int>(std::ceil((width * .25 / Scale() + height * .5 / Scale() + 360) / ChunkSize)) + 1;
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
    if (const auto room = Interior::Find(area))
    {
        return !room->Walkable({x, y}, radius) || (area == Interior::Area::Passage && !quests.PassageOpen() &&
                                                   Interior::PassageGate.Blocks({x, y}, radius));
    }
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
    society.SetProjectEnded(quests.EndingComplete());
    const bool cinematicFrame = CinematicActive();
    if (cinematicFrame && dt > 0)
    {
        UpdateCinematic(dt);
    }
    if (!Indoors())
    {
        Stream(width, height);
        RebuildCollisionIndex();
    }
    if (dt <= 0)
    {
        return;
    }
    // Slow only the finishing shot and its impact. Cutscene timing stays in real seconds.
    visualTime += cinematic == Cinematic::MayorDefeat && cinematicTime < 1.f ? dt * .17f : dt;
    shake = 0;
    for (const auto& burst : bursts)
    {
        const double age = visualTime - burst.start;
        if (age < .16 && burst.hit.incoming && burst.hit.damage >= 9 && !cinematicFrame)
        {
            shake = 1.8 * (1 - age / .16) * std::cos(age * 110) / Scale();
            break;
        }
    }
    if (cinematicFrame)
    {
        if (!IntroActive() && !RepairCallActive())
        {
            society.Update(dt, false);
        }
        return;
    }
    if (quests.EndingComplete())
    {
        cityCycleMinutes = std::fmod(cityCycleMinutes + dt * 3.0, 1440.0);
    }
    const bool automatic =
        area != Interior::Area::Workshop && interaction.Steer(dt, *this, horizontal, vertical);
    if (auto player = Player())
    {
        player->SetInput(horizontal, vertical, running && !automatic);
    }
    ActorContext context{*this, scene};
    const auto previousIncarnation = society.Player().incarnation;
    scene.Update(dt, context);
    if (auto player = Player())
    {
        if (!Indoors())
        {
            const auto p = player->WorldPosition();
            society.Player().position = {p.x, p.y};
        }
        auto& stats = player->Stats();
        society.Update(dt, !Indoors(), stats.Defense(),
                       [this](WorldSociety::Position a, WorldSociety::Position b, double radius)
                       {
                           return CanTravel(a.x, a.y, b.x, b.y, radius);
                       });
        stats.health = society.Player().health;
        stats.AddExperience(society.TakeHuntExperience());
        WorldSociety::Impact hit{};
        while (society.PopImpact(hit))
        {
            quests.RecordImpact(hit);
            AddBurst(hit);
        }
        if (stats.level > observedLevel)
        {
            AddBurst({{PlayerX(), PlayerY()}, 0, false, false}, true);
        }
        observedLevel = stats.level;
        society.Player().maxHealth = stats.MaxHealth();
        society.Player().health = stats.health;
        stats.weapon = society.Player().weapon;
        if (quests.EndingComplete() && !society.Player().alive)
        {
            const auto& hospital = Interior::Hospital();
            society.RecoverAtHospital(hospital.entrance);
            stats.health = society.Player().health;
            stats.invulnerability = 0;
            SetInterior(Interior::Area::Hospital, hospital.spawn);
            cinematic = Cinematic::Hospital;
            cinematicTime = 0;
            cinematicZoom = zoom;
            return;
        }
        if (!quests.EndingComplete() && society.Player().incarnation != previousIncarnation)
        {
            ReturnToOffice(true);
            return;
        }
        if (!Indoors())
        {
            const auto position = society.Player().position;
            player->SetWorldPosition({position.x, position.y, 0});
        }
    }
    events.clear();
    if (!Indoors())
    {
        if (!interaction.Modal())
        {
            quests.TickOrientation(dt);
            if (quests.Data().orientation >= 15)
            {
                interaction.Suspend(society);
                cinematic = Cinematic::RepairCall;
                cinematicTime = 0;
                cinematicZoom = zoom;
            }
        }
        quests.Update(society);
        interaction.UpdateBanner(dt, *this);
    }
    else if (area == Interior::Area::Passage && society.Player().alive)
    {
        quests.ReachFacility({PlayerX(), PlayerY()});
    }
    else if (area == Interior::Area::Facility && UpdateMayorFight(dt))
    {
        return;
    }
    scene.Commit();
    const double follow = 1 - std::exp(-9 * dt);
    cameraX += (PlayerX() - cameraX) * follow;
    cameraY += (PlayerY() - cameraY) * follow;
    if (area != Interior::Area::Workshop)
    {
        interaction.RefreshHover(*this, width, height);
    }
}

void PrototypeWorld::BeginMayorEntrance()
{
    if (!MayorFightActive() || CinematicActive())
    {
        return;
    }
    cinematic = Cinematic::MayorEntrance;
    cinematicTime = 0;
    cinematicZoom = zoom;
}

Color PrototypeWorld::MayorWarningColor() const
{
    switch (mayorAttack)
    {
        case MayorAttack::Orbital:
            return Color(1, .21f, .25f);
        case MayorAttack::Beam:
            return Color(.83f, .39f, 1);
        case MayorAttack::MoveShock:
            return Color(1, .57f, .10f);
        default:
            return Color(.25f, .64f, 1);
    }
}

bool PrototypeWorld::MayorFightActive() const
{
    return area == Interior::Area::Facility &&
           quests.Data().story == QuestJournal::StoryPhase::MayorConfronted;
}

bool PrototypeWorld::MayorLocked() const
{
    return MayorFightActive() && mayorLocked;
}

float PrototypeWorld::MayorExposure() const
{
    return mayorExposure;
}

int PrototypeWorld::DisabledMayorRelays() const
{
    return (disabledMayorRelays & 1 ? 1 : 0) + (disabledMayorRelays & 2 ? 1 : 0);
}

const wchar_t* PrototypeWorld::MayorAttackWarning() const
{
    if (mayorWarning <= 0)
    {
        return L"";
    }
    switch (mayorAttack)
    {
        case MayorAttack::Orbital:
            return L"궤도 폭격 · 원 밖으로 이동";
        case MayorAttack::Beam:
            return L"직선 사격 · 사선에서 벗어나기";
        case MayorAttack::MoveShock:
            return L"주황 충격파 · 시설 전체 · 이동";
        case MayorAttack::StillShock:
            return L"파란 충격파 · 시설 전체 · 정지";
    }
    return L"";
}

void PrototypeWorld::SetMayorLock(bool locked)
{
    mayorLocked = locked && MayorFightActive();
}

bool PrototypeWorld::FireAtMayor(float range, float damage)
{
    const auto target = Interior::Mayor();
    const WorldSociety::Position from{PlayerX(), PlayerY()};
    const float before = quests.Data().mayorHealth;
    if (!MayorLocked() || mayorExposure <= 0 || WorldSociety::Distance(from, target) > range ||
        !CanTravel(from.x, from.y, target.x, target.y, 2) ||
        !quests.DamageMayor(damage * MayorDamageMultiplier))
    {
        return false;
    }
    AddBurst({target, before - quests.Data().mayorHealth, false, false});
    if (!MayorFightActive())
    {
        SetMayorLock(false);
        mayorWarning = mayorImpactFlash = 0;
        cinematic = Cinematic::MayorDefeat;
        cinematicTime = 0;
        cinematicZoom = zoom;
    }
    return true;
}

bool PrototypeWorld::UpdateMayorFight(float dt)
{
    if (!MayorFightActive())
    {
        return false;
    }
    mayorImpactFlash = (std::max)(0.0f, mayorImpactFlash - dt);
    if (mayorExposure > 0)
    {
        mayorExposure = (std::max)(0.0f, mayorExposure - dt);
        const double elapsed = MayorExposureDuration - mayorExposure;
        if (elapsed < .26)
        {
            shake = 2.4 * (1 - elapsed / .26) * std::sin(105 * elapsed) / Scale();
        }
        if (mayorExposure == 0)
        {
            disabledMayorRelays = 0;
        }
        return false;
    }
    const auto mayor = Interior::Mayor();
    const WorldSociety::Position player{PlayerX(), PlayerY()};
    if (mayorWarning <= 0)
    {
        mayorAttackDelay -= dt;
        if (mayorAttackDelay <= 0)
        {
            // Every other attack can short a relay, keeping the shield break within reach.
            constexpr MayorAttack pattern[] = {MayorAttack::Orbital, MayorAttack::Beam,
                                               MayorAttack::Orbital, MayorAttack::MoveShock,
                                               MayorAttack::Orbital, MayorAttack::StillShock};
            mayorAttack = pattern[nextMayorAttack];
            nextMayorAttack = (nextMayorAttack + 1) % (sizeof(pattern) / sizeof(pattern[0]));
            mayorAttackTarget = player;
            mayorWarningDuration = mayorAttack == MayorAttack::Orbital ? .95f
                                   : mayorAttack == MayorAttack::Beam  ? .85f
                                                                       : 1.35f;
            mayorWarning = mayorWarningDuration;
            mayorLastPlayer = player;
            mayorShockMovement = 0;
            if (mayorAttack == MayorAttack::Beam)
            {
                const double dx = player.x - mayor.x, dy = player.y - mayor.y;
                const double distance = std::hypot(dx, dy);
                const double ux = distance > .001 ? dx / distance : 0;
                const double uy = distance > .001 ? dy / distance : 1;
                // Stop the beam at the first solid fixture or room boundary.
                double clear = 0, blocked = 460;
                for (int i = 0; i < 12; ++i)
                {
                    const double length = (clear + blocked) * .5;
                    if (CanTravel(mayor.x, mayor.y, mayor.x + ux * length, mayor.y + uy * length, 2))
                    {
                        clear = length;
                    }
                    else
                    {
                        blocked = length;
                    }
                }
                mayorAttackTarget = {mayor.x + ux * clear, mayor.y + uy * clear};
            }
        }
        return false;
    }
    if (mayorAttack == MayorAttack::MoveShock || mayorAttack == MayorAttack::StillShock)
    {
        // Count the portion of this frame that overlaps the final movement window.
        const float sample = (std::max)(0.0f, (std::min)(ShockMovementWindow, mayorWarning) -
                                                  (std::max)(0.0f, mayorWarning - dt));
        mayorShockMovement += WorldSociety::Distance(player, mayorLastPlayer) * sample / dt;
        mayorLastPlayer = player;
    }
    mayorWarning -= dt;
    if (mayorWarning > 0)
    {
        return false;
    }
    mayorImpactFlash = .2f;
    mayorAttackDelay = MayorAttackDelay;
    float damage = 0;
    if (mayorAttack == MayorAttack::Orbital)
    {
        if (mayorExposure <= 0)
        {
            for (unsigned i = 0; i < sizeof(Interior::MayorRelays) / sizeof(Interior::MayorRelays[0]); ++i)
            {
                if (WorldSociety::Distance(Interior::MayorRelays[i], mayorAttackTarget) <= OrbitalRadius)
                {
                    disabledMayorRelays |= 1u << i;
                }
            }
            if (DisabledMayorRelays() == 2)
            {
                mayorExposure = MayorExposureDuration;
                mayorImpactFlash = 0;
            }
        }
        if (WorldSociety::Distance(player, mayorAttackTarget) <= OrbitalRadius)
        {
            damage = 24;
        }
    }
    else if (mayorAttack == MayorAttack::Beam)
    {
        const double dx = mayorAttackTarget.x - mayor.x, dy = mayorAttackTarget.y - mayor.y;
        const double length = std::hypot(dx, dy);
        const double x = player.x - mayor.x, y = player.y - mayor.y;
        const double along = x * dx + y * dy;
        if (length > .001 && along >= 0 && along <= length * length &&
            std::abs(x * dy - y * dx) <= BeamHalfWidth * length &&
            CanTravel(mayor.x, mayor.y, player.x, player.y, 2))
        {
            damage = 18;
        }
    }
    else
    {
        const bool moved = mayorShockMovement >= ShockMovementThreshold;
        const bool mustMove = mayorAttack == MayorAttack::MoveShock;
        damage = moved != mustMove ? 22.0f : 0.0f;
    }
    auto actor = Player();
    const float before = actor ? actor->Stats().health : 0;
    if (!actor || damage <= 0 || !actor->Stats().TakeDamage(damage))
    {
        return false;
    }
    auto& stats = actor->Stats();
    AddBurst({{PlayerX(), PlayerY()}, before - stats.health, true, false});
    society.Player().health = stats.health;
    if (!stats.IsDown())
    {
        return false;
    }
    society.RevivePlayer();
    ReturnToOffice(true);
    return true;
}

void PrototypeWorld::ResetMayorFightEffects()
{
    mayorLocked = false;
    mayorAttack = MayorAttack::Orbital;
    nextMayorAttack = disabledMayorRelays = 0;
    mayorExposure = 0;
    mayorShockMovement = 0;
    mayorAttackDelay = MayorAttackDelay;
    mayorWarning = mayorWarningDuration = mayorImpactFlash = 0;
}

ActorId PrototypeWorld::BuildInterior(Interior::Area roomArea)
{
    const auto& layout = *Interior::Find(roomArea);
    const bool passage = roomArea == Interior::Area::Passage;
    const bool facility = roomArea == Interior::Area::Facility;
    auto& room = scene.Spawn<GeometryActor>(0, layout.id);
    room.SetEnabled(false);
    const double width = layout.width, depth = layout.depth;
    const auto exit = layout.exit;
    const double left = exit.x - 18, right = exit.x + 18;
    const Color wall(.12f, .19f, .24f), metal(.20f, .29f, .36f), cyan(.12f, .85f, .90f);
    const Color light = facility                                 ? Color(.44f, .71f, 1)
                        : passage                                ? Color(.74f, .41f, 1)
                        : roomArea == Interior::Area::Inspection ? Color(1, .60f, .18f)
                                                                 : cyan;
    room.AddBox(0, 0, -5, width, depth, 5, Color(.075f, .115f, .15f));
    room.AddBox(-4, -4, 0, width + 4, 4, 58, wall);
    room.AddBox(-4, 0, 0, 4, depth, 58, wall);
    room.AddBox(width, 0, 0, 3, depth, 5, wall);
    room.AddBox(0, depth, 0, left, 3, 5, wall);
    room.AddBox(right, depth, 0, width - right, 3, 5, wall);
    room.AddBox(10, 0, 43, width - 20, 2, 2, light.Glow(1.2f));
    room.AddBox(0, 10, 43, 2, depth - 20, 2, light.Glow(1.2f));
    for (const auto& f : layout.fixtures)
    {
        room.AddBox(f.x, f.y, 0, f.width, f.depth, f.height, metal);
        room.AddBox(f.x + 2, f.y + 2, f.height, f.width - 4, f.depth - 4, 1, wall);
        room.AddBox(f.x + 3, f.y + f.depth - 1, f.height - 5, f.width - 6, 1.5, 2, light.Glow(.7f));
    }
    if (roomArea == Interior::Area::Hospital)
    {
        for (const auto& bed : {layout.fixtures[0], layout.fixtures[1]})
        {
            room.AddBox(bed.x + 3, bed.y + 3, bed.height, bed.width - 6, bed.depth - 6, 3,
                        Color(.64f, .80f, .80f));
            room.AddBox(bed.x + 4, bed.y + 5, bed.height + 3, 10, bed.depth - 10, 2, Color(.86f, .94f, .94f));
        }
        room.AddBox(105, 20, 25, 22, 2, 6, cyan.Glow(1.4f));
        room.AddBox(113, 20, 17, 6, 2, 22, cyan.Glow(1.4f));
    }
    const auto object = facility ? QuestJournal::Object::CoreTerminal : quests.InteriorObject(roomArea);
    if (facility)
    {
        const auto& base = layout.fixtures.front();
        const double center = base.x + base.width * .5;
        room.AddBox(center - 22, base.y + 8, base.height, 44, 40, 58, wall);
        for (double x : {center - 34, center + 28})
        {
            room.AddBox(x, base.y + 8, base.height, 6, 40, 68, metal);
        }
        const auto chamber = Interior::SealedChamber();
        room.AddBox(chamber.x - 9, chamber.y - 7, 0, 18, 2, 40, wall);
        room.AddBox(chamber.x - 8, chamber.y - 5, 5, 16, 2, 30, Color(.12f, .22f, .28f));
    }
    if (object != QuestJournal::Object::None)
    {
        const auto p = quests.ObjectPosition(society, object);
        room.AddBox(p.x - 9, p.y - 7, 0, 18, 14, 24, metal);
        if (!facility)
        {
            room.AddBox(p.x - 6, p.y + 6, 15, 12, 2, 6, light.Glow(1.5f));
        }
    }
    else
    {
        room.AddBox(40, 35, 25, 26, 12, 5, Color(.30f, .37f, .44f));
        room.AddBox(49, 40, 30, 8, 2, 2, light.Glow(1.5f));
    }
    if (passage)
    {
        const auto approach = Interior::FacilityApproach();
        room.AddBox(approach.x - 26, 0, 0, 52, 5, 46, metal);
        room.AddBox(approach.x - 26, 5, 42, 52, 2, 3, light.Glow(1.4f));
        room.AddBox(approach.x - 22, approach.y - 5, .1, 44, 10, 1, light.Glow(1.4f));
    }
    room.AddBox(left, exit.y - 5, .1, 36, 10, 1, cyan.Glow(1.4f));
    room.AddBox(left, depth, 0, 3, 4, 34, cyan.Glow(.8f));
    room.AddBox(right - 3, depth, 0, 3, 4, 34, cyan.Glow(.8f));
    room.AddBox(left, depth, 34, 36, 4, 3, cyan.Glow(.8f));
    return room.Id();
}

Interior::Area PrototypeWorld::DoorInReach() const
{
    using Interior::Area;
    if (!Player() || Player()->Stats().IsDown() || !society.Player().alive)
    {
        return Area::Outside;
    }
    const auto reachable = [&](WorldSociety::Position door)
    {
        return WorldSociety::Distance({PlayerX(), PlayerY()}, door) <= Interior::DoorRange &&
               CanTravel(PlayerX(), PlayerY(), door.x, door.y, Interior::PlayerRadius);
    };
    if (const auto room = Interior::Find(area))
    {
        if (reachable(room->exit))
        {
            return area;
        }
        if (area == Area::Passage && quests.CanEnter(Area::Facility) &&
            reachable(Interior::FacilityApproach()))
        {
            return Area::Facility;
        }
        return Area::Outside;
    }
    for (const auto candidate : Interior::Rooms)
    {
        if (candidate != Area::Facility && quests.CanEnter(candidate) &&
            reachable(Interior::Find(candidate)->entrance))
        {
            return candidate;
        }
    }
    return Area::Outside;
}

bool PrototypeWorld::UseInteriorDoor()
{
    if (CinematicActive())
    {
        return false;
    }
    const auto door = DoorInReach();
    const auto room = Interior::Find(door);
    if (!room)
    {
        return false;
    }
    if (door == area)
    {
        if (area == Interior::Area::Facility)
        {
            SetInterior(Interior::Area::Passage, Interior::FacilityApproach());
        }
        else
        {
            SetInterior(Interior::Area::Outside, society.Player().position);
            if (door == Interior::Area::Passage && quests.EndingComplete() && !homecomingSeen)
            {
                cinematic = Cinematic::Homecoming;
                cinematicTime = 0;
                cinematicZoom = zoom;
            }
        }
    }
    else
    {
        if (!Indoors())
        {
            society.Player().position = society.Player().previousPosition = room->entrance;
        }
        quests.Enter(door);
        SetInterior(door, room->spawn);
    }
    return true;
}

void PrototypeWorld::SetInterior(Interior::Area nextArea, WorldSociety::Position position)
{
    const bool inside = nextArea != Interior::Area::Outside;
    interaction.Suspend(society);
    interaction.Reset();
    society.ClearLock();
    ResetMayorFightEffects();
    if (inside)
    {
        for (auto* projectile : scene.Query<ProjectileActor>())
        {
            projectile->Destroy();
        }
    }
    ClearBursts();
    area = nextArea;
    scene.SetEnabled(terrainRoot, !inside);
    scene.SetEnabled(combatRoot, !inside);
    scene.SetEnabled(workshopRoot, area == Interior::Area::Workshop);
    scene.SetEnabled(inspectionRoot, area == Interior::Area::Inspection);
    scene.SetEnabled(passageRoot, area == Interior::Area::Passage);
    scene.SetEnabled(facilityRoot, area == Interior::Area::Facility);
    scene.SetEnabled(hospitalRoot, area == Interior::Area::Hospital);
    auto player = Player();
    player->SetInput(0, 0, false);
    player->SetWorldPosition({position.x, position.y, 0});
    for (auto* drone : scene.Query<CompanionDroneActor>())
    {
        drone->ResetFollow();
    }
    cameraX = position.x;
    cameraY = position.y;
    scene.Commit();
}

void PrototypeWorld::Reset()
{
    interaction.Reset();
    ResetMayorFightEffects();
    area = Interior::Area::Outside;
    chunks.clear();
    colliders.clear();
    obstacles.clear();
    ++collisionRevision;
    events.clear();
    scene.Clear();
    navigation.Reset();
    cameraX = cameraY = 32;
    visualTime = 0;
    ClearBursts();
    observedLevel = 1;
    cityCycleMinutes = 0;
    cinematic = Cinematic::None;
    cinematicTime = 0;
    homecomingSeen = false;
    worldSeed = static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    society.Reset(static_cast<unsigned>(worldSeed ^ (worldSeed >> 32)));
    quests.Reset(society);
    quests.PinClient(society);
    terrainRoot = scene.Spawn<Actor>(0, "TerrainRoot").Id();
    scene.Spawn<DecorationActor>(terrainRoot, DecorationType::Rain);
    combatRoot = scene.Spawn<Actor>(0, "CombatRoot").Id();
    workshopRoot = BuildInterior(Interior::Area::Workshop);
    inspectionRoot = BuildInterior(Interior::Area::Inspection);
    passageRoot = BuildInterior(Interior::Area::Passage);
    facilityRoot = BuildInterior(Interior::Area::Facility);
    hospitalRoot = BuildInterior(Interior::Area::Hospital);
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

void PrototypeWorld::ReturnToOffice(bool revival)
{
    const auto& office = Interior::Workshop();
    auto& person = society.Player();
    person.position = person.previousPosition = person.destination = office.entrance;
    SetInterior(Interior::Area::Workshop, office.spawn);
    if (revival)
    {
        auto& stats = Player()->Stats();
        stats.health = person.health = stats.MaxHealth();
        stats.invulnerability = 0;
        cinematic = Cinematic::Revival;
        cinematicTime = 0;
        cinematicZoom = zoom;
    }
}

void PrototypeWorld::StartIntro()
{
    if (quests.Data().story != QuestJournal::StoryPhase::Awakening || CinematicActive())
    {
        return;
    }
    ReturnToOffice(false);
    // The opening slot resumes after the record even if the intro is skipped.
    quests.AdvanceOpening();
    quests.AdvanceOpening();
    quests.BeginOrientation();
    cinematic = Cinematic::Intro;
    cinematicTime = skipHeld = 0;
    UpdateCinematic(0);
}

const std::wstring& PrototypeWorld::IntroLine() const
{
    static const std::wstring lines[] = {L"숨이 멎던 순간이… 기억나.",
                                         L"돌아오면 다른 사람이 되는 거 아니었어?",
                                         L"이름도, 얼굴도… 왜 난 그대로지?"};
    return lines[static_cast<int>((cinematicTime - IntroSpeech) / LineDuration)];
}

size_t PrototypeWorld::IntroVisible() const
{
    const float elapsed = std::fmod(cinematicTime - IntroSpeech, LineDuration);
    return (std::min)(IntroLine().size(), static_cast<size_t>(elapsed * 18));
}

void PrototypeWorld::IntroInput(float dt, bool held, bool click)
{
    if (!IntroActive())
    {
        return;
    }
    if (click)
    {
        if (cinematicTime >= IntroSpeech && cinematicTime < TitleStart)
        {
            const int line = static_cast<int>((cinematicTime - IntroSpeech) / LineDuration);
            const float start = IntroSpeech + line * LineDuration;
            cinematicTime = start + (IntroVisible() < IntroLine().size() ? (IntroLine().size() + 1) / 18.f
                                                                         : LineDuration);
        }
        return;
    }
    skipHeld = held ? skipHeld + dt : 0;
}

float PrototypeWorld::DroneWake() const
{
    return IntroActive() ? (std::max)(0.f, (std::min)(1.f, (cinematicTime - 9) / 2)) : 1.f;
}

bool PrototypeWorld::CinematicActive() const
{
    return cinematic != Cinematic::None;
}

void PrototypeWorld::FinishCinematic()
{
    if (RepairCallActive())
    {
        quests.AdvanceOpening();
    }
    homecomingSeen = homecomingSeen || cinematic == Cinematic::Homecoming;
    cinematic = Cinematic::None;
    cameraX = PlayerX();
    cameraY = PlayerY();
}

void PrototypeWorld::AdvanceRepairCall()
{
    if (!RepairCallActive())
    {
        return;
    }
    if (cinematicTime < ReplyAt)
    {
        cinematicTime = cinematicTime < 2 ? 2 : ReplyAt;
    }
    else if (cinematicTime < ReplyAt + 2)
    {
        cinematicTime = ReplyAt + 2;
    }
    else
    {
        FinishCinematic();
    }
}

void PrototypeWorld::UpdateCinematic(float dt)
{
    constexpr float travel = 1.65f, hold = 1.9f;
    cinematicTime += dt;
    if (IntroActive())
    {
        if (skipHeld >= .8f || cinematicTime >= IntroEnd)
        {
            FinishCinematic();
            return;
        }
        const auto ease = [](float value)
        {
            const float v = (std::max)(0.f, (std::min)(1.f, value));
            return v * v * (3 - 2 * v);
        };
        const float reveal = ease((cinematicTime - TitleStart) / 2.8f);
        const float back = ease((cinematicTime - (IntroEnd - 2.5f)) / 2.5f);
        const float pan = reveal * (1 - back);
        cameraX = PlayerX() + (Interior::Workshop().width * .5 - PlayerX()) * pan;
        cameraY = PlayerY() + (Interior::Workshop().depth * .5 - PlayerY()) * pan;
        cinematicZoom = zoom + (1 - back) * (2.05f - zoom - .68f * reveal);
        return;
    }
    if (cinematic == Cinematic::MayorEntrance || cinematic == Cinematic::MayorDefeat)
    {
        const float duration = cinematic == Cinematic::MayorEntrance ? 3.2f : 3.6f;
        if (cinematicTime >= duration)
        {
            FinishCinematic();
            return;
        }
        const float t = (std::min)(1.f, (std::min)(cinematicTime, duration - cinematicTime) / .85f);
        const float focus = t * t * (3 - 2 * t);
        const auto mayor = Interior::Mayor();
        cameraX = PlayerX() + (mayor.x - 18 - PlayerX()) * focus;
        cameraY = PlayerY() + (mayor.y - 18 - PlayerY()) * focus;
        cinematicZoom = zoom + (2.35f - zoom) * focus;
        return;
    }
    if (RepairCallActive() || cinematic == Cinematic::Revival)
    {
        const float duration = RepairCallActive() ? CallEnd : RevivalEnd;
        if (cinematicTime >= duration)
        {
            FinishCinematic();
            return;
        }
        const float amount = (std::min)(1.f, (std::min)(cinematicTime, duration - cinematicTime));
        cinematicZoom = zoom + (1.85f - zoom) * amount * amount * (3 - 2 * amount);
        cameraX = PlayerX();
        cameraY = PlayerY();
        return;
    }
    if (cinematic == Cinematic::Hospital ? cinematicTime >= 2.4f : cinematicTime >= 2 * travel + hold)
    {
        FinishCinematic();
        return;
    }
    if (cinematic == Cinematic::Homecoming)
    {
        const float amount =
            (std::min)(1.0f, (std::min)(cinematicTime, 2 * travel + hold - cinematicTime) / travel);
        const double eased = amount * amount * (3 - 2 * amount);
        const auto plaza = society.Towns()[2].position;
        cameraX = PlayerX() + (plaza.x + 52 - PlayerX()) * eased;
        cameraY = PlayerY() + (plaza.y + 28 - PlayerY()) * eased;
        cinematicZoom = zoom + ((std::min)(zoom, .85f) - zoom) * static_cast<float>(eased);
    }
}

double PrototypeWorld::CityMinute() const
{
    return std::fmod(480.0 + cityCycleMinutes, 1440.0);
}

float PrototypeWorld::Daylight() const
{
    if (Indoors() || !quests.EndingComplete())
    {
        return 0;
    }
    const double minute = CityMinute();
    const double transition = (std::min)((minute - 300.0) / 180.0, (1200.0 - minute) / 180.0);
    const double daylight = (std::max)(0.0, (std::min)(1.0, transition));
    return static_cast<float>(daylight * daylight * (3.0 - 2.0 * daylight));
}

void PrototypeWorld::ToggleRange()
{
    if (auto range = scene.Find<RangeIndicatorActor>(rangeId))
    {
        range->ToggleRange();
    }
}

void PrototypeWorld::ClearBursts()
{
    bursts = {};
    nextBurst = 0;
    shake = 0;
    if (const auto player = Player())
    {
        observedLevel = player->Stats().level;
    }
    WorldSociety::Impact discarded{};
    while (society.PopImpact(discarded))
    {
    }
}

void PrototypeWorld::AddBurst(WorldSociety::Impact hit, bool levelUp)
{
    auto& burst = bursts[nextBurst++ % bursts.size()];
    burst = {hit, {}, visualTime, levelUp};
    if (!hit.incoming && !levelUp)
    {
        const auto drones = scene.Query<CompanionDroneActor>();
        const auto p = drones.empty() ? Point(PlayerX(), PlayerY(), 0) : drones.front()->WorldPosition();
        burst.origin = {p.x, p.y, p.z + 39};
    }
}

void PrototypeWorld::DrawBursts(Renderer& renderer) const
{
    const Color cyan(.15f, .88f, 1), orange(1, .42f, .08f);
    for (const auto& burst : bursts)
    {
        const double t = visualTime - burst.start;
        const auto& hit = burst.hit;
        const double lifetime = burst.levelUp ? .8 : hit.destroyed ? .52 : .28;
        if (t >= lifetime)
        {
            continue;
        }
        const auto p = hit.position;
        const double x = (p.x - CameraX()), y = (p.y - CameraY());
        if (std::abs(x - y) * Scale() > renderer.Width() * .5 + 180 * Scale() ||
            std::abs(x + y) * Scale() * .5 > renderer.Height() * .5 + 180 * Scale())
        {
            continue;
        }
        const Point center(p.x, p.y, 22);
        const float fade = static_cast<float>(1 - t / lifetime);
        if (burst.levelUp)
        {
            DrawShockFront(renderer, center, 12 + 86 * (1 - fade * fade), (cyan * fade).Glow(3 * fade));
        }
        else if (!hit.incoming && t < .13)
        {
            const auto from = burst.origin;
            const double r = 5 * (1 - t / .13);
            renderer.Box(from.x - r, from.y - r, from.z - r, 2 * r, 2 * r, 2 * r, cyan.Glow(4));
            DrawStrip(renderer, from, center, r * .42, cyan.Glow(2));
            DrawStrip(renderer, {from.x, from.y, from.z + .4}, {p.x, p.y, 22.4}, r * .15,
                      Color(1, 1, 1).Glow(3));
        }
        if (!burst.levelUp && t < .1)
        {
            const double r = (hit.destroyed ? 15 : 8) * (1 - t * 10);
            renderer.Box(p.x - r, p.y - r, 22 - r, 2 * r, 2 * r, 2 * r, Color(1, .95f, .82f).Glow(5));
        }
        if (hit.destroyed && t < .32)
        {
            DrawShockFront(renderer, center, 8 + 132 * t, (orange * fade).Glow(3 * fade));
        }

        // Analytic trajectories keep rendering independent of the simulation RNG.
        const int count = hit.destroyed ? 16 : burst.levelUp ? 12 : 7;
        for (int i = 0; i < count; ++i)
        {
            const double a = i * 2.39996 + burst.start;
            const double distance = burst.levelUp ? 25 : (75 + (i * 37) % 88) * t;
            const double z = burst.levelUp ? 5 + t * (60 + i * 4) : 22 + t * (42 + (i * 17) % 66 - 185 * t);
            if (z <= 0)
            {
                continue;
            }
            const double r = (hit.destroyed && i % 3 == 0 ? 4 : 1.9) * fade;
            const Color tint = burst.levelUp ? cyan : i % 3 == 0 ? Color(1, .91f, .66f) : orange;
            renderer.Box(p.x + distance * std::cos(a) - r, p.y + distance * std::sin(a) - r, z, 2 * r, 2 * r,
                         3 * r, (tint * fade).Glow(3 * fade));
        }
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
    DrawBursts(renderer);
    if (IntroActive() && cinematicTime >= IntroSpeech - 3 && cinematicTime < IntroSpeech)
    {
        const double remaining = (IntroSpeech - cinematicTime) / 3;
        for (int i = 0; i < 42; ++i)
        {
            const double a = i * 2.4 + cinematicTime * 2;
            const double radius = remaining * (25 + i % 9 * 6);
            renderer.Box(PlayerX() + radius * std::cos(a), PlayerY() + radius * std::sin(a),
                         16 + remaining * (i % 13 * 5 - 12), 1.1, 1.1, 2.6, Color(.2f, .9f, 1).Glow(2));
        }
    }
    if (Indoors())
    {
        if (area == Interior::Area::Passage && !quests.PassageOpen())
        {
            const auto& gate = Interior::PassageGate;
            renderer.Box(gate.x, gate.y, 0, gate.width, gate.depth, gate.height, Color(.20f, .22f, .28f));
            renderer.Box(gate.x + 5, gate.y + gate.depth, 28, gate.width - 10, 2, 3,
                         Color(1, .23f, .20f).Glow(1.3f));
        }
        if (area == Interior::Area::Facility)
        {
            const auto story = quests.Data().story;
            if (story < QuestJournal::StoryPhase::ProjectEnded)
            {
                const Color glow(.44f, .71f, 1);
                const auto& base = Interior::Facility().fixtures.front();
                const double center = base.x + base.width * .5;
                renderer.Box(center - 12, base.y + 15, base.height + 8, 24, 34, 39, glow.Glow(2.2f));
                renderer.Box(center - 24, base.y + 47, base.height + 50, 48, 3, 4, glow.Glow(1.5f));
                const auto chamber = Interior::SealedChamber();
                renderer.Box(chamber.x - 6, chamber.y - 3, 8, 12, 1, 12, Color(.40f, .39f, .66f));
                renderer.Box(chamber.x - 4, chamber.y - 3, 20, 8, 1, 9, Color(.70f, .71f, .72f));
                renderer.Box(chamber.x - 9, chamber.y - 4, 36, 18, 2, 2, glow.Glow(1.1f));
                const auto terminal = Interior::CoreTerminal();
                renderer.Box(terminal.x - 6, terminal.y + 6, 15, 12, 2, 6, glow.Glow(1.5f));
            }
            if (quests.ObjectVisible(QuestJournal::Object::Mayor) && !homecomingSeen)
            {
                const auto p = quests.ObjectPosition(society, QuestJournal::Object::Mayor);
                const std::uint64_t incarnation = story >= QuestJournal::StoryPhase::MayorReturned ? 1 : 0;
                if (!renderer.DrawCharacter(1000003, static_cast<int>(WorldSociety::Job::Merchant),
                                            {p.x, p.y, 0}, visualTime, incarnation))
                {
                    renderer.Box(p.x - 8, p.y - 5, 0, 16, 10, 28, Color(.22f, .27f, .38f));
                    renderer.Box(p.x - 5, p.y - 4, 28, 10, 8, 11, Color(.78f, .65f, .56f));
                }
            }
            if (quests.ObjectVisible(QuestJournal::Object::FarewellGirl))
            {
                DrawStoryGirl(renderer, Interior::FacilityCompanion(), visualTime);
            }
            DrawMayorFight(renderer);
        }
        return;
    }
    DrawSociety(renderer);
    if (quests.EndingComplete())
    {
        const auto visible = [&](WorldSociety::Position p)
        {
            return WorldSociety::Distance({cameraX, cameraY}, p) <=
                   (renderer.Width() + renderer.Height()) / Scale();
        };
        const auto hospital = Interior::Hospital().entrance;
        if (visible(hospital))
        {
            const Color sign = Color(.2f, 1, .76f).Glow(1.5f);
            ActorDrawing::Ring(renderer, {hospital.x, hospital.y, 0}, 17, sign);
            renderer.Box(hospital.x - 10, hospital.y + 14, 30, 20, 3, 5, sign);
            renderer.Box(hospital.x - 2.5, hospital.y + 14, 22.5, 5, 3, 20, sign);
        }
        if (visible(Interior::MayorGrave))
        {
            const auto grave = Interior::MayorGrave;
            renderer.Box(grave.x - 9, grave.y - 6, 0, 18, 12, 4, Color(.26f, .29f, .31f));
            renderer.Box(grave.x - 6, grave.y - 3, 4, 12, 6, 16, Color(.42f, .45f, .48f));
            const auto mayor = Interior::MemorialMayor;
            if (!renderer.DrawCharacter(1000003, static_cast<int>(WorldSociety::Job::Merchant),
                                        {mayor.x, mayor.y, 0}, visualTime, 2))
            {
                renderer.Box(mayor.x - 7, mayor.y - 6, 0, 14, 12, 26, Color(.24f, .32f, .46f));
                renderer.Box(mayor.x - 4, mayor.y - 4, 26, 8, 8, 8, Color(.82f, .69f, .58f));
            }
        }
    }
    if (quests.CanEnter(Interior::Area::Inspection))
    {
        const auto gate = Interior::Inspection().entrance;
        renderer.Box(gate.x - 17, gate.y - 5, .4, 34, 10, 1, Color(1, .60f, .18f).Glow(1.5f));
    }
    if (quests.CanEnter(Interior::Area::Passage))
    {
        const auto gate = Interior::Passage().entrance;
        renderer.Box(gate.x - 17, gate.y - 5, .4, 34, 10, 1, Color(.74f, .41f, 1).Glow(1.5f));
    }
    if (quests.HasSite())
    {
        const auto p = quests.DronePosition(society);
        const Color accent = quests.DroneInteractable() ? Color(1, .65f, .15f) : Color(.15f, .9f, .65f);
        renderer.Box(p.x - 10, p.y - 7, 8, 20, 14, 7, Color(.24f, .31f, .39f));
        renderer.Box(p.x - 4, p.y + 7, 11, 8, 2, 3, accent.Glow(1.5f));
        ActorDrawing::Ring(renderer, {p.x, p.y, 0}, 17, accent);
    }
    if (quests.ObjectVisible(QuestJournal::Object::Wreck))
    {
        const auto p = quests.ObjectPosition(society, QuestJournal::Object::Wreck);
        renderer.Box(p.x - 9, p.y - 7, 1, 18, 14, 8, Color(.24f, .28f, .35f));
        renderer.Box(p.x + 7, p.y - 4, 0, 5, 12, 3, Color(.38f, .42f, .46f));
        renderer.Box(p.x - 5, p.y + 5, 7, 6, 2, 2, Color(.92f, .32f, .13f).Glow(1.2f));
    }
    for (const auto object : {QuestJournal::Object::Relay, QuestJournal::Object::Receiver})
    {
        if (!quests.ObjectVisible(object))
        {
            continue;
        }
        const auto p = quests.ObjectPosition(society, object);
        if (!renderer.FitAsset(renderer.AssetRole("terminals"), {p.x - 9, p.y - 7, 0}, {18, 14, 24}))
        {
            renderer.Box(p.x - 9, p.y - 7, 0, 18, 14, 24, Color(.22f, .29f, .35f));
            renderer.Box(p.x - 6, p.y + 6, 15, 12, 2, 6, Color(.12f, .8f, .85f).Glow(1.1f));
        }
    }
    if (quests.ObjectVisible(QuestJournal::Object::Girl))
    {
        DrawStoryGirl(renderer, quests.ObjectPosition(society, QuestJournal::Object::Girl), visualTime);
    }
}

void PrototypeWorld::DrawMayorFight(Renderer& renderer) const
{
    const auto p = Interior::Mayor();
    if (MayorFightActive())
    {
        const Color shield = Color(.25f, .88f, 1).Glow(1.7f);
        if (mayorExposure <= 0)
        {
            ActorDrawing::Ring(renderer, {p.x, p.y, 3}, 22, shield);
            ActorDrawing::Ring(renderer, {p.x, p.y, 38}, 20, shield);
            // Broken arcs leave the mayor and the lock-on silhouette visible.
            for (int i = 0; i < 12; ++i)
            {
                const double a = visualTime * .65 + i * .523598776;
                const double x = p.x + 22 * std::cos(a), y = p.y + 22 * std::sin(a);
                const double z = 5 + 12 * (1 + std::sin(visualTime * 3 + i));
                renderer.Box(x - .5, y - .5, z, 1, 1, 8, shield);
                const double b = a + .34;
                DrawStrip(renderer, {x, y, z}, {p.x + 22 * std::cos(b), p.y + 22 * std::sin(b), z}, .6,
                          shield);
            }
        }
        else
        {
            const double age = MayorExposureDuration - mayorExposure;
            if (age < .8)
            {
                const float fade = static_cast<float>(1 - age / .8);
                DrawShockFront(renderer, {p.x, p.y, 0}, 22 + 86 * age, (shield * fade).Glow(2 * fade));
                for (int i = 0; i < 32; ++i)
                {
                    const double a = i * 2.39996;
                    const double radius = 21 + (45 + i % 6 * 13) * age;
                    const double z = 6 + i % 8 * 4 + age * (48 + i % 5 * 10 - 135 * age);
                    if (z <= 0)
                    {
                        continue;
                    }
                    const double x = p.x + radius * std::cos(a), y = p.y + radius * std::sin(a);
                    renderer.Box(x, y, z, 2 * fade, 2 * fade, (4 + i % 5) * fade,
                                 (shield * fade).Glow(3 * fade));
                }
            }
        }
        for (unsigned i = 0; i < sizeof(Interior::MayorRelays) / sizeof(Interior::MayorRelays[0]); ++i)
        {
            const auto relay = Interior::MayorRelays[i];
            const bool live = (disabledMayorRelays & (1u << i)) == 0;
            renderer.Box(relay.x - 9, relay.y - 9, 0, 18, 18, 17, Color(.15f, .23f, .29f));
            renderer.Box(relay.x - 6, relay.y - 6, 17, 12, 12, 4, live ? shield : Color(.24f, .28f, .30f));
            if (live)
            {
                ActorDrawing::Ring(renderer, {relay.x, relay.y, 0}, 16, shield);
                DrawStrip(renderer, {relay.x, relay.y, 19}, {p.x, p.y, 28}, 1.1, shield);
            }
        }
        if (mayorWarning > 0 || mayorImpactFlash > 0)
        {
            const bool impact = mayorImpactFlash > 0;
            const Color color = MayorWarningColor().Glow(impact ? 2.4f : 1.2f);
            if (mayorAttack == MayorAttack::Beam)
            {
                DrawStrip(renderer, {p.x, p.y, 1.2}, {mayorAttackTarget.x, mayorAttackTarget.y, 1.2},
                          BeamHalfWidth, color * (impact ? 1.0f : .38f));
                DrawStrip(renderer, {p.x, p.y, 1.6}, {mayorAttackTarget.x, mayorAttackTarget.y, 1.6},
                          impact ? 3 : 1, color.Glow(2));
            }
            else
            {
                const bool orbital = mayorAttack == MayorAttack::Orbital;
                const Point center =
                    orbital ? Point{mayorAttackTarget.x, mayorAttackTarget.y, .5} : Point{p.x, p.y, .5};
                if (orbital)
                {
                    ActorDrawing::Ring(renderer, center, OrbitalRadius, color);
                    if (impact)
                    {
                        renderer.Box(center.x - 3, center.y - 3, 1, 6, 6, 95, color.Glow(3));
                    }
                    else
                    {
                        DrawShockFront(renderer, center, OrbitalRadius * mayorWarning / mayorWarningDuration,
                                       color);
                    }
                    const double extent = OrbitalRadius * (impact ? 1 : mayorWarning / mayorWarningDuration);
                    renderer.Quad({center.x - extent, center.y, 1}, {center.x, center.y - extent, 1},
                                  {center.x + extent, center.y, 1}, {center.x, center.y + extent, 1},
                                  color * .45f);
                }
                else
                {
                    const auto& room = Interior::Facility();
                    const double farX = (std::max)(p.x, room.width - p.x);
                    const double farY = (std::max)(p.y, room.depth - p.y);
                    const double radius = std::hypot(farX, farY);
                    const double progress = impact ? 1 : 1 - mayorWarning / mayorWarningDuration;
                    DrawShockFront(renderer, center, radius * progress, color);
                    if (progress > .08)
                    {
                        DrawShockFront(renderer, center, radius * (progress - .08), color * .52f);
                    }
                }
            }
        }
    }
    else if (quests.Data().story == QuestJournal::StoryPhase::MayorDefeated)
    {
        renderer.Box(p.x - 7, p.y - 15, 0, 14, 25, 7, Color(.22f, .27f, .38f));
        renderer.Box(p.x - 5, p.y + 10, 1, 10, 8, 7, Color(.78f, .65f, .56f));
    }
}

void PrototypeWorld::SocietyAction(char action)
{
    if (Indoors())
    {
        return;
    }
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
    if (CinematicActive())
    {
        DrawCinematic(renderer, text);
        return;
    }
    if (interaction.StoryDialogue() && !paused)
    {
        return;
    }
    RenderContext context{renderer, *this, &text, help, paused};
    scene.Draw(context, RenderLayer::Overlay);
}
