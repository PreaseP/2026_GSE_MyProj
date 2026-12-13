#include "stdafx.h"
#include "SaveGame.h"
#include "PrototypeWorld.h"
#include "PlayerActor.h"
#include <Windows.h>
#include <chrono>
#include <cwchar>
#include <stdexcept>

namespace
{
    using Society = WorldSociety;

    void Require(bool condition)
    {
        if (!condition)
        {
            throw std::runtime_error("Invalid world snapshot");
        }
    }
} // namespace

SaveGame::Snapshot SaveGame::Capture(const PrototypeWorld& world)
{
    Require(world.Player() != nullptr);
    Snapshot snapshot;
    snapshot.society = world.society;
    snapshot.society.HoldTrader(0);
    snapshot.society.HoldConversation(0);
    snapshot.society.ClearLock();
    snapshot.stats = world.Player()->Stats();
    snapshot.quests = world.quests;
    snapshot.area = world.CurrentArea();
    if (world.Indoors())
    {
        snapshot.interiorPosition = {world.PlayerX(), world.PlayerY()};
    }
    snapshot.seed = world.worldSeed;
    snapshot.zoom = world.zoom;
    snapshot.visualTime = world.visualTime;
    snapshot.cityCycleMinutes = world.cityCycleMinutes;
    snapshot.homecomingSeen = world.homecomingSeen;
    const auto weapons = world.scene.Query<AutoWeaponActor>();
    if (!weapons.empty())
    {
        snapshot.attackCooldown = weapons.front()->cooldown;
    }
    const auto position = snapshot.society.Player().position;
    int town = snapshot.society.TownAt(position);
    const bool outside = town < 0;
    if (outside)
    {
        town = 0;
        for (int i = 1; i < static_cast<int>(snapshot.society.towns.size()); ++i)
        {
            if (Society::Distance(position, snapshot.society.towns[i].position) <
                Society::Distance(position, snapshot.society.towns[town].position))
            {
                town = i;
            }
        }
    }
    snapshot.town = snapshot.society.towns[town].name;
    if (snapshot.area == Interior::Area::Facility)
    {
        snapshot.town += L" · 중앙 시설";
    }
    else if (snapshot.area == Interior::Area::Passage)
    {
        snapshot.town += L" · 정비 통로";
    }
    else if (snapshot.area == Interior::Area::Inspection)
    {
        snapshot.town += L" · 폐쇄된 점검 구역";
    }
    else if (snapshot.area == Interior::Area::Hospital)
    {
        snapshot.town += L" · 병원";
    }
    else if (snapshot.area == Interior::Area::Workshop)
    {
        snapshot.town += world.quests.Data().story >= QuestJournal::StoryPhase::ReturnHome
                             ? L" · 집 겸 사무실"
                             : L" · 드론 정비소 실내";
    }
    else if (outside)
    {
        snapshot.town += L" 외곽";
    }
    SYSTEMTIME local = {};
    GetLocalTime(&local);
    wchar_t stamp[32] = {};
    swprintf_s(stamp, L"%04u/%02u/%02u %02u:%02u", local.wYear, local.wMonth, local.wDay, local.wHour,
               local.wMinute);
    snapshot.savedAt = stamp;
    snapshot.timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                             std::chrono::system_clock::now().time_since_epoch())
                             .count();
    return snapshot;
}

void SaveGame::Restore(const Snapshot& snapshot, PrototypeWorld& world, int width, int height)
{
    // Call only on a new candidate world; publish it to gameplay after restoration succeeds.
    Require(world.chunks.empty());
    Require(ValidStage(snapshot));
    world.society = snapshot.society;
    Require(world.quests.Restore(snapshot.quests.Data(), world.society));
    world.quests.PinClient(world.society);
    world.worldSeed = snapshot.seed;
    world.zoom = snapshot.zoom;
    world.visualTime = snapshot.visualTime;
    world.cityCycleMinutes = snapshot.cityCycleMinutes;
    world.homecomingSeen = snapshot.homecomingSeen;
    auto player = world.Player();
    Require(player != nullptr);
    player->Stats() = snapshot.stats;
    const auto position = snapshot.area == Interior::Area::Outside ? world.society.Player().position
                                                                   : snapshot.interiorPosition;
    world.SetInterior(snapshot.area, position);
    const auto weapons = world.scene.Query<AutoWeaponActor>();
    if (!weapons.empty())
    {
        weapons.front()->cooldown = snapshot.attackCooldown;
    }
    world.Update(0, 0, 0, false, width, height);
    // Older saves may stand on a formerly vacant lot. Resolve only after streaming collision data.
    const double radius = Interior::PlayerRadius;
    if (!world.Indoors() && world.Blocked(position.x, position.y, radius))
    {
        auto safe = position;
        double best = 384;
        for (const auto& box : world.obstacles)
        {
            if (position.x < box.left - radius || position.x > box.right + radius ||
                position.y < box.top - radius || position.y > box.bottom + radius)
            {
                continue;
            }
            const Society::Position exits[] = {{box.left - radius - 1, position.y},
                                               {box.right + radius + 1, position.y},
                                               {position.x, box.top - radius - 1},
                                               {position.x, box.bottom + radius + 1}};
            for (const auto exitPoint : exits)
            {
                const double distance = Society::Distance(position, exitPoint);
                if (distance < best && !world.Blocked(exitPoint.x, exitPoint.y, radius))
                {
                    best = distance;
                    safe = exitPoint;
                }
            }
        }
        Require(best < 384);
        world.society.Player().position = world.society.Player().previousPosition = safe;
        world.SetInterior(Interior::Area::Outside, safe);
    }
}
