// Headless regression tests: no window, OpenGL context or game assets required.
#include "WorldSociety.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <set>
#include <algorithm>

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
    assert(society.Towns().size() == 7);
    assert(society.People().size() == 281);
    assert(society.Houses().size() == 280);
    std::set<std::uint64_t> ids;
    std::set<std::wstring> names;
    std::vector<int> residents(society.Towns().size()), monsters(society.Towns().size());
    int humans = 0, machines = 0;
    for (const auto& person : society.People())
    {
        assert(ids.insert(person.id).second);
        assert(!person.name.empty() && names.insert(person.name).second);
        assert(person.home >= 0 && static_cast<size_t>(person.home) < society.Towns().size());
        assert(person.alive && person.health > 0 && person.health <= person.maxHealth);
        assert(person.gold >= 0 && person.cargo >= 0);
        assert(std::isfinite(person.position.x) && std::isfinite(person.position.y));
        if (person.job == Society::Job::Machine)
        {
            ++machines;
            ++monsters[person.home];
        }
        else if (person.job != Society::Job::Player)
        {
            assert(person.house >= 0 && person.house < static_cast<int>(society.Houses().size()));
            const auto& house = society.Houses()[person.house];
            assert(house.owner == person.id && house.town == person.home);
            if (person.migrationTarget >= 0)
            {
                const auto& reserved = society.Houses()[person.reservedHouse];
                assert(reserved.reservedBy == person.id && reserved.owner == 0);
                assert(reserved.town == person.migrationTarget);
            }
            ++humans;
            ++residents[person.home];
        }
    }
    assert(humans == 210 && machines == 70);
    for (size_t i = 0; i < society.Towns().size(); ++i)
    {
        assert(residents[i] >= 24 && residents[i] <= 36 && monsters[i] == 10);
    }
    std::set<std::uint64_t> owners;
    for (const auto& house : society.Houses())
    {
        assert(house.id >= 0 && house.town >= 0 && house.town < 7);
        assert(society.TownAt(house.entrance) == house.town);
        if (house.owner != 0)
        {
            assert(ids.count(house.owner) == 1 && owners.insert(house.owner).second);
            assert(house.reservedBy == 0);
        }
        if (house.reservedBy != 0)
        {
            assert(ids.count(house.reservedBy) == 1);
        }
    }
    assert(owners.size() == 210);
    for (const auto& town : society.Towns())
    {
        assert(town.stock >= 0 && town.gold >= 0);
    }
}

void CheckSmoothMovement()
{
    Society society;
    society.Reset(123);
    society.Player().position = {10000, -10000};
    assert(Society::Distance(society.RenderPosition(society.Player()), society.Player().position) == 0);
    for (const auto& person : society.People())
    {
        assert(Society::Distance(society.RenderPosition(person), person.position) == 0);
    }

    // Both a hunter and a patrolling monster must move between simulation ticks.
    const size_t indices[] = {1, 31};
    std::vector<Society::Position> starts, ends, displays;
    for (const auto index : indices)
    {
        starts.push_back(society.People()[index].position);
    }
    society.Update(.1f);
    for (size_t i = 0; i < starts.size(); ++i)
    {
        const auto& person = society.People()[indices[i]];
        ends.push_back(person.position);
        assert(Society::Distance(starts[i], ends[i]) > 0);
        assert(Society::Distance(society.RenderPosition(person), starts[i]) < .0001);
    }
    for (int frame = 1; frame <= 2; ++frame)
    {
        society.Update(.025f);
        for (size_t i = 0; i < starts.size(); ++i)
        {
            const auto& person = society.People()[indices[i]];
            const auto display = society.RenderPosition(person);
            assert(Society::Distance(person.position, ends[i]) == 0);
            const double progress =
                Society::Distance(display, starts[i]) / Society::Distance(ends[i], starts[i]);
            assert(std::abs(progress - frame * .25) < .0001);
        }
    }
    for (const auto index : indices)
    {
        displays.push_back(society.RenderPosition(society.People()[index]));
    }
    society.Update(0);
    for (size_t i = 0; i < displays.size(); ++i)
    {
        assert(Society::Distance(society.RenderPosition(society.People()[indices[i]]), displays[i]) == 0);
    }
    society.Update(.05f);
    for (size_t i = 0; i < ends.size(); ++i)
    {
        assert(Society::Distance(society.RenderPosition(society.People()[indices[i]]), ends[i]) < .0001);
    }

    // A long frame and several short frames leave the same simulation and displayed positions.
    Society split;
    split.Reset(123);
    split.Player().position = {10000, -10000};
    for (int tick = 0; tick < 5; ++tick)
    {
        split.Update(.1f);
    }
    split.Update(.05f);
    society.Update(.35f);
    assert(std::abs(society.Time() - split.Time()) < .0001);
    for (size_t i = 0; i < society.People().size(); ++i)
    {
        assert(Society::Distance(society.People()[i].position, split.People()[i].position) < .0001);
        assert(Society::Distance(society.RenderPosition(society.People()[i]),
                                 split.RenderPosition(split.People()[i])) < .0001);
    }
    society.Reset(321);
    for (const auto& person : society.People())
    {
        assert(Society::Distance(society.RenderPosition(person), person.position) == 0);
    }
}

