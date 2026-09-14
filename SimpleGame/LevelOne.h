#pragma once

#include "Renderer.h"
#include <random>
#include <string>
#include <vector>

class PrototypeWorld;

class LevelOne
{
public:
    void Reset(unsigned int seed);
    void Update(float dt, PrototypeWorld& world);
    void Draw(Renderer& renderer, const PrototypeWorld& world) const;
    void ToggleRange();
    bool IsDown() const;
    bool IsComplete() const;
    float Health() const;
    float MaxHealth() const;
    float Damage() const;
    float Cooldown() const;
    float Range() const;
    float PickupRange() const;
    int ExperienceRequired() const;
    std::wstring Status() const;
    std::wstring Objectives() const;
    std::wstring Notice() const;

private:
    enum class DropType
    {
        Soul,
        Upgrade,
        Heal,
        Magnet
    };

    struct Enemy
    {
        double x, y;
        float health, maxHealth, hitFlash;
        int kind;
    };

    struct Projectile
    {
        double x, y, dx, dy;
        float remaining, damage;
    };

    struct Drop
    {
        double x, y;
        DropType type;
        float age;
        bool attracted;
    };

    struct Navigation
    {
        static const int Side = 37;
        static const int Center = Side / 2;
        static const int Step = 20;
        double x = 0, y = 0;
        std::vector<int> distance;
    };

    void RebuildNavigation(const PrototypeWorld& world);
    void Spawn(const PrototypeWorld& world);
    void MoveEnemies(float dt, PrototypeWorld& world);
    void Fire(float dt, const PrototypeWorld& world);
    void UpdateProjectiles(float dt, const PrototypeWorld& world);
    void UpdateDrops(float dt, const PrototypeWorld& world);
    void AddExperience(int amount);
    void SetNotice(const std::wstring& message);
    void DrawRing(Renderer& renderer, double x, double y, double radius, Color color) const;

    std::mt19937 random;
    std::vector<Enemy> enemies;
    std::vector<Projectile> projectiles;
    std::vector<Drop> drops;
    Navigation navigation;
    int level = 1, experience = 0, weapon = 0, kills = 0;
    int souls = 0, upgrades = 0, heals = 0, magnets = 0;
    float health = 100, shotTimer = 0, spawnTimer = 2, navTimer = 0;
    float invulnerability = 0, magnetTimer = 0, noticeTimer = 0, time = 0;
    bool showRange = true, complete = false;
    std::wstring notice;
};
