#include "stdafx.h"
#include "PlayerStats.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <iomanip>

float PlayerStats::MaxHealth() const
{
    return 100.0f + (level - 1) * 12.0f;
}

float PlayerStats::Damage() const
{
    return 14.0f + weapon * 5.0f;
}

float PlayerStats::Cooldown() const
{
    return .8f / (1 + attackSpeed * .25f);
}

float PlayerStats::Defense() const
{
    return (level - 1) * .5f;
}

float PlayerStats::Range() const
{
    return (std::min)(300.0f, 220.0f + (level - 1) * 6.0f);
}

float PlayerStats::PickupRange() const
{
    return magnetTimer > 0 ? 320.0f : (std::min)(80.0f, 44.0f + (level - 1) * 3.0f);
}

int PlayerStats::ExperienceRequired() const
{
    return 18 + (level - 1) * 12;
}

void PlayerStats::Update(float dt)
{
    invulnerability = (std::max)(0.0f, invulnerability - dt);
    magnetTimer = (std::max)(0.0f, magnetTimer - dt);
}

bool PlayerStats::TakeDamage(float amount)
{
    if (IsDown() || invulnerability > 0 || amount <= 0)
    {
        return false;
    }
    health = (std::max)(0.0f, health - (std::max)(1.0f, amount - Defense()));
    invulnerability = .8f;
    return true;
}

bool PlayerStats::AddExperience(int amount)
{
    if (level >= 20)
    {
        return false;
    }
    const int previous = level;
    // All supported levels together require less than 2400 XP.
    experience = static_cast<int>((std::min)(2400ll, static_cast<long long>(experience) + amount));
    while (level < 20 && experience >= ExperienceRequired())
    {
        experience -= ExperienceRequired();
        ++level;
        health = (std::min)(MaxHealth(), health + 24.0f);
    }
    if (level == 20)
    {
        experience = 0;
    }
    return previous != level;
}

bool PlayerStats::Collect(DropType type)
{
    switch (type)
    {
        case DropType::Soul:
            return AddExperience(8);
        case DropType::Upgrade:
            weapon = (std::min)(8, weapon + 1);
            break;
        case DropType::Heal:
            health = (std::min)(MaxHealth(), health + 35.0f);
            break;
        case DropType::Magnet:
            magnetTimer = 8;
            break;
    }
    return false;
}

std::wstring PlayerStats::Status() const
{
    std::wostringstream text;
    text << L"성장 " << level << L"단계   체력 " << static_cast<int>(std::ceil(health)) << L"/"
         << static_cast<int>(MaxHealth()) << L"   경험치 " << experience << L"/" << ExperienceRequired()
         << L"   방어 " << Defense() << L"   공격력 +" << weapon << L" · " << static_cast<int>(Damage())
         << L"   속도 +" << attackSpeed << L" · " << std::fixed << std::setprecision(2) << Cooldown()
         << L"초";
    return text.str();
}