void CheckHuntingGroundSpawns()
{
    Society society;
    society.Reset(123);
    const auto clear = [](Society::Position, Society::Position)
    {
        return true;
    };
    for (const auto& monster : society.People())
    {
        if (monster.job != Society::Job::Machine)
        {
            continue;
        }
        for (int life = 0; life < 4; ++life)
        {
            assert(society.TownAt(monster.position) < 0);
            assert(Society::Distance(monster.position, monster.destination) == 0);
            for (const auto& other : society.People())
            {
                if (other.job == Society::Job::Machine && monster.id != other.id)
                {
                    assert(Society::Distance(monster.position, other.position) >= 136);
                }
            }
            const auto previous = monster.position;
            society.Player().position = previous;
            society.Player().cooldown = 0;
            const float remaining = monster.health;
            assert(society.LockTarget(monster.id) && society.Fire(40, 999, clear));
            Society::Impact impact{};
            assert(society.PopImpact(impact) && impact.destroyed && !impact.incoming);
            assert(impact.machineHome == monster.home);
            assert(impact.damage == remaining && Society::Distance(impact.position, previous) == 0);
            assert(monster.alive && Society::Distance(previous, monster.position) >= 136);
            assert(Society::Distance(monster.position, monster.previousPosition) == 0);
        }
    }
    CheckPopulation(society);
}

void CheckDelayedNews()
{
    Society society;
    society.Reset(123);
    society.Player().position = {10000, -10000};
    for (int tick = 0; tick < 100; ++tick)
    {
        society.Update(.1f);
    }
    assert(society.DeliveredLetters() == 0 && society.Migrations() == 0);
    assert(!society.Letters().empty());
    for (size_t home = 0; home < society.Towns().size(); ++home)
    {
        assert(society.Towns()[home].news.size() == 1);
        assert(society.Towns()[home].news.front().town == static_cast<int>(home));
    }
}

void CheckMachineAttack()
{
    Society society;
    society.Reset(123);
    for (const auto& entry : society.People())
    {
        auto& person = const_cast<Society::Person&>(entry);
        person.position = {10000.0 + person.id * 200, 10000};
    }

    auto& machine = const_cast<Society::Person&>(society.People()[31]);
    auto& target = const_cast<Society::Person&>(society.People()[1]);
    auto& offStreet = const_cast<Society::Person&>(society.People()[2]);
    machine.position = machine.destination = society.HuntingGround(machine.home);
    machine.monsterKind = Society::MonsterKind::Legged;
    const auto origin = machine.position;
    target.position = target.destination = {origin.x, origin.y + 110};
    offStreet.position = offStreet.destination = {origin.x + 50, origin.y + 50};
    target.activity = offStreet.activity = Society::Activity::Reflect;
    target.actionTime = offStreet.actionTime = 10;

    // A closer resident outside the street must not block pursuit of the reachable resident.
    for (int tick = 0; tick < 20; ++tick)
    {
        society.Update(.1f);
    }
    assert(machine.position.y > origin.y);
    assert(target.health == target.maxHealth - 3);
    assert(offStreet.health == offStreet.maxHealth);

    target.position = target.destination = {10000, 10000};
    offStreet.position = offStreet.destination = {10200, 10000};
    machine.position = origin;
    machine.monsterKind = Society::MonsterKind::Winged;
    auto& player = society.Player();
    player.position = {origin.x + 170, origin.y + 60};
    const auto blocked = [](Society::Position, Society::Position, double)
    {
        return false;
    };
    const auto clear = [](Society::Position, Society::Position, double)
    {
        return true;
    };
    for (int tick = 0; tick < 36; ++tick)
    {
        society.Update(.1f, true, 0, blocked);
    }
    assert(machine.position.x > origin.x + 100);
    assert(player.health == player.maxHealth);
    society.Update(.1f, true, 0, clear);
    assert(machine.monsterCombat.target == player.id && machine.monsterCombat.windup > 0);
    assert(player.health == player.maxHealth);
    player.position.y += 40;
    for (int tick = 0; tick < 7; ++tick)
    {
        society.Update(.1f, true, 0, clear);
    }
    assert(machine.shotTime > 0 && player.health == player.maxHealth);
    Society::Impact impact{};
    assert(!society.PopImpact(impact));
    for (int tick = 0; tick < 22; ++tick)
    {
        society.Update(.1f, true, 0, clear);
    }
    assert(player.health < player.maxHealth && machine.selfDefense > 0);
    assert(society.PopImpact(impact) && impact.incoming && impact.damage == 5);
    assert(!society.PopImpact(impact));
}

