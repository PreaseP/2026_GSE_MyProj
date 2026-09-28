// Headless regression tests: no window, OpenGL context or game assets required.
#include "WorldSociety.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <set>

using Society = WorldSociety;

int TotalGold(const Society& society)
{
    int gold = 0;
    for (const auto& person : society.People())
    {
        gold += person.gold;
    }
    for (const auto& town : society.Towns())
    {
        gold += town.gold;
    }
    return gold;
}

void CheckPopulation(const Society& society)
{
    assert(society.People().size() == 34);
    std::set<std::uint64_t> ids;
    int humans = 0, machines = 0;
    for (const auto& person : society.People())
    {
        assert(ids.insert(person.id).second);
        assert(person.alive && person.health > 0 && person.health <= person.maxHealth);
        assert(person.gold >= 0 && person.cargo >= 0);
        assert(std::isfinite(person.position.x) && std::isfinite(person.position.y));
        if (person.job == Society::Job::Machine)
        {
            ++machines;
        }
        else if (person.job != Society::Job::Player)
        {
            ++humans;
        }
    }
    assert(humans == 18 && machines == 15);
    for (const auto& town : society.Towns())
    {
        assert(town.stock >= 0 && town.gold >= 0);
    }
}

int main()
{
    const auto clear = [](Society::Position, Society::Position)
    {
        return true;
    };
    Society society;
    society.Reset(123);
    CheckPopulation(society);
    const int totalGold = TotalGold(society);
    society.Update(0);
    assert(society.Time() == 0);
    society.Player().cargo = 3;
    society.Interact('e');
    assert(society.Player().cargo == 0 && society.Player().gold == 84);
    society.Interact('y');
    assert(society.Player().weapon == 1 && society.Player().gold == 54);
    society.Player().health = 1;
    society.Interact('t');
    assert(society.Player().health == society.Player().maxHealth);
    assert(TotalGold(society) == totalGold);
    society.Player().position = {5000, 5000};
    const int beforeGold = society.Player().gold;
    society.Interact('y');
    assert(society.Player().gold == beforeGold && society.Player().weapon == 1);

    // A civilian cannot be hit with PK off, and walls reject all shots.
    society.Reset(123);
    society.SelectNext();
    assert(society.Selected() && society.Selected()->job == Society::Job::Hunter);
    assert(!society.Fire(60, 999, clear));
    society.TogglePK();
    assert(!society.Fire(60, 999,
                         [](Society::Position, Society::Position)
                         {
                             return false;
                         }));
    const auto victimId = society.Selected()->id;
    const int victimGold = society.Selected()->gold;
    assert(society.Fire(60, 999, clear));
    assert(society.Selected()->id == victimId && society.Selected()->alive);
    assert(society.Selected()->gold == 0 && society.Player().gold == 60 + victimGold);
    assert(society.Respawns() == 1);
    CheckPopulation(society);

    // A killed monster is present again immediately, without a simulation update.
    society.Reset(123);
    society.Player().position = {270, 32};
    assert(society.Fire(40, 999, clear));
    assert(society.Player().cargo == 2 && society.Respawns() == 1);
    CheckPopulation(society);

    // Offscreen population keeps hunting, trading, growing and reflecting for 10 minutes.
    society.Reset(123);
    society.Player().position = {10000, -10000};
    const int economy = TotalGold(society);
    for (int i = 0; i < 6000; ++i)
    {
        society.Update(.1f);
        CheckPopulation(society);
        assert(TotalGold(society) == economy);
    }
    int insight = 0, kills = 0, merchantGold = 0;
    for (const auto& person : society.People())
    {
        insight += person.insight;
        kills += person.kills;
        if (person.job == Society::Job::Merchant)
        {
            merchantGold += person.gold;
        }
    }

    std::cout << "10 minute simulation: trades=" << society.Trades() << " kills=" << kills
              << " insight=" << insight << " respawns=" << society.Respawns()
              << " merchant_gold=" << merchantGold << std::endl;

    assert(insight > 100 && kills > 30 && society.Trades() > 20 && society.Respawns() > 30);
    // Player death also returns immediately to the town, with no added NPC or duplicate identity.
    society.Reset(321);
    society.Player().position = {280, 32};
    society.Player().health = 1;
    for (int i = 0; i < 20 && society.Respawns() == 0; ++i)
    {
        society.Update(.1f);
    }
    assert(society.Player().health == society.Player().maxHealth);
    assert(society.Player().position.x == 32 && society.Player().position.y == 32);
    CheckPopulation(society);
    std::cout << "All society regression checks passed.\n";
}
