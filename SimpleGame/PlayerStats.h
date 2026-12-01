#pragma once
#include "GameEvents.h"
#include <string>

// Reusable character progression component; no scene ownership or level objectives.
class PlayerStats
{
public:
    int level = 1, experience = 0, weapon = 0;
    int attackSpeed = 0;
    float health = 100, invulnerability = 0, magnetTimer = 0;
    void Update(float dt);
    bool AddExperience(int amount);
    bool Collect(DropType type);
    bool TakeDamage(float amount);

    bool IsDown() const
    {
        return health <= 0;
    }

    float MaxHealth() const;
    float Defense() const;
    float Damage() const;
    float Cooldown() const;
    float Range() const;
    float PickupRange() const;
    int ExperienceRequired() const;
    std::wstring Status() const;
};