void CheckPostEndingSociety()
{
    Society society;
    society.Reset(123);
    society.SetProjectEnded(true);
    const auto id = society.People()[1].id;
    const int house = society.People()[1].house;
    const auto clear = [](Society::Position, Society::Position)
    {
        return true;
    };
    society.TogglePK();
    assert(society.LockTarget(id) && society.Fire(60, 999, clear));
    assert(!society.FindPerson(id)->alive && society.Houses()[house].owner == 0);
    assert(society.Residents(0) == 29);
    society.Player().position = {10000, -10000};
    for (int tick = 0; tick < 760; ++tick)
    {
        society.Update(.1f);
    }
    assert(society.People().size() == Society::StartingPopulation + Society::FirstArrivalCount);
    assert(!society.FindPerson(id)->alive);

    // A hospital transfer restores health without spending the player's gold or recording a resurrection.
    auto& player = society.Player();
    player.health = 1;
    auto& machine = const_cast<Society::Person&>(society.People()[31]);
    machine.position = machine.destination = {player.position.x + 20, player.position.y};
    machine.monsterKind = Society::MonsterKind::Legged;
    machine.cooldown = 0;
    const int gold = player.gold;
    for (int tick = 0; tick < 8; ++tick)
    {
        society.Update(.1f, true, 0,
                       [](Society::Position, Society::Position, double)
                       {
                           return true;
                       });
    }
    assert(!player.alive);
    const int respawns = society.Respawns();
    const Society::Position hospital{136, 70};
    society.RecoverAtHospital(hospital);
    assert(player.alive && player.health == player.maxHealth && player.gold == gold &&
           society.Respawns() == respawns && Society::Distance(player.position, hospital) == 0);
}

