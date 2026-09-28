#include "stdafx.h"
#include "WorldSociety.h"
#include <algorithm>
#include <cmath>

double WorldSociety::Distance(Position a, Position b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}

void WorldSociety::Reset(unsigned seed)
{
    random.seed(seed);
    people.clear();
    events.clear();
    towns = {{L"새벽 정비촌", {32, 32}, 1500, 24, 8},
             {L"유리 시장", {800, 32}, 1500, 12, 12},
             {L"경계 연구촌", {32, 800}, 1500, 18, 10}};
    nextId = 1;
    selected = 0;
    accumulator = 0;
    economyTimer = 0;
    time = 0;
    trades = respawns = 0;
    pk = false;
    Person player;
    player.id = nextId++;
    player.job = Job::Player;
    player.gold = 60;
    people.push_back(player);
    for (int home = 0; home < 3; ++home)
    {
        for (int index = 0; index < 6; ++index)
        {
            Person person;
            person.id = nextId++;
            person.home = person.market = home;
            person.job = index < 2 ? Job::Hunter
                                   : (index < 4 ? Job::Merchant : (index == 4 ? Job::Raider : Job::Seeker));
            person.position = towns[home].position;
            person.position.x += (index % 3 - 1) * 13;
            person.position.y += (index / 3) * 16;
            person.gold = 50 + static_cast<int>(random() % 50);
            person.greed = person.job == Job::Merchant ? .9f : .45f;
            person.violence = person.job == Job::Raider ? .9f : .08f;
            person.wisdom = person.job == Job::Seeker ? .95f : .2f;
            person.cargo = person.job == Job::Merchant ? 3 : 0;
            person.actionTime = index * .4f;
            people.push_back(person);
        }
        for (int index = 0; index < 5; ++index)
        {
            Person machine;
            machine.id = nextId++;
            machine.job = Job::Machine;
            machine.home = home;
            machine.position = HuntingGround(home);
            machine.position.x += index * 24;
            machine.health = machine.maxHealth = 45;
            machine.gold = 0;
            people.push_back(machine);
        }
    }
    Log(L"새벽 정비촌 도착. E 판매 / T 치료 / Y 강화 / K PK 전환 / N 인물 관찰");
}

WorldSociety::Position WorldSociety::HuntingGround(int home) const
{
    const auto p = towns[home].position;
    return {p.x + 240, p.y};
}

