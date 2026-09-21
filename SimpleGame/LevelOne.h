#pragma once
#include "PlayerStats.h"
#include <random>
#include <string>
class PrototypeWorld;

// Level-specific tutorial rules. Actor ownership and behavior belong to the scene.
class LevelOne
{
public:
    void Reset(unsigned int seed, PrototypeWorld& world);
    void Update(float dt, PrototypeWorld& world);
    bool IsDown() const;

    bool IsComplete() const
    {
        return complete;
    }

    float Health() const
    {
        return Stats().health;
    }

    float MaxHealth() const
    {
        return Stats().MaxHealth();
    }

    float Damage() const
    {
        return Stats().Damage();
    }

    float Cooldown() const
    {
        return Stats().Cooldown();
    }

    float Range() const
    {
        return Stats().Range();
    }

    float PickupRange() const
    {
        return Stats().PickupRange();
    }

    int ExperienceRequired() const
    {
        return Stats().ExperienceRequired();
    }

    std::wstring Status() const
    {
        return Stats().Status();
    }

    std::wstring Objectives() const;
    std::wstring Notice() const;

private:
    const PlayerStats& Stats() const;
    void SetNotice(const std::wstring& message);
    PrototypeWorld* owner = nullptr;
    std::mt19937 random;
    int kills = 0, souls = 0, upgrades = 0, heals = 0, magnets = 0;
    float spawnTimer = 2, noticeTimer = 0;
    bool complete = false;
    std::wstring notice;
};