int main()
{
    CheckPostEndingSociety();
    CheckHuntingGroundSpawns();
    CheckSmoothMovement();
    CheckDelayedNews();
    CheckMachineAttack();
    const auto clear = [](Society::Position, Society::Position)
    {
        return true;
    };
    Society society;
    society.Reset(123);
    CheckPopulation(society);
    for (int home = 0; home < 7; ++home)
    {
        assert(society.Residents(home) == 30);
        assert(society.Towns()[home].news.size() == 1);
        double nearest = 1e9;
        for (int other = 0; other < 7; ++other)
        {
            if (home != other)
            {
                nearest = (std::min)(nearest, Society::Distance(society.Towns()[home].position,
                                                                society.Towns()[other].position));
            }
        }
        assert(std::abs(nearest - 2688) < .001 && std::abs(nearest / 125 - 21.504) < .001);
    }
    assert(society.Letters().empty() && society.DeliveredLetters() == 0 && society.Migrations() == 0);
    const int totalGold = TotalGold(society);
    society.Update(0);
    assert(society.Time() == 0);
    society.Player().cargo = 3;
    society.Interact('e');
    assert(society.Player().cargo == 0 && society.Player().gold == 84);
    society.Player().health = 1;
    society.Interact('t');
    assert(society.Player().health == society.Player().maxHealth);
    assert(TotalGold(society) == totalGold);

    // A civilian cannot be hit with PK off, and walls reject all shots.
    society.Reset(123);
    society.SelectNext();
    assert(society.Selected() && society.Selected()->job == Society::Job::Hunter);
    assert(!society.Fire(60, 999, clear));
    society.TogglePK();
    assert(!society.Fire(60, 999, clear)); // In town, PK alone no longer permits automatic initiation.
    assert(society.LockTarget(society.Selected()->id));
    assert(!society.Fire(60, 999,
                         [](Society::Position, Society::Position)
                         {
                             return false;
                         }));
    const auto victimId = society.Selected()->id;
    const auto victimName = society.Selected()->name;
    const int victimGold = society.Selected()->gold;
    society.Update(.1f);
    society.Update(.05f);
    assert(Society::Distance(society.RenderPosition(*society.Selected()), society.Selected()->position) > 0);
    assert(society.Fire(60, 999, clear));
    assert(society.Selected()->id == victimId && society.Selected()->alive);
    assert(society.Selected()->name == victimName);
    assert(society.Selected()->gold == 0 && society.Player().gold == 60 + victimGold);
    assert(society.MaterialDrops().empty() && society.TakeHuntExperience() == 0);
    assert(society.Respawns() == 1);
    assert(Society::Distance(society.RenderPosition(*society.Selected()), society.Selected()->position) == 0);
    CheckPopulation(society);

    // A killed monster is present again immediately, without a simulation update.
    society.Reset(123);
    society.Player().position = {10000, -10000};
    society.Update(.1f);
    society.Update(.05f);
    const auto& monster = society.People()[31];
    assert(monster.job == Society::Job::Machine);
    assert(Society::Distance(society.RenderPosition(monster), monster.position) > 0);
    society.Player().position = monster.position;
    const auto location = monster.position;
    const auto kind = monster.monsterKind;
    assert(society.LockTarget(monster.id));
    assert(society.Fire(40, 999, clear));
    assert(society.Player().cargo == 0 && society.Player().gold == 66 && society.Respawns() == 1);
    assert(society.TakeHuntExperience() == 8 && society.TakeHuntExperience() == 0);
    assert(society.MaterialDrops().size() == 1);
    const auto drop = society.MaterialDrops().front();
    assert(drop.kind == kind && Society::Distance(drop.position, location) == 0);
    assert(drop.quantity == 1 || drop.quantity == 2);
    assert(!society.CollectMaterial(drop.id, {location.x + 200, location.y}));
    assert(society.CollectMaterial(drop.id, location) && society.MaterialCount(kind) == drop.quantity);
    assert(!society.CollectMaterial(drop.id, location) && society.MaterialDrops().empty());
    assert(Society::Distance(society.RenderPosition(monster), monster.position) == 0);
    CheckPopulation(society);

    const auto& merchant = society.People()[11];
    assert(merchant.job == Society::Job::Merchant);
    const_cast<Society::Person&>(merchant).position = society.Towns()[0].position;
    society.Player().position = merchant.position;
    using Offer = Society::GrowthOffer;
    const auto growth = kind == Society::MonsterKind::Winged ? Offer::Speed : Offer::Damage;
    const int balance = society.Player().gold;
    int speed = 0;
    assert(!society.BuyGrowth(merchant.id, growth, 1, speed).trade.available);
    assert(society.Player().gold == balance && society.MaterialCount(kind) == drop.quantity);
    if (kind != Society::MonsterKind::Armored)
    {
        assert(society.BuyGrowth(merchant.id, growth, 2, speed).trade.available);
        assert(society.Player().gold == balance - 20 && society.MaterialCount(kind) == drop.quantity - 1);
        assert(speed == (growth == Offer::Speed ? 1 : 0));
        assert(society.Player().weapon == (growth == Offer::Damage ? 1 : 0));
    }
    else
    {
        assert(!society.BuyGrowth(merchant.id, growth, 2, speed).trade.available);
        assert(society.Player().gold == balance);
    }

    const auto give = Society::MonsterKind::Winged;
    const auto receive = Society::MonsterKind::Armored;
    assert(!society.ExchangeMaterials(merchant.id, give, receive).available);
    auto& hunted = const_cast<Society::Person&>(monster);
    for (int kill = 0; kill < 3; ++kill)
    {
        hunted.monsterKind = give;
        society.Player().position = hunted.position;
        society.Player().cooldown = 0;
        assert(society.LockTarget(hunted.id) && society.Fire(40, 999, clear));
        assert(society.CollectMaterial(society.MaterialDrops().back().id, society.Player().position));
    }
    const int beforeGive = society.MaterialCount(give), beforeReceive = society.MaterialCount(receive);
    assert(!society.ExchangeMaterials(merchant.id, give, receive).available); // Out of range.
    society.Player().position = merchant.position;
    assert(!society.ExchangeMaterials(merchant.id, give, give).available);
    const int tradeGold = society.Player().gold;
    assert(society.ExchangeMaterials(merchant.id, give, receive).available);
    assert(society.MaterialCount(give) == beforeGive - 3 &&
           society.MaterialCount(receive) == beforeReceive + 1);
    assert(society.Player().gold == tradeGold);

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
    assert(society.DeliveredLetters() > 0 && society.Migrations() > 0);
    for (const auto& letter : society.Letters())
    {
        assert(letter.origin != letter.destination);
        assert(letter.deliveredAt < 0 || letter.deliveredAt >= letter.sentAt);
        for (const auto& report : letter.reports)
        {
            assert(report.observedAt <= letter.sentAt);
        }
    }
    // Player death also returns immediately to the town, with no added NPC or duplicate identity.
    society.Reset(321);
    society.Player().position = {1192, 32};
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