int WorldSociety::TownAt(Position position) const
{
    for (size_t i = 0; i < towns.size(); ++i)
    {
        if (Distance(position, towns[i].position) <= 78)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void WorldSociety::Log(const std::wstring& text)
{
    events.push_front(L"[" + std::to_wstring(static_cast<int>(time)) + L"초] " + text);
    while (events.size() > 4)
    {
        events.pop_back();
    }
}

bool WorldSociety::Sell(Person& person, Town& town)
{
    const int count = (std::min)(person.cargo, town.gold / town.price);
    if (count <= 0)
    {
        return false;
    }
    person.cargo -= count;
    town.stock += count;
    person.gold += count * town.price;
    town.gold -= count * town.price;
    ++trades;
    Log(JobName(person.job) + std::wstring(L" #") + std::to_wstring(person.id) + L" → " + town.name +
        L": 부품 " + std::to_wstring(count) + L"개 판매");
    return true;
}

bool WorldSociety::Buy(Person& person, Town& town)
{
    const int cost = town.price + 1;
    const int count = (std::min)(4, (std::min)(town.stock, person.gold / cost));
    if (count <= 0)
    {
        return false;
    }
    person.gold -= count * cost;
    town.gold += count * cost;
    town.stock -= count;
    person.cargo += count;
    ++trades;
    return true;
}

void WorldSociety::Decide(Person& person)
{
    if (person.job == Job::Machine)
    {
        person.activity = Activity::Hunt;
        person.destination = HuntingGround(person.home);
        return;
    }
    if (person.health < person.maxHealth * .45f)
    {
        person.activity = Activity::Rest;
        person.destination = towns[person.home].position;
        return;
    }
    const float raidScore = person.violence * 1.4f;
    const float tradeScore = person.greed + (person.cargo >= 4 ? 1.0f : 0.0f);
    const float reflectScore = person.wisdom;
    if (person.cargo > 0 && tradeScore > raidScore && tradeScore > reflectScore)
    {
        person.activity = Activity::Trade;
        person.destination = towns[person.market].position;
    }
    else if (raidScore > .8f)
    {
        person.activity = Activity::Raid;
        person.destination = HuntingGround(person.home);
    }
    else if (reflectScore > .7f)
    {
        person.activity = Activity::Reflect;
        person.destination = towns[person.home].position;
    }
    else if (person.job == Job::Merchant)
    {
        // A robbed merchant can recover starting capital by salvaging, rather than staying broke forever.
        if (person.gold < 9 && person.cargo == 0)
        {
            person.activity = Activity::Hunt;
            person.destination = HuntingGround(person.home);
        }
        else
        {
            person.activity = Activity::Trade;
            person.destination = towns[person.market].position;
        }
    }
    else
    {
        person.activity = Activity::Hunt;
        person.destination = HuntingGround(person.home);
    }
    if (person.activity == Activity::Trade && person.cargo > 0 &&
        towns[person.market].gold < towns[person.market].price)
    {
        for (size_t i = 0; i < towns.size(); ++i)
        {
            if (towns[i].gold > towns[person.market].gold)
            {
                person.market = static_cast<int>(i);
            }
        }
        person.destination = towns[person.market].position;
    }
}

void WorldSociety::Move(Person& person, Position target, float dt)
{
    // All autonomous routes use the permanent 64-wide street grid, including unloaded chunks.
    // Reach a vertical street, then its target intersection, then the horizontal destination.
    const double roadX = 32 + std::round((person.position.x - 32) / 384) * 384;
    Position waypoint = target;
    if (std::abs(person.position.y - target.y) > .1)
    {
        waypoint = std::abs(person.position.x - roadX) > .1 ? Position{roadX, person.position.y}
                                                            : Position{roadX, target.y};
    }
    const double distance = Distance(person.position, waypoint);
    if (distance > .01)
    {
        const double speed = person.job == Job::Machine ? 42 : (person.job == Job::Raider ? 73 : 60);
        const double step = (std::min)(distance, speed * dt);
        person.position.x += (waypoint.x - person.position.x) / distance * step;
        person.position.y += (waypoint.y - person.position.y) / distance * step;
    }
}

void WorldSociety::Die(Person& victim, Person& killer)
{
    if (!victim.alive)
    {
        return;
    }
    victim.health = 0;
    victim.alive = false;
    victim.activity = Activity::Dead;
    victim.deadTime = 0;
    ++killer.kills;
    killer.gold += victim.gold;
    killer.cargo += victim.cargo + (victim.job == Job::Machine ? 2 : 0);
    victim.gold = victim.cargo = 0;
    if (killer.job != Job::Player)
    {
        killer.maxHealth = (std::min)(180.0f, killer.maxHealth + 2);
    }
    if (victim.job != Job::Machine)
    {
        Log(L"#" + std::to_wstring(killer.id) + L" → #" + std::to_wstring(victim.id) +
            L" 사망·자산 약탈. 소속 마을에서 즉시 부활합니다.");
    }
    Revive(victim);
}

void WorldSociety::Hit(Person& attacker, Person& target, float damage)
{
    if (!target.alive || !attacker.alive || attacker.cooldown > 0)
    {
        return;
    }
    attacker.cooldown = .85f;
    attacker.shotEnd = target.position;
    attacker.shotTime = .18f;
    target.health -= damage;
    if (attacker.job == Job::Player && target.job != Job::Machine)
    {
        target.hostile = 20;
        attacker.violence = (std::min)(1.0f, attacker.violence + .025f);
    }
    if (target.health <= 0)
    {
        Die(target, attacker);
    }
}

void WorldSociety::Revive(Person& person)
{
    person.alive = true;
    person.health = person.maxHealth;
    person.position = towns[person.home].position;
    if (person.job == Job::Machine)
    {
        person.position = HuntingGround(person.home);
        person.position.x += static_cast<int>(random() % 5) * 24;
    }
    person.market = person.home;
    person.cooldown = person.hostile = person.deadTime = person.shotTime = person.actionTime = 0;
    person.activity = Activity::Travel;
    ++respawns;
    person.cooldown = 1;
    if (person.job != Job::Machine)
    {
        Log(L"#" + std::to_wstring(person.id) + L" 마을 부활 · 직업과 성장 유지");
    }
}

void WorldSociety::Step(float dt)
{
    time += dt;
    economyTimer += dt;
    if (economyTimer >= 10)
    {
        economyTimer -= 10;
        for (auto& resident : people)
        {
            if (resident.job != Job::Player && resident.job != Job::Machine && resident.gold > 0)
            {
                --resident.gold;
                ++towns[resident.home].gold;
            }
        }
    }
    for (auto& person : people)
    {
        person.cooldown = (std::max)(0.0f, person.cooldown - dt);
        person.shotTime = (std::max)(0.0f, person.shotTime - dt);
        person.hostile = (std::max)(0.0f, person.hostile - dt);
        if (!person.alive)
        {
            Revive(person);
            continue;
        }
        if (person.job == Job::Player)
        {
            if (TownAt(person.position) >= 0 && person.cooldown <= 0)
            {
                person.health = (std::min)(person.maxHealth, person.health + dt * 2);
            }
            continue;
        }
        person.actionTime -= dt;
        if (person.actionTime <= 0)
        {
            Decide(person);
            person.actionTime = 1;
        }
        Person* target = nullptr;
        double nearest = person.job == Job::Machine ? 130 : 220;
        for (auto& other : people)
        {
            if (!other.alive || other.id == person.id)
            {
                continue;
            }
            const bool machineEnemy =
                person.job == Job::Machine && other.job != Job::Machine && TownAt(other.position) < 0;
            const bool hunting =
                person.job != Job::Machine && person.activity == Activity::Hunt && other.job == Job::Machine;
            const bool raiding = person.activity == Activity::Raid && other.job != Job::Machine &&
                                 other.job != Job::Raider && TownAt(other.position) < 0 &&
                                 TownAt(person.position) < 0 && (other.gold > 0 || other.cargo > 0);
            const bool revenge = other.job == Job::Player && person.hostile > 0;
            const bool defending = other.job == Job::Raider && person.job == Job::Hunter &&
                                   TownAt(person.position) < 0 && TownAt(other.position) < 0;
            const double distance = Distance(person.position, other.position);
            if ((machineEnemy || hunting || raiding || revenge || defending) && distance < nearest)
            {
                nearest = distance;
                target = &other;
            }
        }
        if (target && person.activity != Activity::Rest)
        {
            // NPC fights stay on streets; targets inside buildings cannot be shot through walls.
            const bool sameStreet = std::abs(person.position.y - target->position.y) < 24 ||
                                    std::abs(person.position.x - target->position.x) < 24;
            if (nearest < 85 && sameStreet)
            {
                Hit(person, *target, person.job == Job::Machine ? 3.0f : 9.0f);
            }
            else
            {
                Position chase = target->position;
                chase.y = 32 + std::round((chase.y - 32) / 384) * 384;
                Move(person, chase, dt);
            }
            continue;
        }
        if (person.job == Job::Machine)
        {
            auto patrol = HuntingGround(person.home);
            patrol.x += static_cast<int>(person.id % 5) * 24;
            Move(person, patrol, dt);
            continue;
        }
        Move(person, person.destination, dt);
        if (Distance(person.position, person.destination) > 8)
        {
            continue;
        }
        const int townIndex = TownAt(person.position);
        if (person.activity == Activity::Rest && townIndex >= 0)
        {
            person.health = (std::min)(person.maxHealth, person.health + dt * 8);
            // Keep resting until sufficiently recovered rather than oscillating at 45%.
            if (person.health < person.maxHealth * .9f)
            {
                person.actionTime = 1;
            }
        }
        else if (person.activity == Activity::Trade && townIndex >= 0)
        {
            auto& town = towns[townIndex];
            Sell(person, town);
            if (person.job == Job::Merchant)
            {
                // Buy at the cheap depot, sell at a dearer market. Never buy solely to sell at a loss.
                if (townIndex == 0)
                {
                    Buy(person, town);
                }
                person.market = townIndex == 0 ? 1 + static_cast<int>(person.id % 2) : 0;
            }
            person.actionTime = 0;
            Decide(person);
        }
        else if (person.activity == Activity::Reflect && townIndex >= 0)
        {
            // Fixed-step accumulation, independent of render rate.
            person.deadTime += dt;
            if (person.deadTime >= 6)
            {
                person.deadTime = 0;
                ++person.insight;
                person.maxHealth = (std::min)(180.0f, person.maxHealth + 1);
                person.health = (std::min)(person.maxHealth, person.health + 5);
                person.wisdom = (std::min)(1.0f, person.wisdom + .002f);
            }
        }
    }
}

void WorldSociety::Update(float dt)
{
    if (!std::isfinite(dt) || dt <= 0)
    {
        return;
    }
    accumulator += (std::min)(dt, .5f);
    while (accumulator >= .1f)
    {
        Step(.1f);
        accumulator -= .1f;
    }
}

bool WorldSociety::Fire(double range, float damage, const std::function<bool(Position, Position)>& clearShot)
{
    auto& player = Player();
    if (!player.alive || player.cooldown > 0)
    {
        return false;
    }
    Person* target = nullptr;
    double nearest = range;
    for (auto& person : people)
    {
        if (person.job == Job::Player || !person.alive)
        {
            continue;
        }
        const bool hostile = person.job == Job::Machine || person.hostile > 0 ||
                             (person.job == Job::Raider && TownAt(person.position) < 0);
        if (!hostile && !(pk && person.id == selected))
        {
            continue;
        }
        const double distance = Distance(player.position, person.position);
        if (distance < nearest && clearShot(player.position, person.position))
        {
            nearest = distance;
            target = &person;
        }
    }
    if (!target)
    {
        return false;
    }
    Hit(player, *target, damage);
    return true;
}

void WorldSociety::TogglePK()
{
    pk = !pk;
    Log(pk ? L"PK 켜짐: N으로 선택한 인물도 드론이 공격합니다. 마을에서도 보복합니다."
           : L"PK 꺼짐: 고장 드론·야외 약탈자·보복 중인 인물만 공격합니다.");
}

void WorldSociety::SelectNext()
{
    std::vector<std::uint64_t> nearby;
    for (const auto& person : people)
    {
        if (person.job != Job::Player && person.alive && Distance(Player().position, person.position) < 500)
        {
            nearby.push_back(person.id);
        }
    }
    const auto found = std::find(nearby.begin(), nearby.end(), selected);
    selected = nearby.empty()
                   ? 0
                   : (found == nearby.end() || found + 1 == nearby.end() ? nearby.front() : *(found + 1));
}

void WorldSociety::Interact(char action)
{
    auto& player = Player();
    if (!player.alive)
    {
        return;
    }
    const int index = TownAt(player.position);
    if (index < 0)
    {
        Log(L"거래는 마을의 청록색 거점 주변에서 가능합니다.");
        return;
    }
    auto& town = towns[index];
    if (action == 'e')
    {
        if (!Sell(player, town))
        {
            Log(L"판매할 부품이 없거나 시장의 자금이 부족합니다.");
        }
    }
    else if (action == 't')
    {
        if (player.health >= player.maxHealth)
        {
            Log(L"이미 체력이 가득합니다.");
        }
        else if (player.gold >= 10)
        {
            player.gold -= 10;
            town.gold += 10;
            player.health = player.maxHealth;
            Log(L"정비소 치료 완료: 10 크레딧.");
        }
        else
        {
            Log(L"치료 비용 10 크레딧이 필요합니다. 마을에서 기다리면 천천히 회복합니다.");
        }
    }
    else if (action == 'y')
    {
        const int cost = 30 + player.weapon * 10;
        if (player.weapon >= 8)
        {
            Log(L"드론 강화 최대 단계입니다.");
        }
        else if (player.gold >= cost && town.stock > 0)
        {
            player.gold -= cost;
            town.gold += cost;
            --town.stock;
            ++player.weapon;
            Log(L"드론 강화 완료: +" + std::to_wstring(player.weapon));
        }
        else
        {
            Log(L"강화 비용 " + std::to_wstring(cost) + L" 크레딧과 시장 부품 1개가 필요합니다.");
        }
    }
}

const WorldSociety::Person* WorldSociety::Selected() const
{
    for (const auto& person : people)
    {
        if (person.id == selected)
        {
            return &person;
        }
    }
    return nullptr;
}

const std::vector<WorldSociety::Person>& WorldSociety::People() const
{
    return people;
}

const std::vector<WorldSociety::Town>& WorldSociety::Towns() const
{
    return towns;
}

const std::deque<std::wstring>& WorldSociety::Events() const
{
    return events;
}

WorldSociety::Person& WorldSociety::Player()
{
    return people.front();
}

const WorldSociety::Person& WorldSociety::Player() const
{
    return people.front();
}

bool WorldSociety::PK() const
{
    return pk;
}

double WorldSociety::Time() const
{
    return time;
}

int WorldSociety::Trades() const
{
    return trades;
}

int WorldSociety::Respawns() const
{
    return respawns;
}

const wchar_t* WorldSociety::JobName(Job job)
{
    const wchar_t* names[] = {L"사냥꾼", L"상인", L"약탈자", L"구도자", L"고장 드론", L"현장 요원"};
    return names[static_cast<int>(job)];
}

const wchar_t* WorldSociety::ActivityName(Activity activity)
{
    const wchar_t* names[] = {L"이동", L"사냥", L"약탈", L"거래", L"귀환·회복", L"성찰", L"사망"};
    return names[static_cast<int>(activity)];
}
