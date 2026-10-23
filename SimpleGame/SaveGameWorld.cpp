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
    snapshot.society.RequestAttention(0);
    snapshot.society.ClearLock();
    snapshot.stats = world.Player()->Stats();
    snapshot.quests = world.quests;
    snapshot.seed = world.worldSeed;
    snapshot.zoom = world.zoom;
    snapshot.visualTime = world.visualTime;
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
    snapshot.town = snapshot.society.towns[town].name + (outside ? L" 외곽" : L"");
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
    world.society = snapshot.society;
    Require(world.quests.Restore(snapshot.quests.Data(), world.society));
    world.society.HoldTrader(0);
    world.society.HoldConversation(0);
    world.society.RequestAttention(0);
    world.society.ClearLock();
    world.interaction.Reset();
    world.worldSeed = snapshot.seed;
    world.zoom = snapshot.zoom;
    world.visualTime = snapshot.visualTime;
    auto player = world.Player();
    Require(player != nullptr);
    player->Stats() = snapshot.stats;
    const auto p = world.society.Player().position;
    player->SetWorldPosition({p.x, p.y, 0});
    world.cameraX = p.x;
    world.cameraY = p.y;
    const auto weapons = world.scene.Query<AutoWeaponActor>();
    if (!weapons.empty())
    {
        weapons.front()->cooldown = snapshot.attackCooldown;
    }
    world.Update(0, 0, 0, false, width, height);
}
